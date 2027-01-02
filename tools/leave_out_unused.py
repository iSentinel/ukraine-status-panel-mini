"""Leave out parts of the libraries that the firmware never uses.

Runs by itself in every build (extra_scripts in platformio.ini); there is
nothing to start by hand.

The linker keeps a function when some table or switch of its library names
it, also when nothing ever calls it. The functions listed here are such
ones. For each the linker takes another function, so the listed one and all
it needs stay out of the firmware:

* ESP8266: uspLeftOut() (src/LeftOut.cpp), which does nothing.
* ESP32: abort(), which is in every program. Some ESP32 builds first link the
  Espressif libraries alone, without src/, so uspLeftOut() is not there.

A function from this list no longer does its work and nothing says so while
building, so tests/test_leave_out_unused.py checks that src/ calls none.

The names are those of the compiled library (print them with the "nm" of the
compiler). A name that a newer library no longer has does no harm. But a
newer library can begin to call a listed function itself, which the test
does not see: after every update of a library look through its code again.
"""

# Pictures: the panel draws text, lines and filled shapes only. Without the
# video function (YCbCr) its tables of 6.8 KB stay out too.
PICTURES = {
    "_ZN11Arduino_GFX": (
        "10drawBitmapEssPKhsstt",
        "10drawBitmapEssPhsstt",
        "17draw3bitRGBBitmapEssPhss",
        "17drawIndexedBitmapEssPhPthsss",
        "17drawIndexedBitmapEssPhPtsss",
        "18draw16bitRGBBitmapEssPKtss",
        "18draw16bitRGBBitmapEssPtss",
        "18draw24bitRGBBitmapEssPKhss",
        "18draw24bitRGBBitmapEssPhss",
        "19drawGrayscaleBitmapEssPKhss",
        "19drawGrayscaleBitmapEssPhss",
        "20draw16bitBeRGBBitmapEssPtss",
        "22draw16bitBeRGBBitmapR1EssPtss",
        "26draw16bitRGBBitmapWithMaskEssPtPhss",
        "31draw16bitRGBBitmapWithTranColorEssPttss",
    ),
    "_ZN11Arduino_TFT": (
        "10drawBitmapEssPKhsstt",
        "10drawBitmapEssPhsstt",
        "15drawYCbCrBitmapEssPhS0_S0_ss",
        "17drawIndexedBitmapEssPhPtsss",
        "18draw16bitRGBBitmapEssPKtss",
        "18draw16bitRGBBitmapEssPtss",
        "18draw24bitRGBBitmapEssPKhss",
        "18draw24bitRGBBitmapEssPhss",
        "19drawGrayscaleBitmapEssPKhss",
        "19drawGrayscaleBitmapEssPhss",
        "20draw16bitBeRGBBitmapEssPtss",
        "22draw16bitBeRGBBitmapR1EssPtss",
        "26draw16bitRGBBitmapWithMaskEssPtPhss",
    ),
    "_ZN15Arduino_DataBus": (
        "16writeYCbCrPixelsEPhS0_S0_tt",
        "23write16bitBeRGBBitmapR1EPtss",
    ),
}

ESP8266 = (
    # Tables for C++ exceptions; the ESP8266 builds have none.
    "__register_frame_info",
    # Text for a serial monitor; only the display library asks for it, when
    # it meets an unknown command. Serial.printf() is another function.
    "printf",
)

# Secure connections of the panel (not of the loader, which reads its
# certificates as text and offers the ciphers of the library).
ESP8266_PANEL = (
    # Ciphers that the panel does not offer (kCiphers in src/MiniClient.cpp).
    "br_ssl_engine_set_default_aes_ccm",
    "br_ssl_engine_set_default_des_cbc",
    # A certificate of the panel itself, for servers that ask for one.
    "br_ssl_client_set_single_rsa",
    "br_ssl_client_set_single_ec",
    "br_ecdsa_i15_sign_asn1",
    "br_rsa_pkcs1_sign_get_default",
    "br_rsa_private_get_default",
    # Certificates as text; the panel has them in binary (src/TlsRoots.h).
    # Text is refused then, as if it had no certificate.
    "_ZN5brssl10decode_pemEPKvjPj",
)


def left_out(esp8266, loader):
    """Names of the functions that a build leaves out."""
    names = [group + name for group, tails in PICTURES.items() for name in tails]
    if esp8266:
        names += ESP8266
    if esp8266 and not loader:
        names += ESP8266_PANEL
    return names


def link_flags(names, esp8266):
    """The linker flags that put another function in place of `names`."""
    instead = "uspLeftOut" if esp8266 else "abort"
    return [f"-Wl,--defsym={name}={instead}" for name in names]


if "Import" in globals():   # only when PlatformIO runs this file
    Import("env")  # noqa: F821
    on_esp8266 = env.subst("$PIOPLATFORM") == "espressif8266"  # noqa: F821
    is_loader = env.subst("$PIOENV") == "usp_mini_loader"  # noqa: F821
    env.Append(LINKFLAGS=link_flags(  # noqa: F821
        left_out(on_esp8266, is_loader), on_esp8266))
