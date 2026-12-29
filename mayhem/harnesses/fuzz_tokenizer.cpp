// Fuzzes tokenizer::Tokenizer::from_sources (tokenizer.json parse: model, normalizer, pre-tokenizer,
// added tokens) and then encode / decode on the same input. Input layout (seeds in testsuite/):
//   u32 little-endian N | N bytes of tokenizer.json | the rest is the text to encode.
// An input shorter than 4 bytes or with N past the end is rejected (-1): the layout needs both parts.
#include "tokenizer/tokenizer.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 4) { return -1; }
    const size_t n = static_cast<size_t>(data[0]) | static_cast<size_t>(data[1]) << 8 |
                     static_cast<size_t>(data[2]) << 16 | static_cast<size_t>(data[3]) << 24;
    if (n > size - 4) { return -1; }
    tokenizer::Tokenizer::Sources sources;
    sources.tokenizer_json.assign(reinterpret_cast<const char*>(data + 4), n);
    const std::string text(reinterpret_cast<const char*>(data + 4 + n), size - 4 - n);
    try {
        const auto tok = tokenizer::Tokenizer::from_sources(sources);
        const auto ids = tok.encode(text, true);
        (void)tok.decode(ids);
        (void)tok.encode_with_special_tokens(text);
        (void)tok.encode_ordinary(text);
    } catch (const std::exception&) {
    }
    return 0;
}
