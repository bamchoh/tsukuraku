// os/tls.hpp on Linux and macOS: the CA bundle file.
#include "os/tls.hpp"

#include <filesystem>

#include <mbedtls/x509_crt.h>

namespace hml::os {

int load_system_ca(mbedtls_x509_crt* ca)
{
    int n = 0;
    for(const char* path : { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/cert.pem" })
        if(mbedtls_x509_crt_parse_file(ca, path) >= 0) { n++; break; }          // (> 0: some entries of the bundle were not understood)
    return n;
}

std::string system_ca_file()
{
    for(const char* c : { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt" })
        if(std::filesystem::exists(c)) return c;
    return "";
}

} // namespace hml::os
