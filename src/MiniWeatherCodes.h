#pragma once
#include <stdint.h>
namespace uspmini {
enum class Condition : uint8_t { Clear, Cloud, Fog, Drizzle, Rain, Snow, Storm, Unknown };
inline Condition condition(uint8_t code) {
  if (code==0) return Condition::Clear;
  if (code>=1 && code<=3) return Condition::Cloud;
  if (code==45 || code==48) return Condition::Fog;
  if (code==51 || code==53 || code==55 || code==56 || code==57) return Condition::Drizzle;
  if (code==61 || code==63 || code==65 || code==66 || code==67 ||
      code==80 || code==81 || code==82) return Condition::Rain;
  if (code==71 || code==73 || code==75 || code==77 ||
      code==85 || code==86) return Condition::Snow;
  if (code==95 || code==96 || code==99) return Condition::Storm;
  return Condition::Unknown;
}
}
