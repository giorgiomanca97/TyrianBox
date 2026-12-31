// TyrianBox: the Arduino GIGA R1 WiFi with the GIGA Display Shield.
//
// The game runs in its own thread with a large stack. The main thread (loop) handles the
// serial port: it prints what the game logs and takes commands, one per line:
//
//   dump                         send the current frame, see tools/read-frame.py
//   stats                        speed, memory and sound load
//   set <player> <what> <value>  press a button from the PC: fire, change, left_sidekick,
//                                right_sidekick, menu, pause, up, right, down, left, x, y
//   touch <finger 1-5> <x> <y>   put a finger on the panel (800x480) or move it, -1 -1 lifts it
//   hash <seed>                  log a checksum of every frame and fix the demos' randomness
//   clock <seconds>              set the clock, in seconds since 1970, local time
//   light <step>                 test the light: step 0 to 31, or -1 for normal
//   panel <0 or 1>               restart with the panel at Arduino's 50.9 Hz, or at 69.6 Hz as usual
//   profile <0 or 1>             how long each kind of drawing takes, see between.c
//   between <0 to 2>             pictures between the steps of a level at 69.6 Hz: none, simple, fine
//   record <ms>                  keep the game's pictures for this long, then send them, see tools/record.py
//   nosave                       write nothing to the flash until the box restarts
//   restart
//   crash, hang, cut             test whether the box recovers: cut resets it at once, like a power cut

#ifdef ARDUINO

#define PLATFORM_IMPLEMENTATION
#include "platform.h"
#include "pack.h"

#include "Arduino_H7_Video.h"
#include "BlockDevice.h"
#include "FATFileSystem.h"
#include "LittleFileSystem.h"
#include "MBRBlockDevice.h"
#include "SDRAM.h"
#include "Wire.h"
#include "dsi.h"
extern "C" {
#include "video_modes.h"
}
#include "mbed.h"
#include "pinDefinitions.h"
#include <mbed_error.h>
#include <time.h>

// ---------------------------------------------------------------- pins

// Buttons connect the pin to GND. In the order of PLATFORM_FIRE and so on, -1 if there is none.
static const int BUTTON_PINS[2][PLATFORM_BUTTONS] = { { 22, 23, 24, 25, 26, 27 }, { 28, 29, 30, 31, -1, -1 } };
// Optional arcade stick with four switches: up, right, down, left
static const int SWITCH_PINS[2][4] = { { 32, 33, 34, 35 }, { 36, 37, 38, 39 } };
// Analog stick: x, y. Powered with 3.3 V, never with 5 V.
static const int STICK_PINS[2][2] = { { A0, A1 }, { A2, A3 } };
static const bool STICK_INVERTED[2][2] = { { false, false }, { false, false } };

const uint32_t HANG_MS = 20000;              // restart if the game is stuck for this long
const uint32_t WATCHDOG_MS = 30000;          // the same, by the hardware, if everything is stuck

// ---------------------------------------------------------------- log

// Text from printf waits here until a PC reads it, so that the game never waits for the PC.
class Log : public mbed::FileHandle {
public:
  char text[8192];
  volatile uint32_t in = 0, out = 0;
  ssize_t write(const void *data, size_t size) override {
    for (size_t i = 0; i < size; i++) text[in++ % sizeof(text)] = ((const char *)data)[i];
    return size;
  }
  ssize_t read(void *, size_t) override { return -EAGAIN; }
  off_t seek(off_t, int) override { return -ESPIPE; }
  int close() override { return 0; }
  int isatty() override { return 1; }
  void send() {
    if (in - out > sizeof(text)) out = in - sizeof(text);  // the oldest text is lost
    while (Serial && out != in) {
      uint32_t start = out % sizeof(text);
      size_t size = min((uint32_t)(in - out), (uint32_t)(sizeof(text) - start));
      out += Serial.write((const uint8_t *)text + start, size);
    }
  }
};
static Log gameLog;

namespace mbed {
FileHandle *mbed_override_console(int) { return &gameLog; }
FileHandle *mbed_target_override_console(int) { return &gameLog; }
}

// ---------------------------------------------------------------- restarts and crashes

// The backup registers keep their value during a restart. The bootloader uses some of the first
// ones: register 8 seems to hold the reason for the reset, 3 for software and 4 for the watchdog.
#define RESET_REASON RTC->BKP8R
#define CRASH_COUNT RTC->BKP20R  // restarts in a row that didn't go well
#define CRASH_CODE RTC->BKP21R
#define CRASH_ADDRESS RTC->BKP22R
#define TOTAL_CRASHES RTC->BKP23R
#define SEED RTC->BKP24R
#define VALID RTC->BKP25R  // set once the others have been set to 0 after a power cut
#define LAST_CRASH_CODE RTC->BKP26R  // for "stats"
#define PANEL RTC->BKP27R  // PANEL_SLOW for Arduino's refresh rate
const uint32_t PANEL_SLOW = 0x509;

static volatile bool settled = false;    // it has been running well for a while
static volatile char testFault = '\0';  // 'c' to crash, 'h' to hang, in the game's thread

extern "C" void mbed_error_hook(const mbed_error_ctx *error) {
  CRASH_CODE = error->error_status;
  CRASH_ADDRESS = error->error_address;
  NVIC_SystemReset();
}

uint32_t platform_demo_seed = 0;

static volatile uint32_t lastSign = 0;  // when the game last showed that it isn't stuck

// Reads the moment before the clock: another thread may change it to a later one in between
static uint32_t millisSince(const volatile uint32_t &moment) {
  const uint32_t then = moment;
  return millis() - then;
}

static void signOfLife() {
  lastSign = millis();
  mbed::Watchdog::get_instance().kick();
}

uint32_t platform_ticks(void) { return millis(); }
uint32_t platform_us(void) { return micros(); }

void platform_delay(uint32_t ms) {
  signOfLife();
  delay(ms);
}

uint32_t platform_random_seed(void) {
  SEED = SEED * 1664525 + 1013904223 + micros() + time(NULL);
  return SEED;
}

static void audioRampDown();

void platform_exit(int code) {
  printf("the game ended with code %d, restarting\n", code);
  static bool ending = false;
  if (ending) NVIC_SystemReset();  // the message below couldn't be shown either
  ending = true;
  if (code == 0) {
    CRASH_COUNT = 0;
  } else {
    CRASH_COUNT++;
    platform_message("THE GAME STOPPED WITH AN ERROR.\nIT WILL START AGAIN IN A MOMENT.");
  }
  audioRampDown();
  delay(code == 0 ? 100 : 3000);
  NVIC_SystemReset();
}

// ---------------------------------------------------------------- memory

static size_t used = 0, mostUsed = 0;
const uint32_t OVERLAY = 0x60177000;  // what is drawn around the picture, after the two frame buffers
const uint32_t HEAP_START = OVERLAY + OVERLAY_SIZE, SDRAM_END = 0x60800000;

void *platform_malloc(size_t size) {
  uint32_t *block = (uint32_t *)SDRAM.malloc(size + 8);  // its size comes first
  if (block == NULL) {
    printf("error: out of memory, %u bytes wanted, %u in use\n", size, used);
    platform_exit(1);
  }
  block[0] = size;
  used += size;
  mostUsed = max(mostUsed, used);
  return block + 2;
}

void *platform_calloc(size_t count, size_t size) {
  void *memory = platform_malloc(count * size);
  memset(memory, 0, count * size);
  return memory;
}

void platform_free(void *memory) {
  if (memory == NULL) return;
  uint32_t *block = (uint32_t *)memory - 2;
  used -= block[0];
  SDRAM.free(block);
}

void *platform_realloc(void *old, size_t size) {
  void *memory = platform_malloc(size);
  if (old != NULL) {
    memcpy(memory, old, min(size, (size_t)((uint32_t *)old)[-2]));
    platform_free(old);
  }
  return memory;
}

