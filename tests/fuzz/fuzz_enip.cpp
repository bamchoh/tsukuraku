// Fuzz target (#798): what an EtherNet/IP device answers - the encapsulation header, RegisterSession, SendRRData and
// the CIP replies in it (a Multiple Service Packet, Read Tag data, string values). The first byte chooses the number of
// services a Multiple Service Packet asked for and the elements a Read Tag asked for; the rest is the answer. The same
// bytes are also read as a route ("1,0") from a project.
#include "enip.hpp"
#include "fuzz_input.hpp"

HML_FUZZ_TARGET(enip)
{
    using namespace hml;
    fuzz::Input in(data, size);
    const uint8_t choice = in.choice();
    const uint8_t* p = in.bytes();
    const int len = in.len();
    std::string err;
    EnipHeader h;
    if(enip_parse_header(p, len, h) && len >= 24) (void)enip_parse_register_reply(h, p + 24, len - 24, &err);
    std::vector<uint8_t> cip;
    const uint8_t* reply_at = p;
    int reply_len = len;
    if(len >= 24 && enip_parse_rr_data(p + 24, len - 24, cip, &err)) { reply_at = cip.data(); reply_len = static_cast<int>(cip.size()); }
    CipReply reply;
    if(enip_parse_reply(reply_at, reply_len, reply, &err)) {
        std::vector<CipReply> replies;
        (void)enip_parse_multiple(reply.data, choice % 16, replies, &err);
        replies.push_back(reply);
        for(const CipReply& r : replies) {
            EnipType type;
            std::vector<uint8_t> values;
            if(enip_parse_read_data(r.data, static_cast<uint16_t>(choice % 8 + 1), type, values, &err))
                (void)enip_string_value(type, values.data(), values.size());
        }
    }
    std::vector<uint8_t> route;
    (void)enip_parse_route(in.text(), route, &err);
    return 0;
}
