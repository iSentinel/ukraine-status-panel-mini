// NothrowNew.cpp - "new (std::nothrow)" for builds without C++ exceptions.
//
// The panel asks for its larger buffers with new (std::nothrow): when
// there is no memory it gets nullptr, skips that request and goes on.
// The C++ library makes this version of new by calling the ordinary one
// and catching its exception. In an ESP32 build without exceptions there
// is nothing to catch, so a failed request would restart the panel instead
// (github.com/espressif/esp-idf/issues/18226).
//
// These versions ask malloc() directly, so a failed request gives nullptr
// again. The linker uses them in place of the ones of the C++ library, for
// the libraries too. The ordinary new still restarts the panel when there
// is no memory, as it does in a build with exceptions: nothing catches them.
#if defined(ARDUINO_ARCH_ESP32) && !defined(__cpp_exceptions)
#include <cstdlib>
#include <new>

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  return std::malloc(size ? size : 1);   // new never gives nullptr for size 0
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return std::malloc(size ? size : 1);
}
#endif  // ARDUINO_ARCH_ESP32 && !__cpp_exceptions
