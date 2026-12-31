#pragma once
// Keeps today's measurements of the mains (PowerHistory) in a file, so that
// a restart does not clear today's hours with and without power.
//
// The file is written every 10 minutes while the Power screen shows the
// measurements, and before a restart that the panel does itself. After any
// other restart up to 10 minutes are missing; like the time without a panel
// they count as "unknown", never as "no power".
#include "MiniFlashText.h"
#include "MiniPowerHistory.h"

namespace uspmini {
#define USP_POWER_DAY_FILE "/power-day"
constexpr uint32_t kPowerDaySaveMs=10*60000UL;

/** A number for one device: its address, and its phase (or 255 for a ping). */
inline uint32_t powerDaySource(const char* host,uint8_t phase){
  uint32_t number=2166136261u;   // FNV-1a
  for(;*host;++host)number=(number^uint8_t(*host))*16777619u;
  return (number^phase)*16777619u;
}

// The file: the number of the device (4 bytes), then the PowerHistory.
constexpr size_t kPowerDayFileSize=sizeof(uint32_t)+sizeof(PowerHistory);

/**
 * Read the measurements of the device `source` into `day`. No file, a broken
 * one or the file of another device leaves `day` empty. A day that is over is
 * dropped by the next PowerHistory::record().
 */
template <class FileSystem>
void loadPowerDay(FileSystem& fs,uint32_t source,PowerHistory& day){
  day.clear();
  auto file=fs.open(USP_POWER_DAY_FILE,"r");
  if(!file)return;
  uint32_t from=0;
  const bool whole=file.size()==kPowerDayFileSize&&
      size_t(file.read(reinterpret_cast<uint8_t*>(&from),sizeof(from)))==sizeof(from)&&
      size_t(file.read(reinterpret_cast<uint8_t*>(&day),sizeof(day)))==sizeof(day);
  file.close();
  if(!whole||from!=source||day.latest>=1440)day.clear();
}

/** Write the measurements of the device `source`. After a failed write the
 *  next save tries again; a file that was cut is not read. */
template <class FileSystem>
void savePowerDay(FileSystem& fs,uint32_t source,const PowerHistory& day){
  auto file=fs.open(USP_POWER_DAY_FILE,"w");
  if(!file)return;
  file.write(reinterpret_cast<const uint8_t*>(&source),sizeof(source));
  file.write(reinterpret_cast<const uint8_t*>(&day),sizeof(day));
  file.close();
}
}  // namespace uspmini
