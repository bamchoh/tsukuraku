// Fuzz target (#798): what a Modbus RTU / ASCII unit answers - the length an RTU response announces, its CRC, an
// ASCII line. The first byte says how many bytes of the RTU frame have come so far.
#include "fuzz_input.hpp"
#include "modbus_link.hpp"

HML_FUZZ_TARGET(modbus)
{
    using namespace hml;
    fuzz::Input in(data, size);
    const uint8_t choice = in.choice();
    const uint8_t* p = in.bytes();
    const int len = in.len();
    (void)modbus_rtu_response_len(p, std::min(len, static_cast<int>(choice)));
    (void)modbus_rtu_check(p, len);
    std::vector<uint8_t> adu;
    (void)modbus_ascii_decode(in.text(), adu);
    return 0;
}