// Fast RAM that Arduino leaves unused:
//   0x20000000  128 KB, the fastest, only for the processor: after 32 KB of Mbed OS, the picture between
//               two steps, then the game's stack. Its largest functions need 8 KB.
//   0x30000000  288 KB: the tiles of the second and third background, then the game's three pictures
//   0x38000000   64 KB: the picture between two steps for the panel's odd lines
const uint32_t GAME_STACK = 32 * 1024;
static uint64_t *const gameStack = (uint64_t *)(0x20020000 - GAME_STACK);
static uint8_t *fastMemory = (uint8_t *)0x30018000;
uint8_t (*const overlay)[LANDSCAPE_W / 8] = (uint8_t (*)[LANDSCAPE_W / 8])OVERLAY;

void *platform_picture(size_t size) {
  if (fastMemory + size > (uint8_t *)0x30048000) return platform_calloc(1, size);
  void *memory = fastMemory;
  fastMemory += (size + 31) & ~31;
  memset(memory, 0, size);
  return memory;
}

void *platform_fast_memory(int purpose) {
  static uint8_t __attribute__((aligned(32))) tiles[TILES_1 * TILE_SIZE];
  static_assert((TILES_2 + TILES_3) * TILE_SIZE <= 0x18000, "the game's pictures come next");
  static_assert(0x20008000 + SCREEN_W * SCREEN_H <= 0x20020000 - GAME_STACK, "the game's stack comes next");
  switch (purpose) {
    case FAST_TILES_1: return tiles;
    case FAST_TILES_2: return (void *)0x30000000;
    case FAST_TILES_3: return (void *)(0x30000000 + TILES_2 * TILE_SIZE);
    case FAST_ODD_LINES: return (void *)0x38000000;
    default: return (void *)0x20008000;
  }
}

// ---------------------------------------------------------------- video

const int PANEL_W = 480, PANEL_H = 800;         // the panel is natively portrait
const int LEFT = STRIP_H;
static int top() { return screen_upside_down ? PANEL_H - 2 * SCREEN_W - picture_left() : picture_left(); }

static Arduino_H7_Video Display(PANEL_W, PANEL_H, GigaDisplayShield);

static uint32_t frameCount = 0, turnSum = 0;  // since the start
static uint32_t frameMost = 0, turnMost = 0;  // since the last "stats"
static uint32_t hashSeed = 0;

static uint16_t *shown;  // the panel buffer that was filled last
static const uint8_t *shownPixels;
static const uint32_t *shownPalette;
static rtos::Semaphore frameReady(0), frameSent(0);
static volatile bool frameWanted = false;

// Each column of the game's picture becomes two identical rows on the panel. The processor turns the
// picture, four by four pixels at a time, because the graphics accelerator (DMA2D) can't. That looks
// up the colours and doubles everything while the game goes on: it writes each pixel as one of 32 bits,
// which are two of the panel's, first for the odd rows, then for the even ones.
//
// The panel's even and odd lines can also come from two pictures. Then the processor has to combine
// them, and the accelerator only looks up the colours and doubles the rows.
static uint8_t __attribute__((aligned(32))) turned[SCREEN_W * 2 * SCREEN_H];
static volatile bool drawing = false, secondRows;
static volatile uint32_t drawSum = 0;  // since the start
static uint32_t drawStart, drawErrors = 0, panelErrors = 0;

static void __attribute__((optimize("O3"))) turn(const uint8_t *even, const uint8_t *odd) {
  const bool upside = screen_upside_down, fine = even != odd;
  const int step = (upside ? SCREEN_W : -SCREEN_W) / 4, doubling = fine ? 2 : 1;
  // In blocks of 32 columns, one line of the processor's cache, and 40 lines. Reading whole columns
  // would throw everything out of the cache before its neighbours are needed.
  for (int block = 0; block < SCREEN_W * SCREEN_H; block += 32 * 40) {
    const int left = block / (32 * SCREEN_H) * 32, line = block / 32 % SCREEN_H;
    for (int y = left; y < left + 32; y += 4) {
      const int from = upside ? line * SCREEN_W + SCREEN_W - 4 - y : (SCREEN_H - 1 - line) * SCREEN_W + y;
      const uint32_t *a = (const uint32_t *)((upside ? even : odd) + from), *b = (const uint32_t *)((upside ? odd : even) + from);
      uint32_t *rows[4];
      for (int i = 0; i < 4; i++) rows[i] = (uint32_t *)(turned + ((y + (upside ? 3 - i : i)) * SCREEN_H + line) * doubling);
      for (int x = 0; x < 40 / 4 * doubling; x++) {
        uint32_t p, q, r, s;
        if (fine) {
          p = a[0], q = b[0], r = a[step], s = b[step];
          a += 2 * step, b += 2 * step;
        } else {
          p = a[0], q = a[step], r = a[2 * step], s = a[3 * step];
          a += 4 * step;
        }
        const uint32_t pq02 = (p & 0x00FF00FF) | (q & 0x00FF00FF) << 8, pq13 = (p >> 8 & 0x00FF00FF) | (q & 0xFF00FF00);
        const uint32_t rs02 = (r & 0x00FF00FF) | (s & 0x00FF00FF) << 8, rs13 = (r >> 8 & 0x00FF00FF) | (s & 0xFF00FF00);
        rows[0][x] = (pq02 & 0xFFFF) | rs02 << 16;
        rows[1][x] = (pq13 & 0xFFFF) | rs13 << 16;
        rows[2][x] = pq02 >> 16 | (rs02 & 0xFFFF0000);
        rows[3][x] = pq13 >> 16 | (rs13 & 0xFFFF0000);
      }
    }
  }
}

// Rings that show where the fingers are. The accelerator blends them over the finished picture, one
// after the other. Beside the picture they have to be removed again before the next ones.
enum { RING = 52 };
struct Ring { uint32_t from, to; int width, lines; };  // in the picture of a ring, and on the panel
static uint8_t __attribute__((aligned(32))) ringPicture[RING][RING];  // how much of each pixel it covers
static Ring rings[FINGERS];
static volatile int ringsPlaced = 0, ringsDrawn = 0;

static void drawRing(const Ring &r) {
  DMA2D->FGMAR = r.from;
  DMA2D->FGOR = RING - r.width;
  DMA2D->FGPFCCR = DMA2D_INPUT_A8;
  DMA2D->FGCOLR = 0xFFFFFF;
  DMA2D->BGMAR = DMA2D->OMAR = r.to;
  DMA2D->BGOR = DMA2D->OOR = PANEL_W - r.width;
  DMA2D->BGPFCCR = DMA2D_INPUT_RGB565;
  DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
  DMA2D->NLR = r.width << DMA2D_NLR_PL_Pos | r.lines;
  DMA2D->CR = DMA2D_M2M_BLEND | DMA2D_CR_TCIE | DMA2D_CR_TEIE | DMA2D_CR_CEIE;
  DMA2D->CR |= DMA2D_CR_START;
}

static void drawRows(uint16_t *to) {
  DMA2D->OMAR = (uint32_t)to;
  DMA2D->CR |= DMA2D_CR_START;
}

static void drawInterrupt() {
  const uint32_t flags = DMA2D->ISR;
  DMA2D->IFCR = flags;
  if (flags & (DMA2D_ISR_TEIF | DMA2D_ISR_CEIF)) drawErrors++;
  if (!secondRows) {
    secondRows = true;
    drawRows((uint16_t *)DMA2D->OMAR + PANEL_W);
    return;
  }
  if (ringsDrawn < ringsPlaced) {
    drawRing(rings[ringsDrawn++]);
    return;
  }
  LTDC->SRCR = LTDC_SRCR_VBR;  // the panel shows it from the next vertical blank
  drawSum += micros() - drawStart;
  drawing = false;
}

