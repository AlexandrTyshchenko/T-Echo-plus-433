
#include "GxEPDDisplay.h"

#ifndef DISPLAY_ROTATION
  #define DISPLAY_ROTATION 3
#endif

#ifdef ESP32
  SPIClass SPI1 = SPIClass(FSPI);
#endif

#ifndef EPD_WASHING_MACHINE_CYCLES
  #define EPD_WASHING_MACHINE_CYCLES 0
#endif

#ifdef EINK_CYRILLIC
// Cyrillic (Ukrainian) text on the e-paper screen.
// The stock FreeSans fonts only have ASCII. The *Cyr fonts have the Cyrillic
// letters and a few symbols at glyph codes 0x80.. (made by cyrillic/make_cyr_font.py
// from the same FreeSans). print() decodes UTF-8 and switches between the two fonts.
#include "cyrillic/FreeSans9ptCyr.h"
#include "cyrillic/FreeSansBold12ptCyr.h"
#include "cyrillic/FreeSans18ptCyr.h"

#define CYR_GLYPH_ELLIPSIS  0xD3
#define CYR_GLYPH_UNKNOWN   0xD4   // box, drawn for a character with no glyph

// Unicode -> glyph code in the *Cyr fonts, 0 if there is none.
// Same order as CODEPOINTS in cyrillic/make_cyr_font.py
static uint8_t cyrGlyph(uint32_t cp) {
  if (cp >= 0x0410 && cp <= 0x044F) return 0x80 + (cp - 0x0410);   // А..я
  switch (cp) {
    case 0x0401: return 0xC0;   // Ё
    case 0x0451: return 0xC1;   // ё
    case 0x0404: return 0xC2;   // Є
    case 0x0454: return 0xC3;   // є
    case 0x0406: return 0xC4;   // І
    case 0x0456: return 0xC5;   // і
    case 0x0407: return 0xC6;   // Ї
    case 0x0457: return 0xC7;   // ї
    case 0x0490: return 0xC8;   // Ґ
    case 0x0491: return 0xC9;   // ґ
    case 0x040E: return 0xCA;   // Ў
    case 0x045E: return 0xCB;   // ў
    case 0x00AB: return 0xCC;   // «
    case 0x00BB: return 0xCD;   // »
    case 0x2014: return 0xCE;   // em dash
    case 0x2116: return 0xCF;   // №
    case 0x00B0: return 0xD0;   // °
    case 0x20B4: return 0xD1;   // ₴
    case 0x20AC: return 0xD2;   // €
    case 0x2026: return CYR_GLYPH_ELLIPSIS;
  }
  return 0;
}

// Reads one UTF-8 character at s and moves s past it.
// Returns 0 for a broken or cut-off sequence (the UI cuts strings by bytes).
static uint32_t nextCodepoint(const char*& s) {
  uint8_t c = (uint8_t)*s++;
  if (c < 0x80) return c;
  int n;
  uint32_t cp;
  if (c >= 0xC2 && c <= 0xDF) { n = 1; cp = c & 0x1F; }
  else if (c >= 0xE0 && c <= 0xEF) { n = 2; cp = c & 0x0F; }
  else if (c >= 0xF0 && c <= 0xF4) { n = 3; cp = c & 0x07; }
  else return 0;   // stray continuation byte or invalid lead byte
  for (int i = 0; i < n; i++) {
    uint8_t b = (uint8_t)*s;
    if ((b & 0xC0) != 0x80) return 0;   // cut off (also stops at the terminating zero)
    cp = (cp << 6) | (b & 0x3F);
    s++;
  }
  return cp;
}

// Picks the glyph for a character: returns its code, sets 'cyr' when it is in the *Cyr font.
// Returns 0 when nothing is drawn.
static uint8_t glyphFor(uint32_t cp, bool& cyr) {
  cyr = false;
  if (cp == '\n' || (cp >= 0x20 && cp <= 0x7E)) return (uint8_t)cp;
  if (cp < 0xA0) return 0;   // control characters
  uint8_t g = cyrGlyph(cp);
  if (g) { cyr = true; return g; }
  switch (cp) {
    case 0x00A0: return ' ';                                             // no-break space
    case 0x2018: case 0x2019: case 0x02BC: case 0x00B4: return '\'';     // apostrophes
    case 0x201C: case 0x201D: case 0x201E: return '"';                   // quotes
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2212: return '-';
  }
  // invisible characters: zero-width, joiners, variation selectors, combining marks, emoji skin tones
  if ((cp >= 0x200B && cp <= 0x200F) || cp == 0x2060 || cp == 0xFEFF) return 0;
  if ((cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x0300 && cp <= 0x036F)) return 0;
  if ((cp >= 0x1F3FB && cp <= 0x1F3FF) || (cp >= 0xE0000 && cp <= 0xE007F)) return 0;
  cyr = true;
  return CYR_GLYPH_UNKNOWN;
}

