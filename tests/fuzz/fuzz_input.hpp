// The input of a fuzz target (#798), split: a first byte that chooses (a count, a frame type ...) and the bytes after it,
// copied to a block of their own size on the heap - a read past their end is one AddressSanitizer sees (none at all
// for no bytes: a pointer that is not null, as a driver's buffer, with nothing behind it).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// A target's entry: LLVMFuzzerTestOneInput in a libFuzzer build (-DHML_FUZZ=ON: tests/fuzz/CMakeLists.txt), else
// hml_fuzz_<name> - hml_tests runs it over the target's seeds and the inputs that once broke it (test_fuzz_inputs.cpp).
#ifdef HML_LIBFUZZER
#define HML_FUZZ_TARGET(name) extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
#else
#define HML_FUZZ_TARGET(name) int hml_fuzz_##name(const uint8_t* data, size_t size)
#endif

namespace hml::fuzz {

class Input {
public:
    Input(const uint8_t* data, size_t size)
    {
        len_ = size > 0 ? size - 1 : 0;
        bytes_.reset(new uint8_t[len_]);
        if(size > 0) { choice_ = data[0]; std::copy(data + 1, data + size, bytes_.get()); }
    }
    uint8_t        choice() const { return choice_; }
    const uint8_t* bytes() const { return bytes_.get(); }
    int            len() const { return static_cast<int>(len_); }
    std::string    text() const { return std::string(bytes_.get(), bytes_.get() + len_); }

private:
    uint8_t choice_ = 0;
    size_t  len_ = 0;
    std::unique_ptr<uint8_t[]> bytes_;
};

} // namespace hml::fuzz
