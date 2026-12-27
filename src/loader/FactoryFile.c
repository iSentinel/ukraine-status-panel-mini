// FactoryFile.c — see FactoryFile.h.
//
// The LittleFS code of the ESP8266 core is compiled into this file, in its
// form that can only read. platformio.ini gives the folder it comes from.
#define LFS_READONLY
// A damaged storage must give an error, not stop the program.
#define LFS_NO_ASSERT
#define LFS_NO_DEBUG
#define LFS_NO_WARN
#define LFS_NO_ERROR
#include "../lib/littlefs/lfs.c"
#include "../lib/littlefs/lfs_util.c"

#include "FactoryFile.h"

// The storage of the factory firmware. The other sizes are those of the
// ESP8266 core, with which the factory firmware is built.
enum { STORAGE_START = 0x100000, STORAGE_END = 0x3FA000, BLOCK = 8192, PIECE = 64 };

static int readBlock(const struct lfs_config* config, lfs_block_t block, lfs_off_t offset,
                     void* out, lfs_size_t size) {
  (void)config;
  return factoryFlashRead(STORAGE_START + block * BLOCK + offset, out, size) ? 0 : LFS_ERR_IO;
}

static int readOpened(lfs_t* storage, const char* path, char* out, uint32_t most) {
  uint32_t cache[PIECE / 4];
  const struct lfs_file_config config = {.buffer = cache};
  lfs_file_t file;
  if (lfs_file_opencfg(storage, &file, path, LFS_O_RDONLY, &config)) return -1;
  int length = -1;
  if (lfs_file_size(storage, &file) <= (lfs_soff_t)most)
    length = lfs_file_read(storage, &file, out, most);
  lfs_file_close(storage, &file);
  return length < 0 ? -1 : length;
}

int factoryFileRead(const char* path, char* out, uint32_t most) {
  // On the stack: needed once, and the loader has little memory to spare.
  uint32_t readCache[PIECE / 4], writeCache[PIECE / 4], map[PIECE / 4];
  const struct lfs_config config = {
      .read = readBlock,
      .read_size = PIECE,
      .prog_size = PIECE,
      .block_size = BLOCK,
      .block_count = (STORAGE_END - STORAGE_START) / BLOCK,
      .block_cycles = 16,
      .cache_size = PIECE,
      .lookahead_size = PIECE,
      .read_buffer = readCache,
      .prog_buffer = writeCache,
      .lookahead_buffer = map,
  };
  lfs_t storage;
  if (lfs_mount(&storage, &config)) return -1;
  const int length = readOpened(&storage, path, out, most);
  lfs_unmount(&storage);
  return length;
}
