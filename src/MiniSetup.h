#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pgmspace.h>
#define MINI_QR_FLASH PROGMEM
namespace uspmini {
constexpr int kSetupQrSize=29;
constexpr int kSetupQrQuiet=4;
constexpr int kSetupQrScale=4;
constexpr int kSetupQrPixels=(kSetupQrSize+2*kSetupQrQuiet)*kSetupQrScale;
inline bool setupQrMatches(const char* ssid,const char* pass) {
  return ssid && !strcmp(ssid,"USP-mini-Setup") && (!pass||!*pass);
}
// Wi-Fi QR codes for the panel's own open networks, one number per row,
// the leftmost dot in bit 28. Remake them with tools/make_wifi_qr.py.
// QR version 3, ECC M, byte payload WIFI:T:nopass;S:USP-mini-Setup;;
// Generated with python-qrcode; verified via independent OpenCV decoder.
alignas(4) static const uint32_t kSetupQrRows[kSetupQrSize] MINI_QR_FLASH={
0x1fc59e7fu,0x104ce541u,0x17459c5du,0x1744e45du,0x174fdc5du,
0x1052c241u,0x1fd5557fu,0x000e4d00u,0x12d926a0u,0x139a614eu,
0x12ff1226u,0x0994664fu,0x0e61136bu,0x1fbc2e07u,0x03453417u,
0x1a04de60u,0x1663ea85u,0x092e2226u,0x11d58057u,0x048a9e20u,
0x137d61ffu,0x00168d1cu,0x1fcbd35au,0x105c8116u,0x174469f1u,
0x175c5edeu,0x17495a95u,0x10466cd2u,0x1fd3996au
};
// QR version 3, ECC M, byte payload WIFI:T:nopass;S:USP-mini-Loader;;
// The network of the loader (src/loader). Checked with OpenCV as well.
alignas(4) static const uint32_t kLoaderQrRows[kSetupQrSize] MINI_QR_FLASH={
0x1fcc3f7fu,0x10420941u,0x1753545du,0x17561a5du,0x1750ef5du,
0x1052f541u,0x1fd5557fu,0x001fa100u,0x17c96e7cu,0x0f883f76u,
0x15e501a8u,0x11b15153u,0x155902acu,0x0210ee76u,0x1afaf0f4u,
0x050f8458u,0x124a590bu,0x17250d3au,0x14db3990u,0x15924251u,
0x145819fcu,0x0016c714u,0x1fc1e554u,0x10588318u,0x175479f6u,
0x175416afu,0x175ff276u,0x104376eau,0x1fddaae4u
};
// One row of a QR table above (kSetupQrRows or kLoaderQrRows).
inline uint32_t qrRow(const uint32_t* rows,int y) {
  if(y<0||y>=kSetupQrSize)return 0;
  return pgm_read_dword(rows+y);
}
inline void formatPanelIP(uint32_t ip,char (&out)[20]) {
  if(!ip){strcpy(out,"IP: --");return;}
  snprintf(out,sizeof(out),"IP: %u.%u.%u.%u",unsigned(ip>>24),
      unsigned((ip>>16)&255),unsigned((ip>>8)&255),unsigned(ip&255));
}
}
#undef MINI_QR_FLASH
