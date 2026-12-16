#include "enip.hpp"
#include <cctype>
#include "util.hpp"

namespace hml {
namespace {

void put16(std::vector<uint8_t>& b, uint32_t v) { b.push_back(static_cast<uint8_t>(v)); b.push_back(static_cast<uint8_t>(v >> 8)); }
void put32(std::vector<uint8_t>& b, uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }
uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) { return static_cast<uint32_t>(get16(p)) | (static_cast<uint32_t>(get16(p + 2)) << 16); }

std::vector<uint8_t> header(uint16_t command, size_t length, uint32_t session, uint64_t context)
{
    std::vector<uint8_t> b;
    put16(b, command); put16(b, static_cast<uint32_t>(length)); put32(b, session); put32(b, 0);
    for(int i = 0; i < 8; i++) b.push_back(static_cast<uint8_t>(context >> (8 * i)));
    put32(b, 0);
    return b;
}

bool ident_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool ident_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// a message to an object of class / instance: service | path size | 20 class 24 instance
std::vector<uint8_t> to_object(uint8_t service, uint8_t cls, uint8_t instance)
{
    return { service, 0x02, 0x20, cls, 0x24, instance };
}

} // namespace

// ---------------------------------------------------------------- types

int enip_type_size(const EnipType& t)
{
    switch(t.code) {
        case kCipBool: case kCipSint: case kCipUsint: case kCipByte: return 1;
        case kCipInt: case kCipUint: case kCipWord: return 2;
        case kCipDint: case kCipUdint: case kCipDword: case kCipReal: return 4;
        case kCipLint: case kCipUlint: case kCipLword: case kCipLreal: return 8;
        case kCipStruct: return t.handle == kLogixStringHandle ? kLogixStringBytes : 0;
        default: return 0;
    }
}

bool enip_type_integer(const EnipType& t)
{
    switch(t.code) {
        case kCipSint: case kCipInt: case kCipDint: case kCipLint: case kCipUsint: case kCipUint: case kCipUdint: case kCipUlint:
        case kCipByte: case kCipWord: case kCipDword: case kCipLword: return true;
        default: return false;
    }
}

bool enip_type_string(const EnipType& t)
{
    return t.code == kCipString || t.code == kCipShortString || (t.code == kCipStruct && t.handle == kLogixStringHandle);
}

std::string enip_type_name(const EnipType& t)
{
    switch(t.code) {
        case kCipBool: return "BOOL";
        case kCipSint: return "SINT";
        case kCipInt: return "INT";
        case kCipDint: return "DINT";
        case kCipLint: return "LINT";
        case kCipUsint: return "USINT";
        case kCipUint: return "UINT";
        case kCipUdint: return "UDINT";
        case kCipUlint: return "ULINT";
        case kCipReal: return "REAL";
        case kCipLreal: return "LREAL";
        case kCipString: return "STRING (CIP)";
        case kCipShortString: return "SHORT_STRING";
        case kCipByte: return "BYTE";
        case kCipWord: return "WORD";
        case kCipDword: return "DWORD";
        case kCipLword: return "LWORD";
        case kCipStruct: return t.handle == kLogixStringHandle ? "STRING" : vformat("a structure (handle 0x%04X)", t.handle);
        default: return vformat("type 0x%04X", t.code);
    }
}

std::optional<EnipType> enip_type_from_name(const std::string& n)
{
    struct Name { const char* a; const char* b; const char* c; uint16_t code; };
    static const Name names[] = {
        { "bool", "bit", nullptr, kCipBool },
        { "sint", "int8", "s8", kCipSint }, { "int", "int16", "s16", kCipInt }, { "dint", "int32", "s32", kCipDint },
        { "lint", "int64", "s64", kCipLint },
        { "usint", "uint8", "u8", kCipUsint }, { "uint", "uint16", "u16", kCipUint }, { "udint", "uint32", "u32", kCipUdint },
        { "ulint", "uint64", "u64", kCipUlint },
        { "real", "float", "f32", kCipReal }, { "lreal", "double", "f64", kCipLreal },
        { "byte", nullptr, nullptr, kCipByte }, { "word", nullptr, nullptr, kCipWord }, { "dword", nullptr, nullptr, kCipDword },
        { "lword", nullptr, nullptr, kCipLword },
    };
    for(const Name& x : names) {
        if(iequals(n, x.a) || (x.b && iequals(n, x.b)) || (x.c && iequals(n, x.c))) return EnipType{ x.code, 0 };
    }
    if(iequals(n, "string")) return EnipType{ kCipStruct, kLogixStringHandle };
    return std::nullopt;
}

