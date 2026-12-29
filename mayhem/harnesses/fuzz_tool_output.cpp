// Fuzzes the parsers of text the MODEL generates (steered by prompt injection): tool-call extraction for
// every ToolCallFormat, the streaming tool-call filter, the reasoning split, and the tool-argument schema
// check. First byte selects the format; the rest is the generated text.
#include "serve/output_parsers.h"
#include "serve/tool_call_parser.h"
#include "serve/tool_constraints.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

using namespace sinfer::serve;

static std::vector<ToolDefinition> make_tools() {
    std::vector<ToolDefinition> tools;
    ToolDefinition weather;
    weather.name = "get_weather";
    weather.description = "Weather lookup";
    weather.parameters_json =
        R"({"type":"object","properties":{"city":{"type":"string"},"days":{"type":"integer"},"units":{"type":"string","enum":["c","f"]},"coords":{"type":"array","items":{"type":"number"}}},"required":["city"]})";
    weather.definition_json = R"({"type":"function","function":{"name":"get_weather","parameters":)" +
                              weather.parameters_json + "}}";
    tools.push_back(weather);
    ToolDefinition code;
    code.name = "run_code";
    code.parameters_json = R"({"type":"object","properties":{"code":{"type":"string"},"opts":{"type":"object","properties":{"flag":{"type":"boolean"}}}}})";
    code.definition_json = R"({"type":"function","function":{"name":"run_code"}})";
    tools.push_back(code);
    return tools;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) { return -1; }
    static const std::vector<ToolDefinition> tools = make_tools();
    const uint8_t sel = data[0];
    const std::string text(reinterpret_cast<const char*>(data + 1), size - 1);
    static const ToolCallFormat formats[] = {ToolCallFormat::QwenXml,  ToolCallFormat::Qwen3Coder, ToolCallFormat::MuseAtem,
                                             ToolCallFormat::Spark25,  ToolCallFormat::Llama3Json, ToolCallFormat::Gemma4,
                                             ToolCallFormat::Mistral,  ToolCallFormat::None};
    const ToolCallFormat format = formats[sel & 0x7];
    const bool constrained = (sel & 0x8) != 0;
    try {
        const auto parsed = parse_tool_calls(format, text, 64, (sel & 0x10) ? tools : std::vector<ToolDefinition>{}, constrained);
        for (const auto& call : parsed.tool_calls) {
            for (const auto& tool : tools) {
                if (tool.name == call.name) { (void)tool_arguments_match_schema(tool, call.arguments_json); }
            }
        }
        (void)split_reasoning((sel & 0x20) ? ReasoningFormat::ThinkTags : ReasoningFormat::None, std::string(), text);
        // Streaming path: feed the text in two pieces split by a byte of the input.
        ToolCallStreamFilter filter((sel & 7) == 0 || (sel & 7) == 4, (sel & 7) == 2, (sel & 7) == 5,
                                    (sel & 7) == 1, (sel & 7) == 6);
        const size_t cut = text.empty() ? 0 : static_cast<uint8_t>(text[0]) % (text.size() + 1);
        (void)filter.feed(std::string_view(text).substr(0, cut));
        (void)filter.feed(std::string_view(text).substr(cut));
        (void)filter.finish(parsed.is_tool_call_response);
    } catch (const std::exception&) {
    }
    return 0;
}
