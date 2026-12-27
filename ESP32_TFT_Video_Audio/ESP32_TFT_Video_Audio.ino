/*
  ESP32 + 2.8 inch SPI TFT (320x240): play videos, a live camera
  or a laptop screen, with sound. Sound uses a MAX98357A amplifier.

  No extra libraries are needed. Only "esp32 by Espressif Systems" must be
  installed in the Arduino IDE.

  1. Upload this sketch.
  2. Connect the phone or laptop to the Wi-Fi "ESP32-TFT", password 12345678.
  3. Open http://192.168.4.1 in the browser and choose a source.
*/

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <Preferences.h>
#include "font.h"
#include "webpage.h"
#include "audio.h"

// ===================== SETTINGS =====================
// Display driver: 1 = ILI9341 (most 2.8 inch boards), 0 = ST7789
#define DISPLAY_IS_ILI9341 1

// Wiring (ESP32 GPIO numbers)
const int PIN_SCK  = 18;
const int PIN_MISO = 19;
const int PIN_MOSI = 23;
const int PIN_CS   = 15;
const int PIN_DC   = 2;
const int PIN_RST  = 4;

// MAX98357A sound amplifier
const int PIN_BCLK = 26;
const int PIN_LRC  = 25;
const int PIN_DIN  = 22;

// Lower this to 10000000 if the picture is noisy
const uint32_t SPI_SPEED = 27000000;

const char* WIFI_NAME     = "ESP32-TFT";
const char* WIFI_PASSWORD = "12345678";   // at least 8 characters
// ====================================================

const int W = 320;
const int H = 240;
// A smooth picture is 160x120. A sharp picture arrives as 4 strips of 320x60,
// so that sound can be sent between the strips. Both have the same size.
const uint32_t PICTURE_BYTES = 160UL * 120UL * 2UL;
const uint32_t MAX_SOUND_BYTES = 40000;
const uint32_t READ_TIMEOUT_MS = 4000;
const int MAX_CLIENTS = 4;

const uint16_t BLACK = 0x0000, WHITE = 0xFFFF, RED = 0xF800;
const uint16_t GREEN = 0x07E0, BLUE = 0x001F, YELLOW = 0xFFE0;

// Four landscape directions (two of them mirrored, for unusual panels)
const uint8_t DIRECTIONS[4] = {0x20, 0xE0, 0x60, 0xA0};

WiFiServer server(80);
WiFiClient clients[MAX_CLIENTS];
Preferences prefs;

uint8_t direction = 0;
bool swapRedBlue = false;
bool invertColours = false;
uint32_t framesShown = 0;

static uint8_t inBuf[640];
static uint8_t outBuf[640];

// --------------------- display ---------------------

void sendCommand(uint8_t c, const uint8_t* data, size_t n) {
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  SPI.write(c);
  digitalWrite(PIN_DC, HIGH);
  if (n) SPI.writeBytes(data, n);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
}

void sendCommand(uint8_t c) {
  sendCommand(c, nullptr, 0);
}

void applyPictureSettings() {
  uint8_t m = DIRECTIONS[direction & 3];
  bool bgr = DISPLAY_IS_ILI9341 ? !swapRedBlue : swapRedBlue;
  if (bgr) m |= 0x08;
  sendCommand(0x36, &m, 1);
  bool inv = DISPLAY_IS_ILI9341 ? invertColours : !invertColours;
  sendCommand(inv ? 0x21 : 0x20);
}

void displayBegin() {
  pinMode(PIN_CS, OUTPUT);
  pinMode(PIN_DC, OUTPUT);
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);

  digitalWrite(PIN_RST, HIGH); delay(20);
  digitalWrite(PIN_RST, LOW);  delay(20);
  digitalWrite(PIN_RST, HIGH); delay(150);
  sendCommand(0x01);           delay(150);   // software reset

#if DISPLAY_IS_ILI9341
  const uint8_t pwr1[] = {0x23};             sendCommand(0xC0, pwr1, 1);
  const uint8_t pwr2[] = {0x10};             sendCommand(0xC1, pwr2, 1);
  const uint8_t vcom1[] = {0x3E, 0x28};      sendCommand(0xC5, vcom1, 2);
  const uint8_t vcom2[] = {0x86};            sendCommand(0xC7, vcom2, 1);
  const uint8_t rate[] = {0x00, 0x18};       sendCommand(0xB1, rate, 2);
#endif

  const uint8_t colour16[] = {0x55};         sendCommand(0x3A, colour16, 1);
  sendCommand(0x11);           delay(150);   // wake up
  applyPictureSettings();
  sendCommand(0x29);           delay(50);    // display on
}

