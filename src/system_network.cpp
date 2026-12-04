// System > Network: the IP settings of an interface through NetworkManager (nmcli) on Linux - information only on
// the PC - and the check of a static address before it is applied.
// (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include "util.hpp"

namespace hml {

namespace {

// ---------------------------------------------------------------- network (NetworkManager / nmcli)

bool safe_arg(const std::string& s)
{
    for(char c : s) {
        if(!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == ',' || c == ':' || c == '/' || c == '-' || c == '_' || c == ' ')) return false;
    }
    return true;
}

class NetworkPage final : public SettingsPage {
public:
    std::string id() const override { return "network"; }
    std::string title() const override { return "Network"; }
    std::string summary() override
    {
        // (the first address and how many more there are: the tile has one line)
        const std::string all = local_ip_addresses();
        const size_t comma = all.find(',');
        if(comma == std::string::npos) return all;
        const long more = static_cast<long>(std::count(all.begin(), all.end(), ','));
        return all.substr(0, comma) + vformat("  (+%ld)", more);
    }
#ifdef _WIN32
    bool has_apply() const override { return false; }          // information only on the PC
#endif

    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        auto info = [&](const char* key, const char* label, std::string value) {
            SettingField s; s.key = key; s.label = label; s.type = SettingField::Type::Info; s.value = std::move(value); out.push_back(s);
        };
#ifdef _WIN32
        info("host", "Host name", hostname());
        info("ip", "IP address", local_ip_addresses());
        info("note", "Note", "IP settings can be changed on Linux (NetworkManager) only");
        return out;
#else
        int rc = 0;
        std::string list = run_command("nmcli -t -f DEVICE,TYPE,STATE,CONNECTION device status", &rc);
        if(rc != 0) {
            info("host", "Host name", hostname());
            info("ip", "IP address", local_ip_addresses());
            info("note", "Note", "nmcli (NetworkManager) is not available: " + trim(list).substr(0, 120));
            return out;
        }
        devices_.clear();
        connections_.clear();
        std::string first_connected;
        for(const std::string& line : split_lines(list)) {
            std::vector<std::string> f = split(line, ':');
            if(f.size() < 4) continue;
            if(f[1] != "ethernet" && f[1] != "wifi") continue;
            devices_.push_back(f[0]);
            connections_[f[0]] = f[3];
            if(first_connected.empty() && f[2].rfind("connected", 0) == 0) first_connected = f[0];
        }
        if(devices_.empty()) { info("note", "Note", "no ethernet / wifi device found"); return out; }
        if(std::find(devices_.begin(), devices_.end(), dev_) == devices_.end()) dev_ = first_connected.empty() ? devices_[0] : first_connected;

        SettingField dev; dev.key = "interface"; dev.label = "Interface"; dev.type = SettingField::Type::Select; dev.options = devices_; dev.value = dev_;
        out.push_back(dev);

        std::string con = connections_[dev_];
        std::string method = "dhcp", address, gateway, dns;
        if(!con.empty() && con != "--") {
            std::string cfg = run_command("nmcli -t -f ipv4.method,ipv4.addresses,ipv4.gateway,ipv4.dns connection show \"" + con + "\"");
            for(const std::string& line : split_lines(cfg)) {
                size_t colon = line.find(':');
                if(colon == std::string::npos) continue;
                std::string k = line.substr(0, colon), v = line.substr(colon + 1);
                if(k == "ipv4.method") method = (v == "manual") ? "static" : "dhcp";
                else if(k == "ipv4.addresses") address = v;
                else if(k == "ipv4.gateway") gateway = v;
                else if(k == "ipv4.dns") dns = v;
            }
        }
        SettingField m; m.key = "method"; m.label = "IPv4 method"; m.type = SettingField::Type::Select; m.options = { "dhcp", "static" }; m.value = method;
        out.push_back(m);
        auto text = [&](const char* key, const char* label, std::string value) {
            SettingField s; s.key = key; s.label = label; s.type = SettingField::Type::Text; s.value = std::move(value); out.push_back(s);
        };
        text("address", "Address (CIDR)", address);
        text("gateway", "Gateway", gateway);
        text("dns", "DNS", dns);
        std::string now = trim(run_command("nmcli -g IP4.ADDRESS device show \"" + dev_ + "\""));
        std::replace(now.begin(), now.end(), '\n', ' ');
        info("current", "Current IP", now.empty() ? "-" : now);
        info("connection", "Connection", con);
        return out;
#endif
    }

