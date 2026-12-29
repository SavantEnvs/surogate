// Fuzzes Tokenizer::apply_chat_template_json, the minja (Jinja) chat-template renderer the server and
// the trainer run on model-supplied templates. The tokenizer is a fixed valid one; the template and the
// messages JSON come from the input. Layout: u8 flags | u16 LE template length | template | messages JSON.
// flags bit0 add_generation_prompt, bit1 enable_thinking set, bit2 its value.
#include "tokenizer/tokenizer.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

static const char* kTokenizerJson =
    R"({"version":"1.0","model":{"type":"BPE","vocab":{"a":0,"b":1,"c":2,"ab":3,"<s>":4,"</s>":5},"merges":["a b"]},)"
    R"("added_tokens":[{"id":4,"content":"<s>","special":true},{"id":5,"content":"</s>","special":true}],)"
    R"("pre_tokenizer":{"type":"ByteLevel","add_prefix_space":false,"trim_offsets":true,"use_regex":true},)"
    R"("decoder":{"type":"ByteLevel"}})";

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 3) { return -1; }
    const size_t tl = static_cast<size_t>(data[1]) | static_cast<size_t>(data[2]) << 8;
    if (tl > size - 3) { return -1; }
    tokenizer::Tokenizer::Sources sources;
    sources.tokenizer_json = kTokenizerJson;
    nlohmann::json cfg;
    cfg["chat_template"] = std::string(reinterpret_cast<const char*>(data + 3), tl);
    cfg["bos_token"] = "<s>";
    cfg["eos_token"] = "</s>";
    sources.tokenizer_config_json = cfg.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);  // the harness builds this JSON; the template bytes are the fuzzed part
    const std::string messages(reinterpret_cast<const char*>(data + 3 + tl), size - 3 - tl);
    tokenizer::ChatTemplateVariables vars;
    if (data[0] & 2) { vars.enable_thinking = (data[0] & 4) != 0; }
    try {
        const auto tok = tokenizer::Tokenizer::from_sources(sources);
        (void)tok.apply_chat_template_json(messages, {}, (data[0] & 1) != 0, vars);
    } catch (const std::exception&) {
    }
    return 0;
}
