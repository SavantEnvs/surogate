// Fuzzes the Pillow-style JPEG and WebP decoders that parse untrusted client image bytes
// (csrc/src/serve/media/decode/pil_jpeg.cpp: libjpeg; pil_webp.cpp: libwebp). Byte 0 picks the format,
// the rest is the image: for each, the header probe and the full decode, as decode_image_pil /
// probe_image_pil call them (decode.cpp).
//
// decode_image / decode_image_pil / probe_image_pil themselves live in decode.cpp, which includes the
// libav* headers (libavcodec/avformat/swscale) and holds the FFmpeg decoder in every function, so they
// cannot link without FFmpeg; the JPEG/WebP branches they dispatch to are these detail:: functions, which
// are declared in decode.cpp (lines 647-655) and are called here directly with the same arguments.
#include "media/decode/decode.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <utility>

namespace sinfer::media::decode::detail {
PilImage decode_jpeg_pil(std::span<const std::uint8_t> bytes, std::uint64_t max_pixels);
std::pair<int, int> probe_jpeg_pil(std::span<const std::uint8_t> bytes);
PilImage decode_webp_pil(std::span<const std::uint8_t> bytes, std::uint64_t max_pixels);
std::pair<int, int> probe_webp_pil(std::span<const std::uint8_t> bytes);
} // namespace sinfer::media::decode::detail

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) { return -1; }
    namespace d = sinfer::media::decode::detail;
    const std::span<const std::uint8_t> bytes(data + 1, size - 1);
    constexpr std::uint64_t kMaxPixels = 16ULL << 20;  // 16 Mpixel cap, as the Policy's budget does in production
    const bool jpeg = (data[0] & 1) == 0;
    try {
        (void)(jpeg ? d::probe_jpeg_pil(bytes) : d::probe_webp_pil(bytes));
    } catch (const std::exception&) {
    }
    try {
        (void)(jpeg ? d::decode_jpeg_pil(bytes, kMaxPixels) : d::decode_webp_pil(bytes, kMaxPixels));
    } catch (const std::exception&) {
    }
    return 0;
}
