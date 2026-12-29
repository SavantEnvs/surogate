#!/usr/bin/env bash
#
# mayhem/build.sh — builds the fuzz harnesses over surogate's CPU-only serving parsers.
#
# surogate proper needs nvcc/CUDA (csrc/CMakeLists.txt); the request/output parsers under
# csrc/src/serve/serve do not, so they are compiled directly (the same .cpp files CMake lists for
# `sinfer_serve`) with the sanitizer flags, and each harness links them. nlohmann/json comes from apt.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
S="$SRC/csrc/src/serve"
OUT="$SRC/build-fuzz"          # gitignored upstream (`build*/**`)
mkdir -p "$OUT/san" "$OUT/plain"
INC="-I$S -I$S/../ -I$S/../third_party/cpp-httplib"
CXXSTD="-std=c++20"
LIBS="serve/openai_schema serve/anthropic_schema serve/responses_schema serve/output_parsers serve/tool_call_parser serve/tool_constraints serve/vllm_tool_arguments serve/vllm_qwen3_parser family/impl/frontend/mistral_render family/impl/frontend/inkling_json"
# vllm_tool_arguments.cpp declares `PyValue` with a std::vector of an incomplete type in its own members; libstdc++-14
# under clang evaluates that too early and rejects it. Upstream's file stays untouched: a copy is made in build-fuzz
# with out-of-line (defaulted) special members for PyValue (mayhem/complete_pyvalue.awk), and that copy is compiled
# with clang and SanCov like every other object.
GEN="$OUT/gen"; mkdir -p "$GEN"
awk -f "$SRC/mayhem/complete_pyvalue.awk" "$S/serve/vllm_tool_arguments.cpp" > "$GEN/vllm_tool_arguments.cpp"
src_of() { if [ "$1" = serve/vllm_tool_arguments ]; then echo "$GEN/vllm_tool_arguments.cpp"; else echo "$S/$1.cpp"; fi; }

# 1) the sanitized project objects (fuzz build).
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1"
for l in $LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $INC -I$S/serve $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$(src_of $l)" -o "$OUT/san/$(basename $l).o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
wait
OBJS=""; for l in $LIBS; do OBJS="$OBJS $OUT/san/$(basename $l).o"; done

# 1b) tokenizer + chat template (minja, fmt header-only) and the .sinfer artifact reader: CPU-only sources.
#     minja is a pinned header-only copy from the image (/opt/toolchains/deps); it is copied to build-fuzz and
#     given upstream's own csrc/cmake/patch_minja.sh patch, exactly as CMake's FetchContent step does.
MINJA_SRC="${MINJA_SRC:-/opt/toolchains/deps/minja-143465ab/src}"
rm -rf "$OUT/minja" && mkdir -p "$OUT/minja" && cp -r "$MINJA_SRC/include" "$OUT/minja/include" && chmod -R u+w "$OUT/minja"
(cd "$OUT/minja" && bash "$SRC/csrc/cmake/patch_minja.sh")
T="$SRC/csrc/src"
TOK_INC="-I$T -I$T/tokenizer -I$OUT/minja/include -DFMT_HEADER_ONLY=1"
TOK_LIBS="tokenizer/tokenizer tokenizer/tok_profile tokenizer/unicode tokenizer/unicode_data"
ART_LIBS="reader storage_layouts"
INK_LIBS="inkling_parse inkling_render"
MEDIA_SRC="$S/product/media_acquire/acquire.cpp"
IMG_LIBS="pil_jpeg pil_webp"   # decode.cpp (FFmpeg) is not built: the harness calls these directly
for l in $TOK_LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $TOK_INC $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$T/$l.cpp" -o "$OUT/san/tok_$(basename $l).o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
for l in $ART_LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $INC $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$S/artifact/$l.cpp" -o "$OUT/san/art_$l.o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
for l in $INK_LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $INC $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$S/family/impl/frontend/$l.cpp" -o "$OUT/san/ink_$l.o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
# shellcheck disable=SC2086
$CXX $CXXSTD $INC $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$MEDIA_SRC" -o "$OUT/san/media_acquire.o" &
for l in $IMG_LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD -I$S/media $INC $FUZZ_FLAGS -fsanitize=fuzzer-no-link -c "$S/media/decode/$l.cpp" -o "$OUT/san/img_$l.o" &
done
wait
OBJS_INK="$OBJS"; for l in $INK_LIBS; do OBJS_INK="$OBJS_INK $OUT/san/ink_$l.o"; done
OBJS_TOK=""; for l in $TOK_LIBS; do OBJS_TOK="$OBJS_TOK $OUT/san/tok_$(basename $l).o"; done
OBJS_ART=""; for l in $ART_LIBS; do OBJS_ART="$OBJS_ART $OUT/san/art_$l.o"; done

