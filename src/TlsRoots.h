// TlsRoots.h: the trusted certificates of one HTTPS request.
//
// On the ESP8266 the TLS library needs the certificates in memory while the
// request runs. Given PEM text, it first decodes it with a temporary buffer
// that grows step by step (about two to three times the largest
// certificate) and leaves gaps in the memory. So the binary (DER) copies
// made by tools/make_trust_der.py (MiniTrustDer.h) are loaded instead: each
// certificate is copied in one piece. A list without a binary copy is still
// loaded from its PEM text.
//
// Include this file in one source file only: a list is found by the
// address of its PEM text, and each source file has its own copy of it.
#pragma once
#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP8266)
#include <WiFiClientSecureBearSSL.h>
#include "MiniTrustDer.h"

namespace uspmini {

/** Certificates for one request, loaded from flash into memory. */
class TlsRoots {
 public:
  /**
   * Load the list whose PEM text is `pem`.
   *
   * @return how many certificates are loaded; 0 when memory ran out
   */
  size_t load(const char* pem) {
    DerTrustList entry;
    if (!find(pem, entry)) return list_.append(pem) ? list_.getCount() : 0;
    for (uint8_t i = 0; i < entry.count; ++i) {
      DerCert cert;
      memcpy_P(&cert, entry.certs + i, sizeof(cert));  // the table is in flash
      if (!list_.append(cert.data, cert.size)) return 0;
    }
    return list_.getCount();
  }
  /** The loaded list, for WiFiClientSecure::setTrustAnchors(). */
  const BearSSL::X509List* list() const { return &list_; }

 private:
  /** Find the binary copy of the list `pem`; false when there is none. */
  static bool find(const char* pem, DerTrustList& out) {
    for (const auto& item : kDerTrustLists) {
      memcpy_P(&out, &item, sizeof(out));  // the table is in flash
      if (out.pem == pem) return true;
    }
    return false;
  }
  BearSSL::X509List list_;
};

}  // namespace uspmini
#else
namespace uspmini {
// The ESP32 TLS library reads the PEM text itself: nothing to load here.
struct TlsRoots {};
}  // namespace uspmini
#endif