// ---------------------------------------------------------------- tag names

std::optional<EnipAddress> enip_parse_address(const std::string& text, std::string* err)
{
    auto fail = [&](const std::string& why) -> std::optional<EnipAddress> {
        // (what was typed may be anything: only its beginning is quoted)
        if(err) *err = "\"" + (text.size() > 40 ? text.substr(0, 40) + " ..." : text) + "\": " + why;
        return std::nullopt;
    };
    const char* kExample = "a tag name: Tank_Level, Program:Main.Count, Line.Speed, Values[3], Flags.5";
    std::string s;
    for(char c : text) {
        if(std::isspace(static_cast<unsigned char>(c))) continue;
        if(static_cast<int>(s.size()) >= kEnipMaxText) return fail("longer than a tag name can be");
        s.push_back(c);
    }
    if(s.empty()) return fail(std::string("not ") + kExample);

    EnipAddress a;
    size_t i = 0;
    for(;;) {
        // one name: the first may have colons ("Program:Main", "Local:1:I"); a later one that is a number is a bit
        const size_t from = i;
        const bool first = a.segments.empty();
        if(i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])) && !first) {
            int bit = 0, digits = 0;
            while(i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) { bit = bit * 10 + (s[i] - '0'); i++; if(++digits > 2) return fail("a bit is 0..63"); }
            if(i != s.size()) return fail("a bit number (\"Flags.5\") comes last");
            if(bit > 63) return fail("a bit is 0..63");
            a.bit = bit;
            return a;
        }
        if(i >= s.size() || !ident_start(s[i])) return fail(first ? std::string("not ") + kExample : "a name comes after the \".\"");
        while(i < s.size() && (ident_char(s[i]) || (first && s[i] == ':'))) {
            if(s[i] == ':' && (s[i - 1] == ':' || i + 1 >= s.size() || !ident_char(s[i + 1]))) return fail("a \":\" stands between two names: Program:Main.Count");
            i++;
        }
        if(static_cast<int>(i - from) > kEnipMaxName) return fail(vformat("a name is at most %d characters", kEnipMaxName));
        EnipSegment seg;
        seg.name = s.substr(from, i - from);
        if(i < s.size() && s[i] == '[') {
            i++;
            for(;;) {
                uint64_t n = 0;
                int digits = 0;
                while(i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) { n = n * 10 + static_cast<uint64_t>(s[i] - '0'); i++; if(++digits > 10) break; }
                if(digits == 0 || digits > 10 || n > 0xFFFFFFFFull) return fail("an array index is a number 0..4294967295: Values[3]");
                seg.index.push_back(static_cast<uint32_t>(n));
                if(i < s.size() && s[i] == ',') { i++; if(seg.index.size() >= 3) return fail("an array has at most 3 dimensions"); continue; }
                if(i < s.size() && s[i] == ']') { i++; break; }
                return fail("an array index ends with \"]\": Values[3], Grid[1,2]");
            }
        }
        a.segments.push_back(std::move(seg));
        if(i == s.size()) return a;
        if(s[i] != '.') return fail(vformat("unexpected \"%c\" (%s)", s[i], kExample));
        i++;
    }
}

std::string enip_format_address(const EnipAddress& a)
{
    std::string s;
    for(const EnipSegment& seg : a.segments) {
        if(!s.empty()) s += ".";
        s += seg.name;
        if(seg.index.empty()) continue;
        s += "[";
        for(size_t k = 0; k < seg.index.size(); k++) s += (k ? "," : "") + std::to_string(seg.index[k]);
        s += "]";
    }
    if(a.bit >= 0) s += "." + std::to_string(a.bit);
    return s;
}

