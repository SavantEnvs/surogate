// Fuzzes the HTTP request-body parsers of the serving layer: OpenAI Chat Completions, Completions,
// Anthropic Messages, OpenAI Responses (+ input_tokens). Called as http_server.cpp calls them: JSON
// body parsed into an ordered_json, then the schema parser with the server's RequestLimits.
// The first byte selects the parser and the RequestLimits mode; the rest is the request body.
#include "serve/anthropic_schema.h"
#include "serve/openai_schema.h"
#include "serve/responses_schema.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

using namespace sinfer::serve;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) { return -1; }
    const uint8_t sel = data[0];
    const std::string body(reinterpret_cast<const char*>(data + 1), size - 1);
    auto json = nlohmann::ordered_json::parse(body, nullptr, /*allow_exceptions=*/false);
    if (json.is_discarded()) { return -1; }
    RequestLimits limits;
    limits.vllm_max_tokens = (sel & 0x10) != 0;
    limits.raw_chat        = (sel & 0x20) != 0;
    limits.native_chat     = (sel & 0x40) != 0;
    limits.default_max_tokens = (sel & 0x80) ? 256 : 0;
    try {
        switch (sel & 0x7) {
        case 0: (void)parse_chat_completion_request(json, limits); break;
        case 1: (void)parse_completion_request(json, limits); break;
        case 2: (void)parse_messages_request(json, limits); break;
        case 3: (void)parse_responses_request(json, limits); break;
        case 4: (void)parse_response_input_tokens_request(json, limits); break;
        default: (void)parse_json_response_format(json, "response_format", (sel & 0x8) != 0); break;
        }
    } catch (const std::exception&) {
        // ApiException / json errors are how the server rejects a request (http_server.cpp catches std::exception).
    }
    return 0;
}
