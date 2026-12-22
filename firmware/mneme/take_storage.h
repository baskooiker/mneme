// Keeps the takes in the last sector of the flash, on request.

#ifndef MNEME_TAKE_STORAGE_H_
#define MNEME_TAKE_STORAGE_H_

#include <stm32f4xx_conf.h>

#include "mneme/recorder.h"

namespace mneme {

class TakeStorage {
 public:
  // Erasing takes one to two seconds, in which the CPU stands still.
  static void Save(TakePool* pool) {
    FLASH_Unlock();
    FLASH_ClearFlag(
        FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
        FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
    IWDG_ReloadCounter();
    FLASH_EraseSector(FLASH_Sector_11, VoltageRange_3);
    IWDG_ReloadCounter();
    uint32_t address = kBase + kHeaderSize;
    uint32_t sum = 0;
    for (int i = 0; i < kNumCvs; ++i) {
      Take take = pool->take(i);
      take.slot = i;
      Write(&address, &take, sizeof(Take), &sum);
      Write(&address, pool->buffer(pool->take(i)),
            kRingFrames * sizeof(uint16_t), &sum);
    }
    // The header goes last: an interrupted save is not valid.
    FLASH_ProgramWord(kBase + 4, sum);
    FLASH_ProgramWord(kBase, kMagicWord);
    FLASH_Lock();
  }

  static bool Load(TakePool* pool) {
    const uint32_t* header = reinterpret_cast<const uint32_t*>(kBase);
    if (header[0] != kMagicWord) {
      return false;
    }
    const uint32_t* data = header + kHeaderSize / 4;
    const uint32_t kTakeWords = (sizeof(Take) + kRingFrames * sizeof(uint16_t)) / 4;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < kTakeWords * kNumCvs; ++i) {
      sum = sum * 31 + data[i];
    }
    if (sum != header[1]) {
      return false;
    }
    for (int i = 0; i < kNumCvs; ++i) {
      const Take* take = reinterpret_cast<const Take*>(data + i * kTakeWords);
      const uint32_t* source = data + i * kTakeWords + sizeof(Take) / 4;
      *pool->mutable_take(i) = *take;
      uint32_t* destination = reinterpret_cast<uint32_t*>(
          pool->buffer(pool->take(i)));
      for (uint32_t j = 0; j < kRingFrames * sizeof(uint16_t) / 4; ++j) {
        destination[j] = source[j];
      }
    }
    return true;
  }

 private:
  static void Write(
      uint32_t* address, const void* data, size_t size, uint32_t* sum) {
    const uint32_t* words = static_cast<const uint32_t*>(data);
    for (size_t i = 0; i < size / 4; ++i) {
      FLASH_ProgramWord(*address, words[i]);
      *sum = *sum * 31 + words[i];
      *address += 4;
    }
  }

  static const uint32_t kBase = 0x080e0000;
  static const uint32_t kHeaderSize = 8;
  static const uint32_t kMagicWord = 0x314d4e4d;   // "MNM1"
};

}  // namespace mneme

#endif  // MNEME_TAKE_STORAGE_H_
