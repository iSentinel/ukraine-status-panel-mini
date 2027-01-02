// The table of the optional functions (MiniFunctions.h). A new function is
// one more row here, and one more in kPanelFunctionCount.
#include "MiniFunctions.h"
#include "MiniFuelFunction.h"

namespace uspmini {
const PanelFunction kPanelFunctions[] PROGMEM = {
#if USP_MINI_FUEL
    {Page::Fuel, fuel::configure, fuel::due, fuel::fetch, fuel::drawKey, fuel::drawTitle,
     fuel::drawValues, fuel::writeStatus},
#endif
};
static_assert(sizeof(kPanelFunctions) == kPanelFunctionCount * sizeof(PanelFunction),
              "kPanelFunctionCount counts the rows of the table");

const PanelFunction* functionOf(Page page) {
  for (int i = 0; i < kPanelFunctionCount; i++)
    if (flashPart(&kPanelFunctions[i].page) == page) return &kPanelFunctions[i];
  return nullptr;
}
}  // namespace uspmini
