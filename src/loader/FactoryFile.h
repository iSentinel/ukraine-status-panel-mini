// FactoryFile.h — read one small file of the factory firmware.
//
// The factory firmware of the SmallTV Ultra keeps its settings in a LittleFS
// storage that takes flash 0x100000 to 0x3FA000 (seen on a panel with
// V9.0.50). The storage of our firmware is smaller and starts higher, so the
// loader needs its own way in. It is built without any writing code
// (LFS_READONLY): the storage cannot be changed from here.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Given by the program: read `size` bytes of the flash. 1 = done, 0 = failed.
int factoryFlashRead(uint32_t address, void* out, uint32_t size);

// Read the whole file `path` into `out`. Returns its length, or -1 when there
// is no such storage or file, when it is damaged, or longer than `most`.
int factoryFileRead(const char* path, char* out, uint32_t most);

#ifdef __cplusplus
}
#endif