# 2) lsan hook + the harnesses (fuzzer binary + standalone reproducer each)
# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
for h in fuzz_request_schema fuzz_embedding_request fuzz_tool_output fuzz_tool_schema fuzz_tokenizer fuzz_chat_template fuzz_artifact_reader fuzz_inkling_output fuzz_media_acquire fuzz_image_decode; do
  HINC="$INC"; HOBJS="$OBJS"; HLIBS=""
  case "$h" in
    fuzz_tokenizer|fuzz_chat_template) HINC="$TOK_INC"; HOBJS="$OBJS_TOK" ;;
    fuzz_artifact_reader) HOBJS="$OBJS_ART" ;;
    fuzz_inkling_output) HOBJS="$OBJS_INK" ;;
    fuzz_media_acquire) HOBJS="$OUT/san/media_acquire.o" ;;
    fuzz_image_decode) HINC="$INC -I$S/media"; HOBJS="$OUT/san/img_pil_jpeg.o $OUT/san/img_pil_webp.o"; HLIBS="-ljpeg -lwebp -lwebpdemux" ;;
  esac
  # shellcheck disable=SC2086
  $CXX $CXXSTD $HINC $FUZZ_FLAGS $LIB_FUZZING_ENGINE "$SRC/mayhem/harnesses/$h.cpp" $HOBJS "$OUT/lsan_off.o" -lcurl $HLIBS -lpthread -o "$SRC/$h" &
  # shellcheck disable=SC2086
  $CXX $CXXSTD $HINC $FUZZ_FLAGS "$SRC/mayhem/harnesses/$h.cpp" $HOBJS "$OUT/lsan_off.o" "$OUT/standalone_main.o" -lcurl $HLIBS -lpthread -o "$SRC/$h-standalone" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
wait

# 3) the functional oracle, with the project's NORMAL flags (no sanitizers), run by test.sh
for l in $LIBS; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $INC -I$S/serve -O1 $COVERAGE_FLAGS -c "$(src_of $l)" -o "$OUT/plain/$(basename $l).o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
wait
OBJS_P=""; for l in $LIBS; do OBJS_P="$OBJS_P $OUT/plain/$(basename $l).o"; done
# shellcheck disable=SC2086
$CXX $CXXSTD $INC -O1 $COVERAGE_FLAGS "$SRC/mayhem/selftest.cpp" $OBJS_P -lpthread -o "$SRC/surogate_selftest"

# 4) upstream's own CPU-only tests (csrc/src/testing/serve), built with the project's NORMAL flags and
#    -UNDEBUG (as its CMake does for the tool-constraint tests), run by test.sh. Each links only objects built
#    above plus translate/system_prompt_append. A test is left out only when it needs CUDA headers/libraries,
#    llguidance or FFmpeg (listed in test.sh).
UT="$SRC/csrc/src/testing/serve"
UOUT="$SRC/build-fuzz/upstream-tests"; mkdir -p "$UOUT"
for l in serve/translate serve/system_prompt_append; do
  # shellcheck disable=SC2086
  $CXX $CXXSTD $INC -O1 -UNDEBUG -c "$S/$l.cpp" -o "$OUT/plain/$(basename $l).o" &
done
wait
OBJS_U="$OBJS_P $OUT/plain/translate.o $OUT/plain/system_prompt_append.o"
UINC="$INC -I$UT -I$OUT/minja/include -DFMT_HEADER_ONLY=1"
# name:source  (jinja_compat and embedding_request are header-only; the rest link the serve objects)
for spec in sinfer_jinja_compat_test:family/test_jinja_compat.cpp:0 sinfer_embedding_request_test:encoder/test_embedding_request.cpp:0 \
            sinfer_tool_call_parser_test:test_tool_call_parser.cpp:1 sinfer_vllm_tool_arguments_test:test_vllm_tool_arguments.cpp:1 \
            sinfer_openai_schema_test:test_openai_schema.cpp:1 sinfer_responses_schema_test:test_responses_schema.cpp:1 \
            sinfer_anthropic_schema_test:test_anthropic_schema.cpp:1; do
  IFS=: read -r name src link <<<"$spec"
  O=""; [ "$link" = 1 ] && O="$OBJS_U"
  # shellcheck disable=SC2086
  $CXX $CXXSTD $UINC -O1 -UNDEBUG -DSINFER_SOURCE_DIR="\"$UT\"" "$UT/$src" $O -lpthread -o "$UOUT/$name" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
wait
