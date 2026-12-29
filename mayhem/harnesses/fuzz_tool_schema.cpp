// Fuzzes the tool-schema -> constraint compiler and the argument schema validator. A client-supplied tool
// parameters JSON schema goes through parse_chat_completion_request (as the server does), then
// make_tool_constraint builds the grammar for each tool-call format. Input: first byte = format,
// rest = a full chat request body.
#include "serve/openai_schema.h"
#include "serve/tool_constraints.h"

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
    auto json = nlohmann::ordered_json::parse(body, nullptr, false);
    if (json.is_discarded()) { return -1; }
    try {
        RequestLimits limits;
        GenerationRequest request = parse_chat_completion_request(json, limits);
        static const ToolCallFormat formats[] = {ToolCallFormat::QwenXml,  ToolCallFormat::Qwen3Coder, ToolCallFormat::MuseAtem,
                                                 ToolCallFormat::Spark25,  ToolCallFormat::Llama3Json, ToolCallFormat::Gemma4,
                                                 ToolCallFormat::Mistral,  ToolCallFormat::None};
        (void)make_tool_constraint(request, formats[sel & 0x7], (sel & 0x8) != 0);
        for (const auto& tool : request.tools) { (void)tool_arguments_match_schema(tool, R"({"a":1,"b":"x","c":[1,2]})"); }
    } catch (const std::exception&) {
    }
    return 0;
}
