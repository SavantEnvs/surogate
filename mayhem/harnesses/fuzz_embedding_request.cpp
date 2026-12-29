// Fuzzes parse_embedding_request (serve/encoder/embedding_request.h), the /v1/embeddings body parser
// (upstream fix c7888c1814 "honor embedding requests"). Bytes are the JSON body; the model limits are
// fixed to a typical small encoder and the text encoder is a deterministic byte->token map.
#include "encoder/embedding_request.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string body(reinterpret_cast<const char*>(data), size);
    auto json = nlohmann::json::parse(body, nullptr, /*allow_exceptions=*/false);
    if (json.is_discarded()) { return -1; }
    const auto encode = [](const std::string& text) {
        std::vector<std::int32_t> ids;
        for (const unsigned char c : text) { ids.push_back(static_cast<std::int32_t>(c)); }
        return ids;
    };
    try {
        const auto request = sinfer::encoder::parse_embedding_request(json, "embed-model", 32000, 512, 1024, encode);
        // Serializing the vector the request asks for is the next thing the server does.
        if (!request.sequences.empty()) {
            (void)sinfer::encoder::encode_embedding(std::vector<float>(request.dimensions, 0.5f),
                                                    request.dimensions, request.base64);
        }
    } catch (const std::exception&) {
    }
    return 0;
}
