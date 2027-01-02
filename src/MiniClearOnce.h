// MiniClearOnce.h — remove something from the chip and remember that it is gone.
//
// Looking whether the chip still holds a Wi-Fi password takes time, so it is
// not done at every start. A mark says that nothing is left. It is set only
// after the removal has worked: a failure, or a power cut in between, leaves no
// mark, and the next start tries again.
//
// Pure: tests/test_clear_once.cpp runs it on a computer.
#pragma once

namespace uspmini {

// `chip` has marked(), setMark() and clear(). clear() gives true only when
// nothing is left.
template <class Chip>
void clearOnce(Chip& chip) {
  if (!chip.marked() && chip.clear()) chip.setMark();
}

}  // namespace uspmini
