// TlsRoots.h: the trusted certificates of one HTTPS request.
//
// On the ESP8266 the TLS library needs the certificates in memory while the
// request runs. Given PEM text, it first decodes it with a temporary buffer
// that grows step by step (about two to three times the largest
// certificate) and leaves gaps in the memory. So the binary (DER) copies
// made by tools/make_trust_der.py (MiniTrustDer.h) are loaded instead: each
// certificate is copied in one piece.
//
// Include this file in one source file only: every file that includes it
// gets its own copy of the certificates.
#pragma once
#include <Arduino.h>
#include "TrustRef.h"
#if defined(ARDUINO_ARCH_ESP8266)
#include <WiFiClientSecureBearSSL.h>
#include "MiniTrustDer.h"

namespace uspmini {

/** Certificates for one request, loaded from flash into memory. */
class TlsRoots {
 public:
  /**
   * Load the certificates of `list`.
   *
   * @return how many certificates are loaded; 0 when there is no such list
   *         or memory ran out: the request must not start then
   */
  size_t load(TrustRef list) {
    const uint8_t number = uint8_t(list);   // the first list has number 1
    if (!number || number > kDerTrustListCount) return 0;
    DerTrustList entry;
    memcpy_P(&entry, kDerTrustLists + number - 1, sizeof(entry));  // the table is in flash
    for (uint8_t i = 0; i < entry.count; ++i) {
      DerCert cert;
      memcpy_P(&cert, entry.certs + i, sizeof(cert));
      if (!list_.append(cert.data, cert.size)) return 0;
    }
    return list_.getCount();
  }
  /** The loaded list, for WiFiClientSecure::setTrustAnchors(). */
  const BearSSL::X509List* list() const { return &list_; }

 private:
  BearSSL::X509List list_;
};

}  // namespace uspmini
#else
#include "MiniTrust.h"
namespace uspmini {
// The ESP32 TLS library reads the PEM text itself: nothing to load here.
struct TlsRoots {};
}  // namespace uspmini
#endif
