#!/usr/bin/env bash
#
# mayhem/test.sh — RUNS upstream's CPU-only tests plus surogate_selftest (all built by build.sh with normal flags).
# Selftest: known-answer checks over the request / tool-call / reasoning parsers (each asserts a parsed value).
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# 1) upstream's own CPU-only tests (build.sh step 4), run from the repo root. Each binary is one case:
#    exit 0 = pass, 77 = upstream's skip convention, anything else = fail. Left out, and why:
#      CUDA headers (cuda_runtime.h / cuda_bf16.h via core/device.h, api/ops/*.h, utilities/dtype.h):
#        test_output_parsers (links generation_service.cpp), test_vllm_qwen3_parser, test_vllm_max_tokens,
#        test_decisions*, test_thinking_*, test_http_*, test_lora_*, test_kv_*, test_inkling*, test_mistral*,
#        test_frontend/test_bpe_merges/test_prompt_parity (family/impl/frontend/*.h -> device headers),
#        test_media_decode (FFmpeg), the ops/* and turns_*/tts_*/speech_* tests (kernels, ggml)
#      llguidance (runtime/contract/constraint.cpp includes llguidance.h): test_tool_constraints,
#        test_json_constraint
#      libomp (encoder/cpu/cpu_ops.cpp includes omp.h): encoder/test_cpu_ops
up=0; upfail=0; upskip=0
for t in "$SRC"/build-fuzz/upstream-tests/sinfer_*_test; do
  [ -x "$t" ] || { echo "missing upstream test binary $t" >&2; upfail=$((upfail + 1)); continue; }
  echo "== $(basename "$t")"
  "$t"; rc=$?
  case "$rc" in 0) up=$((up + 1)) ;; 77) upskip=$((upskip + 1)) ;; *) echo "FAIL $(basename "$t") rc=$rc"; upfail=$((upfail + 1)) ;; esac
done
n_bins=$(find "$SRC/build-fuzz/upstream-tests" -name 'sinfer_*_test' -type f 2>/dev/null | wc -l)
[ "$n_bins" -ge 7 ] || { echo "expected 7 upstream test binaries, found $n_bins" >&2; upfail=$((upfail + 1)); }

# 2) the agent-written known-answer selftest
runner="$SRC/surogate_selftest"
[ -x "$runner" ] || { echo "missing $runner (mayhem/build.sh builds it)" >&2; emit_ctrf selftest 0 1 0; exit 1; }
out="$("$runner" 2>&1)"; rc=$?
echo "$out"
passed=$(printf '%s\n' "$out" | grep -c '^PASS ')
failed=$(printf '%s\n' "$out" | grep -c '^FAIL ')
# a run that printed no summary line (crash, neutered binary) is a failure even with zero FAIL lines
printf '%s\n' "$out" | grep -q '^SELFTEST passed=' || failed=$((failed + 1))
[ "$rc" -eq 0 ] || failed=$((failed + 1))
emit_ctrf surogate-upstream-and-selftest $((passed + up)) $((failed + upfail)) "$upskip"
