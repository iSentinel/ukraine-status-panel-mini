#include "MiniWeatherRevision.h"
#include <cassert>

int main() {
  uspmini::WeatherRevisions revisions;
  assert(revisions.forView(false, false) == 0);
  assert(revisions.forView(true, false) == 0);
  assert(revisions.forView(false, true) == 0);

  revisions.primaryChanged();
  assert(revisions.forView(false, false) == 1);
  assert(revisions.forView(true, false) == 0);
  assert(revisions.forView(false, true) == 1);

  revisions.secondaryChanged();
  assert(revisions.forView(false, false) == 1);
  assert(revisions.forView(true, false) == 1);
  assert(revisions.forView(false, true) == 2);

  revisions.secondaryChanged();
  assert(revisions.forView(false, false) == 1);
  assert(revisions.forView(true, false) == 2);
  assert(revisions.forView(false, true) == 3);
  assert(revisions.all() == 3);

  // The fake screen service supplies explicit revisions; counters wrap
  // naturally, and a change still invalidates the combined view.
  uspmini::WeatherRevisions wrap(UINT32_MAX, 4);
  assert(wrap.forView(false, false) == UINT32_MAX);
  assert(wrap.forView(false, true) == 3);
  wrap.primaryChanged();
  assert(wrap.forView(false, false) == 0);
  assert(wrap.forView(true, false) == 4);
  assert(wrap.forView(false, true) == 4);
}
