// TyrianBox flash setup: prepares the GIGA's 16 MB QSPI flash and receives the game data.
// Upload this, run tools/copy-data.py on the PC, then upload TyrianBox.ino again.
//
//   partition 1    0-1 MB   FAT       WiFi firmware and certificates, left unchanged
//   partition 3    1-3 MB   LittleFS  saves and settings
//   partition 2    3-16 MB  FAT       game data
//
// Arduino's WiFiFirmwareUpdater example always erases 14-16 MB. The saves come first so
// that it can only damage game data, which can be copied again.
//
// Commands, one per line: info, format, list, restart, put <size> <crc32> <name>.
// "format" erases partitions 2 and 3. Every answer ends with a line "ok" or "error ...".

#include "BlockDevice.h"
#include "FATFileSystem.h"
#include "LittleFileSystem.h"
#include "MBRBlockDevice.h"
#include "SDRAM.h"
#include "filesystem/Dir.h"
#include "filesystem/File.h"
#include <stdarg.h>

const uint32_t MB = 1024 * 1024;
const uint32_t SAVES_START = 1 * MB, DATA_START = 3 * MB, DATA_END = 16 * MB;
const uint8_t FAT = 0x0B, LINUX = 0x83;  // Windows offers to format unknown FAT partitions, but ignores Linux ones

static mbed::BlockDevice *flash = mbed::BlockDevice::get_default_instance();
static mbed::MBRBlockDevice dataPartition(flash, 2), savesPartition(flash, 3);
static mbed::FATFileSystem dataFiles("data");
static mbed::LittleFileSystem savesFiles("saves");
static bool dataReady = false, savesReady = false;
static uint8_t buffer[4096];

const uint32_t LARGEST_FILE = 4 * MB;
static uint8_t *content;  // one whole file, in SDRAM

static void say(const char *format, ...) {
  char line[128];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  Serial.println(line);
}

static uint32_t addToCrc(uint32_t crc, const uint8_t *data, size_t size) {
  static uint32_t table[256];
  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      table[i] = i;
      for (int bit = 0; bit < 8; bit++) table[i] = (table[i] >> 1) ^ (0xEDB88320u & -(table[i] & 1));
    }
  crc = ~crc;
  while (size--) crc = (crc >> 8) ^ table[(crc ^ *data++) & 0xFF];
  return ~crc;
}

static int fileCrc(const char *name, uint32_t &crc) {
  mbed::File file;
  int error = file.open(&dataFiles, name, O_RDONLY);
  if (error) return error;
  crc = 0;
  ssize_t n;
  while ((n = file.read(buffer, sizeof(buffer))) > 0) crc = addToCrc(crc, buffer, n);
  file.close();
  return n;
}

// ---------------------------------------------------------------- commands

static void info() {
  int error = flash->read(buffer, 0, sizeof(buffer));
  if (error) return say("error reading the flash: %d", error);
  for (int i = 0; i < 4; i++) {
    const uint8_t *entry = buffer + 446 + 16 * i;
    uint32_t start, size;
    memcpy(&start, entry + 8, 4);
    memcpy(&size, entry + 12, 4);
    if (entry[4]) say("partition %d: type 0x%02x, %lu KB to %lu KB", i + 1, entry[4], start * 4, (start + size) * 4);
  }
  struct statvfs space;
  if (dataReady && dataFiles.statvfs("", &space) == 0)
    say("data: %lu KB free of %lu KB", (uint32_t)(space.f_bfree * space.f_frsize / 1024),
        (uint32_t)(space.f_blocks * space.f_frsize / 1024));
  else
    say("data: not ready");
  mbed::File file;
  char text[32] = "";
  if (savesReady && file.open(&savesFiles, "readme.txt", O_RDONLY) == 0) {
    file.read(text, sizeof(text) - 1);
    file.close();
  }
  say("saves: %s", strcmp(text, "TyrianBox saves") == 0 ? "ready" : "not ready");
  say("ok");
}