std::string enip_base_key(const EnipAddress& a)
{
    EnipAddress b = a;
    b.bit = -1;
    std::string s = enip_format_address(b);
    for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<uint8_t> enip_tag_path(const EnipAddress& a)
{
    std::vector<uint8_t> p;
    for(const EnipSegment& seg : a.segments) {
        p.push_back(0x91);
        p.push_back(static_cast<uint8_t>(seg.name.size()));
        p.insert(p.end(), seg.name.begin(), seg.name.end());
        if(seg.name.size() % 2) p.push_back(0x00);
        for(uint32_t n : seg.index) {
            if(n <= 0xFF) { p.push_back(0x28); p.push_back(static_cast<uint8_t>(n)); }
            else if(n <= 0xFFFF) { p.push_back(0x29); p.push_back(0x00); put16(p, n); }
            else { p.push_back(0x2A); p.push_back(0x00); put32(p, n); }
        }
    }
    if(p.size() > 510) p.clear();
    return p;
}

bool enip_parse_route(const std::string& text, std::vector<uint8_t>& out, std::string* err)
{
    auto fail = [&](const std::string& why) { if(err) *err = "route \"" + (text.size() > 40 ? text.substr(0, 40) + " ..." : text) + "\": " + why; out.clear(); return false; };
    out.clear();
    std::vector<std::string> parts;
    std::string cur;
    bool any = false;
    for(char c : text) {
        if(std::isspace(static_cast<unsigned char>(c))) continue;
        any = true;
        if(c == ',') { parts.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    if(!any) return true;
    parts.push_back(cur);
    if(parts.size() % 2) return fail("pairs of port and link: \"1,0\" (the backplane, slot 0)");
    if(parts.size() > 16) return fail("too many steps");
    for(size_t k = 0; k < parts.size(); k += 2) {
        const std::string& port = parts[k];
        const std::string& link = parts[k + 1];
        if(port.empty() || port.size() > 2 || port.find_first_not_of("0123456789") != std::string::npos) return fail("a port is 1..14 (1: the backplane, 2: the Ethernet port of a module)");
        const int pn = std::stoi(port);
        if(pn < 1 || pn > 14) return fail("a port is 1..14 (1: the backplane, 2: the Ethernet port of a module)");
        if(!link.empty() && link.size() <= 3 && link.find_first_not_of("0123456789") == std::string::npos) {
            const int ln = std::stoi(link);
            if(ln > 255) return fail("a slot (link) is 0..255");
            out.push_back(static_cast<uint8_t>(pn));
            out.push_back(static_cast<uint8_t>(ln));
            continue;
        }
        // an IPv4 address: an extended link address
        int dots = 0, num = -1;
        bool ok = !link.empty() && link.size() <= 15;
        for(char c : link) {
            if(!ok) break;                    // (a long row of digits went on multiplying: an int overflow - #798)
            if(c == '.') { if(num < 0) ok = false; dots++; num = -1; continue; }
            if(c < '0' || c > '9') { ok = false; break; }
            num = (num < 0 ? 0 : num) * 10 + (c - '0');
            if(num > 255) ok = false;
        }
        if(!ok || dots != 3 || num < 0) return fail("a link is a slot number (0..255) or an IPv4 address");
        out.push_back(static_cast<uint8_t>(0x10 | pn));
        out.push_back(static_cast<uint8_t>(link.size()));
        out.insert(out.end(), link.begin(), link.end());
        if(link.size() % 2) out.push_back(0x00);
    }
    return true;
}

// ---------------------------------------------------------------- the encapsulation

bool enip_parse_header(const uint8_t* p, int len, EnipHeader& h)
{
    if(len < kEnipHeader) return false;
    h.command = get16(p);
    h.length = get16(p + 2);
    h.session = get32(p + 4);
    h.status = get32(p + 8);
    h.context = 0;
    for(int i = 0; i < 8; i++) h.context |= static_cast<uint64_t>(p[12 + i]) << (8 * i);
    return true;
}

std::vector<uint8_t> enip_register_session(uint64_t context)
{
    std::vector<uint8_t> b = header(kEnipRegisterSession, 4, 0, context);
    put16(b, 1); put16(b, 0);
    return b;
}

std::vector<uint8_t> enip_unregister_session(uint32_t session, uint64_t context)
{
    return header(kEnipUnregisterSession, 0, session, context);
}

bool enip_parse_register_reply(const EnipHeader& h, const uint8_t* data, int len, std::string* err)
{
    auto fail = [&](const std::string& why) { if(err) *err = why; return false; };
    if(h.command != kEnipRegisterSession) return fail("not an answer to RegisterSession");
    if(h.status) return fail("the device refused the session: " + enip_encap_status_text(h.status));
    if(len != 4 || h.length != 4) return fail("the answer to RegisterSession has another length");
    if(get16(data) != 1) return fail("the device speaks another version of the encapsulation protocol");
    if(h.session == 0) return fail("the device gave no session handle");
    return true;
}

std::vector<uint8_t> enip_send_rr_data(uint32_t session, uint64_t context, const std::vector<uint8_t>& cip,
                                       const std::vector<uint8_t>& route, uint32_t timeout_ms)
{
    std::vector<uint8_t> msg;
    if(route.empty()) msg = cip;
    else {
        // ticks of 32 ms (time tick 5): the module on the way gives up before we do
        uint32_t ticks = timeout_ms * 3 / 4 / 32;
        if(ticks < 1) ticks = 1;
        if(ticks > 255) ticks = 255;
        msg = to_object(kCipUnconnectedSend, 0x06, 0x01);
        msg.push_back(0x05);
        msg.push_back(static_cast<uint8_t>(ticks));
        put16(msg, static_cast<uint32_t>(cip.size()));
        msg.insert(msg.end(), cip.begin(), cip.end());
        if(cip.size() % 2) msg.push_back(0x00);
        msg.push_back(static_cast<uint8_t>(route.size() / 2));
        msg.push_back(0x00);
        msg.insert(msg.end(), route.begin(), route.end());
    }
    std::vector<uint8_t> b = header(kEnipSendRRData, 16 + msg.size(), session, context);
    put32(b, 0);                 // interface handle: CIP
    put16(b, 0);                 // timeout (ignored for unconnected messages)
    put16(b, 2);                 // items
    put16(b, 0x0000); put16(b, 0);                       // null address
    put16(b, 0x00B2); put16(b, static_cast<uint32_t>(msg.size()));     // unconnected data
    b.insert(b.end(), msg.begin(), msg.end());
    return b;
}

bool enip_parse_rr_data(const uint8_t* d, int len, std::vector<uint8_t>& cip, std::string* err)
{
    auto fail = [&](const char* why) { if(err) *err = why; return false; };
    cip.clear();
    if(len < 8) return fail("the answer is too short");
    const int count = get16(d + 6);
    if(count < 2 || count > 8) return fail("the answer has another number of items");
    int at = 8;
    bool address = false, data = false;
    for(int k = 0; k < count; k++) {
        if(len - at < 4) return fail("the answer ends inside an item");
        const uint16_t type = get16(d + at), n = get16(d + at + 2);
        at += 4;
        if(n > len - at) return fail("an item is longer than the answer");
        if(type == 0x0000 && n == 0) address = true;
        else if(type == 0x00B2) {
            if(data) return fail("the answer has two data items");
            data = true;
            cip.assign(d + at, d + at + n);
        }
        at += n;
    }
    if(at != len) return fail("the answer is longer than its items");
    if(!address || !data) return fail("not an answer to an unconnected message");
    return true;
}

std::string enip_encap_status_text(uint32_t status)
{
    const char* t = "a status the EtherNet/IP specification does not define";
    switch(status) {
        case 0x0001: t = "the command is not supported"; break;
        case 0x0002: t = "no memory in the device for the command"; break;
        case 0x0003: t = "badly formed data in the command"; break;
        case 0x0064: t = "invalid session handle"; break;
        case 0x0065: t = "invalid length"; break;
        case 0x0069: t = "the protocol version is not supported"; break;
        default: break;
    }
    return vformat("%s (encapsulation status 0x%04X)", t, static_cast<unsigned>(status));
}

// ---------------------------------------------------------------- CIP messages

std::vector<uint8_t> enip_read_tag(const std::vector<uint8_t>& path, uint16_t elements)
{
    std::vector<uint8_t> b{ kCipReadTag, static_cast<uint8_t>(path.size() / 2) };
    b.insert(b.end(), path.begin(), path.end());
    put16(b, elements);
    return b;
}

std::vector<uint8_t> enip_write_tag(const std::vector<uint8_t>& path, const EnipType& type, uint16_t elements, const uint8_t* data, size_t len)
{
    std::vector<uint8_t> b{ kCipWriteTag, static_cast<uint8_t>(path.size() / 2) };
    b.insert(b.end(), path.begin(), path.end());
    put16(b, type.code);
    if(type.code == kCipStruct) put16(b, type.handle);
    put16(b, elements);
    b.insert(b.end(), data, data + len);
    return b;
}

std::vector<uint8_t> enip_write_bit(const std::vector<uint8_t>& path, int size, int bit, bool on)
{
    std::vector<uint8_t> b{ kCipReadModifyWrite, static_cast<uint8_t>(path.size() / 2) };
    b.insert(b.end(), path.begin(), path.end());
    put16(b, static_cast<uint32_t>(size));
    // OR mask: the bit set to set it; AND mask: everything but the bit kept to clear it
    for(int k = 0; k < size; k++) b.push_back(on && bit / 8 == k ? static_cast<uint8_t>(1u << (bit % 8)) : 0x00);
    for(int k = 0; k < size; k++) b.push_back(!on && bit / 8 == k ? static_cast<uint8_t>(~(1u << (bit % 8))) : 0xFF);
    return b;
}

std::vector<uint8_t> enip_multiple(const std::vector<std::vector<uint8_t>>& services)
{
    std::vector<uint8_t> b = to_object(kCipMultiple, 0x02, 0x01);
    put16(b, static_cast<uint32_t>(services.size()));
    size_t offset = 2 + 2 * services.size();
    for(const auto& s : services) { put16(b, static_cast<uint32_t>(offset)); offset += s.size(); }
    for(const auto& s : services) b.insert(b.end(), s.begin(), s.end());
    return b;
}

bool enip_parse_reply(const uint8_t* p, int len, CipReply& out, std::string* err)
{
    auto fail = [&](const char* why) { if(err) *err = why; return false; };
    if(len < 4) return fail("the CIP reply is too short");
    if(!(p[0] & 0x80)) return fail("not a CIP reply (a request?)");
    const int ext = p[3];
    if(4 + 2 * ext > len) return fail("the extended status is longer than the reply");
    out.service = p[0];
    out.status = p[2];
    out.ext.clear();
    for(int k = 0; k < ext; k++) out.ext.push_back(get16(p + 4 + 2 * k));
    out.data.assign(p + 4 + 2 * ext, p + len);
    return true;
}

bool enip_parse_multiple(const std::vector<uint8_t>& d, size_t count, std::vector<CipReply>& out, std::string* err)
{
    auto fail = [&](const char* why) { if(err) *err = why; return false; };
    out.clear();
    if(d.size() < 2) return fail("the reply to a Multiple Service Packet is too short");
    const size_t n = get16(d.data());
    if(n != count) return fail("the reply to a Multiple Service Packet has another number of replies");
    if(2 + 2 * n > d.size()) return fail("the reply to a Multiple Service Packet ends inside its offsets");
    for(size_t k = 0; k < n; k++) {
        const size_t from = get16(d.data() + 2 + 2 * k);
        const size_t to = k + 1 < n ? get16(d.data() + 2 + 2 * (k + 1)) : d.size();
        if(from < 2 + 2 * n || to > d.size() || to < from + 4) return fail("an offset in the reply to a Multiple Service Packet is wrong");
        CipReply r;
        if(!enip_parse_reply(d.data() + from, static_cast<int>(to - from), r, err)) return false;
        out.push_back(std::move(r));
    }
    return true;
}

bool enip_parse_read_data(const std::vector<uint8_t>& d, uint16_t elements, EnipType& type, std::vector<uint8_t>& values, std::string* err)
{
    auto fail = [&](const std::string& why) { if(err) *err = why; return false; };
    values.clear();
    if(d.size() < 2) return fail("the reply has no type");
    type.code = get16(d.data());
    type.handle = 0;
    size_t at = 2;
    if(type.code == kCipStruct) {
        if(d.size() < 4) return fail("the reply has no structure handle");
        type.handle = get16(d.data() + 2);
        at = 4;
    }
    const size_t have = d.size() - at;
    const int size = enip_type_size(type);
    if(size > 0) {
        const size_t want = static_cast<size_t>(elements) * static_cast<size_t>(size);
        // (a Logix STRING alone may come without the 2 bytes that fill it up to 88)
        const bool short_string = type.code == kCipStruct && elements == 1 && have == kLogixStringBytes - 2;
        if(have != want && !short_string) return fail(vformat("%u bytes of %s instead of %u", static_cast<unsigned>(have), enip_type_name(type).c_str(), static_cast<unsigned>(want)));
    }
    else if(type.code == kCipString || type.code == kCipShortString) {
        if(elements != 1) return fail("more than one string of a varying length");
        const size_t head = type.code == kCipString ? 2 : 1;
        if(have < head) return fail("the string has no length");
        const size_t n = type.code == kCipString ? get16(d.data() + at) : d[at];
        if(n > have - head) return fail("the string is longer than the reply");
    }
    values.assign(d.begin() + static_cast<std::ptrdiff_t>(at), d.end());
    return true;
}

std::string enip_string_value(const EnipType& t, const uint8_t* p, size_t len)
{
    size_t at = 0, n = 0;
    if(t.code == kCipStruct) {
        if(len < 4) return "";
        const int32_t l = static_cast<int32_t>(get32(p));
        at = 4;
        n = l < 0 ? 0 : static_cast<size_t>(l);
        if(n > kLogixStringChars) n = kLogixStringChars;
    }
    else if(t.code == kCipString) { if(len < 2) return ""; n = get16(p); at = 2; }
    else if(t.code == kCipShortString) { if(len < 1) return ""; n = p[0]; at = 1; }
    else return "";
    if(n > len - at) n = len - at;
    std::string s;
    for(size_t i = 0; i < n; i++) {
        const char c = static_cast<char>(p[at + i]);
        if(c == '\0') break;
        s.push_back(c);
    }
    return s;
}

bool enip_string_bytes(const EnipType& t, const std::string& s, size_t size, std::vector<uint8_t>& out, std::string* err)
{
    out.clear();
    if(!(t.code == kCipStruct && t.handle == kLogixStringHandle)) {
        if(err) *err = enip_type_string(t) ? "writing a " + enip_type_name(t) + " is not supported (only the STRING of Logix)" : enip_type_name(t) + " is not a string";
        return false;
    }
    const size_t n = s.size() < static_cast<size_t>(kLogixStringChars) ? s.size() : static_cast<size_t>(kLogixStringChars);
    out.assign(size == static_cast<size_t>(kLogixStringBytes - 2) ? kLogixStringBytes - 2 : kLogixStringBytes, 0);
    out[0] = static_cast<uint8_t>(n);
    for(size_t i = 0; i < n; i++) out[4 + i] = static_cast<uint8_t>(s[i]);
    return true;
}

std::string enip_status_text(uint8_t status, const std::vector<uint16_t>& ext)
{
    const uint16_t e = ext.empty() ? 0 : ext[0];
    const char* t = "error";
    std::string extra;
    switch(status) {
        case 0x00: t = "done"; break;
        case 0x01:
            t = "connection failure";
            switch(e) {
                case 0x0100: extra = "the connection is in use"; break;
                case 0x0106: extra = "ownership conflict"; break;
                case 0x0204: extra = "the target did not answer in time: is there a controller at the end of the route path (\"path\" / \"slot\")?"; break;
                case 0x0205: extra = "the target cannot be reached: check the route path"; break;
                case 0x0311: extra = "a port in the route path does not exist"; break;
                case 0x0312: extra = "nothing at that link address (slot) of the route path"; break;
                case 0x0315: extra = "a segment of the route path is not valid"; break;
                case 0x031E: extra = "the device has no room for more unconnected messages"; break;
                default: break;
            }
            break;
        case 0x02: t = "resource unavailable (the controller is busy)"; break;
        case 0x03: t = "invalid parameter value"; break;
        case 0x04: t = "path segment error: no tag of that name, or a member it does not have"; break;
        case 0x05: t = "path destination unknown: no such tag, member or array element"; break;
        case 0x06: t = "partial transfer: the reply had no room for all the data"; break;
        case 0x07: t = "connection lost"; break;
        case 0x08: t = "service not supported"; break;
        case 0x09: t = "invalid attribute value"; break;
        case 0x0A: t = "attribute list error"; break;
        case 0x0C: t = "object state conflict (the mode of the controller?)"; break;
        case 0x0E: t = "the attribute cannot be set"; break;
        case 0x0F: t = "privilege violation: the tag may not be accessed from outside (External Access, or not published on the network)"; break;
        case 0x10: t = "device state conflict (the key switch, or safety memory)"; break;
        case 0x11: t = "the reply would be too large"; break;
        case 0x13: t = "not enough data in the request (data size)"; break;
        case 0x14: t = "attribute not supported"; break;
        case 0x15: t = "too much data in the request (data size)"; break;
        case 0x16: t = "the object does not exist"; break;
        case 0x1E: t = "an embedded service failed"; break;
        case 0x20: t = "invalid parameter"; break;
        case 0x26: t = "the path size is wrong"; break;
        case 0xFF:
            t = "general error";
            switch(e) {
                case 0x2104: extra = "the offset is beyond the end of the tag"; break;
                case 0x2105: extra = "the elements go beyond the end of the tag (an array index too large?)"; break;
                case 0x2107: extra = "the type in the request is not the type of the tag"; break;
                default: break;
            }
            break;
        default: break;
    }
    std::string s = vformat("%s (status 0x%02X", t, status);
    if(!ext.empty()) s += vformat(", extended 0x%04X", e);
    s += ")";
    if(!extra.empty()) s += ": " + extra;
    return s;
}

} // namespace hml
