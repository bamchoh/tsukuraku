// Fuzz target (#798): what an S7 CPU answers, through every parser the driver uses, in the order it uses them.
// The first byte chooses the number of items a read / write asked for; the rest is the answer.
#include "fuzz_input.hpp"
#include "s7.hpp"

HML_FUZZ_TARGET(s7)
{
    using namespace hml;
    fuzz::Input in(data, size);
    const size_t items = in.choice() % 20;
    const uint8_t* p = in.bytes();
    const int len = in.len();
    std::string err;
    if(len >= 4) (void)s7_tpkt_body_len(p, 1024);
    (void)s7_parse_connect_confirm(p, len, &err);
    bool last = false;
    (void)s7_cotp_data(p, len, &last);
    S7Response r;
    if(s7_parse_response(p, len, r, &err)) {
        uint16_t pdu = 0;
        (void)s7_parse_setup(r, &pdu);
        std::vector<S7ItemResult> read;
        (void)s7_parse_read_data(r, items, read, &err);
        std::vector<uint8_t> codes;
        (void)s7_parse_write_data(r, items, codes, &err);
    }
    return 0;
}
