#pragma once
// SD y pantalla simuladas para las funciones de miniatura extraidas del firmware.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

#define HAS_MEDIA 1
#define HAS_BAK_VIEW_IN_FLASH 0
#define TERN_(o, a)
#define ISEOL(C) ((C) == '\n' || (C) == '\r')

static std::vector<uint8_t> sd;
static unsigned char public_buf[513];
static unsigned char bmp_public_buf[14 * 1024];

struct MediaFile { bool open(MediaFile *, const char *, int) { return true; } uint32_t fileSize() { return (uint32_t)sd.size(); } void close() {} };
#define O_READ 1
struct Card {
  size_t pos = 0; bool opened = false;
  void openFileRead(const char *) { pos = 0; opened = true; }
  bool isFileOpen() { return opened; }
  int read(void *dst, size_t n) { const size_t k = pos < sd.size() ? std::min(n, sd.size() - pos) : 0; memcpy(dst, sd.data() + pos, k); pos += k; return (int)k; }
  int get() { return pos < sd.size() ? sd[pos++] : -1; }
  void setIndex(uint32_t i) { pos = i; }
  uint32_t getIndex() { return (uint32_t)pos; }
  void closefile() { opened = false; }
  void abortFilePrintNow() { opened = false; }
  const char *diveToFile(bool, MediaFile *&, const char *n) { return n; }
  void startOrResumeFilePrinting() {}
} card;

static std::vector<uint16_t> screen(200 * 200);
static int win_y, win_origin;
struct Tft { void WriteSequence(uint16_t *p, int n) { const int row = win_y - win_origin; if (row >= 0 && row < 200 && n == 200) memcpy(&screen[row * 200], p, 400); } };
struct SpiTft { Tft tftio; void setWindow(int, int y, int, int) { win_y = y; } } SPI_TFT;

struct Color { uint16_t full; };
#define LV_COLOR_BACKGROUND Color{0x1234}
#define ARQ_COL_BG          Color{0x1234}
#define ARQ_CONFIRM_THUMB_X 10
#define ARQ_CONFIRM_THUMB_Y 60
#define ARQ_CONFIRM_THUMB_S 200

static uint32_t To_pre_view;
static bool gcode_preview_over, default_preview_flg, once_flag;
static int preview_src, preview_fill_line;
static uintptr_t gPicturePreviewStart;
static uint32_t size = 809;
static uint16_t row;
static int sel_id;
static char file_path[] = "/PIEZA.GCO";
struct { char *file_name[1] = { file_path }; } list_file;
struct { bool from_flash_pic; uint32_t curFilesize; } gCfgItems;
static void update_spi_flash() {}
static int feedrate_percentage;
struct { int flow_percentage[2]; float e_factor[2]; } planner;
struct { void watchdog_refresh() {} } hal;
