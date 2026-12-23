#include <cassert>
#include <cstdlib>
#include <string>
#include "PortalJsonReply.h"

struct CountingAllocator : ArduinoJson::Allocator {
  size_t live = 0;
  bool fail = false;
  void* allocate(size_t n) override {
    void* p = fail ? nullptr : std::malloc(n);
    if (p) ++live;
    return p;
  }
  void deallocate(void* p) override {
    if (p) --live;
    std::free(p);
  }
  void* reallocate(void* p, size_t n) override {
    if (!p) return allocate(n);
    if (n) return std::realloc(p, n);
    deallocate(p);
    return nullptr;
  }
};

int main() {
  CountingAllocator heap;
  JsonDocument doc(&heap);
  size_t size = 123;
  for (int count : {0, 1, 17, 256, 1025}) {
    doc["title"] = "Київ\n\"test\"";
    auto items = doc["items"].to<JsonArray>();
    for (int i = 0; i < count; ++i) items.add(std::to_string(i));
    std::string reference;
    serializeJson(doc, reference);
    assert(heap.live && !doc.overflowed());
    auto out = smalltv::takeJsonReply(doc, size);
    assert(!heap.live && doc.isNull());
    assert(out && size == reference.size() && out[size] == 0);
    assert(std::string(out.get(), size) == reference);
  }
  doc["ok"] = true;
  heap.fail = true;
  doc["bad"] = std::string(512, 'x');
  assert(doc.overflowed());
  auto out = smalltv::takeJsonReply(doc, size);
  assert(!out && !size && !heap.live && doc.isNull());
}