    std::string apply(const std::map<std::string, std::string>& values) override
    {
#ifdef _WIN32
        (void)values;
        return "Changing the IP address is only supported on Linux (NetworkManager)";
#else
        auto get = [&](const char* k) { auto it = values.find(k); return it == values.end() ? std::string() : it->second; };
        std::string dev = get("interface");
        if(dev.empty()) return "no network device";
        if(dev != dev_) { dev_ = dev; return "interface changed: values reloaded, press Apply again"; }
        std::string con = connections_[dev];
        if(con.empty() || con == "--") return "device " + dev + " has no NetworkManager connection";
        std::string method = get("method"), address = get("address"), gateway = get("gateway"), dns = get("dns");
        for(const std::string& s : { con, address, gateway, dns }) if(!safe_arg(s)) return "invalid characters in a value";

        // A typing mistake made the device unreachable at once (only "not empty" was checked): the values are checked,
        // and a change is applied only when Apply is pressed a second time.
        if(method == "static") {
            if(address.empty()) return "address is required for a static IP (e.g. 192.168.0.8/24)";
            if(address.find('/') == std::string::npos) address += "/24";
            if(const std::string why = network_problem(address, gateway, dns); !why.empty()) return why;
        }
        const std::string want = method + "|" + address + "|" + gateway + "|" + dns;
        if(want != confirm_) {
            confirm_ = want;
            return method == "static" ? "Press Apply again to change the address to " + address + ": the device is reached only there afterwards."
                                      : "Press Apply again to take the address from DHCP: the device may be reached at another address afterwards.";
        }
        confirm_.clear();
        std::string cmd = "nmcli connection modify \"" + con + "\"";
        if(method == "static") {
            cmd += " ipv4.method manual ipv4.addresses \"" + address + "\" ipv4.gateway \"" + gateway + "\" ipv4.dns \"" + dns + "\"";
        }
        else cmd += " ipv4.method auto ipv4.addresses \"\" ipv4.gateway \"\" ipv4.dns \"\"";
        auto run_privileged = [](const std::string& c, std::string& out) {
            int rc = 0;
            out = run_command(c, &rc);
            if(rc != 0) out = run_command("sudo -n " + c, &rc);   // polkit says "auth": no agent in a service
            return rc;
        };
        std::string out;
        if(run_privileged(cmd, out) != 0) return "nmcli: " + trim(out).substr(0, 160) + " (sudo ./tools/rpi/install_service.sh --sudoers)";
        if(run_privileged("nmcli connection up \"" + con + "\"", out) != 0) return "activation failed: " + trim(out).substr(0, 160);
        return "";
#endif
    }

private:
    std::string confirm_;                 // the values Apply was pressed once for (pressed again: applied)
    std::string dev_;
    std::vector<std::string> devices_;
    std::map<std::string, std::string> connections_;
};

} // namespace

// "a.b.c.d/prefix", a gateway in that network, DNS servers: "" when they make sense (Network page)
static bool ipv4_of(const std::string& s, uint32_t& out)
{
    unsigned a, b, c, d;
    char extra;
    if(std::sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
    out = (a << 24) | (b << 16) | (c << 8) | d;
    return true;
}
std::string network_problem(const std::string& address, const std::string& gateway, const std::string& dns)
{
    const size_t slash = address.find('/');
    uint32_t ip = 0, gw = 0;
    char* end = nullptr;
    const long prefix = slash == std::string::npos ? -1 : std::strtol(address.c_str() + slash + 1, &end, 10);
    if(slash == std::string::npos || !ipv4_of(address.substr(0, slash), ip) || !end || *end || prefix < 8 || prefix > 30)
        return "the address is like 192.168.0.8/24 (four numbers 0 to 255, then / and the prefix 8 to 30)";
    const uint32_t mask = prefix == 0 ? 0 : 0xFFFFFFFFu << (32 - prefix);
    if((ip & ~mask) == 0 || (ip & ~mask) == ~mask) return "the address is the network or broadcast address of its network: choose another";
    if(!gateway.empty()) {
        if(!ipv4_of(gateway, gw)) return "the gateway is like 192.168.0.1 (four numbers 0 to 255)";
        if((gw & mask) != (ip & mask)) return "the gateway is not in the network of the address (check the address, the prefix and the gateway)";
        if(gw == ip) return "the gateway is the address of the device itself";
    }
    std::string one;
    for(size_t i = 0; i <= dns.size(); i++) {
        if(i == dns.size() || dns[i] == ',' || dns[i] == ' ') {
            uint32_t x;
            if(!one.empty() && !ipv4_of(one, x)) return "DNS: IP addresses separated by commas (e.g. 192.168.0.1, 8.8.8.8)";
            one.clear();
        }
        else one += dns[i];
    }
    return "";
}

std::unique_ptr<SettingsPage> make_network_page() { return std::make_unique<NetworkPage>(); }

} // namespace hml
