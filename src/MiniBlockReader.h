#pragma once

// Reads the body of an answer from the connection in small blocks. Asking the
// TLS connection for each byte takes about a tenth of a millisecond, which is
// too slow for a list of 40 KB. Used for the crypto prices, the bank
// rates, the schedule summary, the alert list and the target list.
// Tests: tests/test_block_reader.cpp.

#include <stddef.h>
#include <stdint.h>

namespace uspmini {

// Read only bytes reported as immediately available. The connection is never
// reused. A short TLS read is normal, even with a larger requested block.
// When the time is up, the rest of the current block (at most 127 bytes) may
// still come: whoever uses the answer checks the time once more at its end.
template<class Client> class BlockReader {
 public:
  BlockReader(Client& client, void (*idle)()) : client_(client), idle_(idle) {}

  int next() {
    if (pos_ < end_) return block_[pos_++];
    while (!client_.expired()) {
      const int ready = client_.available();
      if (ready > 0) {
        const size_t want = size_t(ready) < sizeof(block_) ? size_t(ready) : sizeof(block_);
        const int count = client_.read(block_, want);
        if (count > 0 && size_t(count) <= want) {
          end_ = uint8_t(count);
          pos_ = 1;
          return block_[0];
        }
        if (count < 0 || count > int(want)) return -1;
      }
      // connected() is already false when the last bytes and the end of the
      // connection came together after available(): so ask once more.
      if (!client_.connected() && client_.available() <= 0) return -1;
      idle_();
    }
    return -1;
  }

 private:
  Client& client_;
  void (*idle_)();
  uint8_t block_[128], pos_ = 0, end_ = 0;
};

}  // namespace uspmini