static void draw(const uint32_t *palette, uint16_t *panel, bool fine) {
  NVIC_SetVector(DMA2D_IRQn, (uint32_t)drawInterrupt);
  for (int i = 0; i < 256; i++) {
    // A RGB565 colour, twice. It comes out unchanged as one pixel of 32 bits. For single pixels it
    // has to go in with 24 bits, and becomes the same RGB565 colour again.
    const uint32_t c = palette[i];
    DMA2D->FGCLUT[i] = fine ? 0xFF000000 | (c & 0xF800) << 8 | (c & 0x07E0) << 5 | (c & 0x001F) << 3 : c;
  }
  DMA2D->IFCR = 0x3F;
  DMA2D->CR = DMA2D_M2M_PFC | DMA2D_CR_TCIE | DMA2D_CR_TEIE | DMA2D_CR_CEIE;
  DMA2D->FGMAR = (uint32_t)turned;
  DMA2D->FGOR = 0;
  DMA2D->FGPFCCR = DMA2D_INPUT_L8;
  DMA2D->OPFCCR = fine ? DMA2D_OUTPUT_RGB565 : DMA2D_OUTPUT_ARGB8888;
  DMA2D->OOR = fine ? 2 * PANEL_W - 2 * SCREEN_H : PANEL_W - SCREEN_H;
  DMA2D->NLR = (fine ? 2 * SCREEN_H : SCREEN_H) << DMA2D_NLR_PL_Pos | SCREEN_W;
  drawing = true;
  secondRows = false;
  ringsDrawn = 0;
  drawStart = micros();
  drawRows(panel + top() * PANEL_W + LEFT);
}

// Counts the panel's refreshes, one line after it has finished a picture and may have taken the next
static volatile uint32_t refreshes = 0, refreshedAt = 0, refreshTime = 0;
static void refreshInterrupt() {
  LTDC->ICR = LTDC_ICR_CLIF;
  const uint32_t now = micros();
  refreshTime = now - refreshedAt;
  refreshedAt = now;
  refreshes++;
}

static void countRefreshes() {
  LTDC->IER = 0;
  NVIC_SetVector(LTDC_IRQn, (uint32_t)refreshInterrupt);
  LTDC->LIPCR = (LTDC->AWCR & LTDC_AWCR_AAH) + 2;
  LTDC->ICR = LTDC_ICR_CLIF | LTDC_ICR_CRRIF;
  LTDC->IER = LTDC_IER_LIE;
}

uint32_t platform_refreshes(uint32_t *since) {
  core_util_critical_section_enter();
  const uint32_t number = refreshes;
  *since = micros() - refreshedAt;
  core_util_critical_section_exit();
  return number;
}

void platform_wait_refresh(uint32_t number) {
  signOfLife();
  for (int i = 0; i < 100 && (int32_t)(number - refreshes) > 0; i++) delay(1);
}

// Everything around the picture that is in this area
static void drawOverlay(uint16_t *panel, const Area &area) {
  for (int x = area.left; x < area.right; x++) {
    uint16_t *row = panel + (screen_upside_down ? PANEL_H - 1 - x : x) * PANEL_W;
    const bool besidePicture = x < picture_left() || x >= picture_left() + 2 * SCREEN_W;
    for (int y = area.top; y < area.bottom; y++) {
      if (!besidePicture && y >= STRIP_H && y < STRIP_H + 2 * SCREEN_H) {
        y = STRIP_H + 2 * SCREEN_H - 1;
        continue;
      }
      const bool on = overlay[y][x / 8] >> (7 - x % 8) & 1;
      row[screen_upside_down ? y : PANEL_W - 1 - y] = on ? OVERLAY_COLOUR : 0;
    }
  }
}

static Touch fingerNow(int number);  // where it is, as the player sees the panel
static Touch ringAt[FINGERS];        // the rings in the last picture

// Removes the rings of this buffer's last picture and prepares those of the next one
static void placeRings(uint16_t *panel, int buffer) {
  static Area places[2][FINGERS];
  static int count[2] = { 0, 0 };
  for (int i = 0; i < count[buffer]; i++) drawOverlay(panel, places[buffer][i]);
  count[buffer] = 0;
  for (Touch &t : ringAt) t.down = false;
  if (screen_touches && ringPicture[RING / 2][2] == 0) {
    for (int y = 0; y < RING; y++)
      for (int x = 0; x < RING; x++) {
        const float distance = hypotf(x - (RING - 1) / 2.0f, y - (RING - 1) / 2.0f);
        ringPicture[y][x] = 255 * constrain(2.5f - fabsf(distance - 23), 0.0f, 1.0f);
      }
  }
  for (int i = 0; i < FINGERS && screen_touches; i++) {
    const Touch t = fingerNow(i);
    if (!t.down) continue;
    ringAt[i] = t;
    const Area a = { max(t.x - RING / 2, 0), max(t.y - RING / 2, 0), min(t.x + RING / 2, (int)LANDSCAPE_W), min(t.y + RING / 2, (int)LANDSCAPE_H) };
    // The same on the panel, which is upright. A ring looks the same from every side.
    const int column = screen_upside_down ? a.top : PANEL_W - a.bottom, line = screen_upside_down ? PANEL_H - a.right : a.left;
    const int firstColumn = screen_upside_down ? t.y - RING / 2 : PANEL_W - (t.y + RING / 2);
    const int firstLine = screen_upside_down ? PANEL_H - (t.x + RING / 2) : t.x - RING / 2;
    rings[count[buffer]] = { (uint32_t)&ringPicture[line - firstLine][column - firstColumn], (uint32_t)(panel + line * PANEL_W + column),
                             a.bottom - a.top, a.right - a.left };
    places[buffer][count[buffer]++] = a;
  }
  ringsPlaced = count[buffer];
}

// What happened since the last call with the same argument. Mbed OS counts how long nothing runs.
struct Counters { uint64_t time, idle; uint32_t frames, turning, drawing; };  // microseconds
static Counters countersSince(Counters &last) {
  mbed_stats_cpu_t cpu;
  mbed_stats_cpu_get(&cpu);
  const Counters now = { cpu.uptime, cpu.idle_time, frameCount, turnSum, drawSum };
  const Counters change = { max(now.time - last.time, 1ull), now.idle - last.idle, now.frames - last.frames,
                            now.turning - last.turning, now.drawing - last.drawing };
  last = now;
  return change;
}

void platform_usage(Usage *usage) {
  static Counters last;
  const Counters c = countersSince(last);
  usage->fps = (c.frames * 10000000ull + c.time / 2) / c.time;
  usage->cpu = 100 - (int)(c.idle * 100 / c.time);
  usage->gpu = c.drawing * 100ull / c.time;
  usage->memory = used;
  usage->memory_total = SDRAM_END - HEAP_START;
}

static uint32_t crcOf(uint32_t crc, const void *data, size_t size) {
  static uint32_t table[256];
  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      table[i] = i;
      for (int bit = 0; bit < 8; bit++) table[i] = (table[i] >> 1) ^ (0xEDB88320u & -(table[i] & 1));
    }
  crc = ~crc;
  for (const uint8_t *p = (const uint8_t *)data; size--; p++) crc = (crc >> 8) ^ table[(crc ^ *p) & 0xFF];
  return ~crc;
}

static void backlight(int level);
static volatile uint32_t lastInput = 0;

// ---------------------------------------------------------------- recording

// The pictures of a recording wait in the unused part of the SDRAM, because USB is too slow to send
// them at once. Each has a header, then the picture itself, its colours if they changed, and what is
// drawn around it if that changed. The first and the last of these are packed, see pack.h.
struct RecordedPicture {
  uint32_t ms;
  uint32_t size, colours, around;  // bytes of the three parts
  int16_t rings[FINGERS][2];       // where the rings are, -1 if there is none
};
static volatile uint32_t recordFor = 0;       // milliseconds
static volatile bool recordReady = false;     // to be sent
static uint8_t *recording = NULL;             // the last picture, then what has been recorded
static uint32_t recordSize, recordRoom, recordStart, recordCount, recordTime;
const uint32_t RECORD_AT = SCREEN_W * SCREEN_H;

