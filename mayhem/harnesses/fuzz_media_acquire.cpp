// Fuzzes media_acquire::acquire_bytes' data-URI and URL policy, the entry point for every image/audio the
// serving API accepts as a "data:" URI or a URL. The input is the source string; byte 0 picks the kind.
// Remote fetching is switched off in the policy (allow_remote=false) so no input reaches the network:
// the harness covers the URI parsing, base64 decoding and the byte/scheme policy, not libcurl transfers.
// Path sources are not fuzzed: with an empty media_root they read any file, which would make a result
// depend on the host's files.
#include "product/media_acquire/acquire.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) { return -1; }
    namespace ma = sinfer::product::media_acquire;
    ma::Source source;
    source.kind = (data[0] & 1) ? ma::SourceKind::Url : ma::SourceKind::Data;
    source.value.assign(reinterpret_cast<const char*>(data + 1), size - 1);
    ma::Policy policy;
    policy.allow_remote = false;
    policy.max_bytes = 1 << 20;
    try {
        (void)ma::acquire_bytes(source, policy);
    } catch (const std::exception&) {
    }
    return 0;
}