// Start writing pixels into a rectangle. Call endPixels() when finished.
void startPixels(int x, int y, int w, int h) {
  int x2 = x + w - 1, y2 = y + h - 1;
  uint8_t cx[] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x2 >> 8), (uint8_t)x2};
  uint8_t cy[] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y2 >> 8), (uint8_t)y2};
  sendCommand(0x2A, cx, 4);
  sendCommand(0x2B, cy, 4);
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  SPI.write(0x2C);
  digitalWrite(PIN_DC, HIGH);
}

void endPixels() {
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
}

void fillRect(int x, int y, int w, int h, uint16_t colour) {
  for (int i = 0; i < w; i++) {
    outBuf[i * 2] = colour >> 8;
    outBuf[i * 2 + 1] = colour & 0xFF;
  }
  startPixels(x, y, w, h);
  for (int r = 0; r < h; r++) SPI.writeBytes(outBuf, w * 2);
  endPixels();
}

void drawText(int x, int y, const char* text, uint16_t colour, int size) {
  for (; *text; text++, x += 6 * size) {
    const uint8_t* g = glyph(*text);
    for (int col = 0; col < 5; col++)
      for (int row = 0; row < 7; row++)
        if (g[col] & (1 << row))
          fillRect(x + col * size, y + row * size, size, size, colour);
  }
}

void showColourBars() {
  const uint16_t c[] = {RED, GREEN, BLUE, WHITE};
  const char* names[] = {"RED", "GREEN", "BLUE", "WHITE"};
  for (int i = 0; i < 4; i++) {
    fillRect(i * 80, 0, 80, H, c[i]);
    drawText(i * 80 + 8, 110, names[i], i == 3 || i == 1 ? BLACK : WHITE, 2);
  }
}

void showInstructions() {
  fillRect(0, 0, W, H, BLACK);
  drawText(10, 10,  "1. CONNECT TO WI-FI", YELLOW, 2);
  drawText(10, 38,  WIFI_NAME, WHITE, 3);
  drawText(10, 72,  "PASSWORD", YELLOW, 2);
  drawText(10, 96,  WIFI_PASSWORD, WHITE, 3);
  drawText(10, 138, "2. OPEN IN BROWSER", YELLOW, 2);
  drawText(10, 166, WiFi.softAPIP().toString().c_str(), GREEN, 3);
  drawText(10, 210, "3. CHOOSE A SOURCE", YELLOW, 2);
}

// --------------------- web server ---------------------

bool readFully(WiFiClient& c, uint8_t* dst, size_t need) {
  size_t got = 0;
  uint32_t last = millis();
  while (got < need) {
    if (c.available() > 0) {
      int n = c.read(dst + got, need - got);
      if (n > 0) {
        got += n;
        last = millis();
      }
    } else {
      if (!c.connected() || millis() - last > READ_TIMEOUT_MS) return false;
      delay(1);
    }
  }
  return true;
}

// Reads one header line without the line ending
bool readLine(WiFiClient& c, char* line, size_t size) {
  size_t n = 0;
  uint8_t ch;
  while (true) {
    if (!readFully(c, &ch, 1)) return false;
    if (ch == '\n') break;
    if (ch != '\r' && n < size - 1) line[n++] = ch;
  }
  line[n] = 0;
  return true;
}

void reply(WiFiClient& c, const char* status, const char* type, const char* body) {
  size_t len = strlen(body);
  char head[256];
  int n = snprintf(head, sizeof(head),
                   "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
                   "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n",
                   status, type, (unsigned)len);
  // Short answers go out in one piece, which is much faster
  if (n + len < sizeof(head)) {
    memcpy(head + n, body, len);
    c.write((const uint8_t*)head, n + len);
    return;
  }
  c.write((const uint8_t*)head, n);
  if (len) c.write((const uint8_t*)body, len);
}

bool receiveSound(WiFiClient& c, uint32_t length) {
  while (length) {
    size_t n = length < sizeof(inBuf) ? length : sizeof(inBuf);
    if (!readFully(c, inBuf, n)) return false;
    soundAdd(inBuf, n);
    length -= n;
  }
  return true;
}

// Draws the picture while it arrives, so no large memory buffer is needed.
// part 0 = whole smooth picture, 1 to 4 = strip of a sharp picture
bool receivePicture(WiFiClient& c, int part) {
  bool ok = true;
  if (part > 0) {
    startPixels(0, (part - 1) * 60, W, 60);
    for (int y = 0; y < 60 && ok; y++) {
      ok = readFully(c, inBuf, 640);
      if (ok) SPI.writeBytes(inBuf, 640);
    }
  } else {
    startPixels(0, 0, W, H);
    for (int y = 0; y < H / 2 && ok; y++) {
      ok = readFully(c, inBuf, 320);
      if (!ok) break;
      for (int x = 0; x < 160; x++) {
        outBuf[x * 4]     = outBuf[x * 4 + 2] = inBuf[x * 2];
        outBuf[x * 4 + 1] = outBuf[x * 4 + 3] = inBuf[x * 2 + 1];
      }
      SPI.writeBytes(outBuf, 640);
      SPI.writeBytes(outBuf, 640);
    }
  }
  endPixels();
  if (ok && ++framesShown == 1) Serial.println("First picture received");
  return ok;
}

