// EtherNet/IP with CIP explicit messaging, as Rockwell ControlLogix / CompactLogix and Omron
// NJ / NX controllers take it for reading and writing tags by name: the pieces the client
// driver (driver_enip.cpp) is built from. Nothing here does I/O, so every byte can be tested.
//
// On the wire (all numbers little-endian), TCP port 44818:
//   encapsulation header (24 bytes)  command (2) | length of what follows (2) | session handle (4) |
//                                    status (4) | sender context (8, echoed) | options (4)
//   0x0065 RegisterSession   data: protocol version 1 (2) | options 0 (2)  -> the session handle
//   0x006F SendRRData        data: interface handle 0 (4) | timeout (2) | item count 2 (2) |
//                                  null address item 00 00 00 00 | unconnected data item B2 00 | length (2) | CIP message
//   0x0066 UnRegisterSession
//   CIP request     service (1) | path size in words (1) | path | data
//   CIP reply       service | 0x80 (1) | 0 (1) | general status (1) | extended status size in words (1) | extended status | data
//   0x52 Unconnected Send to the Connection Manager (class 6, instance 1), when there is a route
//        path (ControlLogix: the backplane, port 1, slot 0 = "1,0"): priority / time tick (1) |
//        timeout ticks (1) | message size (2) | message (| pad to even) | route path size in words (1) | 0 | route path.
//        Its answer is the answer of the message, or 0xD2 when the route failed.
//   0x0A Multiple Service Packet to the Message Router (class 2, instance 1): number (2) |
//        offsets (2 each, from the number on) | services. The answer: number | offsets | replies.
//   0x4C Read Tag   path = the tag | element count (2)   reply data: type (2, a structure: A0 02 + handle (2)) | values
//   0x4D Write Tag  path | type (2 or 4) | element count (2) | values
//   0x4E Read Modify Write Tag  path | mask size (2) | OR mask | AND mask   (one bit of an integer, alone)
//   a tag path: symbolic segments 91 | length | name (| pad), array indices 28 n / 29 00 n(2) / 2A 00 n(4)
//
// Tags are written as in Studio 5000 / Sysmac Studio: "Tank_Level", "Program:Main.Count",
// "Line.Speed" (a member of a structure), "Values[3]", "Grid[1,2]" (array elements),
// "Flags.5" (bit 5 of an integer: the driver reads the integer and takes the bit; a write
// changes that bit alone, with Read Modify Write).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hml {

// ---- CIP data types (the type code of a Read Tag reply)
constexpr uint16_t kCipBool = 0xC1, kCipSint = 0xC2, kCipInt = 0xC3, kCipDint = 0xC4, kCipLint = 0xC5,
                   kCipUsint = 0xC6, kCipUint = 0xC7, kCipUdint = 0xC8, kCipUlint = 0xC9,
                   kCipReal = 0xCA, kCipLreal = 0xCB,
                   kCipString = 0xD0,        // CIP STRING: length (2) + characters (Omron NJ / NX)
                   kCipByte = 0xD1, kCipWord = 0xD2, kCipDword = 0xD3, kCipLword = 0xD4,
                   kCipShortString = 0xDA,   // length (1) + characters
                   kCipStruct = 0x02A0;      // a structure: the 2 bytes after it name which (the structure handle)
constexpr uint16_t kLogixStringHandle = 0x0FCE;      // the predefined STRING of Logix: LEN (DINT) + DATA (SINT[82]), 88 bytes
constexpr int      kLogixStringChars = 82;
constexpr int      kLogixStringBytes = 88;

// The CIP type of a value (with the structure handle of a structure; 0 otherwise).
struct EnipType {
    uint16_t code = 0;
    uint16_t handle = 0;
    bool operator==(const EnipType& o) const { return code == o.code && (code != kCipStruct || handle == o.handle); }
    bool operator!=(const EnipType& o) const { return !(*this == o); }
};
// Bytes of one element of the type; 0 = not a type this driver reads (or, for the CIP strings,
// a length that varies).
int  enip_type_size(const EnipType& t);
bool enip_type_integer(const EnipType& t);           // SINT .. ULINT, BYTE .. LWORD (has bits)
bool enip_type_string(const EnipType& t);            // the Logix STRING, a CIP STRING or SHORT_STRING
std::string enip_type_name(const EnipType& t);       // "DINT", "STRING", "structure 0x1234"
// "dint", "int32", "real", "float" ... (as a map row writes it). nullopt = not a type name.
std::optional<EnipType> enip_type_from_name(const std::string& name);