static bool hasNonAscii(const char* str) {
  for (; *str; str++) {
    if ((uint8_t)*str >= 0x80) return true;
  }
  return false;
}
#endif

// Color scheme
ColorVal UIColor::window_bkg = GxEPD_WHITE;
ColorVal UIColor::title_bkg = GxEPD_WHITE;
ColorVal UIColor::title_txt = GxEPD_BLACK;
ColorVal UIColor::primary_txt = GxEPD_BLACK;
ColorVal UIColor::secondary_txt = GxEPD_BLACK;
ColorVal UIColor::warning_txt = GxEPD_BLACK;
ColorVal UIColor::popup_bkg = GxEPD_WHITE;
ColorVal UIColor::popup_txt = GxEPD_BLACK;
ColorVal UIColor::corp_blue = GxEPD_BLACK;

bool GxEPDDisplay::begin() {
  display.epd2.selectSPI(SPI1, SPISettings(4000000, MSBFIRST, SPI_MODE0));
#ifdef ESP32
  SPI1.begin(PIN_DISPLAY_SCLK, PIN_DISPLAY_MISO, PIN_DISPLAY_MOSI, PIN_DISPLAY_CS);
#else
  SPI1.begin();
#endif
  display.init(115200, true, 2, false);
  display.setRotation(DISPLAY_ROTATION);
  setTextSize(1);  // Default to size 1

  display.setFullWindow();

  for (int i = 0; i < EPD_WASHING_MACHINE_CYCLES; i++) {
    display.fillScreen(GxEPD_BLACK);
    display.display(false);
    delay(2000);
    display.fillScreen(GxEPD_WHITE);
    display.display(false);
    delay(2000);
  }

  display.setPartialWindow(0, 0, display.width(), display.height());
  _partial_refresh_count = 0;

  #if DISP_BACKLIGHT
  digitalWrite(DISP_BACKLIGHT, LOW);
  pinMode(DISP_BACKLIGHT, OUTPUT);
  #endif
  _init = true;
  _isOn = true;
  return true;
}

void GxEPDDisplay::turnOn() {
  if (!_init) begin();
  if (!_isOn) {
    _isOn = true;
  }
}

void GxEPDDisplay::turnOn(int max_partial) {
  setMaxPartialRefresh(max_partial);
  turnOn();
}

// 24x24 sleep icon, MSB-first (matches GxEPDDisplay::drawXbm)
static const uint8_t sleep_icon_24x24[] = {
  0x00, 0x00, 0xff, 0x00, 0x00, 0xff, 0x00, 0xe0, 0x0e, 0x03, 0xc0, 0x18,
  0x0f, 0x80, 0x70, 0x1f, 0x80, 0xff, 0x3f, 0x80, 0xff, 0x3f, 0x00, 0x00,
  0x7f, 0x3f, 0x00, 0x7f, 0x3f, 0x00, 0xff, 0x0e, 0x00, 0xff, 0x1c, 0x7c,
  0xff, 0xbf, 0x7c, 0xff, 0xbf, 0x38, 0xff, 0xc0, 0x7c, 0xff, 0xe0, 0x7c,
  0xff, 0xf0, 0x00, 0x7f, 0xfc, 0x00, 0x7f, 0xff, 0xf8, 0x3f, 0xff, 0xf0,
  0x1f, 0xff, 0xf0, 0x0f, 0xff, 0xe0, 0x07, 0xff, 0x80, 0x01, 0xff, 0x00
};

void GxEPDDisplay::drawSleepIcon() {
  const int W = 24, H = 24;
  int x = (int)(display.width() / scale_x) - W;   // top-right, logical coordinates
  int y = 0;

  display.fillRect((x - 5) * scale_x - 1, y * scale_y, (W+5) * scale_x + 2, (H-2) * scale_y + 1, GxEPD_WHITE);
  _curr_color = GxEPD_BLACK;
  drawXbm(x, y, sleep_icon_24x24, W, H);
  if (_busy_hook) display.epd2.setBusyCallback(busyCallback, this);
  display.display(true);
  display.epd2.setBusyCallback(NULL);
}

