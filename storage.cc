#include "storage.h"

#include <stdint.h>

#include <memory>

#include "FreeRTOS.h"
#include "config.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/flash.h"
#include "pico/platform.h"
#include "semphr.h"

#if CONFIG_ENABLE_BT
#include "pico/btstack_flash_bank.h"
#include "pico/cyw43_arch.h"
#endif

// The end of the linked binary in flash, provided by the linker script.
extern "C" char __flash_binary_end;

extern "C" {
#include "littlefs/lfs.h"

static SemaphoreHandle_t __not_in_flash("storage") semaphore;
static lfs_t __not_in_flash("storage") lfs;

// The filesystem ends where the space reserved by the platform begins.
#if CONFIG_ENABLE_BT
// The Bluetooth bonds sit in the BTstack flash bank. The bank already stays
// below the last sector that the SDK keeps free on RP2350 A2.
#define FS_END PICO_FLASH_BANK_STORAGE_OFFSET
#elif PICO_RP2350 && PICO_RP2350_A2_SUPPORTED
// The SDK keeps the last sector free on RP2350 A2.
#define FS_END (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#else
// RP2040 has nothing reserved at the end of flash.
#define FS_END PICO_FLASH_SIZE_BYTES
#endif
#define FS_OFFSET (FS_END - CONFIG_FLASH_FILESYSTEM_SIZE)

// The XIP alias to read through without caching. RP2350 has an alias that
// skips address translation, which is also what the SDK's bond store reads.
#if PICO_RP2350
#define FS_READ_BASE XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE
#else
#define FS_READ_BASE XIP_NOCACHE_NOALLOC_BASE
#endif

static int read(const struct lfs_config* c, lfs_block_t block, lfs_off_t off,
                void* buffer, lfs_size_t size);
static int prog(const struct lfs_config* c, lfs_block_t block, lfs_off_t off,
                const void* buffer, lfs_size_t size);
static int erase(const struct lfs_config* c, lfs_block_t block);
static int sync(const struct lfs_config* c);
static int lock(const struct lfs_config* c);
static int unlock(const struct lfs_config* c);

void failure(const char*) {}

// Compile time validation
constexpr struct lfs_config CreateLFSConfig() {
  if ((CONFIG_FLASH_FILESYSTEM_SIZE) % (FLASH_SECTOR_SIZE) != 0) {
    failure("Filesystem size has to be a multiple of FLASH_SECTOR_SIZE");
  }
  if ((CONFIG_FLASH_FILESYSTEM_SIZE) > PICO_FLASH_SIZE_BYTES) {
    failure("Filesystem is larger than PICO_FLASH_SIZE_BYTES");
  }

  const struct lfs_config cfg = {
      // block device operations
      .read = read,
      .prog = prog,
      .erase = erase,
      .sync = sync,

      // block device configuration
      .read_size = 64,
      .prog_size = FLASH_PAGE_SIZE,
      .block_size = FLASH_SECTOR_SIZE,
      .block_count = CONFIG_FLASH_FILESYSTEM_SIZE / FLASH_SECTOR_SIZE,
      .block_cycles = 500,
      .cache_size = FLASH_SECTOR_SIZE / 4,
      .lookahead_size = 32,
  };
  return cfg;
}

constexpr struct lfs_config __not_in_flash("storage1")
    kLFSConfig = CreateLFSConfig();

static int read(const struct lfs_config* c, lfs_block_t block, lfs_off_t off,
                void* buffer, lfs_size_t size) {
  memcpy(buffer,
         (uint8_t*)(FS_READ_BASE) + FS_OFFSET + (block * c->block_size) + off,
         size);
  return LFS_ERR_OK;
}

struct FlashOp {
  bool erase;
  uint32_t offset;
  const uint8_t* data;
  uint32_t size;
};

// Runs with interrupts off and the other core parked, out of RAM.
static void __no_inline_not_in_flash_func(DoFlashOp)(void* param) {
  const FlashOp* op = (const FlashOp*)param;
  if (op->erase) {
    flash_range_erase(op->offset, op->size);
  } else {
    flash_range_program(op->offset, op->data, op->size);
  }
}

static int RunFlashOp(const FlashOp* op) {
  if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED) {
    // Only core 0 runs before the scheduler starts. flash_safe_execute would
    // wait for a lockout task that can never be scheduled.
    const uint32_t irq = save_and_disable_interrupts();
    DoFlashOp((void*)op);
    restore_interrupts(irq);
    return LFS_ERR_OK;
  }

#if CONFIG_ENABLE_BT
  // The Bluetooth context task holds this lock while BTstack runs, including
  // its bond writes, which also go through flash_safe_execute. Holding it here
  // keeps the two writers from entering flash_safe_execute together. The
  // context does not exist until Bluetooth init has run.
  async_context_t* bt_context = cyw43_arch_async_context();
  if (bt_context != NULL) {
    async_context_acquire_lock_blocking(bt_context);
  }
#endif
  const int result = flash_safe_execute(DoFlashOp, (void*)op, UINT32_MAX);
#if CONFIG_ENABLE_BT
  if (bt_context != NULL) {
    async_context_release_lock(bt_context);
  }
#endif
  return result == PICO_OK ? LFS_ERR_OK : LFS_ERR_IO;
}