// ---- tag names
struct EnipSegment {
    std::string name;                    // "Program:Main", "Count"
    std::vector<uint32_t> index;         // [3], [1,2]
};
struct EnipAddress {
    std::vector<EnipSegment> segments;
    int bit = -1;                        // "Flags.5": 5 (of the integer the segments name)
};
constexpr int kEnipMaxName = 128;        // characters of one name (Logix: 40; Omron: more)
constexpr int kEnipMaxText = 256;        // of a whole address
// "Tank_Level", "Program:Main.Count", "Line.Speed", "Values[3]", "Flags.5". nullopt (and *err) when not.
std::optional<EnipAddress> enip_parse_address(const std::string& text, std::string* err = nullptr);
std::string enip_format_address(const EnipAddress& a);     // as typed, without spaces
// The same tag (Logix and Omron names do not care about case): the address in lower case, without the bit.
std::string enip_base_key(const EnipAddress& a);
// The request path of the tag (without the bit). Empty when it does not fit into a path (255 words).
std::vector<uint8_t> enip_tag_path(const EnipAddress& a);

// ---- the route ("1,0": port 1 = the backplane, slot 0). "" = none: the message goes to the
// Message Router of the device the TCP connection is with (CompactLogix 5380, Micro800, Omron NJ / NX).
// A link may be an IPv4 address ("2,192.168.1.10": port 2, an Ethernet module, to that address).
bool enip_parse_route(const std::string& text, std::vector<uint8_t>& out, std::string* err = nullptr);

// ---- the encapsulation
constexpr int kEnipHeader = 24;
constexpr uint16_t kEnipRegisterSession = 0x0065, kEnipUnregisterSession = 0x0066, kEnipSendRRData = 0x006F;
struct EnipHeader {
    uint16_t command = 0, length = 0;
    uint32_t session = 0, status = 0;
    uint64_t context = 0;
};
bool enip_parse_header(const uint8_t* p, int len, EnipHeader& out);
std::vector<uint8_t> enip_register_session(uint64_t context);
std::vector<uint8_t> enip_unregister_session(uint32_t session, uint64_t context);
// The session handle from the answer to RegisterSession (its 4 bytes of data checked).
bool enip_parse_register_reply(const EnipHeader& h, const uint8_t* data, int len, std::string* err = nullptr);
// SendRRData with a CIP message. With a route, the message goes into an Unconnected Send
// (timeout_ms: how long the module on the way waits for the target).
std::vector<uint8_t> enip_send_rr_data(uint32_t session, uint64_t context, const std::vector<uint8_t>& cip,
                                       const std::vector<uint8_t>& route, uint32_t timeout_ms);
// The CIP message in the data of an answer to SendRRData (the Common Packet Format items checked).
bool enip_parse_rr_data(const uint8_t* data, int len, std::vector<uint8_t>& cip, std::string* err = nullptr);
std::string enip_encap_status_text(uint32_t status);

// ---- CIP messages
constexpr uint8_t kCipReadTag = 0x4C, kCipWriteTag = 0x4D, kCipReadModifyWrite = 0x4E, kCipMultiple = 0x0A,
                  kCipUnconnectedSend = 0x52;
std::vector<uint8_t> enip_read_tag(const std::vector<uint8_t>& path, uint16_t elements);
std::vector<uint8_t> enip_write_tag(const std::vector<uint8_t>& path, const EnipType& type, uint16_t elements,
                                    const uint8_t* data, size_t len);
// One bit of an integer of `size` bytes (1, 2, 4, 8).
std::vector<uint8_t> enip_write_bit(const std::vector<uint8_t>& path, int size, int bit, bool on);
// Several messages in one Multiple Service Packet.
std::vector<uint8_t> enip_multiple(const std::vector<std::vector<uint8_t>>& services);
// Bytes a Multiple Service Packet of nothing takes (request and reply), and each service in it more.
constexpr int kEnipMultipleRequestHead = 8, kEnipMultipleReplyHead = 6, kEnipMultipleEach = 2;

struct CipReply {
    uint8_t service = 0;                 // with 0x80
    uint8_t status = 0;                  // the general status, 0 = done
    std::vector<uint16_t> ext;           // the extended status
    std::vector<uint8_t> data;
};
bool enip_parse_reply(const uint8_t* p, int len, CipReply& out, std::string* err = nullptr);
// The replies in the data of the reply to a Multiple Service Packet of `count` services.
bool enip_parse_multiple(const std::vector<uint8_t>& data, size_t count, std::vector<CipReply>& out, std::string* err = nullptr);
// The data of a Read Tag reply: the type and the bytes of the values (exactly elements * size,
// or for a CIP string the whole of it).
bool enip_parse_read_data(const std::vector<uint8_t>& data, uint16_t elements, EnipType& type, std::vector<uint8_t>& values,
                          std::string* err = nullptr);
// The characters of a string value (the length in it is the PLC's word, never more than is there).
std::string enip_string_value(const EnipType& t, const uint8_t* p, size_t len);
// The bytes a string is written with: as long as the type keeps it (the Logix STRING: 82
// characters) and the declared size of the tag says (`size`, the bytes its reads have: 0 = unknown).
// false (and *err) when the type is not a string.
bool enip_string_bytes(const EnipType& t, const std::string& s, size_t size, std::vector<uint8_t>& out, std::string* err = nullptr);

// "path segment error (0x04): no tag of that name, or a member or element it does not have"
std::string enip_status_text(uint8_t status, const std::vector<uint16_t>& ext);

} // namespace hml