static void recordPicture(const uint8_t *pixels, const uint32_t *palette) {
  static uint16_t colours[256];
  static unsigned around, usage;
  if (recordReady) return;
  if (recordFor == 0) {
    if (recording != NULL) SDRAM.free(recording);  // it has been sent
    recording = NULL;
    return;
  }
  const uint32_t began = micros();
  const bool first = recording == NULL;
  if (first) {
    // As much as there is, but 512 KB stay free for the game
    for (recordRoom = 5 * 1024 * 1024; recordRoom >= 1024 * 1024; recordRoom -= 128 * 1024) {
      void *all = SDRAM.malloc(recordRoom + 512 * 1024);
      if (all == NULL) continue;
      SDRAM.free(all);
      recording = (uint8_t *)SDRAM.malloc(recordRoom);
      break;
    }
    if (recording == NULL) {
      printf("error: no memory for a recording\n");
      recordFor = 0;
      return;
    }
    recordSize = RECORD_AT;
    recordStart = millis();
    recordCount = recordTime = 0;
  }

  RecordedPicture header = { millis() - recordStart };
  uint8_t *to = recording + recordSize + sizeof(header);
  if (first) memcpy(recording, pixels, SCREEN_W * SCREEN_H);
  header.size = pack(pixels, SCREEN_W * SCREEN_H, first ? NULL : recording, SCREEN_W, to);
  to += header.size;
  bool changed = first;
  for (int i = 0; i < 256; i++) {
    changed = changed || colours[i] != (uint16_t)palette[i];
    colours[i] = palette[i];
  }
  if (changed) {
    header.colours = sizeof(colours);
    memcpy(to, colours, sizeof(colours));
    to += sizeof(colours);
  }
  if (first || around != overlay_changes || usage != usage_changes) {
    around = overlay_changes;
    usage = usage_changes;
    header.around = pack((const uint8_t *)overlay, OVERLAY_SIZE, NULL, LANDSCAPE_W / 8, to);
    to += header.around;
  }
  for (int i = 0; i < FINGERS; i++) {
    header.rings[i][0] = ringAt[i].down ? ringAt[i].x : -1;
    header.rings[i][1] = ringAt[i].down ? ringAt[i].y : -1;
  }
  memcpy(recording + recordSize, &header, sizeof(header));
  recordSize = to - recording;
  recordCount++;
  recordTime += micros() - began;
  if (header.ms >= recordFor || recordSize + sizeof(header) + 2 * PACK_MOST > recordRoom) recordReady = true;
}

void platform_show(const uint8_t *pixels, const uint32_t *palette) {
  static uint32_t number = 0, before = 0;
  static unsigned drawn[2] = { ~0u, ~0u }, drawnUsage[2];
  static int drawnUpsideDown[2] = { -1, -1 };

  if (testFault == 'c') *(volatile uint32_t *)0xFFFFFFF0 = 0;
  while (testFault == 'h') {}
  signOfLife();
  while (drawing || LTDC->SRCR & LTDC_SRCR_VBR) delay(1);  // the previous frame isn't on the panel yet

  const uint32_t start = micros();
  uint16_t *panel = (uint16_t *)dsi_getCurrentFrameBuffer();
  const int which = (uint32_t)panel != 0x60000000;
  placeRings(panel, which);
  if (drawnUpsideDown[which] != screen_upside_down || overlay_changes - drawn[which] > 1) {
    drawOverlay(panel, { 0, 0, LANDSCAPE_W, LANDSCAPE_H });
  } else {
    if (drawn[which] != overlay_changes) drawOverlay(panel, overlay_area);
    if (drawnUsage[which] != usage_changes) drawOverlay(panel, { 0, LANDSCAPE_H - STRIP_H, LANDSCAPE_W, LANDSCAPE_H });
  }
  drawn[which] = overlay_changes;
  drawnUpsideDown[which] = screen_upside_down;
  drawnUsage[which] = usage_changes;
  const uint8_t *odd = picture_between != NULL ? picture_between : pixels;
  turn(pixels, odd);
  SCB_CleanDCache();                  // the accelerator and the panel don't see the processor's cache
  dsi_drawCurrentFrameBuffer(false);  // choose this buffer, once it has been drawn
  draw(palette, panel, odd != pixels);
  if (LTDC->ISR & LTDC_ISR_FUIF) {  // the memory was too slow for the panel
    LTDC->ICR = LTDC_ICR_CFUIF;
    panelErrors++;
  }
  const uint32_t now = micros();

  frameCount++;
  turnSum += now - start;
  turnMost = max(turnMost, now - start);
  if (before != 0) frameMost = max(frameMost, now - before);
  before = now;

  if (picture_between != NULL) return;  // only the game's own pictures matter below
  recordPicture(pixels, palette);

  if (hashSeed != 0 && !picture_repeated) {
    uint16_t colours[256];
    for (int i = 0; i < 256; i++) colours[i] = palette[i];
    const uint32_t crc = crcOf(0, pixels, SCREEN_W * SCREEN_H);
    printf("frame %lu %08lx %08lx\n", number, crc, crcOf(crc, colours, sizeof(colours)));
  }
  if (!picture_repeated) number++;

  if (screen_dim > 0 && millisSince(lastInput) > screen_dim * 60000u)
    backlight(1);  // 10%
  else
    backlight(screen_brightness);

  shown = panel;
  shownPixels = pixels;
  shownPalette = palette;
  if (frameWanted) {
    frameWanted = false;
    frameReady.release();
    frameSent.acquire();
  }
}

// ---------------------------------------------------------------- backlight

// The light's driver on the shield (LV52204) takes commands on one wire, PB_12: an address and a
// brightness from 0 to 31, 8 bits each. The timing is the same as in
// TI's TPS61165 datasheet, chapter "Digital One-Wire Brightness Dimming". The shield has a pull-up
// resistor, so the pin only ever pulls the wire low, and the driver can answer by doing the same.
const int LIGHT_BIT = 10;       // microseconds: the short part of a bit, the long part is 2.5 times that
static int backlightLevel = 0;  // of 10
static int lightStep = -1;      // what the driver was told last, -1 before the first command
static int lightTest = -1;      // a step set over USB, to test the light
static int lightAnswer = -1;  // how long the driver answered, in microseconds, for "stats"
static rtos::Mutex lightMutex;

static void lightWire(bool high) { GPIOB->BSRR = high ? GPIO_BSRR_BS12 : GPIO_BSRR_BR12; }

static void sendLightByte(uint8_t value) {
  for (int bit = 7; bit >= 0; bit--) {
    const bool one = value >> bit & 1;
    lightWire(false);
    wait_us(one ? LIGHT_BIT : LIGHT_BIT * 5 / 2);
    lightWire(true);
    wait_us(one ? LIGHT_BIT * 5 / 2 : LIGHT_BIT);
  }
  lightWire(false);  // the end of the byte
  wait_us(LIGHT_BIT);
  lightWire(true);
}

static void startLight() {
  __HAL_RCC_GPIOB_CLK_ENABLE();
  lightWire(true);
  GPIO_InitTypeDef pin = {};
  pin.Pin = GPIO_PIN_12;
  pin.Mode = GPIO_MODE_OUTPUT_OD;
  pin.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &pin);
  // Off for a moment, then a signal within 1 ms that commands will follow
  lightWire(false);
  delay(20);
  core_util_critical_section_enter();
  lightWire(true);
  wait_us(150);
  lightWire(false);
  wait_us(400);
  lightWire(true);
  core_util_critical_section_exit();
  wait_us(50);
}

