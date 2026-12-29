// Fuzzes sinfer::artifact::Reader, the .sinfer model-artifact reader (header, object table, geometry and
// external-file declarations). Reader only opens a path, so the input is written to a scratch file under
// $TMPDIR (mkstemp, removed after each run) and opened; the file is the whole input.
#include "artifact/reader.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <unistd.h>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const char* dir = std::getenv("TMPDIR");
    std::string path = std::string(dir && *dir ? dir : "/tmp") + "/surogate-artifact-XXXXXX";
    const int fd = ::mkstemp(path.data());
    if (fd < 0) { return 0; }
    size_t off = 0;
    while (off < size) {
        const ssize_t w = ::write(fd, data + off, size - off);
        if (w <= 0) { break; }
        off += static_cast<size_t>(w);
    }
    ::close(fd);
    try {
        sinfer::artifact::Reader reader(path);
        for (const auto& object : reader.objects()) {
            (void)sinfer::artifact::object_name(object);
            (void)sinfer::artifact::object_bytes(object);
            (void)reader.payload(object);
        }
        (void)reader.geometry();
        (void)reader.external_files();
    } catch (const std::exception&) {
    }
    ::unlink(path.c_str());
    return 0;
}