static void format() {
  if (dataReady) dataFiles.unmount();
  if (savesReady) savesFiles.unmount();
  dataReady = savesReady = false;

  // Drop any other layout after partition 1, because partitions must not overlap.
  int error = flash->read(buffer, 0, sizeof(buffer));
  if (!error && buffer[510] == 0x55 && buffer[511] == 0xAA) {
    memset(buffer + 446 + 16, 0, 3 * 16);
    error = flash->erase(0, sizeof(buffer));
    if (!error) error = flash->program(buffer, 0, sizeof(buffer));
  }
  if (!error) error = mbed::MBRBlockDevice::partition(flash, 2, FAT, DATA_START, DATA_END);
  if (!error) error = mbed::MBRBlockDevice::partition(flash, 3, LINUX, SAVES_START, DATA_START);
  if (error) return say("error partitioning: %d", error);

  error = dataFiles.reformat(&dataPartition);
  if (error) return say("error formatting the data partition: %d", error);
  dataReady = true;

  error = savesFiles.reformat(&savesPartition);
  if (error) return say("error formatting the saves partition: %d", error);
  savesReady = true;
  mbed::File file;
  error = file.open(&savesFiles, "readme.txt", O_WRONLY | O_CREAT | O_TRUNC);
  if (error) return say("error writing to the saves partition: %d", error);
  file.write("TyrianBox saves", 15);
  file.close();
  say("ok");
}

static void list() {
  if (!dataReady) return say("error: no data partition");
  mbed::Dir folder;
  int error = folder.open(&dataFiles, "/");
  if (error) return say("error opening the data partition: %d", error);
  struct dirent entry;
  while (folder.read(&entry) > 0) {
    if (entry.d_type != DT_REG) continue;
    struct stat about;
    uint32_t crc = 0;
    error = dataFiles.stat(entry.d_name, &about);
    if (!error) error = fileCrc(entry.d_name, crc);
    if (error) return say("error reading %s: %d", entry.d_name, error);
    say("file %lu %08lx %s", (uint32_t)about.st_size, crc, entry.d_name);
  }
  folder.close();
  say("ok");
}

static bool receive(uint8_t *to, size_t size) {
  uint32_t last = millis();
  while (size) {
    int c = Serial.read();
    if (c >= 0) {
      *to++ = c;
      size--;
      last = millis();
    } else if (millis() - last > 3000) {
      return false;
    }
  }
  return true;
}

// The PC sends 4 KB at a time and waits for a "." before the next part. The whole file is
// collected in SDRAM and written at once, because the FAT library rewrites its tables after
// every write: writing 4 KB at a time is slow and wears out the flash blocks that hold them.
static void put(uint32_t size, uint32_t crc, const char *name) {
  if (!dataReady) return say("error: no data partition");
  if (!content || size > LARGEST_FILE) return say("error: no room in the SDRAM for %s", name);
  say("send");
  for (uint32_t at = 0; at < size; at += sizeof(buffer)) {
    if (!receive(content + at, min(size - at, (uint32_t)sizeof(buffer)))) return say("!error on %s: timeout", name);
    Serial.write('.');
  }
  if (addToCrc(0, content, size) != crc) return say("error: %s was damaged on the way", name);

  mbed::File file;
  int error = file.open(&dataFiles, name, O_WRONLY | O_CREAT | O_TRUNC);
  if (error) return say("error creating %s: %d", name, error);
  ssize_t done = file.write(content, size);
  error = file.close();
  if (done != (ssize_t)size) return say("error writing %s: %d", name, (int)done);
  uint32_t written = 0;
  if (!error) error = fileCrc(name, written);
  if (error) return say("error checking %s: %d", name, error);
  say(written == crc ? "ok" : "error: wrong checksum for %s", name);
}

// ----------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  SDRAM.begin();
  content = (uint8_t *)SDRAM.malloc(LARGEST_FILE);
  flash->init();
  dataReady = dataFiles.mount(&dataPartition) == 0;
  savesReady = savesFiles.mount(&savesPartition) == 0;
}

void loop() {
  static char line[96];
  static size_t length = 0;
  int c = Serial.read();
  if (c < 0) return;
  if (c != '\n') {
    if (length < sizeof(line) - 1) line[length++] = c;
    return;
  }
  line[length] = 0;
  length = 0;

  unsigned long size, crc;
  char name[64];
  if (strcmp(line, "info") == 0) info();
  else if (strcmp(line, "format") == 0) format();
  else if (strcmp(line, "list") == 0) list();
  else if (sscanf(line, "put %lu %lx %63s", &size, &crc, name) == 3) put(size, crc, name);
  else if (strcmp(line, "restart") == 0) NVIC_SystemReset();
  else say("error: unknown command");
}
