// Known-answer checks over the serving parsers the harnesses fuzz. Built with normal flags by build.sh and
// run by test.sh, which reads the PASS/FAIL lines. Every check asserts a parsed VALUE.
#include "encoder/embedding_request.h"
#include "serve/openai_schema.h"
#include "serve/anthropic_schema.h"
#include "serve/output_parsers.h"
#include "serve/tool_call_parser.h"

#include <nlohmann/json.hpp>

#include <iostream>
#include <string>

using namespace sinfer::serve;
using Json = nlohmann::json;
using OJson = nlohmann::ordered_json;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* name) {
    std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
    (ok ? g_pass : g_fail)++;
}

int main() {
    // Chat Completions body -> GenerationRequest
    {
        RequestLimits limits;
        const auto req = parse_chat_completion_request(
            OJson::parse(R"({"model":"m1","max_tokens":33,"stream":true,"messages":[{"role":"system","content":"s"},{"role":"user","content":"hi"}]})"),
            limits);
        check(req.model == "m1", "chat: model");
        check(req.max_tokens == 33 && req.max_tokens_set, "chat: max_tokens");
        check(req.stream, "chat: stream");
        check(req.messages.size() == 2, "chat: two messages");
        bool threw = false;
        try { (void)parse_chat_completion_request(OJson::parse(R"({"model":"m1","messages":"nope"})"), limits); }
        catch (const ApiException& e) { threw = e.error().status == 400; }
        check(threw, "chat: bad messages rejected with 400");
    }
    // Completions
    {
        RequestLimits limits;
        const auto req = parse_completion_request(OJson::parse(R"({"model":"m2","prompt":"once upon","max_tokens":5})"), limits);
        check(req.raw_prompt && *req.raw_prompt == "once upon" && req.max_tokens == 5, "completion: prompt + max_tokens");
    }
    // Anthropic Messages
    {
        RequestLimits limits;
        const auto req = parse_messages_request(
            OJson::parse(R"({"model":"c1","max_tokens":9,"messages":[{"role":"user","content":"yo"}]})"), limits);
        check(req.model == "c1" && req.max_tokens == 9 && req.messages.size() == 1, "messages: fields");
    }
    // Embeddings (the upstream c7888c1814 area)
    {
        const auto encode = [](const std::string& t) { return std::vector<std::int32_t>(t.begin(), t.end()); };
        const auto r = sinfer::encoder::parse_embedding_request(
            Json::parse(R"({"model":"e","input":["ab","c"],"dimensions":4,"encoding_format":"base64"})"), "e", 1000, 16, 8, encode);
        check(r.sequences.size() == 2 && r.sequences[0] == std::vector<std::int32_t>{'a', 'b'} && r.dimensions == 4 && r.base64,
              "embedding: texts, dimensions, base64");
        const auto t = sinfer::encoder::parse_embedding_request(Json::parse(R"({"input":[1,2,3]})"), "e", 1000, 16, 8, encode);
        check(t.sequences.size() == 1 && t.sequences[0].size() == 3 && t.dimensions == 8, "embedding: token ids");
        bool threw = false;
        try { (void)sinfer::encoder::parse_embedding_request(Json::parse(R"({"input":[1,5000]})"), "e", 1000, 16, 8, encode); }
        catch (const sinfer::encoder::EmbeddingRequestError& e) { threw = e.status == 400 && e.param == "input"; }
        check(threw, "embedding: out-of-vocab id rejected");
        threw = false;
        try { (void)sinfer::encoder::parse_embedding_request(Json::parse(R"({"model":"x","input":"a"})"), "e", 1000, 16, 8, encode); }
        catch (const sinfer::encoder::EmbeddingRequestError& e) { threw = e.status == 404; }
        check(threw, "embedding: unknown model is 404");
    }
    // Model-output tool call parsing
    {
        ToolDefinition tool;
        tool.name = "get_weather";
        tool.parameters_json = R"({"type":"object","properties":{"city":{"type":"string"},"days":{"type":"integer"}}})";
        const auto parsed = parse_qwen_tool_call_output(
            "Calling.\n<tool_call>\n<function=get_weather>\n<parameter=city>\nParis\n</parameter>\n"
            "<parameter=days>\n2\n</parameter>\n</function>\n</tool_call>",
            64, {tool});
        check(parsed.is_tool_call_response && parsed.content == "Calling." && parsed.tool_calls.size() == 1, "tool: structure");
        if (!parsed.tool_calls.empty()) {
            const Json args = Json::parse(parsed.tool_calls[0].arguments_json);
            check(parsed.tool_calls[0].name == "get_weather" && args.at("city") == "Paris" && args.at("days") == 2, "tool: name and typed args");
        } else {
            check(false, "tool: name and typed args");
        }
        const auto plain = parse_tool_calls(ToolCallFormat::QwenXml, "just text", 64);
        check(!plain.is_tool_call_response && plain.content == "just text" && plain.tool_calls.empty(), "tool: plain text is content");
    }
    // Reasoning split
    {
        const auto t = split_reasoning(ReasoningFormat::ThinkTags, "why", "answer");
        check(t.reasoning == "why" && t.content == "answer", "reasoning: think tags keep the split");
        const auto n = split_reasoning(ReasoningFormat::None, "why", "answer");
        check(n.reasoning.empty() && n.content == "whyanswer", "reasoning: none rejoins the stream");
    }
    std::cout << "SELFTEST passed=" << g_pass << " failed=" << g_fail << '\n';
    return g_fail == 0 ? 0 : 1;
}