static void backlight(int level) {
  // Seen on the shield: step 6 is darker than 31, but 12 and 19 look the same as 31
  static const uint8_t steps[11] = { 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 31 };
  backlightLevel = level;
  const int step = lightTest >= 0 ? lightTest : steps[level];
  if (step == lightStep) return;
  lightMutex.lock();
  if (lightStep < 0) startLight();  // also after a restart, because the driver remembers its brightness
  lightStep = step;
  core_util_critical_section_enter();
  sendLightByte(0x72);
  core_util_critical_section_exit();
  wait_us(LIGHT_BIT * 2);
  core_util_critical_section_enter();
  sendLightByte(0x80 | step);  // 0x80 asks for an answer
  wait_us(3);
  int answer = 0;
  while (answer < 1000 && (GPIOB->IDR & GPIO_IDR_ID12) == 0) {
    wait_us(5);
    answer += 5;
  }
  core_util_critical_section_exit();
  lightAnswer = answer;
  lightMutex.unlock();
}

// ---------------------------------------------------------------- controls

static Controls forced[2];  // from the serial port
static float centre[2][2];
static bool stickFound[2] = { false, false };

static void setPin(PinName name, uint32_t mode, uint32_t pull) {
  GPIO_InitTypeDef setting = {};
  setting.Pin = 1 << STM_PIN(name);
  setting.Mode = mode;
  setting.Pull = pull;
  HAL_GPIO_Init((GPIO_TypeDef *)(GPIOA_BASE + 0x400 * STM_PORT(name)), &setting);
}

static int pinTest[2][2][2];  // for "stats"

// A pin with nothing connected keeps the charge of the pull resistor for a moment, a stick doesn't.
static bool stickConnected(int player, int axis, int &value) {
  const int pin = STICK_PINS[player][axis];
  const PinName name = g_APinDescription[pin].name;
  int *seen = pinTest[player][axis];
  for (int i = 0; i < 2; i++) {
    setPin(name, GPIO_MODE_INPUT, i == 0 ? GPIO_PULLDOWN : GPIO_PULLUP);
    delayMicroseconds(50);
    setPin(name, GPIO_MODE_ANALOG, GPIO_NOPULL);
    seen[i] = analogRead(pin);
  }
  delayMicroseconds(50);
  value = analogRead(pin);
  return abs(seen[1] - seen[0]) < 500;  // of 4095
}

static void lookForSticks() {
  for (int player = 0; player < 2; player++) {
    int value[2];
    const bool x = stickConnected(player, 0, value[0]), y = stickConnected(player, 1, value[1]);
    if ((x && y) != stickFound[player]) {
      stickFound[player] = x && y;
      printf("player %d: stick %s\n", player + 1, x && y ? "connected" : "not connected");
      for (int axis = 0; axis < 2; axis++)  // unless somebody is holding it
        centre[player][axis] = value[axis] > 1400 && value[axis] < 2700 ? value[axis] : 2048;
    }
  }
}

static int16_t readAxis(int player, int axis) {
  if (!stickFound[player]) return 0;
  const float value = analogRead(STICK_PINS[player][axis]) - centre[player][axis];
  const float range = value < 0 ? centre[player][axis] : 4095 - centre[player][axis];
  const float result = constrain(value / range * 1.1f, -1.0f, 1.0f) * 32767;  // full before the very end
  return STICK_INVERTED[player][axis] ? -result : result;
}

// A change counts at once, then the pin is ignored for 5 ms while the contact bounces
static bool pressed(int pin) {
  static uint32_t changed[64];
  static bool state[64];
  if (pin < 0) return false;
  const bool now = digitalRead(pin) == LOW;
  if (now != state[pin] && millis() - changed[pin] >= 5) {
    state[pin] = now;
    changed[pin] = millis();
  }
  return state[pin];
}

static void setupControls() {
  analogReadResolution(12);
  for (int player = 0; player < 2; player++) {
    for (int pin : BUTTON_PINS[player])
      if (pin >= 0) pinMode(pin, INPUT_PULLUP);
    for (int pin : SWITCH_PINS[player]) pinMode(pin, INPUT_PULLUP);
  }
  lookForSticks();
}

void platform_read_controls(Controls controls[2]) {
  static Controls last[2];
  static uint32_t readAt = 0, lookedAt = 0;
  if (millis() - readAt >= 2) {
    readAt = millis();
    if (millis() - lookedAt > 1000) {
      lookedAt = millis();
      lookForSticks();
    }
    for (int player = 0; player < 2; player++) {
      Controls &c = last[player], &f = forced[player];
      c.x = f.x ? f.x : readAxis(player, 0);
      c.y = f.y ? f.y : readAxis(player, 1);
      c.up = f.up || pressed(SWITCH_PINS[player][0]);
      c.right = f.right || pressed(SWITCH_PINS[player][1]);
      c.down = f.down || pressed(SWITCH_PINS[player][2]);
      c.left = f.left || pressed(SWITCH_PINS[player][3]);
      bool active = c.up || c.right || c.down || c.left || abs(c.x) > 10000 || abs(c.y) > 10000;
      for (int i = 0; i < PLATFORM_BUTTONS; i++) {
        c.button[i] = f.button[i] || pressed(BUTTON_PINS[player][i]);
        active = active || c.button[i];
      }
      if (active) lastInput = millis();
    }
  }
  memcpy(controls, last, sizeof(last));
}

// ---------------------------------------------------------------- touch panel

// The panel's controller (GT911) finds up to five fingers about 100 times per second. It signals
// when it has something new, so nothing is read while nobody touches the panel. Pins and start as
// in Arduino's library Arduino_GigaDisplayTouch.
const uint8_t TOUCH_ADDRESS = 0x5D;
const int TOUCH_SIGNAL = PinNameToIndex(PI_1), TOUCH_RESET = PinNameToIndex(PI_2);

static struct { bool down, unread; int16_t x, y; } panelFinger[FINGERS];  // x and y as the panel counts them
static Touch forcedTouch[FINGERS];  // from the serial port
static rtos::Thread *touchThread;
static rtos::EventFlags touchFlags;
static volatile uint32_t touchReports = 0, touchErrors = 0;

static bool touchRead(uint16_t from, uint8_t *data, size_t size) {
  Wire1.beginTransmission(TOUCH_ADDRESS);
  Wire1.write(from >> 8);
  Wire1.write(from & 0xFF);
  if (Wire1.endTransmission() != 0) return false;
  if (Wire1.requestFrom(TOUCH_ADDRESS, size) != size) return false;
  for (size_t i = 0; i < size; i++) data[i] = Wire1.read();
  return true;
}

static void touchLoop() {
  for (;;) {
    touchFlags.wait_any_for(1, std::chrono::milliseconds(100));  // now and then without a signal, to be safe
    uint8_t status, points[8 * FINGERS];
    if (!touchRead(0x814E, &status, 1)) {
      touchErrors++;
      continue;
    }
    if (!(status & 0x80)) continue;  // nothing new
    const int count = min(status & 15, (int)FINGERS);
    if (count > 0 && !touchRead(0x814F, points, 8 * count)) {
      touchErrors++;
      continue;
    }
    Wire1.beginTransmission(TOUCH_ADDRESS);  // ready for the next report
    Wire1.write(0x81);
    Wire1.write(0x4E);
    Wire1.write(0);
    Wire1.endTransmission();

    bool seen[FINGERS] = {};
    core_util_critical_section_enter();
    for (int i = 0; i < count; i++) {
      const uint8_t *p = points + 8 * i;
      const int number = p[0] % FINGERS;
      auto &f = panelFinger[number];
      seen[number] = true;
      f.x = p[1] | p[2] << 8;
      f.y = p[3] | p[4] << 8;
      if (!f.down) f.unread = true;
      f.down = true;
    }
    for (int i = 0; i < FINGERS; i++)
      if (!seen[i]) panelFinger[i].down = false;
    core_util_critical_section_exit();
    touchReports++;
  }
}