void GxEPDDisplay::turnOff(bool blank) {
  if (blank) {
    blankScreen();
  } else {
    drawSleepIcon();
  }
  _isOn = false;
  last_display_crc_value=0;
  display.hibernate();
}

void GxEPDDisplay::blankScreen() {
  // do full refresh before powering off to clear screen
  // no full refresh needed at wakeup
  if (_busy_hook) display.epd2.setBusyCallback(busyCallback, this);
  display.clearScreen(0xFF); // Clears microcontroller side RAM
  display.writeScreenBuffer(0xFF); // Forces 0xFF (White) into the display controller's history registers
  display.epd2.setBusyCallback(NULL);
  _partial_refresh_count = 0;
  last_display_crc_value = 0;
}

void GxEPDDisplay::clear() {
  display.fillScreen(GxEPD_WHITE);
  display.setTextColor(GxEPD_BLACK);
  display_crc.reset();
}

void GxEPDDisplay::startFrame(ColorVal bkg) {
  display.fillScreen(bkg);
  display.setTextColor(_curr_color = UIColor::primary_txt);
  display_crc.reset();
  if (_force_full_refresh 
      || (_max_partial_refresh > 0 
          && _partial_refresh_count >= _max_partial_refresh)) {
    // forces a full wipe of the screen ...
    if (_busy_hook) display.epd2.setBusyCallback(busyCallback, this);
    display.clearScreen(0xFF); // Clears microcontroller side RAM
    display.writeScreenBuffer(0xFF); // Forces 0xFF (White) into the display controller's history registers
    display.epd2.setBusyCallback(NULL);
    // we'll need a partial refresh after that (whatever crc value is)
    last_display_crc_value = 0;
    _partial_refresh_count = 0;
    _force_full_refresh = false;
  } else {
    display.setPartialWindow(0, 0, display.width(), display.height());
  }
}

void GxEPDDisplay::setTextSize(int sz) {
  display_crc.update<int>(sz);
#ifdef EINK_CYRILLIC
  switch(sz) {
    case 2:  // Medium Bold
      _font_ascii = &FreeSansBold12pt7b;
      _font_cyr = &FreeSansBold12ptCyr;
      break;
    case 3:  // Large
      _font_ascii = &FreeSans18pt7b;
      _font_cyr = &FreeSans18ptCyr;
      break;
    default: // Small
      _font_ascii = &FreeSans9pt7b;
      _font_cyr = &FreeSans9ptCyr;
      break;
  }
  display.setFont(_font_ascii);
#else
  switch(sz) {
    case 1:  // Small
      display.setFont(&FreeSans9pt7b);
      break;
    case 2:  // Medium Bold
      display.setFont(&FreeSansBold12pt7b);
      break;
    case 3:  // Large
      display.setFont(&FreeSans18pt7b);
      break;
    default:
      display.setFont(&FreeSans9pt7b);
      break;
  }
#endif
}

void GxEPDDisplay::setColor(ColorVal c) {
  display_crc.update<ColorVal> (c);
  display.setTextColor(_curr_color = c);
}

void GxEPDDisplay::setCursor(int x, int y) {
  display_crc.update<int>(x);
  display_crc.update<int>(y);
  display.setCursor((x+offset_x)*scale_x, (y+offset_y)*scale_y);
}

void GxEPDDisplay::print(const char* str) {
  display_crc.update<char>(str, strlen(str));
#ifdef EINK_CYRILLIC
  if (hasNonAscii(str)) {
    printUTF8(str);
    return;
  }
#endif
  display.print(str);
}

#ifdef EINK_CYRILLIC
void GxEPDDisplay::printUTF8(const char* str) {
  bool cyr_selected = false;
  while (*str) {
    bool cyr;
    uint8_t g = glyphFor(nextCodepoint(str), cyr);
    if (g == 0) continue;
    if (cyr != cyr_selected) {
      display.setFont(cyr ? _font_cyr : _font_ascii);
      cyr_selected = cyr;
    }
    display.write(g);
  }
  if (cyr_selected) display.setFont(_font_ascii);
}