void saveSettings() {
  prefs.putUChar("dir", direction);
  prefs.putBool("swap", swapRedBlue);
  prefs.putBool("inv", invertColours);
  applyPictureSettings();
  showColourBars();
}

void handleRequest(WiFiClient& c) {
  char line[256], method[8] = "", path[64] = "";
  if (!readLine(c, line, sizeof(line))) { c.stop(); return; }
  sscanf(line, "%7s %63s", method, path);

  uint32_t length = 0;
  while (true) {
    if (!readLine(c, line, sizeof(line))) { c.stop(); return; }
    if (!line[0]) break;
    if (!strncasecmp(line, "Content-Length:", 15)) length = strtoul(line + 15, nullptr, 10);
  }

  // Body of /av/<sound bytes>/<part>: first the sound, then the picture
  unsigned soundBytes = 0;
  int part = 0;
  if (!strcmp(method, "POST") && sscanf(path, "/av/%u/%d", &soundBytes, &part) == 2) {
    bool sizeOk = soundBytes <= MAX_SOUND_BYTES && soundBytes % 2 == 0 && part >= 0 && part <= 4 &&
                  (length == soundBytes || length == soundBytes + PICTURE_BYTES);
    if (!sizeOk) {
      reply(c, "400 Bad Request", "text/plain", "wrong size");
      c.stop();
      return;
    }
    if (receiveSound(c, soundBytes) && (length == soundBytes || receivePicture(c, part)))
      reply(c, "200 OK", "text/plain", "ok");
    else
      c.stop();
    return;
  }

  if (length) { c.stop(); return; }

  if (!strcmp(path, "/")) {
    Serial.println("Web page opened");
    reply(c, "200 OK", "text/html; charset=utf-8", WEB_PAGE);
  } else if (!strcmp(path, "/turn")) {
    direction = (direction + 1) & 3;
    saveSettings();
    reply(c, "200 OK", "text/plain", "ok");
  } else if (!strcmp(path, "/swap")) {
    swapRedBlue = !swapRedBlue;
    saveSettings();
    reply(c, "200 OK", "text/plain", "ok");
  } else if (!strcmp(path, "/invert")) {
    invertColours = !invertColours;
    saveSettings();
    reply(c, "200 OK", "text/plain", "ok");
  } else if (!strcmp(path, "/beep")) {
    soundTest();
    reply(c, "200 OK", "text/plain", "ok");
  } else if (!strcmp(path, "/bars")) {
    showColourBars();
    reply(c, "200 OK", "text/plain", "ok");
  } else {
    reply(c, "404 Not Found", "text/plain", "not found");
  }
}

// --------------------- main program ---------------------

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("ESP32 TFT video player starting");

  prefs.begin("tftvideo", false);
  direction = prefs.getUChar("dir", 0);
  swapRedBlue = prefs.getBool("swap", false);
  invertColours = prefs.getBool("inv", false);

  displayBegin();
  showColourBars();
  Serial.println("Display started: you should see 4 colour bars");

  if (soundBegin(PIN_BCLK, PIN_LRC, PIN_DIN)) {
    Serial.println("Sound started: you should hear 2 tones");
    soundTest();
  } else {
    Serial.println("ERROR: sound did not start");
  }
  delay(2000);

  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(WIFI_NAME, WIFI_PASSWORD);
  WiFi.setSleep(false);
  delay(200);
  server.begin();
  server.setNoDelay(true);
  showInstructions();

  Serial.println(ok ? "Wi-Fi started" : "ERROR: Wi-Fi did not start");
  Serial.print("Wi-Fi name: ");  Serial.println(WIFI_NAME);
  Serial.print("Password:   ");  Serial.println(WIFI_PASSWORD);
  Serial.print("Open:       http://"); Serial.println(WiFi.softAPIP());
}

void loop() {
  // Browsers open several connections, so keep a few at the same time
  WiFiClient fresh = server.accept();
  if (fresh) {
    static int oldest = 0;
    int slot = -1;
    for (int i = 0; i < MAX_CLIENTS; i++)
      if (!clients[i].connected()) { slot = i; break; }
    if (slot < 0) {
      slot = oldest;
      oldest = (oldest + 1) % MAX_CLIENTS;
      clients[slot].stop();
    }
    clients[slot] = fresh;
    clients[slot].setNoDelay(true);
  }

  bool busy = false;
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (clients[i].available() > 0) {
      handleRequest(clients[i]);
      busy = true;
    }
  }
  if (!busy) delay(1);
}