static bool setupTouch() {
  Wire1.begin();
  Wire1.setClock(400000);
  pinMode(TOUCH_RESET, OUTPUT);
  pinMode(TOUCH_SIGNAL, OUTPUT);
  digitalWrite(TOUCH_RESET, LOW);
  digitalWrite(TOUCH_SIGNAL, LOW);  // low during the reset chooses the address
  delay(11);
  digitalWrite(TOUCH_RESET, HIGH);
  delay(57);
  pinMode(TOUCH_SIGNAL, INPUT);
  uint8_t id[4];
  if (!touchRead(0x8140, id, sizeof(id))) return false;
  printf("touch panel: GT%c%c%c\n", id[0], id[1], id[2]);
  attachInterrupt(digitalPinToInterrupt(TOUCH_SIGNAL), []() { touchFlags.set(1); }, RISING);
  touchThread = new rtos::Thread(osPriorityAboveNormal, 4096, NULL, "touch");
  touchThread->start(touchLoop);
  return true;
}

static Touch fingerNow(int number) {
  core_util_critical_section_enter();
  const auto f = panelFinger[number];
  const Touch forced = forcedTouch[number];
  core_util_critical_section_exit();
  if (forced.down) return forced;
  Touch t = { f.down };
  t.x = constrain(screen_upside_down ? PANEL_H - 1 - f.y : f.y, 0, LANDSCAPE_W - 1);
  t.y = constrain(screen_upside_down ? f.x : PANEL_W - 1 - f.x, 0, LANDSCAPE_H - 1);
  return t;
}

void platform_read_touches(Touch touches[FINGERS]) {
  core_util_critical_section_enter();
  for (int i = 0; i < FINGERS; i++) {
    auto &f = panelFinger[i];
    touches[i] = fingerNow(i);
    touches[i].down = touches[i].down || f.unread;
    f.unread = false;
  }
  core_util_critical_section_exit();
  for (int i = 0; i < FINGERS; i++)
    if (touches[i].down) lastInput = millis();
}

// ---------------------------------------------------------------- audio

// A timer starts both DAC channels (A12, A13 and the audio jack) for each sample. DMA feeds
// them from a buffer in two halves: while one plays, the audio thread fills the other.
const int AUDIO_RATE = 44100, AUDIO_BLOCK = 256;

static uint32_t __attribute__((aligned(32))) audioBuffer[2 * AUDIO_BLOCK];
static DAC_HandleTypeDef dac;
static DMA_HandleTypeDef dacDma;
static TIM_HandleTypeDef dacTimer;
static rtos::Thread *audioThread;
static rtos::EventFlags audioFlags;
static rtos::Mutex audioMutex;
static volatile AudioCallback audioCallback = NULL;
static volatile int audioLevel = 0;  // rises from 0 to 2048 at the start, to avoid a loud click
static volatile bool audioStopping = false;
static uint32_t audioSum = 0, audioMost = 0, audioCount = 0, audioLate = 0;
static volatile int audioLoudest = 0;  // of 2048, for "stats"

extern "C" void HAL_DAC_ConvHalfCpltCallbackCh1(DAC_HandleTypeDef *) { audioFlags.set(1); }
extern "C" void HAL_DAC_ConvCpltCallbackCh1(DAC_HandleTypeDef *) { audioFlags.set(2); }
static void dacDmaInterrupt() { HAL_DMA_IRQHandler(&dacDma); }

static void audioLoop() {
  static int16_t samples[AUDIO_BLOCK];
  for (;;) {
    const uint32_t flags = audioFlags.wait_any(3);
    if (flags == 3) audioLate++;
    const uint32_t start = micros();
    audioMutex.lock();
    if (audioCallback != NULL)
      audioCallback(NULL, (uint8_t *)samples, sizeof(samples));
    else
      memset(samples, 0, sizeof(samples));
    audioMutex.unlock();

    uint32_t *half = audioBuffer + (flags & 2 ? AUDIO_BLOCK : 0);
    for (int i = 0; i < AUDIO_BLOCK; i++) {
      if (audioStopping && audioLevel > 0) audioLevel--;
      if (!audioStopping && audioLevel < 2048) audioLevel++;
      audioLoudest = max((int)audioLoudest, abs(samples[i] >> 4));
      const uint32_t value = constrain(audioLevel + (samples[i] >> 4) * audioLevel / 2048, 0, 4095);
      half[i] = value << 16 | value;
    }
    SCB_CleanDCache_by_Addr(half, AUDIO_BLOCK * 4);
    const uint32_t spent = micros() - start;
    audioSum += spent;
    audioMost = max(audioMost, spent);
    audioCount++;
  }
}

int platform_audio_rate(void) { return AUDIO_RATE; }

bool platform_audio_start(AudioCallback callback) {
  audioMutex.lock();
  audioCallback = callback;
  audioMutex.unlock();
  if (audioThread != NULL) return true;

  GPIO_InitTypeDef pins = {};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  pins.Pin = GPIO_PIN_4 | GPIO_PIN_5;
  pins.Mode = GPIO_MODE_ANALOG;
  pins.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &pins);

  __HAL_RCC_DMA2_CLK_ENABLE();
  dacDma.Instance = DMA2_Stream7;
  dacDma.Init.Request = DMA_REQUEST_DAC1_CH1;
  dacDma.Init.Direction = DMA_MEMORY_TO_PERIPH;
  dacDma.Init.PeriphInc = DMA_PINC_DISABLE;
  dacDma.Init.MemInc = DMA_MINC_ENABLE;
  dacDma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
  dacDma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
  dacDma.Init.Mode = DMA_CIRCULAR;
  dacDma.Init.Priority = DMA_PRIORITY_HIGH;
  dacDma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  if (HAL_DMA_Init(&dacDma) != HAL_OK) return false;

  __HAL_RCC_DAC12_CLK_ENABLE();
  dac.Instance = DAC1;
  if (HAL_DAC_Init(&dac) != HAL_OK) return false;
  DAC_ChannelConfTypeDef channel = {};
  channel.DAC_Trigger = DAC_TRIGGER_T6_TRGO;
  channel.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  channel.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_DISABLE;
  channel.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
  channel.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
  if (HAL_DAC_ConfigChannel(&dac, &channel, DAC_CHANNEL_1) != HAL_OK) return false;
  if (HAL_DAC_ConfigChannel(&dac, &channel, DAC_CHANNEL_2) != HAL_OK) return false;
  __HAL_LINKDMA(&dac, DMA_Handle1, dacDma);
  NVIC_SetVector(DMA2_Stream7_IRQn, (uint32_t)dacDmaInterrupt);
  HAL_NVIC_SetPriority(DMA2_Stream7_IRQn, 6, 0);
  HAL_NVIC_EnableIRQ(DMA2_Stream7_IRQn);

  __HAL_RCC_TIM6_CLK_ENABLE();
  RCC_ClkInitTypeDef clocks;
  uint32_t latency;
  HAL_RCC_GetClockConfig(&clocks, &latency);
  const uint32_t timerClock = HAL_RCC_GetPCLK1Freq() * (clocks.APB1CLKDivider == RCC_APB1_DIV1 ? 1 : 2);
  dacTimer.Instance = TIM6;
  dacTimer.Init.Prescaler = 0;
  dacTimer.Init.CounterMode = TIM_COUNTERMODE_UP;
  dacTimer.Init.Period = (timerClock + AUDIO_RATE / 2) / AUDIO_RATE - 1;
  dacTimer.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_Base_Init(&dacTimer) != HAL_OK) return false;
  TIM_MasterConfigTypeDef master = {};
  master.MasterOutputTrigger = TIM_TRGO_UPDATE;
  master.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&dacTimer, &master) != HAL_OK) return false;

  memset(audioBuffer, 0, sizeof(audioBuffer));
  SCB_CleanDCache_by_Addr(audioBuffer, sizeof(audioBuffer));
  audioThread = new rtos::Thread(osPriorityHigh, 16384, NULL, "audio");
  audioThread->start(audioLoop);
  if (HAL_DACEx_DualStart_DMA(&dac, DAC_CHANNEL_1, audioBuffer, 2 * AUDIO_BLOCK, DAC_ALIGN_12B_R) != HAL_OK) return false;
  if (HAL_TIM_Base_Start(&dacTimer) != HAL_OK) return false;
  printf("audio: timer clock %lu Hz, period %lu\n", timerClock, dacTimer.Init.Period + 1);
  return true;
}