// text width in display pixels: the sum of the glyph advances
uint16_t GxEPDDisplay::widthUTF8(const char* str) {
  uint16_t w = 0;
  while (*str) {
    bool cyr;
    uint8_t g = glyphFor(nextCodepoint(str), cyr);
    if (g == 0 || g == '\n') continue;
    const GFXfont* f = cyr ? _font_cyr : _font_ascii;
    uint16_t first = pgm_read_word(&f->first);
    if (g < first || g > pgm_read_word(&f->last)) continue;
    const GFXglyph* glyph = (const GFXglyph*)pgm_read_ptr(&f->glyph) + (g - first);
    w += pgm_read_byte(&glyph->xAdvance);
  }
  return w;
}

void GxEPDDisplay::translateUTF8ToBlocks(char* dest, const char* src, size_t dest_size) {
  size_t j = 0;
  if (dest_size == 0) return;
  while (*src) {
    const char* start = src;
    uint32_t cp = nextCodepoint(src);
    size_t n = src - start;
    if (cp < 0x20 || cp == 0x7F) continue;   // control characters and broken sequences
    if (j + n > dest_size - 1) break;        // never leave half a character
    memcpy(&dest[j], start, n);
    j += n;
  }
  dest[j] = 0;
}
#endif

void GxEPDDisplay::fillRect(int x, int y, int w, int h) {
  display_crc.update<int>(x);
  display_crc.update<int>(y);
  display_crc.update<int>(w);
  display_crc.update<int>(h);
  display.fillRect(x*scale_x, y*scale_y, w*scale_x, h*scale_y, _curr_color);
}

void GxEPDDisplay::drawRect(int x, int y, int w, int h) {
  display_crc.update<int>(x);
  display_crc.update<int>(y);
  display_crc.update<int>(w);
  display_crc.update<int>(h);
  display.drawRect(x*scale_x, y*scale_y, w*scale_x, h*scale_y, _curr_color);
}

void GxEPDDisplay::drawXbm(int x, int y, const uint8_t* bits, int w, int h) {
  display_crc.update<int>(x);
  display_crc.update<int>(y);
  display_crc.update<int>(w);
  display_crc.update<int>(h);
  display_crc.update<uint8_t>(bits, w * h / 8);
  // Calculate the base position in display coordinates
  uint16_t startX = x * scale_x;
  uint16_t startY = y * scale_y;
  
  // Width in bytes for bitmap processing
  uint16_t widthInBytes = (w + 7) / 8;
  
  // Process the bitmap row by row
  for (uint16_t by = 0; by < h; by++) {
    // Calculate the target y-coordinates for this logical row
    int y1 = startY + (int)(by * scale_y);
    int y2 = startY + (int)((by + 1) * scale_y);
    int block_h = y2 - y1;
    
    // Scan across the row bit by bit
    for (uint16_t bx = 0; bx < w; bx++) {
      // Calculate the target x-coordinates for this logical column
      int x1 = startX + (int)(bx * scale_x);
      int x2 = startX + (int)((bx + 1) * scale_x);
      int block_w = x2 - x1;
      
      // Get the current bit
      uint16_t byteOffset = (by * widthInBytes) + (bx / 8);
      uint8_t bitMask = 0x80 >> (bx & 7);
      bool bitSet = pgm_read_byte(bits + byteOffset) & bitMask;
      
      // If the bit is set, draw a block of pixels
      if (bitSet) {
        // Draw the block as a filled rectangle
        display.fillRect(x1, y1, block_w, block_h, _curr_color);
      }
    }
  }
}

uint16_t GxEPDDisplay::getTextWidth(const char* str) {
#ifdef EINK_CYRILLIC
  if (hasNonAscii(str)) {
    return ceil((widthUTF8(str) + 1) / scale_x);
  }
#endif
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  return ceil((w + 1) / scale_x);
}

void GxEPDDisplay::endFrame() {
  if (_isOn == false) return;
  uint32_t crc = display_crc.finalize();
  if (crc != last_display_crc_value) {
    // keep the rest of the firmware running while the panel refreshes (~0.5s partial)
    if (_busy_hook) display.epd2.setBusyCallback(busyCallback, this);
    display.display(true);
    display.epd2.setBusyCallback(NULL);
    _partial_refresh_count++;
  }
  last_display_crc_value = crc;
}
