// Fuzzes the Inkling frontend: parse_output (the model's generated text -> reasoning / content / tool calls,
// run on every Inkling reply) and parse_chat_request (the request body -> ChatRequest).
// Layout: u8 mode | rest. mode bit0 set: rest is a chat-request body for parse_chat_request.
// mode bit0 clear: rest is the generated text, parsed against a fixed request whose bit1 picks
// tool_choice auto vs. required and whose bit2 picks the finish reason ("stop" / "length").
#include "family/impl/frontend/inkling_parse.h"
#include "family/impl/frontend/inkling_render.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ink = sinfer::family::frontend_internal::inkling;

static const std::vector<std::string> kSpellings = {
    "<|message_user|>", "<|message_model|>", "<|message_system|>", "<|message_tool|>", "<|content_text|>",
    "<|content_image|>", "<|content_model_end_sampling|>", "<|content_thinking|>", "<|content_tool_error|>",
    "<|content_xml|>", "<|content_invoke_tool_json|>", "<|content_invoke_tool_text|>", "<|end_message|>"};

static const char* kBodyAuto = R"({"model": "m", "messages": [{"role": "user", "content": "book"}], "tools": [
 {"type": "function", "function": {"name": "book", "description": "d", "parameters": {"type": "object", "properties": {
  "flight_date": {"type": "string"}, "seats": {"type": "integer"}, "tags": {"type": "array", "items": {"type": "string"}},
  "cls": {"enum": ["eco", "biz"]}, "any": {"anyOf": [{"type": "integer"}, {"type": "string"}]},
  "flag": {"type": "boolean"}, "price": {"type": "number"}, "meta": {"type": "object"}}}}}]})";
static const char* kBodyRequired = R"({"model": "m", "messages": [{"role": "user", "content": "book"}], "tool_choice": "required", "tools": [
 {"type": "function", "function": {"name": "book", "parameters": {"type": "object", "properties": {"seats": {"type": "integer"}}}}}]})";

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) { return -1; }
    const std::string_view rest(reinterpret_cast<const char*>(data + 1), size - 1);
    try {
        if (data[0] & 1) {
            (void)ink::parse_chat_request(rest);
            return 0;
        }
        const ink::SpecialTokens tokens = ink::SpecialTokens::resolve([](std::string_view s) -> std::optional<int> {
            for (std::size_t i = 0; i < kSpellings.size(); ++i) {
                if (kSpellings[i] == s) { return 200000 + static_cast<int>(i); }
            }
            return std::nullopt;
        });
        const ink::ParserVocabulary vocabulary = ink::ParserVocabulary::from(tokens, kSpellings);
        const ink::ChatRequest request = ink::parse_chat_request((data[0] & 2) ? kBodyRequired : kBodyAuto);
        (void)ink::parse_output(rest, request, (data[0] & 4) ? "length" : "stop", vocabulary);
    } catch (const std::exception&) {
    }
    return 0;
}
