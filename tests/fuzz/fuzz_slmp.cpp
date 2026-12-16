// Fuzz target (#798): what a MELSEC PLC answers over SLMP - the response header, the whole response, bits in its data.
// The first byte chooses the frame (3E / 4E) and the number of bit points a read asked for.
#include "fuzz_input.hpp"
#include "slmp.hpp"

HML_FUZZ_TARGET(slmp)
{
    using namespace hml;
    fuzz::Input in(data, size);
    const uint8_t choice = in.choice();
    const bool frame4e = choice & 1;
    const uint8_t* p = in.bytes();
    const int len = in.len();
    std::string err;
    const int hl = slmp_response_header_len(frame4e);
    if(len >= hl) (void)slmp_response_body_len(p, frame4e, len - hl);
    SlmpResponse r;
    if(slmp_parse_response(p, len, frame4e, r, &err)) {
        const size_t points = std::min(static_cast<size_t>(choice >> 1), r.data.size() * 2);   // (as the driver asks)
        (void)slmp_unpack_bits(r.data.data(), r.data.size(), points);
    }
    return 0;
}
