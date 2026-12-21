// System settings, what the pages share: running a command of the OS, the IP addresses and the host name of the
// device, and pieces of text (trim, split). (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "os/net.hpp"

// (a command of the OS: stage 2 of #1005)
#ifdef _WIN32
#  define HML_POPEN _popen
#  define HML_PCLOSE _pclose
#else
#  include <sys/wait.h>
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
    const std::vector<std::string> ips = os::local_ipv4_addresses();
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
    os::net_start();
    const std::string host = os::host_name();
    return host.empty() ? "-" : host;
}

} // namespace system_detail

} // namespace hml