static int prog(const struct lfs_config* c, lfs_block_t block, lfs_off_t off,
                const void* buffer, lfs_size_t size) {
  const FlashOp op = {false, FS_OFFSET + (block * c->block_size) + off,
                      (const uint8_t*)buffer, size};
  return RunFlashOp(&op);
}

static int erase(const struct lfs_config* c, lfs_block_t block) {
  const FlashOp op = {true, FS_OFFSET + (block * c->block_size), NULL,
                      c->block_size};
  return RunFlashOp(&op);
}

static int sync(const struct lfs_config* c) { return LFS_ERR_OK; }

// TODO implement the USB mass storage class

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void* buffer, uint32_t bufsize) {
  return 0;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t* buffer, uint32_t bufsize) {
  return 0;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                        uint8_t product_id[16], uint8_t product_rev[4]) {}

bool tud_msc_test_unit_ready_cb(uint8_t lun) { return true; }

void tud_msc_capacity_cb(uint8_t lun, uint32_t* block_count,
                         uint16_t* block_size) {}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer,
                        uint16_t bufsize) {
  return 0;
}
}

Status InitializeStorage() {
  // The filesystem must not overlap the firmware image.
  if ((uintptr_t)&__flash_binary_end - XIP_BASE > (uintptr_t)FS_OFFSET) {
    return ERROR;
  }

  semaphore = xSemaphoreCreateBinary();
  xSemaphoreGive(semaphore);

  // Mount the filesystem or format it
  int err = lfs_mount(&lfs, &kLFSConfig);
  if (err) {
    lfs_format(&lfs, &kLFSConfig);
    lfs_mount(&lfs, &kLFSConfig);
  }
  return OK;
}

Status WriteStringToFile(const std::string& content, const std::string& name) {
  LockSemaphore lock(semaphore);

  lfs_file_t file;
  if (lfs_file_open(&lfs, &file, name.c_str(), LFS_O_RDWR | LFS_O_CREAT) < 0) {
    return ERROR;
  }
  const lfs_ssize_t written =
      lfs_file_write(&lfs, &file, content.c_str(), content.size());
  if (written < 0 || written != content.size()) {
    return ERROR;
  }
  if (lfs_file_close(&lfs, &file) < 0) {
    return ERROR;
  }
  return OK;
}

Status ReadFileContent(const std::string& name, std::string* output) {
  LockSemaphore lock(semaphore);

  lfs_file_t file;
  if (lfs_file_open(&lfs, &file, name.c_str(), LFS_O_RDONLY) < 0) {
    return ERROR;
  }

  const lfs_soff_t file_size = lfs_file_size(&lfs, &file);
  if (file_size < 0) {
    return ERROR;
  }

  std::unique_ptr<uint8_t[]> read_buffer(new uint8_t[file_size]);

  const lfs_ssize_t read_bytes =
      lfs_file_read(&lfs, &file, read_buffer.get(), file_size);
  if (read_bytes < 0 || read_bytes != file_size) {
    return ERROR;
  }
  *output = std::string((char*)read_buffer.get(), (uint32_t)file_size);

  if (lfs_file_close(&lfs, &file) < 0) {
    return ERROR;
  }
  return OK;
}

Status GetFileSize(const std::string& name, size_t* output) {
  LockSemaphore lock(semaphore);

  lfs_file_t file;
  if (lfs_file_open(&lfs, &file, name.c_str(), LFS_O_RDONLY) < 0) {
    return ERROR;
  }

  const lfs_soff_t file_size = lfs_file_size(&lfs, &file);
  if (file_size < 0) {
    return ERROR;
  }
  *output = file_size;

  return OK;
}

Status RemoveFile(const std::string& name) {
  LockSemaphore lock(semaphore);

  if (lfs_remove(&lfs, name.c_str()) < 0) {
    return ERROR;
  }
  return OK;
}