void platform_audio_stop(void) {
  audioMutex.lock();
  audioCallback = NULL;
  audioMutex.unlock();
}

void platform_audio_lock(void) { audioMutex.lock(); }
void platform_audio_unlock(void) { audioMutex.unlock(); }

static void audioRampDown() {
  if (audioThread == NULL) return;
  platform_audio_stop();
  audioStopping = true;
  for (int i = 0; i < 50 && audioLevel > 0; i++) delay(10);
}

// ---------------------------------------------------------------- files

static mbed::BlockDevice *flash = mbed::BlockDevice::get_default_instance();
static mbed::MBRBlockDevice dataPartition(flash, 2), savesPartition(flash, 3);
static mbed::FATFileSystem dataFiles("data");
static mbed::LittleFileSystem savesFiles("saves");

const char *platform_save_dir(void) { return "/saves"; }

// ---------------------------------------------------------------- game thread

extern "C" int tyrian_main(int argc, char *argv[]);

static rtos::Thread gameThread(osPriorityNormal, GAME_STACK, (unsigned char *)gameStack, "game");

static void playGame() {
  static char name[] = "FILE0001", option[16];
  char *arguments[] = { name, option, NULL };
  int count = 1;
  Controls now[2];
  platform_read_controls(now);
  if (now[0].button[PLATFORM_MENU] || touch_menu_held()) {
    strcpy(option, platform_ask_option());
    count = 2;
  }
  tyrian_main(count, arguments);
  platform_exit(0);
}

// Stops here with a message that can be read on the serial port, and tries again later
static void stop(const char *problem, const char *onScreen = NULL) {
  if (onScreen != NULL) platform_message(onScreen);
  for (int i = 0; i < 60; i++) {
    printf("%s\n", problem);
    gameLog.send();
    delay(1000);
    if (Serial.available() && Serial.read() == 'r') break;
  }
  CRASH_COUNT = 0;
  NVIC_SystemReset();
}

// ---------------------------------------------------------------- serial port

static void sendBlock(const void *data, size_t size, uint32_t &crc) {
  crc = crcOf(crc, data, size);
  for (size_t sent = 0; sent < size; sent += 4096)
    Serial.write((const uint8_t *)data + sent, min(size - sent, (size_t)4096));
}

// "TBXMOVIE", the size, the recorded pictures, then a CRC-32 of them
static void sendRecording() {
  const uint32_t size = recordSize - RECORD_AT;
  printf("recorded %lu pictures in %lu bytes, %lu us each\n", recordCount, size, recordTime / recordCount);
  gameLog.send();
  Serial.write((const uint8_t *)"TBXMOVIE", 8);
  Serial.write((const uint8_t *)&size, 4);
  uint32_t crc = 0;
  sendBlock(recording + RECORD_AT, size, crc);
  Serial.write((const uint8_t *)&crc, 4);
  recordFor = 0;
  recordReady = false;  // the game's thread frees the memory
}

// "TBXFRAME", three sizes, then the game's frame, its palette as RGB565 and the panel's buffer,
// then a CRC-32 of those three
static void sendFrame() {
  static uint16_t colours[256];
  // The game waits while its frame is sent, unless it isn't drawing any at the moment
  frameWanted = true;
  bool waiting = frameReady.try_acquire_for(std::chrono::seconds(1));
  if (!waiting && !frameWanted) {  // it came at the last moment
    frameReady.acquire();
    waiting = true;
  }
  frameWanted = false;
  if (shown == NULL) return;
  while (drawing) delay(1);
  SCB_CleanInvalidateDCache();  // the accelerator has written to the memory behind it
  for (int i = 0; i < 256; i++) colours[i] = shownPalette[i];
  const uint32_t sizes[] = { SCREEN_W * SCREEN_H, sizeof(colours), PANEL_W * PANEL_H * 2 };
  Serial.write((const uint8_t *)"TBXFRAME", 8);
  Serial.write((const uint8_t *)sizes, sizeof(sizes));
  uint32_t crc = 0;
  sendBlock(shownPixels, sizes[0], crc);
  sendBlock(colours, sizes[1], crc);
  sendBlock(shown, sizes[2], crc);
  Serial.write((const uint8_t *)&crc, 4);
  if (waiting) frameSent.release();
}

extern "C" uint16_t tyrMusicVolume, fxVolume;  // the game's settings, for "stats"

// What really comes out of A12 and A13, measured at the pins by the chip itself
static void sendSoundPins() {
  static mbed::AnalogIn pins[2] = { PA_4, PA_5 };
  int least[2] = { 65535, 65535 }, most[2] = { 0, 0 };
  for (int i = 0; i < 2000; i++) {
    const int value = pins[i % 2].read_u16();
    least[i % 2] = min(least[i % 2], value);
    most[i % 2] = max(most[i % 2], value);
  }
  printf("sound: music volume %u, effects %u of 255, loudest %d of 2048, A12 %d to %d mV, A13 %d to %d mV\n",
         tyrMusicVolume, fxVolume, audioLoudest, least[0] * 3300 / 65535, most[0] * 3300 / 65535,
         least[1] * 3300 / 65535, most[1] * 3300 / 65535);
  printf("DAC: CR %08lx MCR %08lx SR %08lx out %lu %lu, GPIOA MODER %08lx PUPDR %08lx\n", DAC1->CR, DAC1->MCR,
         DAC1->SR, DAC1->DOR1, DAC1->DOR2, GPIOA->MODER, GPIOA->PUPDR);
  audioLoudest = 0;
}

static void sendStats() {
  static Counters last;
  const Counters c = countersSince(last);
  uint32_t stackLeft = 1;  // the first word is a marker
  while (stackLeft < GAME_STACK / 8 && gameStack[stackLeft] == 0xCCCCCCCCCCCCCCCC) stackLeft++;
  const uint32_t fps = c.frames * 100000000ull / c.time, blocks = max(audioCount, 1ul);
  printf("up %lu s, %lu.%02lu fps, frame most %lu us, busy %d%%\n", millis() / 1000,
         fps / 100, fps % 100, frameMost, 100 - (int)(c.idle * 100 / c.time));
  printf("picture: %lu us to turn (most %lu), %lu us to draw, %lu drawing errors, %lu panel errors\n",
         c.turning / max(c.frames, 1ul), turnMost, c.drawing / max(c.frames, 1ul), drawErrors, panelErrors);
  BetweenStats &b = between_stats;
  printf("panel: %s, a refresh takes %lu us. %lu steps, %lu us each, %lu late. In between: %lu left out, %lu us per pass (most %lu), %lu passes, at most %d each\n",
         panel_smooth ? "smooth" : "normal", (uint32_t)refreshTime, b.steps, b.step_us / max(b.steps, 1ul), b.late, b.skipped, b.us / max(b.passes, 1ul), b.most, b.passes, between_limit);
  memset(&b, 0, sizeof(b));
  mbed_stats_heap_t heap;
  mbed_stats_heap_get(&heap);
  printf("memory %u bytes, most %u, stack free %lu of %lu, small heap most %lu of %lu\n", used, mostUsed, stackLeft * 8,
         GAME_STACK, heap.max_size, heap.reserved_size);
  printf("audio %lu us per block (most %lu) of %d, %lu blocks, %lu late, now %lu\n", audioSum / blocks,
         audioMost, (int)(1000000LL * AUDIO_BLOCK / AUDIO_RATE), audioCount, audioLate, (uint32_t)time(NULL));
  printf("crashes %lu, the last one with code %08lx at %08lx\n", (uint32_t)TOTAL_CRASHES, (uint32_t)LAST_CRASH_CODE,
         (uint32_t)CRASH_ADDRESS);
  for (int player = 0; player < 2; player++)
    printf("stick %d: x %d/%d, y %d/%d, %s\n", player + 1, pinTest[player][0][0], pinTest[player][0][1],
           pinTest[player][1][0], pinTest[player][1][1], stickFound[player] ? "connected" : "not connected");
  printf("touch: %s, %lu reports, %lu errors", touchThread != NULL ? "found" : "NOT found", touchReports, touchErrors);
  for (int i = 0; i < FINGERS; i++)
    if (panelFinger[i].down) printf(", finger %d at %d %d", i + 1, panelFinger[i].x, panelFinger[i].y);
  printf("\n");
  sendSoundPins();
  printf("light: step %d of 31, the driver answered for %d us\n", lightStep, lightAnswer);  // 0 us if it didn't understand
  printf("backlight %d of 10, nobody played for %lu s\n", backlightLevel, millisSince(lastInput) / 1000);
  frameMost = turnMost = 0;
  audioSum = audioMost = audioCount = 0;
}

