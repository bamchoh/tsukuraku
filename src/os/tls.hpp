#pragma once
// The certificates (CAs) the operating system trusts, for TLS through mbedTLS (issue #1005, stage 3).
// os/tls_win.cpp: the certificate store of Windows (ROOT); os/tls_posix.cpp: the CA bundle file of the system.

#include <string>

struct mbedtls_x509_crt;

namespace hml::os {

// Adds the certificates the system trusts to ca. Returns how many sources were read (0: none could be).
int load_system_ca(mbedtls_x509_crt* ca);

// The system's CA bundle file, for a ca_file that was not given ("" where the system keeps them elsewhere: Windows,
// or no bundle found).
std::string system_ca_file();

} // namespace hml::os
