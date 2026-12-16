// Fuzz target (#798): what an OMRON PLC answers over FINS/TCP or FINS/UDP - the FINS/TCP header, the node address
// handshake, the FINS response frame and BCD words in its data.
#include "fins.hpp"
#include "fuzz_input.hpp"

HML_FUZZ_TARGET(fins)
{
    using namespace hml;
    fuzz::Input in(data, size);
    (void)in.choice();
    const uint8_t* p = in.bytes();
    const int len = in.len();
    std::string err;
    if(len >= kFinsTcpHeader) {
        uint32_t command = 0, error = 0;
        const int body = fins_tcp_body_len(p, 2048, &command, &error);
        if(body >= 0 && body <= len - kFinsTcpHeader) {
            uint8_t client = 0, server = 0;
            (void)fins_tcp_parse_handshake(p + kFinsTcpHeader, body, &client, &server);
            FinsResponse r;
            (void)fins_parse_response(p + kFinsTcpHeader, body, r, &err);
        }
    }
    FinsResponse r;                                  // (FINS/UDP: the frame alone)
    if(fins_parse_response(p, len, r, &err)) {
        for(size_t i = 0; i + 4 <= r.data.size(); i += 4) {
            bool ok = false;
            (void)fins_from_bcd(static_cast<uint32_t>(r.data[i]) << 24 | r.data[i + 1] << 16 | r.data[i + 2] << 8 | r.data[i + 3], &ok);
        }
    }
    return 0;
}