static void command(const char *line) {
  static const char *const names[] = { "fire", "change", "left_sidekick", "right_sidekick", "menu", "pause" };
  char what[16];
  int player, value, x, y;
  unsigned long number;
  if (strcmp(line, "dump") == 0) sendFrame();
  else if (strcmp(line, "stats") == 0) sendStats();
  else if (strcmp(line, "restart") == 0) platform_exit(0);
  else if (strcmp(line, "cut") == 0) NVIC_SystemReset();
  else if (strcmp(line, "crash") == 0 || strcmp(line, "hang") == 0) testFault = line[0];
  else if (sscanf(line, "hash %lu", &number) == 1) {
    platform_demo_seed = hashSeed = number;
    show_every_picture = number != 0;
    printf("ok\n");
  } else if (sscanf(line, "clock %lu", &number) == 1) {
    set_time(number);
    printf("ok\n");
  } else if (sscanf(line, "touch %d %d %d", &player, &x, &y) == 3 && player >= 1 && player <= FINGERS) {
    core_util_critical_section_enter();
    forcedTouch[player - 1] = { x >= 0, (int16_t)constrain(x, 0, LANDSCAPE_W - 1), (int16_t)constrain(y, 0, LANDSCAPE_H - 1) };
    core_util_critical_section_exit();
  } else if (sscanf(line, "light %d", &value) == 1 && value >= -1 && value <= 31) {
    lightTest = value;
    backlight(screen_brightness);
    printf("light: step %d of 31, the driver answered for %d us\n", lightStep, lightAnswer);
  } else if (sscanf(line, "panel %d", &value) == 1 && value >= 0 && value <= 1) {
    PANEL = value == 0 ? PANEL_SLOW : 0;
    platform_exit(0);
  } else if (sscanf(line, "profile %d", &value) == 1) {
    between_profile(value);
  } else if (sscanf(line, "between %d", &value) == 1 && value >= 0 && value <= 2) {
    between_limit = value;
    printf("ok\n");
  } else if (sscanf(line, "record %lu", &number) == 1 && recordFor == 0) {
    recordFor = number;
  } else if (strcmp(line, "nosave") == 0) {
    saves_on = false;
    printf("ok\n");
  } else if (sscanf(line, "set %d %15s %d", &player, what, &value) == 3 && (player == 1 || player == 2)) {
    Controls &c = forced[player - 1];
    if (strcmp(what, "x") == 0) c.x = value;
    if (strcmp(what, "y") == 0) c.y = value;
    if (strcmp(what, "up") == 0) c.up = value;
    if (strcmp(what, "right") == 0) c.right = value;
    if (strcmp(what, "down") == 0) c.down = value;
    if (strcmp(what, "left") == 0) c.left = value;
    for (int i = 0; i < PLATFORM_BUTTONS; i++)
      if (strcmp(what, names[i]) == 0) c.button[i] = value;
  } else if (line[0] != '\0') {
    printf("unknown command: %s\n", line);
  }
}

// ----------------------------------------------------------------

void platform_setup() {
  Serial.begin(115200);
  time(NULL);  // starts the clock and gives access to the backup registers
  HAL_PWR_EnableBkUpAccess();
  if (VALID != 0x54425831) {
    CRASH_COUNT = CRASH_CODE = CRASH_ADDRESS = TOTAL_CRASHES = LAST_CRASH_CODE = PANEL = 0;
    VALID = 0x54425831;
  }
  if (CRASH_CODE == 0 && RESET_REASON == RESET_REASON_WATCHDOG) CRASH_CODE = 0xDEAD;
  const uint32_t crash = CRASH_CODE;
  printf("TyrianBox, reset reason %lu, %lu crashes so far\n", (uint32_t)RESET_REASON, (uint32_t)TOTAL_CRASHES);
  if (crash != 0) {
    printf("it crashed: code %08lx at %08lx\n", crash, (uint32_t)CRASH_ADDRESS);
    TOTAL_CRASHES++;
    CRASH_COUNT++;
    LAST_CRASH_CODE = crash;
    CRASH_CODE = 0;
  }
  // The panel's 480 x 800 pixels are sent one per clock tick, with pauses after each line and each
  // picture: (480 + 24 + 30 + 106) x (800 + 4 + 50 + 20) = 640 x 874 ticks. At 38.9 MHz (38900 kHz)
  // that is 69.5 pictures per second. Arduino's own settings are 38 MHz and 320 instead of 106,
  // which makes 50.9. The panel's controller is set up for at least 640 ticks per line.
  panel_smooth = PANEL != PANEL_SLOW;
  if (panel_smooth) {
    envie_known_modes[EDID_MODE_480x800_60Hz].pixel_clock = 38900;
    envie_known_modes[EDID_MODE_480x800_60Hz].hfront_porch = 106;
  }
  // This also starts the SDRAM heap, but leaves out 3.5 MB that it reserves for larger displays
  if (Display.begin()) stop("error: the display failed to start");
  countRefreshes();
  malloc_addblock((void *)HEAP_START, 0x60500000 - HEAP_START);
  SDRAM.free(SDRAM.malloc(1024));  // merges the two blocks

  if (CRASH_COUNT > 3)
    stop("safe mode: it crashed several times in a row. Send r to try again.",
         "THE GAME CRASHED SEVERAL TIMES.\nIT WILL TRY AGAIN IN A MINUTE.");

  int error = flash->init();
  if (error) stop("error: the flash failed to start", "ERROR: THE FLASH FAILED TO START");
  error = dataFiles.mount(&dataPartition);
  if (error) stop("error: no game data, see README.md", "ERROR: NO GAME DATA.\n\nSEE README.MD");
  error = savesFiles.mount(&savesPartition);
  if (error) printf("error %d: games can't be saved\n", error);

  __HAL_RCC_D2SRAM1_CLK_ENABLE();
  __HAL_RCC_D2SRAM2_CLK_ENABLE();
  __HAL_RCC_D2SRAM3_CLK_ENABLE();
  setupControls();
  if (!setupTouch()) printf("error: no touch panel found\n");
  mbed::Watchdog::get_instance().start(WATCHDOG_MS);
  gameThread.start(playGame);
}

void platform_loop() {
  static char line[64];
  static size_t length = 0;
  if (!settled && millis() > 60000) {
    settled = true;
    CRASH_COUNT = 0;
  }
  if (lastSign != 0 && millisSince(lastSign) > HANG_MS) {
    CRASH_CODE = 0xDEAD;  // it was stuck
    CRASH_ADDRESS = 0;
    NVIC_SystemReset();
  }
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[length] = '\0';
      length = 0;
      command(line);
    } else if (length < sizeof(line) - 1) {
      line[length++] = c;
    }
  }
  if (recordReady) sendRecording();
  gameLog.send();
  delay(10);
}

#endif
