// System settings, what the pages share: running a command of the OS, the IP addresses and the host name of the
// device, and pieces of text (trim, split). (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  define HML_POPEN _popen
#  define HML_PCLOSE _pclose
#else
#  include <arpa/inet.h>
#  include <ifaddrs.h>
#  include <net/if.h>
#  include <netdb.h>
#  include <unistd.h>
#  define HML_POPEN popen
#  define HML_PCLOSE pclose
#endif

namespace hml {

// ================================================================ helpers

std::string run_command(const std::string& cmd, int* exit_code)
{
    std::string full = cmd + " 2>&1";
    FILE* p = HML_POPEN(full.c_str(), "r");
    if(!p) { if(exit_code) *exit_code = -1; return ""; }
    std::string out;
    char buf[512];
    size_t n;
    while((n = std::fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    int rc = HML_PCLOSE(p);
#ifndef _WIN32
    if(rc != -1 && WIFEXITED(rc)) rc = WEXITSTATUS(rc);
#endif
    if(exit_code) *exit_code = rc;
    return out;
}

std::string local_ip_addresses()
{
    std::vector<std::string> ips;
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    char host[256] = "";
    if(gethostname(host, sizeof(host)) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        if(getaddrinfo(host, nullptr, &hints, &res) == 0) {
            for(addrinfo* ai = res; ai; ai = ai->ai_next) {
                char txt[INET_ADDRSTRLEN] = "";
                auto* sin = reinterpret_cast<sockaddr_in*>(ai->ai_addr);
                if(inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof(txt))) ips.push_back(txt);
            }
            freeaddrinfo(res);
        }
    }
#else
    ifaddrs* list = nullptr;
    if(getifaddrs(&list) == 0) {
        for(ifaddrs* a = list; a; a = a->ifa_next) {
            if(!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
            if(a->ifa_flags & IFF_LOOPBACK) continue;
            char txt[INET_ADDRSTRLEN] = "";
            auto* sin = reinterpret_cast<sockaddr_in*>(a->ifa_addr);
            if(inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof(txt))) ips.push_back(std::string(txt) + " (" + a->ifa_name + ")");
        }
        freeifaddrs(list);
    }
#endif
    std::string out;
    for(const std::string& ip : ips) { if(!out.empty()) out += ", "; out += ip; }
    return out.empty() ? "-" : out;
}

inline namespace system_detail {

std::string trim(std::string s)
{
    while(!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    size_t i = 0;
    while(i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r')) i++;
    return s.substr(i);
}

std::vector<std::string> split_lines(const std::string& text)
{
    std::vector<std::string> out;
    std::stringstream ss(text);
    std::string line;
    while(std::getline(ss, line)) { line = trim(line); if(!line.empty()) out.push_back(line); }
    return out;
}

std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for(char c : s) { if(c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}

std::string hostname()
{
    char host[256] = "";
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    if(gethostname(host, sizeof(host)) != 0) return "-";
    return host;
}

} // namespace system_detail

} // namespace hml
