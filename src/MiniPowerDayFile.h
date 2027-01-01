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
#define USP_POWER_DAY_NEW_FILE "/power-day.new"   // only while it is being written
constexpr uint32_t kPowerDaySaveMs=10*60000UL;
// After a failed write the next try comes a minute later.
constexpr uint32_t kPowerDayRetryMs=60000;
// The longest time of one save: a new file is written, then it gets the
// name of the old one (kFileWriteWorstMs in Platform.h is for one write).
constexpr uint32_t kPowerDayWorstMs=2000;

/** A number for one device: its address, and its phase (or 255 for a ping). */
inline uint32_t powerDaySource(const char* host,uint8_t phase){
  uint32_t number=2166136261u;   // FNV-1a
  for(;*host;++host)number=(number^uint8_t(*host))*16777619u;
  return (number^phase)*16777619u;
}

// The file: the number of the device (4 bytes), then the PowerHistory.
constexpr size_t kPowerDayFileSize=sizeof(uint32_t)+sizeof(PowerHistory);

/** Read `path` into `day`; true when it is whole and of the device `source`. */
template <class FileSystem>
bool readPowerDay(FileSystem& fs,const char* path,uint32_t source,PowerHistory& day){
  auto file=fs.open(path,"r");
  if(!file)return false;
  uint32_t from=0;
  const bool whole=file.size()==kPowerDayFileSize&&
      size_t(file.read(reinterpret_cast<uint8_t*>(&from),sizeof(from)))==sizeof(from)&&
      size_t(file.read(reinterpret_cast<uint8_t*>(&day),sizeof(day)))==sizeof(day);
  file.close();
  return whole&&from==source&&day.latest<1440;
}

/**
 * Read the saved measurements of the device `source` into `day`. No file, a
 * broken one or the file of another device leaves `day` empty. A day that is
 * over is dropped by the next PowerHistory::record().
 */
template <class FileSystem>
void loadPowerDay(FileSystem& fs,uint32_t source,PowerHistory& day){
  if(!readPowerDay(fs,USP_POWER_DAY_FILE,source,day))day.clear();
}

/** Write the file `path`; true when it took every byte. */
template <class FileSystem>
bool writePowerDay(FileSystem& fs,const char* path,uint32_t source,const PowerHistory& day){
  auto file=fs.open(path,"w");
  if(!file)return false;
  const bool whole=
      file.write(reinterpret_cast<const uint8_t*>(&source),sizeof(source))==sizeof(source)&&
      file.write(reinterpret_cast<const uint8_t*>(&day),sizeof(day))==sizeof(day);
  file.close();
  return whole;
}

/**
 * Save the measurements of the device `source`. They go to a new file, which
 * is read back and only then replaces the last saved one in one step.
 *
 * @return false when that failed; the last saved file is then still there.
 */
template <class FileSystem>
bool savePowerDay(FileSystem& fs,uint32_t source,const PowerHistory& day){
  // Made as a copy: an empty one would cost the ESP8266 80 bytes of memory
  // all the time. Reading replaces every byte of it, or fails.
  PowerHistory stored=day;
  const bool saved=writePowerDay(fs,USP_POWER_DAY_NEW_FILE,source,day)&&
      readPowerDay(fs,USP_POWER_DAY_NEW_FILE,source,stored)&&
      !memcmp(&stored,&day,sizeof(day))&&
      fs.rename(USP_POWER_DAY_NEW_FILE,USP_POWER_DAY_FILE);
  if(!saved)fs.remove(USP_POWER_DAY_NEW_FILE);
  return saved;
}
}  // namespace uspmini
