// os/tls.hpp on Windows: the certificate store.
#include "os/tls.hpp"

#include <windows.h>
#include <wincrypt.h>

#include <mbedtls/x509_crt.h>

namespace hml::os {

int load_system_ca(mbedtls_x509_crt* ca)
{
    int n = 0;
    if(HCERTSTORE store = CertOpenSystemStoreA(0, "ROOT")) {
        for(PCCERT_CONTEXT c = nullptr; (c = CertEnumCertificatesInStore(store, c)) != nullptr;)
            if(mbedtls_x509_crt_parse_der(ca, c->pbCertEncoded, c->cbCertEncoded) == 0) n++;
        CertCloseStore(store, 0);
    }
    return n;
}

std::string system_ca_file() { return ""; }

} // namespace hml::os
