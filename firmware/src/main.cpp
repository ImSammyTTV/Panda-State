/**
 * Panda State: open firmware for BIQU's ESP32-C3 light boards. Written for the
 * Panda Status P2, the light bar for Bambu Lab P2S and X2D printers, and built
 * also for the original Panda Status, the Panda Lux RGB and the Panda RGB
 * Controller (see BOARD_ below).
 *
 * Copyright (C) 2026 ImSammy (imsammy.com). Free software under the GNU General Public
 * License version 3 (SPDX-License-Identifier: GPL-3.0-only); see LICENSE.
 *
 * The stock firmware talks to the printer itself and can show three things:
 * idle, printing, error. It has no idea the plate is still hot after a print,
 * and it draws a finished print in its own green whatever colours it is given
 * (measured on a P2 running stock V1.0.0).
 *
 * This firmware can be told what to show by something that knows more than
 * the bar does (a home-automation system, say, through POST /api/state),
 * and it can also be paired with the printer and work entirely by itself.
 * A controller that is speaking wins; when nothing is, the bar's own printer
 * link decides; with neither it says so.
 *
 * Hardware facts were read from the stock firmware and measured on a working bar.
 *
 * Getting home again is the first design constraint, ahead of any feature:
 *  - The image is installed over the air into the slot that is not running,
 *    so stock stays intact in the other one.
 *  - A build that has never proved it can get on Wi-Fi is "on trial". If it
 *    is not on Wi-Fi within two minutes it hands the bar back to the other
 *    slot by itself. Only a build that has been reachable is kept.
 *  - Stock's own settings (namespace app_nvs) are read, never written.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <mdns.h>
#include <Preferences.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <Adafruit_NeoPixel.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <nvs.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <HTTPClient.h>
#include <memory>
#include <mbedtls/sha256.h>
#include <mbedtls/base64.h>
#include <StreamString.h>
#include <esp_timer.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <PubSubClient.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>
#include <esp_private/panic_internal.h>
#if CONFIG_IDF_TARGET_ARCH_RISCV
#include <riscv/rvruntime-frames.h>
#else
#include <freertos/xtensa_context.h>
#endif
/* The page (page.h) and API_DOC, gzip-compressed before each build by ../web_gz.py; see sendGz. */
#include "web_gz.h"
#if CONFIG_IDF_TARGET_ESP32C3 && __has_include(<esp32c3/rom/miniz.h>)
#include <esp32c3/rom/miniz.h>
#elif CONFIG_IDF_TARGET_ESP32 && __has_include(<esp32/rom/miniz.h>)
#include <esp32/rom/miniz.h>
#elif __has_include(<rom/miniz.h>)
#include <rom/miniz.h>
#else
#include <miniz.h>
#endif
#include "roots_bundle.h"
#ifdef SIM_NET
#include "simnet.h"   // tools/sim: a network for the emulated ESP32, in test builds only
#endif

/* What the firmware calls itself on its page and in /api/status. Plain and generic, so it says what it is on anyone's network. */
#define FW_NAME "panda"
#define FW_VERSION "1.7.29"
/* Where new releases and the add-on store live. A release must carry a
   panda-state-<version>.bin, the image for every board, and a SHA256SUMS.txt that lists it. */
#define UPDATE_REPO "ImSammyTTV/Panda-State"
#ifndef UPDATE_API   // other places only in test builds
#define UPDATE_API "https://api.github.com/repos/" UPDATE_REPO "/releases/latest"
#define UPDATE_RAW "https://raw.githubusercontent.com/" UPDATE_REPO "/"
#endif

/* The chip an image is for (1.7). The source is one, but the chips have different processors, so each takes an image of its
   own: the ESP32-C3's is the one for every board BIQU makes and for an owner's own C3 board, the classic ESP32's is for
   ready-made strip controllers and an owner's own board. The C3's keeps the tag and the file name it has always had, because
   every bar in use looks for them; another chip's file must not begin the same way, or those bars would fetch it. Nor is that
   file on the release page, where people look for a bar's: it is kept beside the install page, which knows which chip it has. */
#if CONFIG_IDF_TARGET_ESP32C3
#define CHIP_NAME "ESP32-C3"
#define IMAGE_FOR "all"
#define RELEASE_FILE "panda-state-"
#define FILE_IS "the file from the release whose name begins with " RELEASE_FILE
static const uint16_t CHIP_ID = 5;   // in every image's header, as the chip's own start-up code checks it
#elif CONFIG_IDF_TARGET_ESP32
#define CHIP_NAME "ESP32"
#define IMAGE_FOR "esp32"
#define RELEASE_FILE "panda-esp32-"
#define FILE_IS "Check for updates, or the install page: imsammyttv.github.io/Panda-State"
static const uint16_t CHIP_ID = 0;
#else
#error "Panda State has no pins, tag or file name for this chip yet"
#endif
static const char *chipNamed(uint16_t id) {
  return id == 0 ? "ESP32" : id == 2 ? "ESP32-S2" : id == 5 ? "ESP32-C3" : id == 9 ? "ESP32-S3" : id == 13 ? "ESP32-C6" : "another chip";
}
/* Every task of the firmware's own runs on the core loop() is on. The classic ESP32 has two, and what the tasks share with the
   loop (flags, numbers, a few texts) was written for tasks that take turns on one. Wi-Fi keeps the other to itself. */
static bool startTask(TaskFunction_t task, const char *name, uint32_t stack, TaskHandle_t *handle) {
  return xTaskCreatePinnedToCore(task, name, stack, nullptr, 1, handle, ARDUINO_RUNNING_CORE) == pdPASS;
}

/* One image for BIQU's boards, all ESP32-C3. Which of them
   it is running on is settled at start-up (boardBegin, further down) from
   something on the bar that says so, never from a guess: the wrong pins on
   the wrong board matter (on the RGB Controller, the P2's microphone clock
   pins are its PWM outputs). Until the board is known no LED or microphone
   pin is touched, and the page asks the owner which it is. Pins for the
   original Panda Status and the RGB Controller were read out of BTT's own
   V1.0.3 and V1.0.2 images (the RMT channel table and the LEDC channel
   set-up), not guessed; the PopStatus's and the Panda Aura's out of their v1.0.0 images the same way.
   The numbers are kept in the settings store: a new board goes on the end. */
enum { BD_NONE, BD_P2, BD_STATUS, BD_LUX, BD_RGB, BD_POP, BD_AURA, BD_AURA_MINI, BD_CREATOR, BD_OWN, BD_COUNT };
struct BoardInfo {
  const char *id;      // in the API and the settings store, and in the tag of the per-board images of earlier versions
  const char *name;
  const char *stock;   // what BTT's own firmware for the board calls itself in its image description; ending in '*', what that name starts with
  /* The .local name the board's stock firmware answers to, read out of BTT's
     own images (the string beside their _http._tcp record), so an owner who
     bookmarked it, or was told it by BTT, still lands on the bar. "pandastatus"
     is answered too: every Panda State before 0.7.6 used it. */
  const char *host;
  const char *apSsid;  // the setup network. The P2 keeps the name it has always had, so its owners find it where the README says
};
static const BoardInfo BOARDS[BD_COUNT] = {
  {"", "Board not yet known", "", "PandaState", "PandaState-Setup"},
  {"p2", "Panda Status P2", "panda_status_p2", "PandaStatusP2", "PandaP2-Setup"},
  {"status", "Panda Status", "panda_status", "PandaStatusV1", "PandaState-Setup"},
  /* The Panda Lux RGB (PX and PX2): BTT's own image drives a strip on GPIO 5 exactly as the original Panda Status does, so it is that board with its own kind of strip and its own name. */
  {"lux", "Panda Lux RGB", "panda_lux_rgb", "PandaLuxRGB", "PandaState-Setup"},
  {"rgb", "Panda RGB Controller", "panda_rgb_controller", "PandaRGBController", "PandaState-Setup"},
  /* The PopStatus, for the Snapmaker U1: built from the same code as the P2's stock firmware, and the same hardware
     (LEDs on GPIO 5, the ES8311 microphone on the same I2C and I2S pins, the button on GPIO 9) with 27 LEDs. Its stock
     image calls itself "u1_status_" and the date it was built, so only the start is compared. */
  {"popstatus", "PopStatus", "u1_status_*", "PopStatus", "PandaState-Setup"},
  /* The Panda Aura, a light along the gantry of a Bambu Lab A1 or A1 mini, one image for each: its own code, not the
     P2's. LEDs on GPIO 0 (60 on the A1's, 42 on the A1 mini's) and 9 more on GPIO 1, both sent green, red, blue. Its
     speaker is left alone: Panda State plays no sound, and with nothing sent to it the amplifier has nothing to play. */
  {"aura", "Panda Aura A1", "panda_aura_a1", "PandaAuraA1", "PandaState-Setup"},
  {"auramini", "Panda Aura A1 mini", "panda_aura_a1mini", "PandaAuraA1mini", "PandaState-Setup"},
  /* The Creator Status, for Creality printers: built from the same code as the PopStatus's stock firmware, and the P2's
     hardware (LEDs on GPIO 5, the ES8311 microphone on the same I2C and I2S pins, the button on GPIO 9). It comes in three
     lengths, 24 LEDs for the K2, 29 for the K2 Pro and 34 for the K2 Plus, from one stock image, so its length is set on the page.
     It follows the printer through Moonraker and keeps it in the PopStatus's 92-byte record. Its stock image calls
     itself "creator_status_" and the date it was built. */
  {"creator", "Creator Status", "creator_status_*", "CreatorStatus", "PandaState-Setup"},
  /* The owner's own board with a strip of addressable LEDs on it (1.6): only ever chosen, never guessed. Which pin the
     strip is on, and whether its LEDs have a white channel, is kept with the board (ownPin); its length is a setting. */
  {"custom", "My own board", "", "PandaState", "PandaState-Setup"},
};
static uint8_t myBoard = BD_NONE;
/* What said so (boardBegin). Kept beside the board, and given to the page by name. */
enum { HOW_NONE, HOW_STOCK, HOW_PANDA, HOW_OWNER, HOW_COUNT };
static const char *const HOW_NAMES[HOW_COUNT] = {"", "stock", "panda", "owner"};
static uint8_t myBoardHow = HOW_NONE;
static const char *boardHow = "";   // HOW_NAMES[myBoardHow]
static bool boardSaved = false;     // it is in the settings store, so the next start does not depend on what is in the other slot
/* Whether a board can be this one at all: every one of BIQU's has an ESP32-C3. */
static inline bool boardHere(int is) { return CHIP_ID == 5 || is == BD_OWN; }
static inline const char *boardId() { return BOARDS[myBoard].id; }
static inline const char *boardName() { return BOARDS[myBoard].name; }
static inline const char *boardHost() { return BOARDS[myBoard].host; }
static inline bool isRgb() { return myBoard == BD_RGB; }
static inline bool isLux() { return myBoard == BD_LUX; }
static inline bool isPop() { return myBoard == BD_POP; }
static inline bool isCreator() { return myBoard == BD_CREATOR; }
static inline bool isAura() { return myBoard == BD_AURA || myBoard == BD_AURA_MINI; }
static inline bool isOwn() { return myBoard == BD_OWN; }
/* The boards with the ES8311 microphone, and with it Music mode and the button's presses. The original Panda Status has it
   too, on the P2's pins, by its stock firmware (V1.0.0). It went without until 1.7.18, so there the chip is asked for first,
   and a bar where none answers works as it did before. */
static bool micChip = false;   // on the original Panda Status: the chip answered at start-up (codecAnswers)
static inline bool hasMic() { return myBoard == BD_P2 || myBoard == BD_POP || myBoard == BD_CREATOR || (myBoard == BD_STATUS && micChip); }
/* The boards whose strip length varies: whatever is plugged in, or the Creator Status's three lengths. */
static inline bool stripSettable() { return myBoard == BD_STATUS || myBoard == BD_LUX || myBoard == BD_CREATOR || myBoard == BD_OWN; }
static const char *BUILD_ID = FW_VERSION " " __DATE__ " " __TIME__;
/* What an image is, where an upload can read it before anything is written: the section right after the app description, a few hundred bytes into every image. The description itself names only the library the firmware was built with, so without a tag a Lux image installed on a P2 without a word (0.7.13). The image for every ESP32-C3 board says "all", another chip's names the chip. The per-board images of earlier versions carry the older tag, with the one board each was built for; those versions do not know this tag, and take this image as they take any file without one. */
static const size_t BOARD_TAG_PREFIX = 18;   // the length of either
static const char OLD_BOARD_TAG[] = "PANDA-STATE-BOARD:";
extern "C" const char PANDA_BOARD_TAG[] __attribute__((section(".rodata_custom_desc"), used, aligned(4))) =
  "PANDA-STATE-IMAGE:" IMAGE_FOR ";" FW_VERSION " " __DATE__ " " __TIME__;

/* The last 64 KB block of each app slot holds the add-on library (0.7.23), and an update erases whole 64 KB blocks as it
   goes, so an image may fill the slot up to that block. The slots are the stock firmware's: 1.94 MB on the P2 (the
   largest image 1.87 MB), 1.63 MB on the Panda Aura (the largest 1.56 MB, read from its stock page's own limit). */
static const uint32_t LIB_BLOCK = 0x10000;
static uint32_t imageLimit() {
  const esp_partition_t *spare = esp_ota_get_next_update_partition(nullptr);
  return spare && spare->size > LIB_BLOCK ? spare->size - LIB_BLOCK : 0;
}

/* The name every bar answers to on the network unless its owner gives it another: pandastate.local, on every board. The board's stock name (PandaStatusP2 and the rest) and "pandastatus" keep answering beside it (keepOtherNames), so a bookmark from stock or from an earlier version still lands on the bar. */
static const char *const DEFAULT_HOST = "pandastate";
static char hostName[33] = "pandastate";
/* The owner's own name for the bar (1.3), any text: "X2D - Office". Shown on the page, to other bars and to Home Assistant.
   Empty: the bar goes by hostName, as before. Up to 32 characters, so up to 128 bytes of UTF-8. */
static const size_t BAR_NAME_MAX = 129;
static char barName[BAR_NAME_MAX] = "";
/* Another bar already answering to this one's .local name, as the last look found it: its name, and a free address to offer instead. Empty when there is none. */
static char clashWith[BAR_NAME_MAX] = "", clashFree[33] = "";
static inline const char *shownName() { return barName[0] ? barName : hostName; }  // what the bar answers to on the network, without ".local": DEFAULT_HOST, or the owner's own
/* Whether a name ends in ".local", in any case: mDNS names are not case-sensitive, and "printer.LOCAL" was sent to ordinary DNS, which cannot answer it. */
static bool endsWithLocal(const String &name) {
  return name.length() > 6 && name.substring(name.length() - 6).equalsIgnoreCase(".local");
}

static bool hostNameValid(const char *name) {
  const size_t len = strlen(name);
  if (len < 1 || len > 32 || name[0] == '-' || name[len - 1] == '-') return false;
  for (const char *c = name; *c; c++) if (!isalnum((unsigned char)*c) && *c != '-') return false;
  return true;
}
static void handleHostName();
static void handleBarName();
/* One thing this bar tells the others about itself. The mDNS library takes a few changes at a time and drops the rest
   without a word, and a new name makes many: so it is offered again until it is taken. */
static void announce(const char *key, const char *value) {
  for (int i = 0; i < 50 && mdns_service_txt_item_set("_panda-state", "_tcp", key, value) == ESP_ERR_NO_MEM; i++) delay(10);
}

/* Measured, not assumed. GPIO 5 is the strip on both the P2 and the original Panda Status. */
static const uint8_t LED_PIN = 5;
/* The owner's own board: the pin its strip is on, and what kind of strip it is (1.7). The kinds all take the same signal; they
   differ in the order their colours come in, and in whether each has a white channel too (four bytes a LED, as the Lux's) and
   which end of the four it is on. A strip's voltage is no matter to the firmware, only to who wires it, so the page says that.
   The numbers are kept in the settings store: a new kind goes on the end. */
enum { LS_WS2812, LS_WS2815, LS_WS2811, LS_COB, LS_SK6812W, LS_WS2814, LS_WS2814L, LS_COUNT };
enum { WHITE_NONE, WHITE_LAST, WHITE_FIRST };
struct StripKind {
  const char *id;      // in the API and on the page
  const char *name;    // in the log
  const char *order;   // the colour order it starts with
  uint8_t white;
};
/* From the makers' datasheets, and for the ones whose LEDs are wired to a chip of their own (WS2811 and on), from what is sold:
   there the maker of the strip decides which colour goes on which output, so the order is only where to start. Most WS2814 take
   white first; an early one, and the Lux's, last. */
static const StripKind STRIPS[LS_COUNT] = {
  {"ws2812", "WS2812, WS2813 or SK6812", "GRB", WHITE_NONE},
  {"ws2815", "WS2815", "GRB", WHITE_NONE},
  {"ws2811", "WS2811", "BRG", WHITE_NONE},
  {"cob", "COB or FCOB", "BRG", WHITE_NONE},
  {"sk6812w", "SK6812 RGBW", "GRB", WHITE_LAST},
  {"ws2814", "WS2814 RGBW", "RGB", WHITE_FIRST},
  {"ws2814l", "WS2814 RGBW, white last", "RGB", WHITE_LAST},
};
static const uint8_t NO_PIN = 255;
static uint8_t ownPin = LED_PIN, ownKind = LS_WS2812;
/* A pin to switch on for as long as the firmware runs, or NO_PIN: some ready-made controllers feed the strip through a relay,
   and until its pin is on the strip has no power. */
static uint8_t ownPower = NO_PIN;
static inline bool ownWhite() { return STRIPS[ownKind].white != WHITE_NONE; }
static int stripFind(const char *id) {
  for (int i = 0; i < LS_COUNT; i++) if (!strcmp(id, STRIPS[i].id)) return i;
  return -1;
}
/* White first, red, green, blue: the library names every order but ones like this. */
static const neoPixelType NEO_W_RGB = (0 << 6) | (1 << 4) | (2 << 2) | 3;
/* The pins a strip may be put on. The page has the same list (PINS). */
#if CONFIG_IDF_TARGET_ESP32
/* Not 6 to 11 (the flash the firmware runs from), 34 to 39 (they can only listen) or 0 (the button, which also decides how the
   chip starts). 20, 24 and 28 to 31 do not exist. */
/* 16 and 17, the usual ones on ready-made controllers, only on the plain chip: in the small packages, and beside extra memory,
   they are lines to the flash or that memory. */
static bool pins1617() { static const bool plain = !strncmp(ESP.getChipModel(), "ESP32-D0WD", 10) && !psramFound(); return plain; }
static bool ownPinOk(int pin) { return (pin >= 1 && pin <= 5) || (pin >= 12 && pin <= 15) || ((pin == 16 || pin == 17) && pins1617()) || pin == 18 || pin == 19 || (pin >= 21 && pin <= 23) || (pin >= 25 && pin <= 27) || pin == 32 || pin == 33; }
static const char OWN_PINS[] = "GPIO 1 to 5, 12 to 19, 21 to 23, 25 to 27, 32 or 33";
#else
/* Not 11 to 17 (the flash the firmware runs from), 18 and 19 (USB, the way back in over a cable) or 9 (the button, which also
   decides how the chip starts). */
static bool ownPinOk(int pin) { return (pin >= 0 && pin <= 8) || pin == 10 || pin == 20 || pin == 21; }
static const char OWN_PINS[] = "GPIO 0 to 8, 10, 20 or 21";
#endif
/* The bar everything is drawn on: 25 LEDs, the P2's own. Other boards show the same 25-LED picture, stretched over their strip or averaged onto their PWM channels. */
static const uint8_t LED_COUNT = 25;
/* The PopStatus's own strip: 27 LEDs, the count its stock image uses throughout its LED code. */
static const uint8_t POP_LEDS = 27;
/* The Panda Aura's, read out of its stock images: the gantry light on GPIO 0, and 9 more LEDs on GPIO 1 that its stock
   firmware lights with the same effects. */
static const uint8_t AURA_PIN = 0, AURA_SIDE_PIN = 1;
static const uint8_t AURA_LEDS = 60, AURA_MINI_LEDS = 42, AURA_SIDE_LEDS = 9;
/* The original Panda Status and the Panda Lux RGB drive whatever strip is plugged in, so its length is a setting. The Lux's own strip is 16 WS2814 LEDs (red, green, blue and a white channel each, four bytes a LED), reported by owners who tried it with WLED; sent three bytes a LED it comes out as garbage. boardBegin makes 16 the Lux's starting length. */
/* No set limit (1.7; it was 300): as many LEDs as this much memory holds, three bytes each or four with white. That is some
   8,000, far past what one wire is good for, and it leaves an update the memory it needs. A long strip is drawn less often
   instead (frameGap). */
static const uint32_t STRIP_BYTES = 24576;
static const uint16_t STRIP_SPARE = 6;   // dark LEDs sent past a set length (see outStrip)
static uint16_t stripLength = 25;
/* The owner's own number of LEDs, on any board with a strip (1.5.4): 0 is the number the board comes with, or the length set for
   a strip that is plugged in. Kept apart from stripLength, which a bar's store may hold from a time it was set as another board. */
static uint16_t ledOverride = 0;
/* How many LEDs the board has when nobody has said otherwise. None on the RGB Controller, whose channels are not LEDs one by one. */
static uint16_t ownLeds() {
  if (myBoard == BD_NONE || isRgb()) return 0;
  return stripSettable() ? stripLength : isPop() ? POP_LEDS : myBoard == BD_AURA ? AURA_LEDS : myBoard == BD_AURA_MINI ? AURA_MINI_LEDS : LED_COUNT;
}
/* How many show the picture, and how many are sent (see outStrip). A bar left as it comes is sent exactly its own. */
static bool fourBytes() { return isLux() || (isOwn() && ownWhite()); }
static uint16_t stripMax() { return STRIP_BYTES / (fourBytes() ? 4 : 3) - STRIP_SPARE; }
static uint16_t litLeds() { return ledOverride && ownLeds() ? ledOverride : ownLeds(); }
static uint16_t sentLeds() {
  const uint16_t own = ownLeds(), lit = litLeds();
  return stripSettable() || lit != own ? max<uint16_t>(lit + STRIP_SPARE, own) : own;
}
/* How long from one picture to the next, in milliseconds: 25, as long as the strip can be told in time. The LEDs are told one
   after another, 30 us each or 40 with white, and nothing else on this task runs meanwhile, the page included; so a long strip
   is given at least half as long again to leave room for it. 300 LEDs still get 25; 1,000 get 45; 8,000 a third of a second. */
static uint32_t drawTook = 0;   // how long a picture has been taking to work out and send, in microseconds (loop): several segments with effects of their own take a while too
static uint32_t frameGap() {
  const uint32_t took = max<uint32_t>((uint32_t)sentLeds() * (fourBytes() ? 40 : 30), drawTook) / 1000;
  return max<uint32_t>(25, took + max<uint32_t>(15, took / 2));
}
/* Segments (1.7): the strip in stretches, one after another from its start, each with something of its own to show. None is the
   whole strip showing the bar. Each says how many LEDs it has, but for the last, which has all that are left, so a strip whose
   length changes never has a stretch nobody chose. The names' order is the numbers' own; the store keeps the names. */
enum { SG_BAR, SG_MORE, SG_STATE, SG_EFFECT, SG_MUSIC, SG_OFF, SG_COUNT };
static const char *const SG_NAMES[SG_COUNT] = {
  "bar",      // the whole bar, over this stretch
  "more",     // the bar again, going on from where the last such stretch left it: with a dark one between, a strip can go round a corner
  "state",    // the colour of what is showing, steady
  "effect",   // an effect of its own, in its own colours, whatever the bar shows
  "music",    // a music style of its own, whether or not the bar is dancing
  "off",
};
struct Segment { uint16_t leds; uint8_t show; bool reversed; uint8_t effect, speed, style; uint32_t colour, colour2; };
static const uint8_t SEG_MAX = 8;
static Segment segments[SEG_MAX];
static uint8_t segCount = 0;
/* What the stretches that are not the bar have to show, kept by whoever draws the bar (render and the like): the state's colour
   as it goes on the LEDs, a picture for each effect or music style, drawn on 25 LEDs as the bar's is and stretched the same way,
   and how bright those are. All nought while the bar is dark. */
static uint8_t segState[3] = {0, 0, 0};
static uint8_t segPicture[SEG_MAX][LED_COUNT][3];
static float segLevel = 0;
/* While a look is being tried, the button answers or an update goes in, and no segment shows the bar: the whole strip does until
   that is over (1.7.1), or none of it would be seen anywhere. */
static bool segAside = false;
static bool segShowsBar() {   // one past the end of a strip made shorter has no LEDs, so it shows nothing
  const int n = litLeds();
  for (int k = 0, at = 0; k < segCount && at < n; at += segments[k++].leds) if (segments[k].show == SG_BAR || segments[k].show == SG_MORE) return true;
  return false;
}
static bool segsOn() { return segCount && !segAside && ownLeds(); }
static volatile bool k2Found = false;   // a Creator Status's length was worked out from the printer since the start
/* The RGB Controller: two 24 V RGB channels on PWM, R, G, B each. Stock also drives GPIO 7 and 8 high at start-up and leaves them there; done the same here. */
static const uint8_t RGB_PINS[2][3] = {{10, 1, 4}, {6, 0, 5}};
static const uint8_t RGB_ENABLE_PINS[2] = {7, 8};
static bool rgbSplit = false;   // false: both channels show the whole bar; true: channel 1 the first half, channel 2 the second
/* The ES8311 audio chip (the microphone) and the button, as the stock firmware's board file sets them. */
static const uint8_t PIN_SDA = 2, PIN_SCL = 3;
static const uint8_t PIN_MCLK = 0, PIN_BCK = 1, PIN_WS = 4, PIN_DIN = 10;   // stock also names DOUT 7; nothing audible is on it
#if CONFIG_IDF_TARGET_ESP32
static const uint8_t PIN_BUTTON = 0;   // the boot button; 9 is a line to the flash on this chip
#else
static const uint8_t PIN_BUTTON = 9;   // to ground when pressed; stock reads it with the pull-up on
#endif

/* Sent as raw bytes in wire order; the colour order is a setting because it
   has not been confirmed on the real LEDs yet (GRB is only the usual one). */
/* Three bytes a LED as built; outBegin makes it four for the Lux, where the colour order setting still picks which of the three colours goes where and the white channel is last on the wire (outLed). Building this touches no pin: that waits for outBegin, and only for a board that has a strip. */
static Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_RGB + NEO_KHZ800);
/* The Panda Aura's second set of LEDs. Only begun on an Aura. */
static Adafruit_NeoPixel strip2(AURA_SIDE_LEDS, AURA_SIDE_PIN, NEO_RGB + NEO_KHZ800);
/* The library hands any POST that is not a form upload to the same upload function, with no upload behind it; this is how that function can tell (0.7.11 fell over on one). */
static void loopAlive();     // for the watch on the loop, below
static void lightsTurn();   // with loop(), below
static void mirrorLoop();   // the sound and pictures from linked bars
struct PandaServer : WebServer {
  using WebServer::WebServer;
  bool uploading() const { return (bool)_currentUpload; }
  /* The library serves one connection at a time and waits up to five seconds for a request on it. Browsers open
     connections ahead of need and may send nothing on them for a while, and meanwhile every other request queued, or
     was turned away and tried again a second or more later: the picture of the lights stalled. So one that has sent
     nothing is put aside as soon as another is waiting, and taken up again when its request comes. Up to 1.7.26 it was
     closed after a quarter second, and with it, now and then, a request whose first packet was lost and sent again. */
  static const int ASIDE = 3;
  struct { WiFiClient client; uint32_t since = 0; bool used = false; } aside[ASIDE];
  /* connected() reads the last network error even when there was none this time, so one left from another connection
     made a good one look closed. */
  static bool open(WiFiClient &c) { errno = 0; return c.connected(); }
  void handleClient() {
    int ready = -1, room = -1;
    for (int i = 0; i < ASIDE; i++) {
      auto &a = aside[i];
      const bool asks = a.used && a.client.available();
      if (a.used && !asks && (millis() - a.since > 5000 || !open(a.client))) { a.client = WiFiClient(); a.used = false; }
      if (!a.used) room = i;
      else if (asks && (ready < 0 || (int32_t)(a.since - aside[ready].since) < 0)) ready = i;
    }
    const uint32_t quiet = millis() - _statusChange;
    if (_currentStatus == HC_WAIT_READ && quiet > (room >= 0 ? 30 : 250) && !_currentClient.available() && (ready >= 0 || _server.hasClient())) {
      if (room >= 0 && open(_currentClient)) { aside[room].client = _currentClient; aside[room].since = _statusChange; aside[room].used = true; }
      _currentClient = WiFiClient();
      _currentStatus = HC_NONE;
    }
    if (_currentStatus == HC_NONE && ready >= 0) {
      _currentClient = aside[ready].client;
      aside[ready].client = WiFiClient(); aside[ready].used = false;
      _currentStatus = HC_WAIT_READ;
      _statusChange = millis();
    }
    errno = 0;
    WebServer::handleClient();
  }
  /* The library listens with room for 4 connections waiting their turn. Every open page asks for the lights five
     times a second and the status once, each on a new connection, so two or three pages open at once overflowed it:
     the extra ones were turned away and tried again a second or more later, and the picture stalled. 12 fits within
     the 16 the network stack allows. Set here, after networking has started, not when the firmware loads. */
  void beginQueued(uint8_t waiting) { _server = WiFiServer(80, waiting); begin(); }
  /* On weak Wi-Fi an answer waits for room to be sent: up to two seconds at a time with a few percent lost (measured on
     the virtual bar), and the library's own wait stopped the lights, which the same loop draws. Here they go on
     meanwhile. An answer that gets nowhere for ten seconds is given up, as the library does, and the connection closed. */
  size_t put(const uint8_t *from, size_t size) {
    size_t done = 0;
    for (uint32_t since = millis(); done < size;) {
      const int to = _currentClient.fd();
      const int n = to < 0 ? -1 : ::send(to, from + done, size - done, MSG_DONTWAIT);
      if (n > 0) { done += n; since = millis(); loopAlive(); continue; }
      if (to < 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) || millis() - since > 10000) { _currentClient.stop(); break; }
      mirrorLoop();
      lightsTurn();
      delay(2);
    }
    return done;
  }
protected:
  size_t _currentClientWrite(const char *b, size_t l) override { return put((const uint8_t *)b, l); }
  size_t _currentClientWrite_P(PGM_P b, size_t l) override { return put((const uint8_t *)b, l); }
};
static PandaServer server(80);

/* ---------------------------------------------------------------- log -- */

/**
 * What the owner did and what went wrong, for a bug report (GET /api/log, "Save a report" on the page).
 *
 * Kept in memory a restart does not clear, so after a crash the lines that led up to it are still there;
 * a power cut does clear it. Only the loop task writes it: other tasks' errors are picked up by
 * logWatch() once a second, from the same fields the page shows. Nothing secret goes in: no Wi-Fi name
 * or password, no access code, no serial number, no Home Assistant user or password.
 */
static const uint32_t LOG_MAGIC = 0x50534C31;
static const size_t LOG_SIZE = 3072;
struct LogStore { uint32_t magic, head, used, starts; char text[LOG_SIZE]; };
RTC_NOINIT_ATTR static LogStore logStore;

/* The least memory free at any one moment. The chip's own figure adds up the low of each of its blocks of memory, which are
   reached at different times, so with two large ones it says far less than there ever was (1.7.24: 9 KB on a bar that had
   70). This one is looked at every 5 ms, so a dip shorter than that can be missed. The report gives both. */
static volatile uint32_t heapLowest = UINT32_MAX;
static void heapWatch() {
  static esp_timer_handle_t timer = nullptr;
  esp_timer_create_args_t args = {};
  args.callback = [](void *) { const uint32_t now = ESP.getFreeHeap(); if (now < heapLowest) heapLowest = now; };
  args.name = "heap";
  if (!timer && esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, 5000);
}
/* The last resort for a bar that is stuck. The loop draws the lights and answers the page, and the chip's own watchdog sees
   nothing wrong while it only waits for something that never comes: a bar froze like that during an install (1.7.26) until
   it was unplugged. Whatever keeps the loop away for a good reason says so with loopAlive(). */
static const uint32_t LOOP_STUCK_MS = 120000;
static volatile uint32_t loopSeenAt = 0;   // 0 until the loop has started
static void loopAlive() { loopSeenAt = millis() | 1; }
static void logLine(const char *format, ...);
/* The library waits for the next piece of an upload without a limit, and the loop with it. One that has brought nothing for
   30 seconds is closed from here, the wait ends, and the bar carries on as it was. */
static const uint32_t UPLOAD_STALL_MS = 30000;
static volatile int uploadFd = -1;
static void loopWatch(void *) {
  const int32_t away = loopSeenAt ? (int32_t)(millis() - loopSeenAt) : 0;
  const int from = uploadFd;
  if (from >= 0 && away > (int32_t)UPLOAD_STALL_MS) { uploadFd = -1; shutdown(from, SHUT_RDWR); return; }
  if (away < (int32_t)LOOP_STUCK_MS) return;
  logLine("Stuck for two minutes: restarting");   // only the loop writes the log otherwise, and it is not running
  esp_restart();
}
static void loopWatchBegin() {
  static esp_timer_handle_t timer = nullptr;
  esp_timer_create_args_t args = {};
  args.callback = loopWatch;
  args.name = "stuck";
  if (!timer && esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, 5000000);
}
static uint32_t lowestHeap() { const uint32_t now = ESP.getFreeHeap(); if (now < heapLowest) heapLowest = now; return heapLowest; }

static void logBegin() {
  /* After a power cut this memory holds noise: anything that does not add up is started afresh. */
  if (logStore.magic != LOG_MAGIC || logStore.head >= LOG_SIZE || logStore.used > LOG_SIZE) {
    memset(&logStore, 0, sizeof logStore);
    logStore.magic = LOG_MAGIC;
  }
  logStore.starts++;
}

static void logLine(const char *format, ...) {
  char line[176];
  const uint32_t up = millis() / 1000;
  int at = snprintf(line, sizeof line, "%lu:%02lu:%02lu ", (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60), (unsigned long)(up % 60));
  va_list args;
  va_start(args, format);
  vsnprintf(line + at, sizeof line - at - 1, format, args);
  va_end(args);
  size_t length = strlen(line);
  line[length++] = '\n';
  for (size_t i = 0; i < length; i++) {
    logStore.text[logStore.head] = line[i];
    logStore.head = (logStore.head + 1) % LOG_SIZE;
    if (logStore.used < LOG_SIZE) logStore.used++;
  }
}

/* The log, oldest line first. Once it has gone round, the first line is a partial one and is left out. */
static void logAppendTo(String &out) {
  const size_t start = logStore.used < LOG_SIZE ? 0 : logStore.head;
  size_t i = 0;
  if (logStore.used == LOG_SIZE) while (i < LOG_SIZE && logStore.text[(start + i) % LOG_SIZE] != '\n') i++;
  if (logStore.used == LOG_SIZE) i++;
  for (; i < logStore.used; i++) out += logStore.text[(start + i) % LOG_SIZE];
}

static void handleLog();   // with loop(), below: it reads most of the firmware's state

/* The tasks the firmware starts, kept so the report can say how close each has come to the end of its stack:
   running out of stack is a crash that otherwise looks like any other. */
static TaskHandle_t taskPrinter = nullptr, taskOnline = nullptr, taskAudio = nullptr, taskHa = nullptr;

/* Why Wi-Fi last dropped, as the driver gave it, and how many times it has since the start. Written from the
   Wi-Fi event task; the loop only reads them. */
static volatile uint8_t wifiLastReason = 0;
static volatile uint16_t wifiDropCount = 0;   // times the bar was on Wi-Fi and lost it; failed attempts to join, and leaving on purpose, are not drops
static volatile uint8_t wifiDropReason = 0;    // why the last of those happened
static volatile bool wifiLinked = false;

/* ---------------------------------------------------- crash record -- */

/**
 * What the chip was doing when it fell over, kept in the same kind of memory as the log and written
 * into the log at the next start: the kind of fault, the address of the instruction, the code
 * addresses on the stack that lead back to it, the task, and how much memory was free just before.
 * The report keeps showing the last one until the power is cut.
 *
 * The addresses mean something only beside the build they came from: that build's firmware.elf and
 * riscv32-esp-elf-addr2line (xtensa-esp32-elf-addr2line on a classic ESP32) turn them into function names and lines. The stack is not unwound (the
 * chip keeps no frame pointers): every word on it that points into code is taken, so a few of the
 * addresses can be left over from earlier calls.
 *
 * The framework's handler is wrapped (-Wl,--wrap=esp_panic_handler in platformio.ini): this runs
 * first and hands on to it, which prints to the serial port and restarts as it always did. It runs
 * with the chip in an unknown state, perhaps with the flash unreadable, so it is kept in RAM, calls
 * only what is in RAM or ROM too, and does nothing but copy numbers.
 */
static const uint32_t CRASH_MAGIC = 0x43524833;   // changed whenever the record below changes shape, so an old one is not misread
static const uint32_t CRASH_STACK = 24;           // enough to see past the dozen or so calls the C++ runtime makes when memory runs out in "new"
struct CrashRecord {
  uint32_t magic;
  uint32_t have;                    // 0 none; 1 written by the handler, not yet in the log; 2 in the log, kept for the report
  uint32_t kind, cause, pc, ra, sp, value;
  uint32_t stack[CRASH_STACK], stackCount;
  char task[16];
  char build[40];                   // the build it happened in: the addresses are that build's, whatever is installed when the report is read
  uint32_t start;                   // which start it happened in, by the log's count
  uint32_t uptime, freeHeap, lowestHeap, largestBlock;   // noted by the loop once a second, so up to a second old
};
RTC_NOINIT_ATTR static CrashRecord crashRecord;
static CrashRecord crashNote;       // the loop's once-a-second figures, copied in by the handler: writing them straight into the record would write over the last crash's

/* Where the chip's data memory is, and whether a word off the stack points into the program (flash or RAM code): that address,
   or 0. Inlined, as the handler may call nothing that is in flash. */
#if CONFIG_IDF_TARGET_ARCH_RISCV
static const uint32_t DATA_FROM = 0x3FC80000u, DATA_TO = 0x3FCE0000u, STACK_BELOW = 0;
static inline __attribute__((always_inline)) uint32_t crashCode(uint32_t v) {
  return !(v & 1) && ((v >= 0x42000000u && v < 0x42800000u) || (v >= 0x40380000u && v < 0x403E0000u)) ? v : 0;
}
#else
static const uint32_t DATA_FROM = 0x3FFAE000u, DATA_TO = 0x40000000u, STACK_BELOW = 16;   // the way back to a caller is kept in the 16 bytes under the stack
static inline __attribute__((always_inline)) uint32_t crashCode(uint32_t v) {
  if (v < 0x40000000u) return 0;
  v = (v & 0x3FFFFFFFu) | 0x40000000u;   // a call keeps how far it moved the registers in the top two bits of the way back
  return (v >= 0x400D0000u && v < 0x40400000u) || (v >= 0x40080000u && v < 0x400A0000u) ? v : 0;
}
#endif
extern "C" void __real_esp_panic_handler(panic_info_t *info);
/* The attribute: a loop that copies is not to be made into a call of the library's memcpy. */
extern "C" void IRAM_ATTR __attribute__((optimize("no-tree-loop-distribute-patterns"))) __wrap_esp_panic_handler(panic_info_t *info) {
  CrashRecord &r = crashRecord;
  if (r.magic == CRASH_MAGIC && r.have != 1) {   // the first fault only: one inside this handler would otherwise write over it
    r.have = 1;
    r.kind = g_panic_abort ? (uint32_t)PANIC_EXCEPTION_ABORT : (uint32_t)info->exception;
#if CONFIG_IDF_TARGET_ARCH_RISCV
    const RvExcFrame *f = (const RvExcFrame *)info->frame;
    r.pc = f ? (uint32_t)f->mepc : (uint32_t)info->addr;
    r.cause = f ? (uint32_t)f->mcause : 0;
    r.ra = f ? (uint32_t)f->ra : 0;
    r.sp = f ? (uint32_t)f->sp : 0;
    r.value = f ? (uint32_t)f->mtval : 0;
#else
    const XtExcFrame *f = (const XtExcFrame *)info->frame;
    r.pc = f ? (uint32_t)f->pc : (uint32_t)info->addr;
    r.cause = f ? (uint32_t)f->exccause : 0;
    r.ra = f ? crashCode((uint32_t)f->a0) : 0;
    r.sp = f ? (uint32_t)f->a1 : 0;
    r.value = f ? (uint32_t)f->excvaddr : 0;
#endif
    r.uptime = crashNote.uptime; r.freeHeap = crashNote.freeHeap; r.lowestHeap = crashNote.lowestHeap; r.largestBlock = crashNote.largestBlock;
    r.start = crashNote.start;
    for (uint32_t i = 0; i < sizeof r.build; i++) r.build[i] = crashNote.build[i];
    uint32_t n = 0;
    /* Only within the chip's data memory, and only words that point into the program (flash or RAM code). */
    if (r.sp >= DATA_FROM + STACK_BELOW && r.sp < DATA_TO && !(r.sp & 3)) {
      const uint32_t *p = (const uint32_t *)(r.sp - STACK_BELOW);
      for (uint32_t i = 0; i < 768 && (uint32_t)(p + i) < DATA_TO && n < CRASH_STACK; i++) {
        const uint32_t v = crashCode(p[i]);
        if (v && v != r.pc && v != r.ra && (n == 0 || r.stack[n - 1] != v)) r.stack[n++] = v;
      }
    }
    r.stackCount = n;
    const TaskHandle_t task = xTaskGetCurrentTaskHandle();
    const char *name = task ? pcTaskGetName(task) : nullptr;
    for (uint32_t i = 0; i < sizeof r.task; i++) r.task[i] = name && i < sizeof r.task - 1 ? name[i] : 0;
  }
  __real_esp_panic_handler(info);
}

static const char *crashKind(uint32_t kind) {
  static const char *KINDS[] = {"debug trap", "interrupt watchdog", "task watchdog", "abort", "fault"};
  return kind < 5 ? KINDS[kind] : "unknown";
}

/* The record as two lines of text, for the log and for the report. */
static void crashText(char *first, size_t firstSize, char *second, size_t secondSize) {
  CrashRecord &r = crashRecord;
  r.task[sizeof r.task - 1] = 0;
  for (char *c = r.task; *c; c++) if (*c < 32 || *c > 126) *c = '?';
  r.build[sizeof r.build - 1] = 0;
  for (char *c = r.build; *c; c++) if (*c < 32 || *c > 126) *c = '?';
  if (r.stackCount > CRASH_STACK) r.stackCount = CRASH_STACK;
  snprintf(first, firstSize, "%s (cause %lu) at %08lx, called from %08lx, value %08lx, build %s, task %s, %lu:%02lu:%02lu after start %lu, free memory %lu, lowest %lu, largest block %lu",
           crashKind(r.kind), (unsigned long)r.cause, (unsigned long)r.pc, (unsigned long)r.ra, (unsigned long)r.value, r.build[0] ? r.build : "?", r.task[0] ? r.task : "?",
           (unsigned long)(r.uptime / 3600), (unsigned long)(r.uptime / 60 % 60), (unsigned long)(r.uptime % 60), (unsigned long)r.start,
           (unsigned long)r.freeHeap, (unsigned long)r.lowestHeap, (unsigned long)r.largestBlock);
  size_t at = 0;
  second[0] = 0;
  for (uint32_t i = 0; i < r.stackCount && at + 10 < secondSize; i++) at += snprintf(second + at, secondSize - at, "%s%08lx", i ? " " : "", (unsigned long)r.stack[i]);
}

/* At the start: a record the handler left goes into the log. After a power cut the memory holds noise and is cleared. */
static void crashBegin() {
  CrashRecord &r = crashRecord;
  if (r.magic != CRASH_MAGIC || r.have > 2) { memset(&r, 0, sizeof r); r.magic = CRASH_MAGIC; }
  if (r.have == 1) {
    char first[288], second[CRASH_STACK * 9 + 4];
    crashText(first, sizeof first, second, sizeof second);
    /* In pieces: a line of the log holds 176 characters. */
    char *cut = strstr(first, ", task ");
    if (cut) { *cut = 0; cut += 2; }
    logLine("Crash record: %s", first);
    if (cut) logLine("Crash record: %s", cut);
    /* Twelve addresses to a line, for the same reason. */
    char *rest = strlen(second) > 12 * 9 ? second + 12 * 9 : nullptr;
    if (rest) rest[-1] = 0;
    logLine("Crash record: stack %s", second[0] ? second : "(nothing readable)");
    if (rest) { logLine("Crash record: stack %s", rest); rest[-1] = ' '; }
    r.have = 2;
  }
  crashNote.start = logStore.starts;
  strlcpy(crashNote.build, BUILD_ID, sizeof crashNote.build);
}

static const char *resetText(esp_reset_reason_t why) {
  switch (why) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restarted by the firmware";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "crash (interrupt watchdog)";
    case ESP_RST_TASK_WDT: return "crash (task watchdog)";
    case ESP_RST_WDT: return "crash (watchdog)";
    case ESP_RST_BROWNOUT: return "power dipped (brownout)";
    case ESP_RST_DEEPSLEEP: return "woke from sleep";
    case ESP_RST_EXT: return "reset pin";
    default: return "unknown";
  }
}
static Preferences prefs;

/* ------------------------------------------------------------- looks -- */

/* The first six are the bar's own. The rest are lamp effects drawn for 25 LEDs. They take two colours: the state's own and a second one. */
enum Effect : uint8_t {
  FX_SOLID, FX_BREATHE, FX_FILL, FX_FLASH, FX_CHASE, FX_RAINBOW,
  FX_GRADIENT, FX_WAVES, FX_SCROLL, FX_THEATRE, FX_SCANNER, FX_METEOR, FX_FIRE, FX_TWINKLE, FX_SPARKLE, FX_RAIN, FX_AURORA,
  FX_HEARTBEAT, FX_STROBE, FX_CANDLE, FX_RIPPLE, FX_STACK,   // 0.7.15; added at the end, as settings keep effects by name
  FX_FADE, FX_PLASMA, FX_LAVA, FX_JUGGLE, FX_BOUNCE, FX_DISSOLVE, FX_FIREWORKS, FX_LIGHTNING, FX_HIGHLIGHT, FX_DRIP,   // 0.7.21
  FX_MARQUEE,   // 1.4.1: a fill with a brighter band running along the filled part (drawn with the bar's own, not a lamp effect)
  FX_CHRISTMAS,   // 1.4.1: red and green drifting along, with white twinkles
  FX_HALLOWEEN, FX_NEWYEAR,   // 1.5.2: orange and purple with flickers; gold with bursts
  FX_COUNT
};
static const char *FX_NAMES[FX_COUNT] = {
  "solid", "breathe", "fill", "flash", "chase", "rainbow",
  "gradient", "waves", "scroll", "theatre", "scanner", "meteor", "fire", "twinkle", "sparkle", "rain", "aurora",
  "heartbeat", "strobe", "candle", "ripple", "stack",
  "fade", "plasma", "lava", "juggle", "bounce", "dissolve", "fireworks", "lightning", "highlight", "drip",
  "marquee", "christmas", "halloween", "newyear",
};

/* Preparing (0.7.19) goes last among the looks: settings keep states by name, and "off" has to stay after every look. */
enum State : uint8_t { ST_IDLE, ST_PRINTING, ST_PAUSED, ST_FINISHED, ST_COOLING, ST_READY, ST_ERROR, ST_OFFLINE, ST_PREPARING, ST_OFF, ST_COUNT };
static const char *ST_NAMES[ST_COUNT] = {"idle", "printing", "paused", "finished", "cooling", "ready", "error", "offline", "preparing", "off"};
/* What a state that is switched off gives way to: the next one along that is on. Idle and offline go dark. */
static const uint8_t ST_INSTEAD[ST_COUNT] = {ST_OFF, ST_IDLE, ST_PRINTING, ST_READY, ST_FINISHED, ST_IDLE, ST_IDLE, ST_OFF, ST_PRINTING, ST_OFF};

/* colour2 is the second colour the two-colour effects use. AUTO means "work one out from the first", so a look set before 0.5.0 (or with only one colour given) still has a sensible partner. */
static const uint32_t AUTO = 0xFFFFFFFF;
/* NONE: the owner wants no second colour. Two-colour effects use the first for both, and a fill or marquee has the dark strip behind it. */
static const uint32_t NONE = 0xFFFFFFFE;
/* A constructor rather than a default on the member: this toolchain's C++11 will not brace-initialise a struct that has one. */
struct Look {
  uint32_t colour; uint8_t effect; uint8_t speed; uint32_t colour2;
  uint8_t level;    // this state's own brightness, 1-100; 0 uses the bar's
  uint16_t limit;   // minutes this state is shown before the bar moves on (idle and offline go dark, the rest go to idle); 0 for as long as it lasts
  bool on;          // false: the state is skipped, and the bar shows the one it gives way to (ST_INSTEAD)
  Look(uint32_t c = 0, uint8_t e = 0, uint8_t s = 50, uint32_t c2 = AUTO) : colour(c), effect(e), speed(s), colour2(c2), level(0), limit(0), on(true) {}
};

/* Idle, printing and error start close to the stock bar's own colours. */
static Look looks[ST_COUNT] = {
  /* idle     */ {0x009DFF, FX_BREATHE, 30},
  /* printing */ {0x1BFF00, FX_FILL, 50},
  /* paused   */ {0xFFB000, FX_BREATHE, 50},
  /* finished */ {0x1BFF00, FX_SOLID, 50},
  /* cooling  */ {0xFF6A00, FX_FILL, 50},
  /* ready    */ {0x1BFF00, FX_BREATHE, 40},
  /* error    */ {0xFF0000, FX_FLASH, 60},
  /* offline  */ {0x404040, FX_BREATHE, 15},
  /* preparing*/ {0x00E5FF, FX_SCANNER, 50, 0x1BFF00},
  /* off      */ {0x000000, FX_SOLID, 50},
};

/* Kinds of error (1.0). What went wrong, read from the printer's error code, can have a look of its own: only its colour and effect differ from Error's, and speed, brightness and how long it is shown stay Error's. Each kind is off until it is switched on, so a bar updated to this shows errors as it did before. */
enum ErrKind : int8_t { EK_NONE = -1, EK_PLATE, EK_FILAMENT, EK_PRINTER, EK_COUNT };
static const char *EK_NAMES[EK_COUNT] = {"plate", "filament", "printer"};
struct KindLook {
  uint32_t colour; uint8_t effect; bool on;
  KindLook(uint32_t c = 0, uint8_t e = 0) : colour(c), effect(e), on(false) {}
};
static KindLook kinds[EK_COUNT] = { {0xFF4FD8, FX_HEARTBEAT}, {0xFF8A3D, FX_CHASE}, {0xFF0000, FX_STROBE} };
static KindLook kindDefaults[EK_COUNT];

static uint8_t brightness = 100;     // 0-100, the same scale the stock bar uses
/* GRB is the WS2812 strips' usual order. The RGB Controller's PWM channels are wired R, G, B (RGB_PINS), and GRB as the default there swapped red and green: boardBegin makes it RGB on that board. */
static char order[4] = "GRB";
/* Whether the store (or a caller) has given each of the settings that only some boards use. One that was given is
   kept when the settings are written back, whatever the board: a bar that does not yet know its board, or is set as
   another for a while, would otherwise lose its strip's length, its split or its colour order on the first save. */
static bool orderGiven = false, stripLengthGiven = false, splitGiven = false;
static bool reversed = false;
/* Whether the LEDs an effect leaves unlit (past a fill's edge, a breath's low point, a flash's off half) keep a faint glow, or go fully dark. */
static bool glow = false;
/* Whether other apps (a dashboard, an automation) may set the state, over HTTP or MQTT. Off, the bar turns them away and follows the printer itself. */
static bool controllers = true;
/* After a print, back to idle as soon as the printer's door is opened (printers with a door sensor): the print has been seen to, whatever the cool-down says. */
static bool doorEndsFinish = false;
static bool pauseError = false;   // a print the printer paused for a problem shows as "error", not "paused" (off unless the owner ticks it)
/* A Bambu Lab printer given a new address by the router is followed there (printerFollow). On unless the owner turns it off. */
static bool followPrinter = true;
/* The cool-down the bar works out for itself when paired: "ready" only once this many minutes have passed AND the bed is at or below the target. A controller that pushes states makes its own decision and ignores these. */
static uint8_t coolMinutes = 10;
static uint8_t coolTarget = 35;
/* The two modes the stock firmware had: follow the printer, or dance to the room. */
enum Mode : uint8_t { MODE_STATUS, MODE_MUSIC, MODE_COUNT };
static const char *MODE_NAMES[MODE_COUNT] = {"status", "music"};
static uint8_t mode = MODE_STATUS;
/* How loud the room has to be to fill the bar. "auto" follows the room: quietest recent sound is empty, loudest is full. */
enum Sensitivity : uint8_t { SENS_LOW, SENS_MEDIUM, SENS_HIGH, SENS_AUTO, SENS_COUNT };
static const char *SENS_NAMES[SENS_COUNT] = {"low", "medium", "high", "auto"};
static uint8_t sensitivity = SENS_MEDIUM;
/* Music between prints (1.1): in the mode that follows the printer, the bar dances to music while the printer is not
   busy with a print (idle, ready, finished or offline) and follows it again when a print starts. Boards with a
   microphone only; off unless the owner turns it on. */
static bool musicIdle = false;
/* Music together (1.5.0). A bar with a microphone splits the sound into eight parts from low to high (BANDS) and sends
   them to the other bars in its group, about 30 times a second. Each bar follows its own share: with four bars, the
   first in name order follows the lowest two parts, the next the two above, and so on; alone, a bar follows the whole
   sound. A board without a microphone dances too, while sound is coming from a bar in its group. The style and the
   colours are shared with the group; which part a bar follows is its own choice (automatic unless the owner picks). */
enum MusicStyle : uint8_t { MS_METER, MS_PULSE, MS_WAVE, MS_CENTRE, MS_FLOW, MS_RIPPLE, MS_SPARKLE, MS_GLOW, MS_COUNT };
static const char *MS_NAMES[MS_COUNT] = {"meter", "pulse", "wave", "centre", "flow", "ripple", "sparkle", "glow"};
static uint8_t musicStyle = MS_METER;
enum MusicColours : uint8_t { MC_METER, MC_ACROSS, MC_CYCLE, MC_OWN, MC_COUNT };
static const char *MC_NAMES[MC_COUNT] = {"meter", "across", "cycle", "own"};
static uint8_t musicColours = MC_METER;
/* The owner's own pair: a blend from the first to the second, across the whole group in name order (along the bar when it is alone). */
static uint32_t musicC1 = 0x00C8FF, musicC2 = 0xFF2A6D;
/* How fast the music styles move and settle, 1-100; 50 is as they were made. Shared with the group. */
static uint8_t musicSpeed = 50;
enum MusicPart : uint8_t { MP_AUTO, MP_WHOLE, MP_BASS, MP_MIDS, MP_HIGHS, MP_COUNT };
static const char *MP_NAMES[MP_COUNT] = {"auto", "whole", "bass", "mids", "highs"};
static uint8_t musicPart = MP_AUTO;
static const int BANDS = 8;
static volatile uint8_t bandOwn[BANDS];   // from this bar's microphone, 0-255 each
static uint8_t bandIn[BANDS];             // from a bar in the group
static uint32_t bandInAt = 0;             // when they last came, 0 for never
static char bandFrom[14] = "";            // which bar they come from
static uint32_t bandAskedAt = 0;          // when a linked bar without a microphone last asked for this one's sound
static bool bandInLive() { return bandInAt && millis() - bandInAt < 1500; }
/* Where this bar sits in its group for music, worked out once a second: its place in name order, and how many. */
static uint8_t musicPos = 0, musicOf = 1;

/* What a controller last said, and when. */
static State current = ST_OFFLINE;
static float progress = 0;           // 0-100; what "fill" draws
static uint32_t lastPushAt = 0;
static bool everPushed = false;
/* A controller is expected to push every few seconds. Past this the bar says so rather
   than showing a state that may no longer be true. */
static const uint32_t LINK_TIMEOUT_MS = 45000;

/* A look being tried from the page, which must not be mistaken for the printer's state. */
static State previewState = ST_IDLE;
static float previewProgress = 0;
static uint32_t previewUntil = 0;
static ErrKind previewKind = EK_NONE;   // a kind of error being tried, with the error state

static uint8_t frame[LED_COUNT][3];  // the bar's picture now, as R,G,B; what is on the strip, with segments, is stripPicture

/* ---------------------------------------------------------- Mirror -- */
/* A bar can show another linked bar's lights, LED for LED, in place of its own. It asks that bar by UDP every two
   seconds to send it what it draws, and that bar sends each frame it draws (40 a second) to every linked bar that
   asked in the last five. Both ends use port 21330. When frames stop coming for a second and a half (the other bar
   off, out of reach, or on a version without this) the bar draws its own lights again until they come back. Each
   bar chooses for itself: it is not one of the settings a group shares. */
static const uint16_t MIRROR_PORT = 21330;
static const char *barId();
static char mirrorId[14] = "";            // the linked bar this one shows, "" for its own lights
static uint8_t mirrorFrame[LED_COUNT][3];
static uint32_t mirrorAt = 0;             // when the last frame came, 0 for none yet
static uint8_t mirrorLevel = 0;           // how bright that bar is, 0-100, and 1 more; 0 from one before 1.7, which does not say
struct MirrorWant { uint32_t ip; uint16_t port; uint32_t until; };
static MirrorWant mirrorWants[4];         // the bars showing this one's lights, and until when
static int mirrorSock = -1;
static bool mirrorLive() { return mirrorId[0] && mirrorAt && millis() - mirrorAt < 1500; }
/* Frames are a fixed 94 bytes: "PSM1F", the sender's id in 14, then R,G,B for each of the 25 LEDs. */
static void mirrorSend() {
  if (mirrorSock < 0) return;
  uint8_t pkt[5 + 14 + sizeof frame] = {};
  bool any = false;
  for (auto &w : mirrorWants) {
    if (!w.until || (int32_t)(w.until - millis()) <= 0) { w.until = 0; continue; }
    if (!any) { memcpy(pkt, "PSM1F", 5); strncpy((char *)pkt + 5, barId(), 13); memcpy(pkt + 19, frame, sizeof frame); pkt[18] = 1 + lroundf(segLevel * 100); any = true; }   // the last byte of the id's field, always nought before 1.7: how bright the bar is, 1 for off
    sockaddr_in to = {};
    to.sin_family = AF_INET; to.sin_port = htons(w.port); to.sin_addr.s_addr = w.ip;
    sendto(mirrorSock, pkt, sizeof pkt, MSG_DONTWAIT, (sockaddr *)&to, sizeof to);
  }
}

static int findName(const char *const *names, int count, const char *name) {
  if (!name) return -1;
  for (int i = 0; i < count; i++) if (strcasecmp(names[i], name) == 0) return i;
  return -1;
}

static bool parseColour(const char *text, uint32_t &out) {
  if (!text) return false;
  if (*text == '#') text++;
  /* Six hex digits and nothing else in them: strtoul also took a sign, spaces and "0x", and "-00001" came out as the "auto" marker. What follows the six is left alone, since frames are runs of them. */
  uint32_t value = 0;
  for (int i = 0; i < 6; i++) {
    const unsigned char c = text[i];   // the terminator is not a hex digit, so a short string stops here
    if (!isxdigit(c)) return false;
    value = value << 4 | (uint32_t)(isdigit(c) ? c - '0' : tolower(c) - 'a' + 10);
  }
  out = value;
  return true;
}

/* A partner for a colour: the same brightness and strength, a sixth of the way round the colour wheel. Close enough to sit well beside it, far enough to be seen. White and greys get a soft blue, since they have no hue to turn. */
static uint32_t partnerOf(uint32_t colour) {
  float r = ((colour >> 16) & 255) / 255.0f, g = ((colour >> 8) & 255) / 255.0f, b = (colour & 255) / 255.0f;
  const float hi = max(r, max(g, b)), lo = min(r, min(g, b)), span = hi - lo;
  if (span < 0.08f) return 0x4060FF;
  float h = hi == r ? fmodf((g - b) / span, 6) : hi == g ? (b - r) / span + 2 : (r - g) / span + 4;
  h = fmodf(h / 6 + 1 + 1.0f / 6, 1) * 6;
  const float s = span / hi, v = hi, f = h - (int)h;
  const float p = v * (1 - s), q = v * (1 - s * f), u = v * (1 - s * (1 - f));
  float rr, gg, bb;
  switch ((int)h % 6) {
    case 0: rr = v; gg = u; bb = p; break;
    case 1: rr = q; gg = v; bb = p; break;
    case 2: rr = p; gg = v; bb = u; break;
    case 3: rr = p; gg = q; bb = v; break;
    case 4: rr = u; gg = p; bb = v; break;
    default: rr = v; gg = p; bb = q; break;
  }
  return ((uint32_t)(rr * 255) << 16) | ((uint32_t)(gg * 255) << 8) | (uint32_t)(bb * 255);
}

static uint32_t secondColour(const Look &look) { return look.colour2 == AUTO ? partnerOf(look.colour) : look.colour2 == NONE ? look.colour : look.colour2; }

static String colourText(uint32_t colour) {
  char text[8];
  snprintf(text, sizeof text, "#%06X", (unsigned)(colour & 0xFFFFFF));
  return String(text);
}

/* -------------------------------------------------------- settings -- */

/* The schedule's and the add-ons' share of the settings; they are defined further down, beside the things they describe. */
static void extraConfigToJson(JsonObject doc);
/* A whole number from a request, within lo..hi: a number, or a string holding one. Anything else is refused rather than read as 0, which is what ArduinoJson makes of a number too big for an int, and 0 passed the brightness check as "off". */
static bool intIn(JsonVariantConst v, int lo, int hi, int &out) {
  double d;
  if (v.is<const char *>()) {
    const char *text = v.as<const char *>();
    char *end = nullptr;
    d = strtod(text, &end);
    if (end == text || *end) return false;
  } else if (v.is<double>()) {
    d = v.as<double>();
  } else {
    return false;
  }
  if (!(d >= lo && d <= hi)) return false;
  out = (int)d;
  return true;
}
static void faZoneChanged();   // with the file add-ons, below
static const char *applyExtraConfig(JsonVariantConst doc);

static void configToJson(JsonObject doc) {
  extraConfigToJson(doc);
  doc["brightness"] = brightness;
  doc["order"] = order;
  doc["reversed"] = reversed;
  doc["glow"] = glow;
  doc["controllers"] = controllers;
  doc["doorEndsFinish"] = doorEndsFinish;
  doc["pauseError"] = pauseError;
  doc["followPrinter"] = followPrinter;
  if (stripSettable()) doc["stripLength"] = stripLength;
  else if (isRgb()) doc["split"] = rgbSplit;
  doc["ledOverride"] = ledOverride;
  JsonArray parts = doc["segments"].to<JsonArray>();
  for (int k = 0; k < segCount; k++) {
    JsonObject one = parts.add<JsonObject>();
    if (k < segCount - 1) one["leds"] = segments[k].leds;   // the last has what is left
    const Segment &seg = segments[k];
    one["show"] = SG_NAMES[seg.show];
    if (seg.reversed) one["reversed"] = true;
    if (seg.show == SG_EFFECT) {
      one["effect"] = FX_NAMES[seg.effect];
      one["colour"] = colourText(seg.colour);
      if (seg.colour2 != AUTO) one["colour2"] = colourText(seg.colour2);
      if (seg.speed != 50) one["speed"] = seg.speed;
    }
    if (seg.show == SG_MUSIC) one["style"] = MS_NAMES[seg.style];
  }
  doc["cool"]["minutes"] = coolMinutes;
  doc["cool"]["target"] = coolTarget;
  doc["mode"] = MODE_NAMES[mode];
  doc["music"]["sensitivity"] = SENS_NAMES[sensitivity];
  doc["music"]["idle"] = musicIdle;
  doc["music"]["style"] = MS_NAMES[musicStyle];
  doc["music"]["colours"] = MC_NAMES[musicColours];
  doc["music"]["colour"] = colourText(musicC1);
  doc["music"]["colour2"] = colourText(musicC2);
  doc["music"]["speed"] = musicSpeed;
  doc["musicPart"] = MP_NAMES[musicPart];
  JsonObject states = doc["states"].to<JsonObject>();
  for (int i = 0; i < ST_OFF; i++) {
    JsonObject one = states[ST_NAMES[i]].to<JsonObject>();
    one["colour"] = colourText(looks[i].colour);
    /* Always the colour actually used, so the page's picker shows it; "colour2Auto" says it was worked out, not chosen. */
    one["colour2"] = colourText(secondColour(looks[i]));
    one["colour2Auto"] = looks[i].colour2 == AUTO;
    if (looks[i].colour2 == NONE) one["colour2None"] = true;
    one["effect"] = FX_NAMES[looks[i].effect];
    one["speed"] = looks[i].speed;
    one["level"] = looks[i].level;
    one["limit"] = looks[i].limit;
    one["on"] = looks[i].on;
  }
  JsonObject ek = doc["errorKinds"].to<JsonObject>();
  for (int i = 0; i < EK_COUNT; i++) {
    JsonObject one = ek[EK_NAMES[i]].to<JsonObject>();
    one["colour"] = colourText(kinds[i].colour);
    one["effect"] = FX_NAMES[kinds[i].effect];
    one["on"] = kinds[i].on;
  }
}

/* Applies whatever is present and valid, leaves the rest alone. Returns an error message or nullptr. */
static const char *applyConfig(JsonVariantConst doc) {
  if (const char *error = applyExtraConfig(doc)) return error;
  if (!doc["brightness"].isNull()) {
    int value;
    if (!intIn(doc["brightness"], 0, 100, value)) return "Brightness is 0-100";
    brightness = value;
  }
  if (!doc["order"].isNull()) {
    const char *value = doc["order"].as<const char *>();
    static const char *ORDERS[] = {"RGB", "RBG", "GRB", "GBR", "BRG", "BGR"};
    int at = findName(ORDERS, 6, value);
    if (at < 0) return "Unknown colour order";
    strcpy(order, ORDERS[at]);
    orderGiven = true;
  }
  if (!doc["reversed"].isNull()) reversed = doc["reversed"].as<bool>();
  if (!doc["glow"].isNull()) glow = doc["glow"].as<bool>();
  if (!doc["controllers"].isNull()) { controllers = doc["controllers"].as<bool>(); if (!controllers) everPushed = false; }   // switched off, whatever one last said stops at once
  if (!doc["doorEndsFinish"].isNull()) doorEndsFinish = doc["doorEndsFinish"].as<bool>();
  if (!doc["pauseError"].isNull()) pauseError = doc["pauseError"].as<bool>();
  if (!doc["followPrinter"].isNull()) followPrinter = doc["followPrinter"].as<bool>();
  /* Taken on any board, and used by the ones that have such a thing (outShow). Only those turn a bad one away:
     the others have always let the field pass. */
  if (!doc["stripLength"].isNull()) {
    int value;
    if (intIn(doc["stripLength"], 1, stripMax(), value)) { stripLength = value; stripLengthGiven = true; }
    else if (stripSettable()) return "The strip is at least 1 LED, and at most what the chip has memory for (strip.max in GET /api/status)";
  }
  if (!doc["ledOverride"].isNull()) {
    int value;
    if (!intIn(doc["ledOverride"], 0, stripMax(), value)) return "The number of LEDs is at least 1 and at most what the chip has memory for (strip.max in GET /api/status), or 0 for the bar's own";
    ledOverride = value;
  }
  /* More than 300 is kept apart (saveConfigNow), where 1.6 and earlier do not see it. */
  { int value;
    if (intIn(doc["longStrip"], 301, stripMax(), value)) { stripLength = value; stripLengthGiven = true; }
    if (intIn(doc["longOverride"], 301, stripMax(), value)) ledOverride = value; }
  if (!doc["split"].isNull()) { rgbSplit = doc["split"].as<bool>(); splitGiven = true; }
  if (!doc["cool"]["minutes"].isNull()) {
    int value;
    if (!intIn(doc["cool"]["minutes"], 0, 120, value)) return "Cool-down is 0-120 minutes";
    coolMinutes = value;
  }
  /* 0.7.14 had this for errors alone; it is now the error look's own limit, and still taken in this form. */
  if (!doc["error"]["minutes"].isNull()) {
    int value;
    if (!intIn(doc["error"]["minutes"], 0, 1440, value)) return "An error is shown for 0-1440 minutes (0: until it clears)";
    looks[ST_ERROR].limit = value;
  }
  if (!doc["cool"]["target"].isNull()) {
    int value;
    if (!intIn(doc["cool"]["target"], 20, 60, value)) return "Bed target is 20-60";
    coolTarget = value;
  }
  if (!doc["mode"].isNull()) {
    int at = findName(MODE_NAMES, MODE_COUNT, doc["mode"].as<const char *>());
    if (at < 0) return "Mode is status or music";
    /* Not turned away while the board is unknown: it may be a P2, and its mode is not to be lost in the meantime. */
    /* Every board takes Music mode since 1.5.0: one without a microphone dances to sound from a bar in its group, and follows the printer while none is coming. Turning it away also refused a whole change sent from a linked bar. */
    mode = at;
  }
  if (!doc["music"]["sensitivity"].isNull()) {
    int at = findName(SENS_NAMES, SENS_COUNT, doc["music"]["sensitivity"].as<const char *>());
    if (at < 0) return "Sensitivity is low, medium, high or auto";
    sensitivity = at;
  }
  if (!doc["music"]["idle"].isNull()) musicIdle = doc["music"]["idle"].as<bool>();
  if (!doc["music"]["style"].isNull()) {
    const int at = findName(MS_NAMES, MS_COUNT, doc["music"]["style"].as<const char *>());
    if (at < 0) return "Music style is meter, pulse, wave, centre, flow, ripple, sparkle or glow";
    musicStyle = at;
  }
  if (!doc["music"]["colours"].isNull()) {
    const int at = findName(MC_NAMES, MC_COUNT, doc["music"]["colours"].as<const char *>());
    if (at < 0) return "Music colours are meter, across, cycle or own";
    musicColours = at;
  }
  if (!doc["music"]["colour"].isNull() && !parseColour(doc["music"]["colour"].as<const char *>(), musicC1)) return "Music colour is #RRGGBB";
  if (!doc["music"]["speed"].isNull()) {
    int value;
    if (!intIn(doc["music"]["speed"], 1, 100, value)) return "Music speed is 1-100";
    musicSpeed = value;
  }
  if (!doc["music"]["colour2"].isNull() && !parseColour(doc["music"]["colour2"].as<const char *>(), musicC2)) return "Second music colour is #RRGGBB";
  if (!doc["musicPart"].isNull()) {
    const int at = findName(MP_NAMES, MP_COUNT, doc["musicPart"].as<const char *>());
    if (at < 0) return "The part to follow is auto, whole, bass, mids or highs";
    musicPart = at;
  }
  JsonObjectConst states = doc["states"].as<JsonObjectConst>();
  for (JsonPairConst pair : states) {
    int at = findName(ST_NAMES, ST_OFF, pair.key().c_str());
    if (at < 0) return "Unknown state";
    JsonVariantConst one = pair.value();
    if (!one["colour"].isNull()) {
      uint32_t colour;
      if (!parseColour(one["colour"].as<const char *>(), colour)) return "Colour must be #RRGGBB";
      looks[at].colour = colour;
    }
    /* An automatic second colour is stored as the colour it worked out, with colour2Auto beside it. The flag is what keeps it automatic after a restart; a colour2 that is not the first colour's partner is one somebody chose, and wins. */
    uint32_t partner;
    if (one["colour2None"].as<bool>() && one["colour2"].isNull()) looks[at].colour2 = NONE;
    else if (one["colour2None"].as<bool>() && strcasecmp(one["colour2"] | "", colourText(looks[at].colour).c_str()) == 0) looks[at].colour2 = NONE;
    else if (one["colour2Auto"].as<bool>() && (one["colour2"].isNull() || (parseColour(one["colour2"].as<const char *>(), partner) && partner == partnerOf(looks[at].colour)))) {
      looks[at].colour2 = AUTO;
    } else if (!one["colour2"].isNull()) {
      const char *text = one["colour2"].as<const char *>();
      uint32_t colour;
      if (text && strcasecmp(text, "auto") == 0) looks[at].colour2 = AUTO;
      else if (text && strcasecmp(text, "none") == 0) looks[at].colour2 = NONE;
      else if (parseColour(text, colour)) looks[at].colour2 = colour;
      else return "Second colour must be #RRGGBB, auto or none";
    }
    if (!one["effect"].isNull()) {
      int fx = findName(FX_NAMES, FX_COUNT, one["effect"].as<const char *>());
      if (fx < 0) return "Unknown effect";
      looks[at].effect = fx;
    }
    if (!one["speed"].isNull()) {
      int speed;
      if (!intIn(one["speed"], 1, 100, speed)) return "Speed is 1-100";
      looks[at].speed = speed;
    }
    if (!one["level"].isNull()) {
      int level;
      if (!intIn(one["level"], 0, 100, level)) return "A state's brightness is 1-100, or 0 for the bar's";
      looks[at].level = level;
    }
    if (!one["limit"].isNull()) {
      int limit;
      if (!intIn(one["limit"], 0, 1440, limit)) return "A state is shown for 0-1440 minutes (0: as long as it lasts)";
      looks[at].limit = limit;
    }
    if (!one["on"].isNull()) looks[at].on = one["on"].as<bool>();
  }
  JsonObjectConst ek = doc["errorKinds"].as<JsonObjectConst>();
  for (JsonPairConst pair : ek) {
    int at = findName(EK_NAMES, EK_COUNT, pair.key().c_str());
    if (at < 0) return "Unknown kind of error";
    JsonVariantConst one = pair.value();
    if (!one["colour"].isNull()) {
      uint32_t colour;
      if (!parseColour(one["colour"].as<const char *>(), colour)) return "Colour must be #RRGGBB";
      kinds[at].colour = colour;
    }
    if (!one["effect"].isNull()) {
      int fx = findName(FX_NAMES, FX_COUNT, one["effect"].as<const char *>());
      if (fx < 0) return "Unknown effect";
      kinds[at].effect = fx;
    }
    if (!one["on"].isNull()) kinds[at].on = one["on"].as<bool>();
  }
  /* Last, as what follows a field that is turned away is not read: a list from a later version costs only itself. All of them or
     none: a list with something wrong in it leaves the segments there were. */
  if (!doc["segments"].isNull()) {
    JsonArrayConst list = doc["segments"].as<JsonArrayConst>();
    if (!doc["segments"].is<JsonArrayConst>() || list.size() > SEG_MAX) return "Segments are a list of 0 to 8";
    Segment parts[SEG_MAX];
    uint8_t count = 0;
    for (JsonVariantConst one : list) {
      Segment &seg = parts[count++];
      int value = 0, speed = 50;
      if (!intIn(one["leds"], 1, STRIP_BYTES / 3, value) && (count < list.size() || !one["leds"].isNull())) return "A segment has at least 1 LED (leds); the last one needs no number, it has the rest";
      const int show = one["show"].isNull() ? (int)SG_BAR : findName(SG_NAMES, SG_COUNT, one["show"].as<const char *>());
      if (show < 0) return "A segment shows bar, more, state, effect, music or off";
      const int effect = one["effect"].isNull() ? (int)FX_SOLID : findName(FX_NAMES, FX_COUNT, one["effect"].as<const char *>());
      if (effect < 0) return "Unknown effect";
      const int style = one["style"].isNull() ? (int)MS_METER : findName(MS_NAMES, MS_COUNT, one["style"].as<const char *>());
      if (style < 0) return "Music style is meter, pulse, wave, centre, flow, ripple, sparkle or glow";
      if (!one["speed"].isNull() && !intIn(one["speed"], 1, 100, speed)) return "Speed is 1-100";
      seg = {(uint16_t)value, (uint8_t)show, one["reversed"] | false, (uint8_t)effect, (uint8_t)speed, (uint8_t)style, 0xFFFFFF, AUTO};
      if (!one["colour"].isNull() && !parseColour(one["colour"].as<const char *>(), seg.colour)) return "A segment's colour is #RRGGBB";
      if (!one["colour2"].isNull() && !parseColour(one["colour2"].as<const char *>(), seg.colour2)) return "A segment's second colour is #RRGGBB";
    }
    memcpy(segments, parts, count * sizeof parts[0]);
    segCount = count;
  }
  return nullptr;
}

/* Settings are kept as a blob ("cfgb"), not a string. The settings store is
   12 KB shared with stock in the other slot, and an NVS string has to fit
   inside one 4 KB page: once no page had 1.1 KB spare, every save failed
   without a sound and each change lasted only until the next restart (an
   add-on pick kept vanishing). A blob is stored in chunks across pages, so it
   fits wherever there is room. The old "cfg" string is read once and removed
   after the first blob save, which also gives its space back.

   Since 1.2 the settings are kept in three pieces, and a save rewrites only a
   piece that changed: the looks ("cfgs"), the kinds of error ("cfge"), and the
   rest ("cfgb"). The store writes the new copy of a blob before it lets go of
   the old one, so a save needs room for a second copy of what it rewrites. As
   one 1.1 KB blob that was 37 entries, and a bar with a stray record from
   other firmware ran out (Dark when the printer's light is off came back off
   after a restart); a change to the schedule now rewrites about 10. The rest
   keeps the name "cfgb", so a build from before 1.2 (going back, or a failed
   trial) still finds the LED wiring, brightness and the rest; only the looks
   and kinds of error are new to it. "pieces" in the rest says the other two
   belong with it: a "cfgb" without it was written by an older build, and is
   the whole of the settings. */
static bool segSaveOk = true;   // the segments' own piece: where there is no room for them, the rest is still saved
static bool cfgSaveOk = true;
static String cfgSaved, cfgSavedStates, cfgSavedKinds, cfgSavedSegments;  // what the store holds, so an unchanged piece writes nothing

/* Puts one piece in the store, if it changed. An empty piece takes its key away. */
static bool savePiece(const char *key, const String &text, String &saved) {
  if (text == saved) return true;   // saved is only ever what the store took
  if (!text.length()) {
    if (prefs.isKey(key)) prefs.remove(key);
    saved = "";
    return true;
  }
  if (prefs.putBytes(key, text.c_str(), text.length()) != text.length()) return false;
  saved = text;
  return true;
}
static SemaphoreHandle_t cfgLock;   // the page, Home Assistant and the add-on task all save: one at a time
/* The looks as built, before any saved setting: a saved look keeps only what differs from these. */
static Look lookDefaults[ST_COUNT];

/* Leaves out of a look whatever matches its default, and a look that matches entirely. The settings store is 12 KB shared with stock, and the full settings (about 2.3 KB by 0.7.22) no longer fitted on some bars: "the settings store is full". Any build reads the result, since a field left out is the default it starts from. */
static void pruneLooks(JsonDocument &doc) {
  JsonObject states = doc["states"];
  for (int i = 0; i < ST_OFF; i++) {
    JsonObject one = states[ST_NAMES[i]];
    if (one.isNull()) continue;
    const Look &l = looks[i], &d = lookDefaults[i];
    if (l.colour == d.colour) one.remove("colour");
    if (l.colour2 == d.colour2) { one.remove("colour2"); one.remove("colour2Auto"); one.remove("colour2None"); }
    else if (l.colour2 == AUTO || l.colour2 == NONE) { one.remove("colour2"); if (l.colour2 == NONE) one.remove("colour2Auto"); }   // the flag alone says it
    else one.remove("colour2Auto");
    if (l.effect == d.effect) one.remove("effect");
    if (l.speed == d.speed) one.remove("speed");
    if (l.level == d.level) one.remove("level");
    if (l.limit == d.limit) one.remove("limit");
    if (l.on == d.on) one.remove("on");
    if (!one.size()) states.remove(ST_NAMES[i]);
  }
  if (!states.size()) doc.remove("states");
  JsonObject ek = doc["errorKinds"];
  for (int i = 0; i < EK_COUNT; i++) {
    JsonObject one = ek[EK_NAMES[i]];
    if (one.isNull()) continue;
    if (kinds[i].colour == kindDefaults[i].colour) one.remove("colour");
    if (kinds[i].effect == kindDefaults[i].effect) one.remove("effect");
    if (kinds[i].on == kindDefaults[i].on) one.remove("on");
    if (!one.size()) ek.remove(EK_NAMES[i]);
  }
  if (!ek.size()) doc.remove("errorKinds");
}

/* JSON as text, in one block of the right size. The library's own way into a String empties it first, room set aside included, and
   then grows it 32 characters at a time, each time needing room for the old copy and the new one. */
static String jsonText(JsonVariantConst doc) {
  struct Out : Print {
    String text;
    size_t write(uint8_t c) override { return text.concat((char)c); }
    size_t write(const uint8_t *from, size_t n) override { return text.concat((const char *)from, n) ? n : 0; }
  } out;
  const size_t size = measureJson(doc);
  if (out.text.reserve(size)) serializeJson(doc, out);
  if (out.text.length() != size) out.text = String();   // no room: nothing, never a part
  return out.text;
}

static void saveConfigNow() {
  JsonDocument doc;
  configToJson(doc.to<JsonObject>());
  /* configToJson gives the page the settings this board has; the store also keeps the ones it was given for another. */
  if (!stripSettable() && stripLengthGiven) doc["stripLength"] = stripLength;
  if (!isRgb() && splitGiven) doc["split"] = rgbSplit;
  if (!ledOverride) doc.remove("ledOverride");
  if (!segCount) doc.remove("segments");
  /* 1.6 and earlier turn a number over 300 away, and with it every setting read after it. They are told 300, so a bar that goes
     back to one keeps its settings; the real number is beside it for this version. */
  if (!doc["stripLength"].isNull() && stripLength > 300) { doc["longStrip"] = stripLength; doc["stripLength"] = 300; }
  if (ledOverride > 300) { doc["longOverride"] = ledOverride; doc["ledOverride"] = 300; }
  pruneLooks(doc);
  String states, kinds, parts, text;
  const bool someStates = doc["states"].size(), someKinds = doc["errorKinds"].size(), someParts = doc["segments"].size();
  if (someStates) states = jsonText(doc["states"]);
  if (someKinds) kinds = jsonText(doc["errorKinds"]);
  if (someParts) parts = jsonText(doc["segments"]);
  doc.remove("states");
  doc.remove("errorKinds");
  doc.remove("segments");
  doc["pieces"] = 1;
  text = jsonText(doc);
  /* Memory ran out on the way: what is stored stays as it was. A part of the settings saved as the whole would lose the rest. */
  if (doc.overflowed() || !text.length() || (someStates && !states.length()) || (someKinds && !kinds.length()) || (someParts && !parts.length())) { cfgSaveOk = false; return; }
  doc.clear();
  /* The looks and kinds first: until the rest is rewritten with "pieces" in it, a restart still reads the old whole copy. */
  bool ok = savePiece("cfgs", states, cfgSavedStates) && savePiece("cfge", kinds, cfgSavedKinds);
  if (ok && text != cfgSaved) {
    ok = prefs.putBytes("cfgb", text.c_str(), text.length()) == text.length();
    if (!ok && prefs.isKey("cfg")) {
      // Not enough room while the old string still sits there: drop it and try again, and put it back if that fails too.
      const String old = prefs.getString("cfg", "");
      prefs.remove("cfg");
      ok = prefs.putBytes("cfgb", text.c_str(), text.length()) == text.length();
      if (!ok) prefs.putString("cfg", old);
    }
    if (ok) {
      if (prefs.isKey("cfg")) prefs.remove("cfg");
      cfgSaved = text;
    }
  }
  /* The segments (1.7) can be as long as all the rest: last, so where they do not fit it is they that are missing, and apart, so
     a change of brightness does not need room for them. */
  segSaveOk = savePiece("cfgp", parts, cfgSavedSegments);
  cfgSaveOk = ok;
}
static void saveConfig() {
  if (cfgLock) xSemaphoreTake(cfgLock, portMAX_DELAY);
  saveConfigNow();
  if (cfgLock) xSemaphoreGive(cfgLock);
}

static String readBlob(const char *key) {
  const size_t size = prefs.isKey(key) ? prefs.getBytesLength(key) : 0;
  if (!size) return "";
  std::unique_ptr<char[]> buf(new char[size + 1]);
  prefs.getBytes(key, buf.get(), size);
  buf[size] = 0;
  return String(buf.get());
}

static void loadConfig() {
  String text = readBlob("cfgb");
  if (!text.length()) text = prefs.getString("cfg", "");
  if (!text.length()) return;
  JsonDocument doc;
  if (deserializeJson(doc, text)) return;
  /* Pieces (1.2): the looks and kinds of error are kept apart. A whole copy from an older build is read as it is, and the next save splits it. */
  if (doc["pieces"].as<int>() == 1) {
    cfgSaved = text;
    cfgSavedStates = readBlob("cfgs");
    cfgSavedKinds = readBlob("cfge");
    JsonDocument part;
    if (cfgSavedStates.length() && !deserializeJson(part, cfgSavedStates)) doc["states"] = part.as<JsonVariantConst>();
    if (cfgSavedKinds.length() && !deserializeJson(part, cfgSavedKinds)) doc["errorKinds"] = part.as<JsonVariantConst>();
    cfgSavedSegments = readBlob("cfgp");
    if (cfgSavedSegments.length() && !deserializeJson(part, cfgSavedSegments)) doc["segments"] = part.as<JsonVariantConst>();
    doc.remove("pieces");
  } else {
    /* Different from anything a save makes now, so the first save writes every piece. */
    cfgSaved = text;
    cfgSavedStates = cfgSavedKinds = cfgSavedSegments = "\x01";
  }
  /* A field at a time, and a look at a time, so one this build does not know (stored by a newer one, before going back to this) costs only itself, not every field after it. */
  for (JsonPairConst field : doc.as<JsonObjectConst>()) {
    if (!strcmp(field.key().c_str(), "states")) {
      for (JsonPairConst state : field.value().as<JsonObjectConst>()) {
        JsonDocument one;
        one["states"][state.key()] = state.value();
        applyConfig(one.as<JsonVariantConst>());
      }
    } else {
      JsonDocument one;
      one[field.key()] = field.value();
      applyConfig(one.as<JsonVariantConst>());
    }
  }
}

/* ---------------------------------------------------- printer link -- */

/**
 * The bar's own link to a Bambu printer, for running without a controller.
 *
 * Bambu printers publish their state over MQTT on the LAN: TLS on port 8883,
 * user "bblp", the printer's access code as the password, topic
 * device/<serial>/report. Measured on an X2D (November 2026): one message a
 * second, 31,712 bytes each. That is far too big to hold in a buffer on this
 * chip beside a TLS session, and an ordinary MQTT library would either need
 * the whole message in memory or silently drop it. So the client here is a
 * small one of its own that reads the message as a stream and picks out the
 * four values the bar needs as they go past, in a few hundred bytes of RAM
 * whatever size the printer's message is.
 *
 * The certificate is not checked: the printer's is self-issued, the link is
 * on the LAN, and the access code is what authenticates it — the same
 * arrangement the stock firmware and every LAN client has.
 */
static String prIp, prSerial, prCode;
static char prProduct[32];   // what the printer calls itself ("Bambu Lab X2D"), "" until it has said; under prLock
/* Bambu Lab printers on this network, as they announce themselves: every few seconds each broadcasts to UDP port 2021
   its address, serial, model code and the name its owner gave it. Heard here, so pairing needs only the access code.
   Read and written in loop() only (the web handlers run there too). */
struct FoundPrinter { uint32_t ip; char serial[21]; char name[33]; char model[9]; uint32_t seenAt; };
static FoundPrinter foundPr[4];
static int findSock = -1;
static bool foundFresh(const FoundPrinter &f) { return f.seenAt && millis() - f.seenAt < 30000; }
static void listenForPrinters() {
  if (findSock < 0) {
    if (WiFi.status() != WL_CONNECTED) return;
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return;
    sockaddr_in at = {};
    at.sin_family = AF_INET; at.sin_port = htons(2021); at.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (sockaddr *)&at, sizeof at) < 0) { close(fd); return; }
    findSock = fd;
  }
  static char buf[640];
  for (int n = 0; n < 4; n++) {   // a few at most each pass; the rest wait for the next
    sockaddr_in from = {};
    socklen_t fromLen = sizeof from;
    const int got = recvfrom(findSock, buf, sizeof buf - 1, MSG_DONTWAIT, (sockaddr *)&from, &fromLen);
    if (got <= 0) return;
    buf[got] = 0;
    if (!strstr(buf, "urn:bambulab-com:device:3dprinter")) continue;
    FoundPrinter f = {};
    f.ip = from.sin_addr.s_addr;
    char *keep = nullptr;
    for (char *line = strtok_r(buf, "\r\n", &keep); line; line = strtok_r(nullptr, "\r\n", &keep)) {
      char *colon = strchr(line, ':');
      if (!colon) continue;
      *colon = 0;
      const char *v = colon + 1;
      while (*v == ' ') v++;
      if (!strcasecmp(line, "USN")) strlcpy(f.serial, v, sizeof f.serial);
      else if (!strcasecmp(line, "DevName.bambu.com")) strlcpy(f.name, v, sizeof f.name);
      else if (!strcasecmp(line, "DevModel.bambu.com")) strlcpy(f.model, v, sizeof f.model);
      else if (!strcasecmp(line, "Location")) { IPAddress a; if (a.fromString(v)) f.ip = (uint32_t)a; }
    }
    const size_t len = strlen(f.serial);
    if (len < 8 || len > 20) continue;
    f.seenAt = millis() | 1;
    int slot = 0;
    for (int i = 0; i < 4; i++) {
      if (!strcmp(foundPr[i].serial, f.serial)) { slot = i; break; }
      // otherwise the slot that has gone quiet longest
      if (!foundFresh(foundPr[i]) || millis() - foundPr[i].seenAt > millis() - foundPr[slot].seenAt) slot = i;
    }
    foundPr[slot] = f;
  }
}
static const FoundPrinter *foundAt(uint32_t ip) {
  for (const auto &f : foundPr) if (foundFresh(f) && f.ip == ip) return &f;
  return nullptr;
}
static const FoundPrinter *foundSerial(const String &serial) {
  for (const auto &f : foundPr) if (foundFresh(f) && serial.equalsIgnoreCase(f.serial)) return &f;
  return nullptr;
}
static SemaphoreHandle_t prLock;              // the strings above and the two below are read by the link's task and written by the web handler
/* Which kind of printer: Bambu (MQTT, above) or Klipper (Moonraker's HTTP API). For Klipper, prIp is the host, prCode an optional Moonraker API key, prSerial unused. */
enum PrinterKind : uint8_t { PR_BAMBU, PR_KLIPPER };
static uint8_t prKind = PR_BAMBU;
static uint16_t prPort = 7125;
static volatile bool prRestart = false;       // settings changed: drop the link and start again
/* Set while a firmware download runs: two TLS sessions at once leave the chip
   too little memory to be sure of finishing the one that matters. */
static volatile bool prPaused = false;
/* Set for the few seconds an add-on or update download needs the memory the printer link's secure session holds. */
static volatile bool prHold = false;
static volatile uint32_t prHeldAt = 0;   // when the printer link was last let go for a download: the bar keeps showing what it showed
static volatile bool prHoldAck = false;      // the printer task has dropped its secure session and is waiting: the memory is free now
static volatile bool prConnected = false;
static volatile uint32_t prDownSince = 0;   // when the saved address stopped answering at all (no connection, or no answer to the sign-in); 0 while it answers
static char prError[48] = "";
static char prGcode[12] = "";                 // RUNNING, PAUSE, FINISH, IDLE, FAILED, PREPARE ...
/* A Bambu print stopped by hand also ends FAILED; only print_error says it was cancelled. */
static volatile bool prCancelled = false;
/* Whether a Bambu printer has said anything but FAILED since the bar started, or was paired with it. It goes on saying FAILED until
   the next print, a day later or after a print that was cancelled (by then without the code that says so), so a bar started
   meanwhile flashed Error for something long over. Only a failure that came while the bar was watching is one to show. */
static volatile bool prSaidOther = false;
/* The error code the printer is reporting (print.print_error), 0 none. Kept through a pause even if the printer goes back to 0, until the print is running again. */
static volatile uint32_t prFault = 0;
static volatile bool klFault = false;   // Klipper says it is shut down or in error
/* Which kind of error a Bambu code is. The kinds are not the code's first digits (0300 holds spaghetti, runout and heater faults alike), so the ones that matter are named one by one, from Bambu's own list of print_error codes; 07xx and 18xx are all filament and AMS. Anything else is just an error. */
static ErrKind faultKind(uint32_t code) {
  switch (code) {
    case 0: return EK_NONE;
    case 0x03008002: case 0x03008003: case 0x03008017:                       // first layer (lidar), spaghetti, something left on the plate
    case 0x0C008001: case 0x0C00C003: case 0x0C00C004: case 0x0C008005: case 0x0C008009:   // the camera: first layer, spaghetti, pile-up at the chute, plate marker
      return EK_PLATE;
    case 0x03008004: return EK_FILAMENT;                                      // ran out
    case 0x03008008: case 0x03008009: case 0x03008018: case 0x0300806E: case 0x0300806F:   // heater faults
      return EK_PRINTER;
  }
  const uint8_t top = code >> 24;
  return top == 0x07 || top == 0x18 ? EK_FILAMENT : EK_NONE;
}
/* The kind of error the printer is reporting now. Klipper says only that it has shut down or is in error, which is the printer itself. */
static ErrKind errKindNow() { return prKind == PR_KLIPPER ? (klFault ? EK_PRINTER : EK_NONE) : faultKind(prFault); }
static volatile int prPercent = -1;
static volatile int klFilePercent = -1, klSlicerPercent = -1;   // Klipper's two progress numbers, the file position and the slicer's (M73), for the report only
static volatile float prBed = NAN;
static volatile uint32_t prLastMsgAt = 0;
static const uint32_t PRINTER_STALE_MS = 30000;

static void prSetError(const char *text) { strlcpy(prError, text, sizeof prError); }

/**
 * Stream scanner: reads the printer's JSON one character at a time, keeping
 * only the path to where it is (the key of each open container) and the few
 * values the bar needs. The path is what tells a tray's "id" from an AMS
 * unit's, so the loaded filament can be found without holding the message.
 *
 * Filament, as Bambu Studio numbers it: every AMS tray has a global id, ams_id * 4 + slot for a
 * regular AMS, the unit's own id (128-135) for an AMS HT, 254/255 for the
 * external spools. A single-nozzle printer says which is loaded in
 * ams.tray_now. A dual-nozzle one (H2D, X2D) cannot say it in one number, so
 * each nozzle reports its own in device.extruder.info[].snow, encoded
 * (ams_id << 8) | slot with 0xFFFF for empty, and bit 8 of
 * device.extruder.state is the nozzle in use.
 */
static struct {
  bool inString, escaped, tooLong, hadString, awaiting, capturing, valueIsString;
  char text[24]; uint8_t length;           // the string just read; a key if a colon follows (room for "nozzle_target_temper", 20)
  char key[24];                            // the key whose value comes next
  char value[32]; uint8_t valueLength;   // room for a printer's own name, "Bambu Lab H2D Pro"
  char path[8][14]; uint8_t depth;         // the key of each open container, "" for an array element
  uint16_t overflow;                       // containers open below the eighth level: counted only, so their closes do not unwind the levels above
  char gcode[12]; int percent; float bed; bool gotGcode, gotPercent, gotBed;
  int trayNow; bool gotTrayNow;
  int extState; bool gotExtState;
  /* The tray, AMS unit or nozzle being read, until its object closes. */
  int slotId; uint32_t slotColour; bool slotHasColour; char slotType[10];
  int unitId; uint8_t unitCount; int unitSlot[4]; uint32_t unitColour[4]; bool unitHas[4]; char unitType[4][10];
  int extId, extSnow;
  /* 0.7.16: how much is left on each spool, the AMS's dryness, the time left and the temperatures. -2: not in this message. */
  int slotRemain; int unitRemain[4]; int unitHumid, unitHumidRaw;
  int timeLeft; float nozzle, nozzleTarget, bedTarget, chamber, chamberTarget;
  bool gotTimeLeft, gotNozzle, gotNozzleTarget, gotBedTarget, gotChamber, gotChamberTarget;
  uint32_t ctc; bool gotCtc;   // newer printers' own place for the chamber's temperature
  int stage; bool gotStage;   // 0.7.19: print.stg_cur, what the printer is doing (levelling, heating the bed...)
  int layer; bool gotLayer;   // 0.7.25: print.layer_num, 0 until the first layer starts
  uint32_t printError; bool gotPrintError;
  uint32_t stat; bool gotStat; long long homeFlag; bool gotHomeFlag;   // 0.7.25: where printers with a door sensor say whether the door is open
  /* 1.1: print.lights_report, one entry per light: {"node": "chamber_light", "mode": "on"}. Some printers have two chamber lights. */
  char lightNode[24]; char lightMode[12]; bool gotLight, lightOn;
  /* The answer to "get_version": one entry per part of the printer (the printer itself is "ota", then each AMS and add-on), with its own name. */
  bool modIsOta; char modName[32]; char product[32]; bool gotProduct;
} scan;

/* What the printer has said about its filament, kept between messages: printers send only what changed. */
struct FilamentTray { int16_t tray; uint32_t colour; char type[10]; int8_t remain; };   // remain: percent left, -1 not known
static FilamentTray filTrays[26];   // 16 AMS trays, 8 in AMS HT units, 2 external spools
static uint8_t filTrayCount = 0;
static volatile int prTrayNow = -1;          // -1 never heard
static volatile int prActiveExt = 0;
static int prSnow[2] = {-1, -1};             // -1 never heard; 0xFFFF empty
static bool prSnowSeen = false;

static void filRemember(int tray, uint32_t colour, bool has, const char *type, int remain = -2) {
  for (int i = 0; i < filTrayCount; i++)
    if (filTrays[i].tray == tray) {
      if (!has) { filTrays[i] = filTrays[--filTrayCount]; return; }   // an emptied tray is forgotten
      filTrays[i].colour = colour; strlcpy(filTrays[i].type, type, sizeof filTrays[i].type);
      if (remain != -2) filTrays[i].remain = constrain(remain, -1, 100);
      return;
    }
  if (!has || filTrayCount >= sizeof filTrays / sizeof filTrays[0]) return;
  filTrays[filTrayCount].tray = tray; filTrays[filTrayCount].colour = colour;
  strlcpy(filTrays[filTrayCount].type, type, sizeof filTrays[filTrayCount].type);
  filTrays[filTrayCount].remain = remain == -2 ? -1 : constrain(remain, -1, 100);
  filTrayCount++;
}

/* Each AMS unit's dryness, kept between messages like the trays. level: the printer's 1 (wet) to 5 (dry); raw: relative humidity in percent, from units that send it. -1: not known. */
struct AmsUnit { int16_t id; int8_t level; int8_t raw; };
static AmsUnit amsUnits[12];
static uint8_t amsCount = 0;
static void amsRemember(int id, int level, int raw) {
  if (id < 0 || (level < 0 && raw < 0)) return;
  int i = 0;
  while (i < amsCount && amsUnits[i].id != id) i++;
  if (i == amsCount) {
    if (amsCount >= sizeof amsUnits / sizeof amsUnits[0]) return;
    amsUnits[amsCount++] = {(int16_t)id, -1, -1};
  }
  if (level >= 0) amsUnits[i].level = constrain(level, 0, 5);
  if (raw >= 0) amsUnits[i].raw = constrain(raw, 0, 100);
}
static volatile int prTimeLeft = -1;                  // minutes left on the print, -1 not known
/* Bambu: the stage the printer says it is at (print.stg_cur), -1 not known. Klipper: 1 while a print has started but not yet extruded (print_duration still 0), else 0. */
static volatile int prStage = -1;
static volatile int prLayer = -1;    // the layer the print is on, -1 not known
static volatile int8_t prDoor = -1;  // 1 the printer's door is open, 0 shut, -1 not known (no sensor, or not said yet)
static volatile int8_t prLight = -1; // 1 the printer's chamber light is on, 0 off, -1 not known (not a Bambu printer, or not said yet)
static volatile float prNozzle = NAN, prNozzleTarget = NAN, prBedTarget = NAN, prChamber = NAN;
static volatile float prChamberTarget = NAN; // what the printer's chamber heater is set to, 0 when it is off; NAN: not said, or a Klipper printer with no such heater
static volatile float prChamberHeater = NAN; // Klipper: what the chamber heater's own sensor reads, where that is another one than the chamber's
static bool prCtcSeen = false;   // Bambu: the printer has given its chamber's temperature in device.ctc, which then counts over chamber_temper

/* "F72323FF" is colour then alpha; an alpha of 00 (or no colour) is an empty tray. */
static bool trayColour(const char *text, uint32_t &out) {
  if (strlen(text) < 6) return false;
  char hex[7]; memcpy(hex, text, 6); hex[6] = 0;
  if (strspn(hex, "0123456789abcdefABCDEF") != 6) return false;
  if (strlen(text) >= 8 && text[6] == '0' && text[7] == '0') return false;
  out = strtoul(hex, nullptr, 16);
  return true;
}

static const char *scanUp(int n) { return scan.depth >= n ? scan.path[scan.depth - n] : "\x01"; }

static void scanReset() { memset(&scan, 0, sizeof scan); scan.slotId = scan.unitId = scan.extId = scan.extSnow = -1; scan.slotRemain = -2; scan.unitHumid = scan.unitHumidRaw = -1; }

static void scanFinish() {
  scan.value[scan.valueLength] = 0;
  scan.capturing = false;
  if (scan.overflow) { scan.key[0] = 0; return; }   // nothing the bar reads is that deep, and the path no longer says where it is
  const char *k = scan.key, *v = scan.value;
  const char *p1 = scanUp(1), *p2 = scanUp(2), *p3 = scanUp(3);
  /* The printer's own name, from the part of the version answer that is the printer itself. Parts can list "name" before or after "product_name". */
  if (!strcmp(p2, "module") && !strcmp(p3, "info")) {
    if (!strcmp(k, "name")) scan.modIsOta = !strcmp(v, "ota");
    else if (!strcmp(k, "product_name")) strlcpy(scan.modName, v, sizeof scan.modName);
    if (scan.modIsOta && scan.modName[0]) { strlcpy(scan.product, scan.modName, sizeof scan.product); scan.gotProduct = true; }
    return;
  }
  if (!strcmp(k, "gcode_state")) { strlcpy(scan.gcode, v, sizeof scan.gcode); scan.gotGcode = true; }
  else if (!strcmp(k, "mc_percent")) { scan.percent = atoi(v); scan.gotPercent = true; }
  else if (!strcmp(k, "bed_temper")) { scan.bed = atof(v); scan.gotBed = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "mc_remaining_time")) { scan.timeLeft = atoi(v); scan.gotTimeLeft = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "nozzle_temper")) { scan.nozzle = atof(v); scan.gotNozzle = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "nozzle_target_temper")) { scan.nozzleTarget = atof(v); scan.gotNozzleTarget = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "bed_target_temper")) { scan.bedTarget = atof(v); scan.gotBedTarget = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "chamber_temper")) { scan.chamber = atof(v); scan.gotChamber = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "ctt")) { scan.chamberTarget = atof(v); scan.gotChamberTarget = true; }
  /* The H2 series, X2D and P2S: device.ctc.info.temp, the temperature in the low 16 bits and the target in the high ones. */
  else if (!strcmp(k, "temp") && !strcmp(p1, "info") && !strcmp(p2, "ctc")) { scan.ctc = strtoul(v, nullptr, 10); scan.gotCtc = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "stg_cur")) { scan.stage = atoi(v); scan.gotStage = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "layer_num")) { scan.layer = atoi(v); scan.gotLayer = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "print_error")) { scan.printError = strtoul(v, nullptr, 10); scan.gotPrintError = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "stat")) { scan.stat = strtoul(v, nullptr, 16); scan.gotStat = true; }
  else if (!strcmp(p1, "print") && !strcmp(k, "home_flag")) { scan.homeFlag = strtoll(v, nullptr, 10); scan.gotHomeFlag = true; }
  else if (!strcmp(k, "tray_now") && !strcmp(p1, "ams")) { scan.trayNow = atoi(v); scan.gotTrayNow = true; }
  else if (!strcmp(k, "state") && !strcmp(p1, "extruder")) { scan.extState = atoi(v); scan.gotExtState = true; }
  /* A light: an element of print.lights_report. */
  else if (!p1[0] && !strcmp(p2, "lights_report")) {
    if (!strcmp(k, "node")) strlcpy(scan.lightNode, v, sizeof scan.lightNode);
    else if (!strcmp(k, "mode")) strlcpy(scan.lightMode, v, sizeof scan.lightMode);
  }
  /* A tray: inside ams.ams[].tray[], or an external spool (vt_tray, or vir_slot[] on dual-nozzle printers). */
  else if ((!p1[0] && (!strcmp(p2, "tray") || !strcmp(p2, "vir_slot"))) || !strcmp(p1, "vt_tray")) {
    if (!strcmp(k, "id")) scan.slotId = atoi(v);
    else if (!strcmp(k, "tray_color")) scan.slotHasColour = trayColour(v, scan.slotColour);
    else if (!strcmp(k, "tray_type")) strlcpy(scan.slotType, v, sizeof scan.slotType);
    else if (!strcmp(k, "remain")) scan.slotRemain = atoi(v);
  }
  /* An AMS unit: an element of ams.ams[]. */
  else if (!p1[0] && !strcmp(p2, "ams")) {
    if (!strcmp(k, "id")) scan.unitId = atoi(v);
    else if (!strcmp(k, "humidity")) scan.unitHumid = atoi(v);
    else if (!strcmp(k, "humidity_raw")) scan.unitHumidRaw = atoi(v);
  }
  /* A nozzle: an element of device.extruder.info[]. */
  else if (!p1[0] && !strcmp(p2, "info") && !strcmp(p3, "extruder")) {
    if (!strcmp(k, "id")) scan.extId = atoi(v);
    else if (!strcmp(k, "snow")) scan.extSnow = atoi(v);
  }
  scan.key[0] = 0;
}

static void scanTrayDone(bool external) {
  if (scan.slotId >= 0) {
    if (external) filRemember(scan.slotId, scan.slotColour, scan.slotHasColour, scan.slotType, scan.slotRemain);
    else if (scan.unitCount < 4) {
      const int i = scan.unitCount++;
      scan.unitSlot[i] = scan.slotId; scan.unitColour[i] = scan.slotColour; scan.unitHas[i] = scan.slotHasColour; scan.unitRemain[i] = scan.slotRemain;
      strlcpy(scan.unitType[i], scan.slotType, sizeof scan.unitType[i]);
    }
  }
  scan.slotId = -1; scan.slotHasColour = false; scan.slotType[0] = 0; scan.slotRemain = -2;
}

/* A container closes: whatever it held is complete. */
static void scanClose() {
  if (scan.overflow) { scan.overflow--; return; }
  if (!scan.depth) return;
  const bool element = !scan.path[scan.depth - 1][0];
  const char *closing = scan.path[scan.depth - 1];
  scan.depth--;
  const char *p1 = scanUp(1), *p2 = scanUp(2);
  if (element && !strcmp(p1, "tray")) scanTrayDone(false);
  else if ((element && !strcmp(p1, "vir_slot")) || !strcmp(closing, "vt_tray")) scanTrayDone(true);
  else if (element && !strcmp(p1, "ams")) {
    /* The unit's id may come before or after its trays, so they are placed only once the unit is complete. */
    if (scan.unitId >= 0)
      for (int i = 0; i < scan.unitCount; i++)
        filRemember(scan.unitId >= 128 ? scan.unitId : scan.unitId * 4 + scan.unitSlot[i], scan.unitColour[i], scan.unitHas[i], scan.unitType[i], scan.unitRemain[i]);
    amsRemember(scan.unitId, scan.unitHumid, scan.unitHumidRaw);
    scan.unitId = -1; scan.unitCount = 0; scan.unitHumid = scan.unitHumidRaw = -1;
  } else if (element && !strcmp(p1, "info") && !strcmp(p2, "extruder")) {
    if (scan.extId == 0 || scan.extId == 1) { prSnow[scan.extId] = scan.extSnow; prSnowSeen = true; }
    scan.extId = scan.extSnow = -1;
  } else if (element && !strcmp(p1, "lights_report")) {
    /* Any chamber light that is not "off" counts as on ("on", or "flashing"); the work light and the rest are not the chamber's. */
    if (!strncmp(scan.lightNode, "chamber_light", 13) && scan.lightMode[0]) {
      scan.gotLight = true;
      if (strcmp(scan.lightMode, "off")) scan.lightOn = true;
    }
    scan.lightNode[0] = scan.lightMode[0] = 0;
  }
}

static void scanOpen(const char *key) {
  if (!key[0] && scan.depth && !strcmp(scan.path[scan.depth - 1], "module")) { scan.modIsOta = false; scan.modName[0] = 0; }   // the next part of the version answer
  /* Too deep to matter: nothing the bar reads lives there. It used to overwrite the eighth level's key and not count the level, so its close then unwound one that was still open, and the trays after it were read in the wrong place. */
  if (scan.depth < 8) { strlcpy(scan.path[scan.depth], key, sizeof scan.path[0]); scan.depth++; }
  else if (scan.overflow < 0xFFFF) scan.overflow++;
}

static void scanFeed(char c) {
  if (scan.capturing) {
    if (scan.valueIsString) {
      if (scan.escaped) scan.escaped = false;
      else if (c == '\\') { scan.escaped = true; return; }
      else if (c == '"') { scanFinish(); return; }
      if (scan.valueLength < sizeof scan.value - 1) scan.value[scan.valueLength++] = c;
      return;
    }
    if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\n' || c == '\r') {
      scanFinish();
      if (c == '}' || c == ']') scanClose();
      return;
    }
    if (scan.valueLength < sizeof scan.value - 1) scan.value[scan.valueLength++] = c;
    return;
  }
  if (scan.inString) {
    if (scan.escaped) scan.escaped = false;
    else if (c == '\\') scan.escaped = true;
    else if (c == '"') { scan.inString = false; scan.hadString = true; scan.text[scan.length] = 0; }
    else if (scan.length < sizeof scan.text - 1) scan.text[scan.length++] = c;
    else scan.tooLong = true;
    return;
  }
  if (c == ' ' || c == '\n' || c == '\r' || c == '\t') return;
  if (c == '"') {
    if (scan.awaiting) { scan.awaiting = false; scan.capturing = true; scan.valueIsString = true; scan.valueLength = 0; return; }
    scan.inString = true; scan.length = 0; scan.tooLong = false; scan.hadString = false;
    return;
  }
  if (c == ':') {
    /* A string followed by a colon was a key. */
    if (scan.hadString && !scan.tooLong) { strlcpy(scan.key, scan.text, sizeof scan.key); scan.awaiting = true; }
    scan.hadString = false;
    return;
  }
  scan.hadString = false;
  if (c == '{' || c == '[') { scanOpen(scan.awaiting ? scan.key : ""); scan.awaiting = false; scan.key[0] = 0; return; }
  if (c == '}' || c == ']') { scanClose(); return; }
  if (c == ',') return;
  if (scan.awaiting) {
    scan.awaiting = false;
    scan.capturing = true; scan.valueIsString = false; scan.valueLength = 0;
    scan.value[scan.valueLength++] = c;
  }
}

static bool gcodeIsRunning() { return !strcmp(prGcode, "RUNNING") || !strcmp(prGcode, "PREPARE"); }

/* Printers that send only what changed leave fields out, so each value is kept until a newer one arrives. */
static void scanCommit() {
  if (scan.gotProduct) { xSemaphoreTake(prLock, portMAX_DELAY); strlcpy(prProduct, scan.product, sizeof prProduct); xSemaphoreGive(prLock); }
  if (scan.gotGcode) strlcpy(prGcode, scan.gcode, sizeof prGcode);
  if (prGcode[0] && strcmp(prGcode, "FAILED")) prSaidOther = true;
  if (scan.gotPercent) prPercent = scan.percent;
  if (scan.gotBed) prBed = scan.bed;
  if (scan.gotTrayNow) prTrayNow = scan.trayNow;
  if (scan.gotExtState) prActiveExt = (scan.extState >> 8) & 1;
  if (scan.gotTimeLeft) prTimeLeft = scan.timeLeft;
  if (scan.gotNozzle) prNozzle = scan.nozzle;
  if (scan.gotNozzleTarget) prNozzleTarget = scan.nozzleTarget;
  if (scan.gotBedTarget) prBedTarget = scan.bedTarget;
  if (scan.gotCtc) { prCtcSeen = true; prChamber = scan.ctc & 0xFFFF; prChamberTarget = scan.ctc >> 16; }
  else if (!prCtcSeen) {
    if (scan.gotChamber) prChamber = scan.chamber;
    if (scan.gotChamberTarget) prChamberTarget = scan.chamberTarget;
  }
  if (scan.gotStage) prStage = scan.stage;
  if (scan.gotLayer) prLayer = scan.layer;
  /* 0x0300400C "the task was canceled", 0x0500400E "printing was cancelled". Printers set print_error back to 0 while still saying FAILED, so 0 changes nothing; any other error, or the next print, does. */
  if (scan.gotPrintError && scan.printError) prCancelled = scan.printError == 0x0300400C || scan.printError == 0x0500400E;
  if (gcodeIsRunning()) prCancelled = false;
  /* 0x03008001 is "paused by the user": not a problem. */
  if (scan.gotPrintError && scan.printError) prFault = scan.printError == 0x03008001 ? 0 : scan.printError;
  else if (scan.gotPrintError && gcodeIsRunning()) prFault = 0;
  static bool wasPaused = false;
  if (wasPaused && gcodeIsRunning() && !(scan.gotPrintError && scan.printError)) prFault = 0;   // resumed: the problem is dealt with
  wasPaused = !strcmp(prGcode, "PAUSE");
  /* The door: bit 23 of print.stat where the printer sends it, else of print.home_flag. */
  if (scan.gotStat) prDoor = (scan.stat >> 23) & 1;
  else if (scan.gotHomeFlag) prDoor = (scan.homeFlag >> 23) & 1;
  if (scan.gotLight) prLight = scan.lightOn;
  prLastMsgAt = millis();
}

/**
 * The filament in use, as a global tray id, or -1 for none. On a
 * dual-nozzle printer the active nozzle's own slot decides; otherwise
 * tray_now, where 255 means nothing loaded.
 */
static int filLoadedTray() {
  if (prSnowSeen) {
    const int s = prSnow[prActiveExt];
    if (s < 0 || s == 0xFFFF) return -1;
    const int ams = (s >> 8) & 255, slot = s & 255;
    if (ams == 255) return slot == 0 ? 254 : 255;
    return ams >= 128 ? ams : ams * 4 + slot;
  }
  return prTrayNow < 0 || prTrayNow == 255 ? -1 : prTrayNow;
}

static const FilamentTray *filFind(int tray) {
  for (int i = 0; i < filTrayCount; i++) if (filTrays[i].tray == tray) return &filTrays[i];
  return nullptr;
}

/* The last filament seen loaded, kept so the bar can still say it between prints (a dual-nozzle printer unloads after each one). */
static FilamentTray filLast = {-1, 0, "", -1};

static bool netRead(WiFiClientSecure &net, uint8_t *into, size_t count, uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t idleFrom = millis();
  while (got < count) {
    if (prRestart) return false;
    int ready = net.available();
    if (ready > 0) {
      int n = net.read(into + got, min((size_t)ready, count - got));
      if (n > 0) { got += n; idleFrom = millis(); continue; }
    }
    if (!net.connected()) return false;
    if (millis() - idleFrom > timeoutMs) return false;
    vTaskDelay(pdMS_TO_TICKS(4));
  }
  return true;
}

static bool netSkip(WiFiClientSecure &net, uint32_t count, uint8_t *scratch, size_t scratchSize) {
  while (count) {
    size_t n = min((size_t)count, scratchSize);
    if (!netRead(net, scratch, n, 8000)) return false;
    count -= n;
  }
  return true;
}

static size_t putString(uint8_t *at, const String &text) {
  at[0] = text.length() >> 8;
  at[1] = text.length() & 255;
  memcpy(at + 2, text.c_str(), text.length());
  return 2 + text.length();
}

static void prWait(uint32_t ms) {
  uint32_t from = millis();
  while (!prRestart && millis() - from < ms) vTaskDelay(pdMS_TO_TICKS(200));
}

/* What a Klipper printer has beyond the usual, which goes by names of its own: worked out from Moonraker's list of objects
   when the link starts, every ten minutes, and after Klipper restarts. Touched by the printer task only. */
struct KlHas {
  char chamber[48]; uint8_t chamberRank;   // the object that gives the chamber's temperature, "" for none, and how sure its name is
  char heater[48];                         // the chamber's heater, which may be another object than the one above, "" for none
  char damp[48];                           // a humidity sensor named after a dryer or a filament box, "" for none
  bool box, mmu;                           // Creality's filament system (CFS); a filament changer run by Happy Hare
};
static KlHas klHas = {};
static uint32_t klListAt = 0, klSpoolAt = 0;   // when the list, and Spoolman, are next asked
/* The spool Moonraker has as the active one in Spoolman. id 0: none. remain: percent left, -1 not known. */
static struct { int id; uint32_t colour; char type[10]; int remain; } klSpool = {0, 0, "", -1};

static void klNote(const char *name, KlHas &has) {
  if (!strcmp(name, "box")) has.box = true;
  if (!strcmp(name, "mmu")) has.mmu = true;
  const char *own = strchr(name, ' ');
  if (!own || strlen(name) >= sizeof has.chamber) return;
  const size_t kind = own++ - name;
  const auto is = [&](const char *k) { return strlen(k) == kind && !strncmp(name, k, kind); };
  char low[sizeof has.chamber];   // section names keep the capitals their owner typed
  size_t n = 0;
  for (; own[n]; n++) low[n] = tolower((uint8_t)own[n]);
  low[n] = 0;
  const auto says = [&](const char *word) { return strstr(low, word) != nullptr; };
  /* The K2 Plus has "heater_generic chamber_heater" and "temperature_sensor chamber_temp", the Snapmaker U1 "temperature_sensor cavity". */
  uint8_t rank = is("temperature_sensor") ? 3 : is("heater_generic") ? 2 : is("temperature_fan") ? 1 : 0;
  if (rank && (says("chamber") || says("cavity") || says("enclosure"))) {
    if (!strcmp(low, "chamber") || !strcmp(low, "chamber_temp") || !strcmp(low, "cavity") || !strcmp(low, "enclosure")) rank += 3;
    if (rank > has.chamberRank) { has.chamberRank = rank; strlcpy(has.chamber, name, sizeof has.chamber); }
    /* Only a heater's target says the chamber is being warmed: a temperature_fan has one too, but it is what the fan cools down to. */
    if (is("heater_generic") && !has.heater[0]) strlcpy(has.heater, name, sizeof has.heater);
  }
  /* Only one that is named for where filament is kept: the room's or the chamber's humidity says nothing about the filament. */
  if (!has.damp[0] && (is("htu21d") || is("sht3x") || is("bme280") || is("aht10")) &&
      (says("dry") || says("filament") || says("spool") || says("mmu") || says("ams") || says("box"))) strlcpy(has.damp, name, sizeof has.damp);
}

/* Moonraker's list of objects, read a character at a time: some printers have hundreds, too many to hold at once. */
struct KlListScan {
  KlHas has = {};
  char name[64]; uint8_t length = 0; bool inString = false, escaped = false;
  void feed(char c) {
    if (!inString) { if (c == '"') { inString = true; length = 0; } return; }
    if (escaped) escaped = false;
    else if (c == '\\') { escaped = true; return; }
    else if (c == '"') { inString = false; name[length] = 0; klNote(name, has); return; }
    if (length < sizeof name - 1) name[length++] = c;
  }
};

/* Models a Klipper printer's network name can say: the ones Creality and Qidi give theirs ("K1C-B24E", "K2Plus-50C1",
   "qidiplus4"), or one its owner chose ("voron-2-4"). Longer names go before the ones they start with. The network name
   itself stays on the bar: only a model from this list is ever kept, shown or sent. */
static const struct { const char *says, *model; } KL_MODELS[] = {
  {"k1max", "Creality K1 Max"}, {"k1c", "Creality K1C"}, {"k1se", "Creality K1 SE"}, {"k1", "Creality K1"},
  {"k2plus", "Creality K2 Plus"}, {"k2pro", "Creality K2 Pro"}, {"k2se", "Creality K2 SE"}, {"k2", "Creality K2"},
  {"ender3v3ke", "Creality Ender-3 V3 KE"}, {"ender3v3se", "Creality Ender-3 V3 SE"}, {"ender3v3plus", "Creality Ender-3 V3 Plus"},
  {"ender3v3", "Creality Ender-3 V3"}, {"ender5max", "Creality Ender-5 Max"}, {"crealityhi", "Creality Hi"},
  {"qidiplus4", "Qidi Plus4"}, {"qidiq1pro", "Qidi Q1 Pro"}, {"qidiq2", "Qidi Q2"}, {"qidimax4", "Qidi Max4"},
  {"xmax3", "Qidi X-Max 3"}, {"xplus3", "Qidi X-Plus 3"}, {"xsmart3", "Qidi X-Smart 3"},
  {"sv08max", "Sovol SV08 Max"}, {"sv08", "Sovol SV08"}, {"sovolzero", "Sovol Zero"}, {"sv07plus", "Sovol SV07 Plus"}, {"sv07", "Sovol SV07"},
  {"sv06plus", "Sovol SV06 Plus"}, {"sv06", "Sovol SV06"},
  {"neptune4max", "Elegoo Neptune 4 Max"}, {"neptune4plus", "Elegoo Neptune 4 Plus"}, {"neptune4pro", "Elegoo Neptune 4 Pro"}, {"neptune4", "Elegoo Neptune 4"},
  {"ad5mpro", "Flashforge AD5M Pro"}, {"ad5m", "Flashforge AD5M"}, {"ad5x", "Flashforge AD5X"},
  {"voron24r2", "Voron 2.4"}, {"voron24", "Voron 2.4"}, {"voron2", "Voron 2.4"}, {"vorontrident", "Voron Trident"}, {"trident", "Voron Trident"},
  {"voron02", "Voron 0"}, {"voron01", "Voron 0"}, {"voron0", "Voron 0"}, {"switchwire", "Voron Switchwire"},
  {"vcore4", "RatRig V-Core 4"}, {"vcore3", "RatRig V-Core 3"}, {"vminion", "RatRig V-Minion"},
};
/* Dashes, dots and capitals do not matter, but the name must stand by itself: "K2Plus-50C1" is not a Plus 5. "k1" and
   "k2" only count at the start, or after the maker's name: Elegoo's boards are called "znp-k1". */
static const char *klModelNamed(const char *host) {
  const auto part = [](char c) { return isalnum((uint8_t)c) != 0; };
  for (const auto &m : KL_MODELS) {
    for (const char *from = host; *from; from++) {
      if (!part(*from) || (from > host && part(from[-1]))) continue;
      if (strlen(m.says) == 2 && from > host && strncasecmp(host, "creality", 8) != 0) break;
      const char *at = from, *want = m.says;
      while (*at && *want) {
        if (!part(*at)) { at++; continue; }
        if (tolower((uint8_t)*at) != *want) break;
        at++; want++;
      }
      if (!*want && !part(*at)) return m.model;
    }
  }
  return nullptr;
}
static const char *klModel = nullptr;           // from KL_MODELS, nullptr for none
static bool klSovol = false, klNamed = false;   // it has the network name Sovol gives its printers; it has been asked

/* An object's name as an address takes it. */
static String klEncode(const char *name) {
  String out;
  for (; *name; name++) {
    const char c = *name;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') { out += c; continue; }
    char hex[4]; snprintf(hex, sizeof hex, "%%%02X", (uint8_t)c); out += hex;
  }
  return out;
}

/* A percentage, which Creality writes as text and others as a number; -1 for "None", "-1" or anything that is not one. */
static int klPercent(JsonVariantConst v) {
  float n = -1;
  if (v.is<float>()) n = v.as<float>();
  else if (const char *text = v.as<const char *>()) { char *end; n = strtof(text, &end); if (end == text) n = -1; }
  return n >= 0 && n <= 100 ? (int)lroundf(n) : -1;
}

/* A colour as "RRGGBB", "#RRGGBB", or Creality's "0RRGGBB". */
static bool klColour(const char *text, uint32_t &out) {
  if (!text) return false;
  if (*text == '#') text++;
  if (strlen(text) == 7 && *text == '0') text++;
  return trayColour(text, out);
}

/* What is left on a spool: what the printer says, else what Spoolman says of the one in use. */
static int klRemain(int own, bool loaded) { return own >= 0 ? own : loaded && klSpool.id ? klSpool.remain : -1; }

/* Creality's filament system: up to four units, T1 to T4, of four slots each, numbered like an AMS's. False if it says nothing. */
static bool klBox(JsonObjectConst box) {
  static const char *UNITS[4] = {"T1", "T2", "T3", "T4"};
  bool any = false;
  int now = 255;
  for (int u = 0; u < 4; u++) {
    JsonObjectConst unit = box[UNITS[u]];
    JsonArrayConst colours = unit["color_value"], left = unit["remain_len"];
    if (colours.isNull()) continue;
    any = true;
    const char *in = unit["filament"] | "";   // the letter of the slot in use, or "None"
    const int slot = strlen(in) == 1 && *in >= 'A' && *in <= 'D' ? *in - 'A' : -1;
    if (slot >= 0) now = u * 4 + slot;
    for (int i = 0; i < 4; i++) {
      uint32_t colour = 0;
      const bool has = klColour(colours[i] | "", colour);
      filRemember(u * 4 + i, colour, has, "", klRemain(klPercent(left[i]), i == slot));
    }
    /* A unit that is not there says 0 or less. */
    const int damp = klPercent(unit["dry_and_humidity"]);
    if (damp > 0) amsRemember(u, -1, damp);
  }
  if (any) prTrayNow = now;
  return any;
}

/* A filament changer run by Happy Hare. Its colours are fractions, and a gate without one has an empty name. */
static bool klMmu(JsonObjectConst mmu) {
  JsonArrayConst rgb = mmu["gate_color_rgb"], names = mmu["gate_color"], status = mmu["gate_status"], types = mmu["gate_material"], spools = mmu["gate_spool_id"];
  if (rgb.isNull()) return false;
  const int gate = !strcmp(mmu["filament"] | "", "Loaded") ? mmu["gate"] | -1 : -1;
  for (int i = 0; i < 16; i++) {
    JsonArrayConst c = rgb[i];
    const char *name = names[i] | "";
    const bool has = c.size() == 3 && *name && (status[i] | -1) != 0;
    uint32_t colour = 0;
    for (int k = 0; has && k < 3; k++) colour = colour << 8 | (uint32_t)lroundf(constrain(c[k] | 0.0f, 0.0f, 1.0f) * 255);
    const int spool = spools[i] | -1;
    filRemember(i, colour, has, types[i] | "", klRemain(-1, i == gate && (spool <= 0 || spool == klSpool.id)));
  }
  prTrayNow = gate >= 0 && gate < 16 ? gate : 255;
  return true;
}

/* A spool as Spoolman describes it. */
static void klSpoolRead(int id, JsonObjectConst spool) {
  JsonObjectConst fil = spool["filament"];
  uint32_t colour = 0xFFFFFF;   // one with no colour given is shown as white
  if (!klColour(fil["color_hex"] | "", colour)) klColour(fil["multi_color_hexes"] | "", colour);
  const float full = spool["initial_weight"] | (fil["weight"] | 0.0f), left = spool["remaining_weight"] | -1.0f;
  klSpool.colour = colour;
  strlcpy(klSpool.type, fil["material"] | "", sizeof klSpool.type);
  klSpool.remain = full > 0 && left >= 0 ? (int)lroundf(min(left / full, 1.0f) * 100) : -1;
  klSpool.id = id;
}

/* One more question to Moonraker, for the parts a printer may not have. The HTTP code, or 0 or less. */
static int klAsk(const String &base, const String &key, const char *path, const char *body, JsonDocument &doc) {
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(5000);
  if (!http.begin(net, base + path)) return 0;
  if (key.length()) http.addHeader("X-Api-Key", key);
  if (body) http.addHeader("Content-Type", "application/json");
  http.useHTTP10(true);
  const int code = body ? http.POST(String(body)) : http.GET();
  JsonDocument filter;
  filter["result"]["spool_id"] = filter["result"]["hostname"] = true;
  JsonObject spool = filter["result"]["response"].to<JsonObject>();
  spool["remaining_weight"] = spool["initial_weight"] = true;
  JsonObject fil = spool["filament"].to<JsonObject>();
  fil["weight"] = fil["material"] = fil["color_hex"] = fil["multi_color_hexes"] = true;
  const bool bad = code == 200 && deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  return bad ? 0 : code;
}

static bool klList(const String &base, const String &key) {
  klListAt = millis() + 30000;   // did not answer: again soon, going by what was known
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(5000);
  if (!http.begin(net, base + "/printer/objects/list")) return false;
  if (key.length()) http.addHeader("X-Api-Key", key);
  http.useHTTP10(true);
  bool whole = false;
  if (http.GET() == 200) {
    KlListScan list;
    uint8_t part[128];
    int left = http.getSize();   // -1 if it did not say: then to the end of the connection
    uint32_t heard = millis();
    while (left && !prRestart && millis() - heard < 5000) {
      const int ready = net.available();
      if (ready <= 0) { if (!net.connected()) break; vTaskDelay(pdMS_TO_TICKS(4)); continue; }
      const int n = net.read(part, min((size_t)ready, sizeof part));
      if (n <= 0) continue;
      heard = millis();
      for (int i = 0; i < n; i++) list.feed((char)part[i]);
      if (left > 0) left = max(0, left - n);
    }
    if (left <= 0) { klHas = list.has; klListAt = millis() + 600000; whole = true; }
  }
  http.end();
  return whole;
}

/* Which model it is, as far as its network name says. Asked along with the list. */
static void klWho(const String &base, const String &key) {
  JsonDocument info;
  if (klAsk(base, key, "/printer/info", nullptr, info) != 200) return;
  const char *host = info["result"]["hostname"] | "";
  klModel = klModelNamed(host);
  klSovol = !strcasecmp(host, "SPI-XI");
  klNamed = true;
}

/* The printer's name for the page and the usage count. What it has goes before what its network is called. nullptr: not
   known yet, "": none but Klipper. */
static const char *klName(bool tasked, float width) {
  /* A Creality K2 answers with the U1's record too, so what has the filament system, or a Creator Status on it, is not a U1. */
  if (tasked && !klHas.box && !isCreator()) return "Snapmaker U1";
  const char *named = klModel ? klModel : "";
  if (tasked && !strncmp(named, "Creality K2", 11)) return named;
  if (tasked) return width <= 200 ? nullptr : width < 280 ? "Creality K2" : width < 325 ? "Creality K2 Pro" : "Creality K2 Plus";   // as for the length of a Creator Status, below
  if (klHas.box) return !strncmp(named, "Creality", 8) ? named : "Creality";
  /* Sovol gives them all one name, and they are nowhere near the same size: 350, 500 and 152 mm. */
  if (klSovol) return width > 340 && width < 370 ? "Sovol SV08" : width > 490 && width < 530 ? "Sovol SV08 Max" : width > 140 && width < 170 ? "Sovol Zero" : "";
  return klNamed ? named : nullptr;
}

/* The active spool, for printers whose owner keeps track of them in Spoolman. */
static void klSpoolman(const String &base, const String &key) {
  klSpoolAt = millis() + 30000;
  JsonDocument status;
  const int code = klAsk(base, key, "/server/spoolman/status", nullptr, status);
  if (code <= 0) return;
  const int id = code == 200 ? status["result"]["spool_id"] | 0 : 0;
  if (code != 200) klSpoolAt = millis() + 600000;   // Moonraker is not set up for it
  if (id <= 0) { klSpool.id = 0; return; }
  if (id != klSpool.id) klSpool.id = 0;             // another spool: nothing is known of it until Spoolman says
  char body[96];
  snprintf(body, sizeof body, "{\"request_method\":\"GET\",\"path\":\"/v1/spool/%d\",\"use_v2_response\":true}", id);
  JsonDocument answer;
  if (klAsk(base, key, "/server/spoolman/proxy", body, answer) != 200) return;
  JsonObjectConst spool = answer["result"]["response"];
  if (!spool.isNull()) klSpoolRead(id, spool);
}

/* Everything above, from the answer to one poll. */
static void klExtras(JsonObjectConst st, int headIdx) {
  JsonVariantConst chamber = st[klHas.chamber]["temperature"];
  prChamber = klHas.chamber[0] && chamber.is<float>() ? chamber.as<float>() : NAN;
  JsonVariantConst target = st[klHas.heater]["target"];
  prChamberTarget = klHas.heater[0] && target.is<float>() ? target.as<float>() : NAN;
  JsonVariantConst own = st[klHas.heater]["temperature"];
  prChamberHeater = klHas.heater[0] && own.is<float>() ? own.as<float>() : NAN;
  if (klHas.damp[0]) amsRemember(0, -1, klPercent(st[klHas.damp]["humidity"]));
  /* What is loaded: from Creality's filament system, a Snapmaker U1's own record, Happy Hare, or else the active spool in
     Spoolman, as the external spool. Only one of them, so they do not write over each other. */
  JsonObjectConst task = st["print_task_config"];
  const bool tasked = !task.isNull() && task.size();
  const char *name = klName(tasked, st["toolhead"]["axis_maximum"][0] | 0.0f);
  if (name && !prRestart && strcmp(prProduct, name) != 0) {
    xSemaphoreTake(prLock, portMAX_DELAY); strlcpy(prProduct, name, sizeof prProduct); xSemaphoreGive(prLock);
    prefs.putString("pmodel", name);   // for the usage count, should the printer be off when it goes
  }
  if (klHas.box && klBox(st["box"])) return;
  if (tasked) {
    JsonArrayConst colours = task["filament_color_rgba"], exists = task["filament_exist"], types = task["filament_type"];
    for (int i = 0; i < 4; i++) {
      uint32_t colour = 0;
      const char *type = types[i] | "";
      if (!strcmp(type, "NONE")) type = "";
      const bool has = (exists[i] | false) && trayColour(colours[i] | "", colour);
      filRemember(i, colour, has, type, klRemain(-1, i == headIdx));
    }
    prTrayNow = headIdx >= 0 && headIdx < 4 ? headIdx : 255;
    return;
  }
  if (klHas.mmu && klMmu(st["mmu"])) return;
  filRemember(254, klSpool.colour, klSpool.id != 0, klSpool.type, klSpool.remain);
  prTrayNow = klSpool.id ? 254 : 255;
}

/**
 * A Creality K2 heats, levels and calibrates before it says the print has begun: print_stats stays "standby", or as the
 * last print left it, until then. What gives it away is Klipper being at work (idle_timeout "Printing": moving, or a
 * command running) with the bed set to heat. At work alone is not enough: moving the head by hand or loading filament
 * is that too. Kept through the short rests between two steps, but never once the bed is turned off.
 * Levelling by hand with the bed hot looks the same from here.
 */
static const uint32_t K2_PREP_REST_MS = 20000;
static bool klK2Preparing(JsonObjectConst st, const char *ps) {
  static uint32_t workedAt = 0;   // when it was last seen preparing, 0 while it is not
  const bool k2 = isCreator() || (klHas.box && st["print_task_config"].size());
  const bool between = !strcmp(ps, "standby") || !strcmp(ps, "complete") || !strcmp(ps, "cancelled");
  const bool bedOn = (st["heater_bed"]["target"] | 0.0f) > 0;
  if (!k2 || !between || !bedOn) { workedAt = 0; return false; }
  if (!strcmp(st["idle_timeout"]["state"] | "", "Printing")) workedAt = millis() | 1;
  else if (workedAt && millis() - workedAt > K2_PREP_REST_MS) workedAt = 0;
  return workedAt != 0;
}

/* A Creality printer, K1 or K2 series and the rest: it has Creality's filament system, a Creator Status on it, or a network name that says so. */
static bool klCreality() { return klHas.box || isCreator() || (klModel && !strncmp(klModel, "Creality", 8)); }

/**
 * Klipper, through Moonraker: one small query every two seconds, mapped onto
 * the same words the Bambu link uses (RUNNING, PAUSE, FINISH, FAILED, IDLE) so
 * the cool-down and everything after it is shared. Moonraker's query answer
 * is a few hundred bytes, so plain polling is simpler and lighter here than
 * holding its websocket open. Klipper itself shut down or in error counts as
 * an error on the bar: the printer cannot print in that state.
 */
static void klipperPoll(const String &host, uint16_t port, const String &key) {
  String address = host;
  /* The HTTP client does not look up .local names itself; mDNS does. */
  if (endsWithLocal(host)) {
    IPAddress found = MDNS.queryHost(host.substring(0, host.length() - 6), 2000);
    if (found == IPAddress()) { prConnected = false; prSetError("Could not find that .local name"); prWait(10000); return; }
    address = found.toString();
  }
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(5000);
  const String base = "http://" + address + ":" + String(port);
  if ((int32_t)(millis() - klListAt) >= 0 && klList(base, key)) klWho(base, key);
  if ((int32_t)(millis() - klSpoolAt) >= 0) klSpoolman(base, key);
  String url = base +
    "/printer/objects/query?webhooks=state&print_stats=state,print_duration&display_status=progress&virtual_sdcard=progress&heater_bed=temperature,target"
    /* The head in use, and every head a printer may have: the Snapmaker U1 has four, extruder to extruder3. Klipper answers
       an object a printer does not have with an empty one, so asking for all of them costs a single printer nothing. */
    "&toolhead=extruder,axis_maximum&extruder=temperature,target&extruder1=temperature,target&extruder2=temperature,target&extruder3=temperature,target"
    /* The Snapmaker U1's own record of what is loaded in each of its four heads. Its presence is also how a U1 is known. */
    "&print_task_config=filament_color_rgba,filament_exist,filament_type";
  const bool oneChamber = !strcmp(klHas.chamber, klHas.heater);   // the heater's own sensor is the chamber's: asked for once
  if (klHas.chamber[0]) url += "&" + klEncode(klHas.chamber) + (oneChamber ? "=temperature,target" : "=temperature");
  if (klHas.heater[0] && !oneChamber) url += "&" + klEncode(klHas.heater) + "=temperature,target";
  if (klHas.damp[0]) url += "&" + klEncode(klHas.damp) + "=humidity";
  if (klHas.box) url += "&box=T1,T2,T3,T4";
  if (klHas.mmu) url += "&mmu=gate,filament,gate_color,gate_color_rgb,gate_status,gate_material,gate_spool_id";
  if (klHas.box || isCreator()) url += "&idle_timeout=state";   // for klK2Preparing
  if (!http.begin(net, url)) { prConnected = false; prSetError("That address does not work"); prWait(15000); return; }
  if (key.length()) http.addHeader("X-Api-Key", key);
  http.useHTTP10(true);   // the answer is read straight off the connection below, which a chunked HTTP/1.1 reply would garble
  const int code = http.GET();
  if (code <= 0) { http.end(); prConnected = false; prSetError("Klipper not reachable"); prWait(10000); return; }
  if (code == 401 || code == 403) { http.end(); prConnected = false; prSetError("Moonraker wants an API key"); prWait(30000); return; }
  if (code != 200) {
    klListAt = millis();   // Klipper restarting, perhaps with other settings
    http.end(); prConnected = false;
    char text[40]; snprintf(text, sizeof text, "Moonraker answered %d", code); prSetError(text);
    prWait(10000); return;
  }
  JsonDocument filter;
  filter["result"]["status"] = true;
  JsonDocument doc;
  const DeserializationError bad = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (bad) { prConnected = false; prSetError("Moonraker's answer did not read"); prWait(10000); return; }
  JsonObjectConst st = doc["result"]["status"];
  /* Without it every field below falls back to "ready" and "standby", and an answer from something that is not Moonraker read as an idle printer. */
  if (st.isNull()) { prConnected = false; prSetError("That does not look like Moonraker"); prWait(10000); return; }
  const char *hooks = st["webhooks"]["state"] | "ready";
  const char *ps = st["print_stats"]["state"] | "standby";
  const char *gcode = "IDLE";
  klFault = !strcmp(hooks, "shutdown") || !strcmp(hooks, "error");
  if (klFault) gcode = "FAILED";
  else if (!strcmp(ps, "printing")) gcode = "RUNNING";
  else if (!strcmp(ps, "paused")) gcode = "PAUSE";
  else if (!strcmp(ps, "complete")) gcode = "FINISH";
  else if (!strcmp(ps, "error")) gcode = "FAILED";
  /* A print stopped while the K2 was still preparing leaves "complete" from the one before: that is not finished again. */
  static bool prepped = false;
  const bool preparing = klK2Preparing(st, ps) && !klFault;
  if (preparing) { gcode = "PREPARE"; prepped = true; }
  else if (strcmp(ps, "complete") != 0) prepped = false;
  else if (prepped && !klFault) gcode = "IDLE";
  strlcpy(prGcode, gcode, sizeof prGcode);
  /* display_status follows M73 from the slicer when it sends it; virtual_sdcard is the file position. The larger is the better
     guess, and what the time left goes by. A Creality printer's own screen and Creality Print show the file position, and its
     slicer's M73 can be far ahead of that (37% at 5%): there, the bar shows what the screen does. */
  const float said = st["display_status"]["progress"] | -1.0f, file = st["virtual_sdcard"]["progress"] | -1.0f;
  klSlicerPercent = said < 0 ? -1 : (int)lroundf(said * 100);
  klFilePercent = file < 0 ? -1 : (int)lroundf(file * 100);
  const float ahead = max(said, file);
  const bool going = !strcmp(gcode, "RUNNING") || !strcmp(gcode, "PAUSE");
  const float shown = going && file >= 0 && klCreality() ? file : ahead;
  prPercent = preparing ? 0 : shown < 0 ? -1 : (int)lroundf(shown * 100);   // until the print begins, the progress is the last one's
  prBed = st["heater_bed"]["temperature"].isNull() ? NAN : st["heater_bed"]["temperature"].as<float>();
  prBedTarget = st["heater_bed"]["target"].isNull() ? NAN : st["heater_bed"]["target"].as<float>();
  /* The nozzle is the head in use: "extruder" for the first, "extruder1" to "extruder3" for the others. */
  /* A Creator Status not yet told which K2 it fits works it out from how wide the printer is: 260 mm for the K2, 300 for the
     K2 Pro, 350 for the K2 Plus. Only from the length it starts with: any other, set here or on the page, is left alone. */
  if (isCreator() && stripLength == 25 && !st["toolhead"]["axis_maximum"].isNull()) {
    const float width = st["toolhead"]["axis_maximum"][0] | 0.0f;
    if (width > 200) {
      stripLength = width < 280 ? 24 : width < 325 ? 29 : 34;
      k2Found = true;
      saveConfig();
      logLine("LEDs: %u, for the K2 this printer looks like (%d mm wide)", (unsigned)stripLength, (int)width);
    }
  }
  const char *head = st["toolhead"]["extruder"] | "extruder";
  if (strncmp(head, "extruder", 8) != 0) head = "extruder";
  const int headIdx = head[8] ? atoi(head + 8) : 0;
  prNozzle = st[head]["temperature"].isNull() ? NAN : st[head]["temperature"].as<float>();
  prNozzleTarget = st[head]["target"].isNull() ? NAN : st[head]["target"].as<float>();
  klExtras(st, headIdx);
  /* Moonraker gives the time spent, not the time left: worked out from the progress once there is enough of it to go on. */
  {
    const float spent = st["print_stats"]["print_duration"] | -1.0f;
    prTimeLeft = !strcmp(gcode, "RUNNING") && spent > 0 && ahead > 0.02f ? (int)lroundf(spent * (1 - ahead) / ahead / 60) : -1;
    /* Klipper counts print_duration from the first extrusion: before it, the start G-code is homing, heating and levelling. */
    prStage = !strcmp(gcode, "RUNNING") && spent == 0 ? 1 : 0;
  }
  prLastMsgAt = millis();
  prConnected = true;
  prSetError("");
  prWait(2000);
}

/**
 * A printer the router gave a new address (after a new router, a power cut,
 * or its lease running out): the bar used to say "Printer not reachable" until
 * it was paired again by hand. Bambu Lab printers announce their serial and
 * address every few seconds (listenForPrinters), so the bar follows its own
 * printer to the new one. To keep this from ever making things worse:
 *  - only once the saved address has not answered at all for two minutes:
 *    a link that works, or a printer that answers but turns the sign-in down,
 *    is never moved;
 *  - only to an announcement with the paired printer's own serial, heard in
 *    the last 30 seconds;
 *  - at most once every five minutes, so two announcements cannot bounce it;
 *  - the printer must still take the saved access code at the new address;
 *  - and the owner can turn it off (followPrinter).
 * The log says that it moved, without the address or serial.
 */
static void printerFollow() {
  static uint32_t movedAt = 0, checkedAt = 0;
  if (!followPrinter || prKind != PR_BAMBU) return;
  const uint32_t down = prDownSince;
  if (!down || millis() - down < 120000) return;
  if (millis() - checkedAt < 5000) return;
  checkedAt = millis();
  if (movedAt && millis() - movedAt < 300000) return;
  xSemaphoreTake(prLock, portMAX_DELAY);
  const String serial = prSerial, ip = prIp;
  xSemaphoreGive(prLock);
  if (!serial.length()) return;
  const FoundPrinter *f = foundSerial(serial);
  if (!f) return;
  const String now = IPAddress(f->ip).toString();
  if (now == ip || f->ip == 0) return;
  xSemaphoreTake(prLock, portMAX_DELAY);
  prIp = now;
  xSemaphoreGive(prLock);
  prefs.putString("pip", now);
  movedAt = millis() | 1;
  prDownSince = 0;
  prRestart = true;
  logLine("Printer: not answering at its saved address for two minutes, and announcing itself at a new one: following it there");
}

static void printerTask(void *) {
  static uint8_t buf[512];
  static uint8_t packet[200];
  for (;;) {
    prRestart = false;   // before the settings are read, so a change made while they are being read asks again rather than being lost
    xSemaphoreTake(prLock, portMAX_DELAY);
    String ip = prIp, serial = prSerial, code = prCode;
    const uint8_t kind = prKind;
    const uint16_t port = prPort;
    xSemaphoreGive(prLock);
    /* A different printer (or none) starts from nothing: what the last one said, its trays and its nozzles are not this one's. Done here, by the only task that writes them. */
    static String usedIp, usedSerial;
    static uint8_t usedKind = 255;
    static uint16_t usedPort = 0;
    if (ip != usedIp || serial != usedSerial || kind != usedKind || port != usedPort) {
      if (usedKind != 255) {   // not at the start: the model kept from before is this printer's
        xSemaphoreTake(prLock, portMAX_DELAY); prProduct[0] = 0; xSemaphoreGive(prLock);
        prefs.remove("pmodel");
      }
      klModel = nullptr; klSovol = klNamed = false;
      usedIp = ip; usedSerial = serial; usedKind = kind; usedPort = port;
      prGcode[0] = 0; prPercent = -1; prBed = NAN; prLastMsgAt = 0;
      filTrayCount = 0; prTrayNow = -1; prActiveExt = 0;
      prSnow[0] = prSnow[1] = -1; prSnowSeen = false;
      amsCount = 0; prTimeLeft = -1; prNozzle = prNozzleTarget = prBedTarget = prChamber = prChamberTarget = NAN; prCtcSeen = false; prStage = -1; prLayer = -1; prDoor = -1; prLight = -1; prCancelled = prSaidOther = false; prFault = 0; klFault = false;
      klHas = {}; klSpool.id = 0; klListAt = klSpoolAt = millis();
      klFilePercent = klSlicerPercent = -1; prChamberHeater = NAN;
      prDownSince = 0;
    }
    /* Acknowledged here too: the link is already down, and a download that asks for it to be let go would otherwise wait out its whole patience. */
    if (prPaused) { prConnected = false; prHoldAck = true; prSetError("Paused while a firmware update downloads"); prWait(1000); continue; }
    if (prHold) { prConnected = false; prHoldAck = true; prSetError("Let go for a moment while the bar downloads from the internet"); prWait(250); continue; }
    /* A few seconds before linking again: the download's secure connection is still being given back, and the page asks for its picture straight after. Both at once with the printer's own handshake was the lowest the memory went. */
    if (prHeldAt && millis() - prHeldAt < 3000) { prWait(250); continue; }
    if (!ip.length() || (kind == PR_BAMBU && !serial.length())) { prConnected = false; prSetError(""); prWait(2000); continue; }
    if (WiFi.status() != WL_CONNECTED) { prConnected = false; prSetError("Waiting for Wi-Fi"); prWait(2000); continue; }
    /* Klipper's link stays "connected" between polls, so it is not reset at the top of each pass. */
    if (kind == PR_KLIPPER) { klipperPoll(ip, port, code); continue; }
    prConnected = false;

    WiFiClientSecure net;
    net.setInsecure();
    net.setHandshakeTimeout(10);
    if (!net.connect(ip.c_str(), 8883)) { prSetError("Printer not reachable"); if (!prDownSince) prDownSince = millis() | 1; net.stop(); prWait(15000); continue; }

    /* CONNECT: MQTT 3.1.1, clean session, user name and password, 60 s keep-alive. */
    String clientId = "panda-" + String((uint32_t)(ESP.getEfuseMac() >> 24), HEX);
    size_t n = 0;
    uint8_t body[160];
    n += putString(body + n, "MQTT");
    body[n++] = 4; body[n++] = 0xC2; body[n++] = 0; body[n++] = 60;
    n += putString(body + n, clientId);
    n += putString(body + n, "bblp");
    n += putString(body + n, code);
    packet[0] = 0x10; packet[1] = n;   // every field is short, so the length fits in one byte
    memcpy(packet + 2, body, n);
    net.write(packet, n + 2);
    if (!netRead(net, buf, 4, 10000) || buf[0] != 0x20) { prSetError("Printer did not answer the sign-in"); if (!prDownSince) prDownSince = millis() | 1; net.stop(); prWait(15000); continue; }
    prDownSince = 0;   // something at the address answers as a printer: it has not moved, whatever it says next
    if (buf[3] != 0) {
      prSetError(buf[3] == 4 || buf[3] == 5 ? "Wrong access code" : "Printer refused the sign-in");   // the serial is not part of the sign-in, so it cannot be what was refused
      net.stop(); prWait(30000); continue;
    }

    /* SUBSCRIBE to the report topic, then the standard "send me everything" request. */
    String topic = "device/" + serial + "/report";
    n = 0;
    body[n++] = 0; body[n++] = 1;
    n += putString(body + n, topic);
    body[n++] = 0;
    packet[0] = 0x82; packet[1] = n; memcpy(packet + 2, body, n);
    net.write(packet, n + 2);
    String request = "device/" + serial + "/request";
    const char *pushall = "{\"pushing\":{\"sequence_id\":\"0\",\"command\":\"pushall\"}}";
    n = putString(body, request);
    memcpy(body + n, pushall, strlen(pushall)); n += strlen(pushall);
    packet[0] = 0x30; packet[1] = n; memcpy(packet + 2, body, n);
    net.write(packet, n + 2);
    /* And what it is: the answer names the printer itself, so the bar need not know every model's serial prefix. */
    const char *getVersion = "{\"info\":{\"sequence_id\":\"1\",\"command\":\"get_version\"}}";
    n = putString(body, request);
    memcpy(body + n, getVersion, strlen(getVersion)); n += strlen(getVersion);
    packet[0] = 0x30; packet[1] = n; memcpy(packet + 2, body, n);
    net.write(packet, n + 2);

    prConnected = true;
    prSetError("");
    uint32_t lastPing = millis(), lastHeard = millis();
    const uint32_t linkedAt = millis();
    bool reported = false;
    while (!prRestart) {
      /* The printer takes the sign-in with any serial number, and the subscription to a wrong one simply never delivers: the page said "waiting for its first message" for ever. A pushall is answered at once, so a long silence means the serial. */
      if (!reported && !prError[0] && millis() - linkedAt > 20000) prSetError("No reports: check the printer's serial");
      /* Every 10 s rather than every 30: an answer to one is what keeps a quiet printer's last report counted as current (below). */
      if (millis() - lastPing > 10000) { const uint8_t ping[2] = {0xC0, 0}; net.write(ping, 2); lastPing = millis(); }
      if (millis() - lastHeard > 90000) break;
      if (net.available() <= 0) { if (!net.connected()) break; vTaskDelay(pdMS_TO_TICKS(10)); continue; }
      if (!netRead(net, buf, 1, 5000)) break;
      const uint8_t head = buf[0];
      uint32_t length = 0; int shift = 0; bool ok = true;
      do {
        if (!netRead(net, buf, 1, 5000)) { ok = false; break; }
        length |= (uint32_t)(buf[0] & 0x7F) << shift;
        shift += 7;
      } while ((buf[0] & 0x80) && shift < 28);
      if (!ok) break;
      lastHeard = millis();
      /* PINGRESP. Some printers report only what changes, and a cold idle one can say nothing for minutes: its last report stays true while it still answers, so it is not shown as offline after 30 s. Only once this link has had a real report. */
      if ((head >> 4) == 13 && reported) prLastMsgAt = millis();   // this link's own report, not one left from before a reconnect: a print that ended meanwhile would otherwise stay "printing"
      if ((head >> 4) != 3) { if (!netSkip(net, length, buf, sizeof buf)) break; continue; }
      /* PUBLISH: topic, then (QoS above 0 only) a packet id, then the JSON. */
      if (length < 2 || !netRead(net, buf, 2, 5000)) break;
      uint32_t topicLength = ((uint32_t)buf[0] << 8) | buf[1];
      uint32_t left = length - 2;
      uint32_t skip = topicLength + ((head & 0x06) ? 2 : 0);
      if (skip > left || !netSkip(net, skip, buf, sizeof buf)) break;
      left -= skip;
      scanReset();
      while (left) {
        size_t chunk = min((size_t)left, sizeof buf);
        if (!netRead(net, buf, chunk, 8000)) { ok = false; break; }
        for (size_t i = 0; i < chunk; i++) scanFeed((char)buf[i]);
        left -= chunk;
      }
      if (!ok) break;
      scanCommit();
      if (!reported) { reported = true; if (prError[0]) prSetError(""); }
    }
    net.stop();
    prConnected = false;
    if (!prRestart) { prSetError("Lost the printer; reconnecting"); prWait(5000); }
  }
}

/**
 * The pairing the stock firmware had, read from its saved settings so a bar
 * that was already paired stays paired. One 57-byte record (namespace
 * app_nvs, key bambu_mqtt_info): address at byte 0 (16 bytes), access code at
 * byte 16 (9 bytes), serial at byte 25 (16 bytes). As with the Wi-Fi record,
 * the layout was worked out from where the fields sit, not from their values.
 */
static bool readStockPairing(String &ip, String &serial, String &code) {
  nvs_handle_t handle;
  if (nvs_open("app_nvs", NVS_READONLY, &handle) != ESP_OK) return false;
  uint8_t blob[192];   // 57 bytes on the P2, 169 on the Panda Aura: the same fields first, then more
  size_t length = sizeof blob;
  esp_err_t result = nvs_get_blob(handle, "bambu_mqtt_info", blob, &length);
  nvs_close(handle);
  if (result != ESP_OK || length < 41) return false;
  blob[15] = 0; blob[24] = 0; blob[40] = 0;
  ip = String((const char *)blob);
  code = String((const char *)blob + 16);
  serial = String((const char *)blob + 25);
  return ip.length() > 0 && serial.length() > 0;
}

/**
 * The PopStatus's stock firmware pairs with a Snapmaker U1 instead, through
 * Moonraker: one 92-byte record (namespace app_nvs, key moonraker_info),
 * read out of its v1.0.0 image, not off a real bar. The address at byte 0
 * (22 bytes), the printer's name at byte 22 (64 bytes), the port as a 32-bit
 * number at byte 88.
 */
static bool readStockU1Pairing(String &ip, uint16_t &port) {
  nvs_handle_t handle;
  if (nvs_open("app_nvs", NVS_READONLY, &handle) != ESP_OK) return false;
  uint8_t blob[92];
  size_t length = sizeof blob;
  esp_err_t result = nvs_get_blob(handle, "moonraker_info", blob, &length);
  nvs_close(handle);
  if (result != ESP_OK || length != sizeof blob) return false;
  blob[21] = 0;
  uint32_t at;
  memcpy(&at, blob + 88, sizeof at);
  /* Only an address or a host name: a record laid out some other way (stock firmware this was not read from) is not taken. */
  for (const char *c = (const char *)blob; *c; c++) if (!isalnum((unsigned char)*c) && *c != '.' && *c != '-' && *c != ':') return false;
  ip = String((const char *)blob);
  port = at > 0 && at < 65536 ? at : 7125;
  return ip.length() > 0;
}

/* What the printer link alone would have the bar show. When a print was seen to end, and the hottest the bed has been since. */
static uint32_t finishedAt = 0;
static uint32_t finishSeenAt = 0;   // when this bar first saw the print finished: the end itself, or its own start-up if that came later
static float finishedHot = NAN;
static char lastGcode[12] = "";

static bool gcodeIs(const char *what) { return strcmp(prGcode, what) == 0; }
static bool printerFresh() { return prConnected && prLastMsgAt && millis() - prLastMsgAt < PRINTER_STALE_MS; }

/* Preparing, held steady: once a print is getting ready it stays so until the first layer starts. Between one step and the next (loading and purging filament, camera calibration, part way through vibration compensation) the printer's stage number passes through others, and the bar flicked between preparing and printing (0.7.24, on an X2D). */
static bool prepHeld = false;
static uint32_t prepQuietSince = 0;     // when the stage last stopped looking like preparation; 0 while it does
static bool doorOpenedAfter = false;    // the door has been opened since the print finished
static int8_t lastDoor = -1;
static bool printerPreparing();

static void trackPrinter() {
  if (!printerFresh()) return;
  /* The door, said in the log when it changes, so whether a printer reports it can be seen in a report. */
  const int8_t door = prDoor;
  if (door != lastDoor && door >= 0 && lastDoor >= 0) logLine("Printer: door %s", door ? "opened" : "shut");
  if (door == 1 && lastDoor == 0 && gcodeIs("FINISH")) doorOpenedAfter = true;
  if (door >= 0) lastDoor = door;
  /* Each new error code goes in the log with the stage, so a report shows what a pause was for. */
  static uint32_t faultWas = 0;
  if (prFault != faultWas) { if (prFault) logLine("Printer: error code %08X, stage %d", (unsigned)prFault, (int)prStage); faultWas = prFault; }
  static bool oldFailure = false;
  const bool old = prKind == PR_BAMBU && gcodeIs("FAILED") && !prSaidOther;
  if (old && !oldFailure) logLine("Printer: the last print failed or was stopped before this start, shown as idle");
  oldFailure = old;
  if (!gcodeIs("FINISH")) doorOpenedAfter = false;
  /* Preparing starts on a preparation stage and ends when a layer starts, progress passes 1%, the print stops, or no preparation stage has been seen for 45 s. */
  const bool running = gcodeIs("RUNNING") || gcodeIs("PREPARE");
  if (!running || prPercent > 1 || prLayer >= 1) { prepHeld = false; prepQuietSince = 0; }
  else if (printerPreparing()) { prepHeld = true; prepQuietSince = 0; }
  else if (prepHeld) {
    if (!prepQuietSince) prepQuietSince = millis() | 1;
    else if (millis() - prepQuietSince > 45000) prepHeld = false;
  }
  const bool wasBusy = !strcmp(lastGcode, "RUNNING") || !strcmp(lastGcode, "PAUSE") || !strcmp(lastGcode, "PREPARE");
  if (gcodeIs("FINISH")) {
    if (!finishSeenAt) finishSeenAt = millis() | 1;
    if (wasBusy) { finishedAt = millis() | 1; finishedHot = prBed; }
    if (!isnan(prBed) && (isnan(finishedHot) || prBed > finishedHot)) finishedHot = prBed;
  } else {
    finishedAt = 0;
    finishSeenAt = 0;
    finishedHot = NAN;
  }
  strlcpy(lastGcode, prGcode, sizeof lastGcode);
}

/* Getting ready to print: what Bambu printers call each step before the first layer (stg_cur), or Klipper before its first extrusion. Only at the very start of a print, so a filament change that heats the nozzle halfway through is still printing. */
static bool printerPreparing() {
  const int st = prStage;
  if (prKind == PR_KLIPPER) return st == 1;
  if (prPercent > 1 || prLayer >= 1) return false;
  switch (st) {
    case 1:  // auto bed levelling
    case 2:  // heating the bed
    case 3:  // vibration compensation
    case 7:  // heating the nozzle
    case 8:  // calibrating extrusion
    case 9:  // scanning the bed surface
    case 11: // identifying the build plate
    case 12: // calibrating the micro lidar
    case 13: // homing
    case 14: // cleaning the nozzle tip
    case 15: // checking the extruder temperature
    case 18: // calibrating the micro lidar
    case 19: // calibrating extrusion flow
    case 25: // calibrating motor noise
    case 4:  // changing filament (loading and purging before the first layer; later in a print, progress or the layer rules it out)
    case 22: // unloading filament
    case 24: // loading filament
      return true;
    default:
      return false;
  }
}

static State printerState(float &fill) {
  fill = prPercent < 0 ? 0 : prPercent;
  /* Stages 5 (a pause written into the file, M400), 16 (paused by the user) and 30 (a pause in the user's G-code) are pauses someone meant, whatever code is about. */
  if (gcodeIs("PAUSE")) return pauseError && prFault && prStage != 5 && prStage != 16 && prStage != 30 ? ST_ERROR : ST_PAUSED;
  if (gcodeIs("PREPARE") || gcodeIs("SLICING") || (gcodeIs("RUNNING") && (prepHeld || printerPreparing()))) return ST_PREPARING;
  if (gcodeIs("RUNNING")) return ST_PRINTING;
  /* Klipper's FAILED is a fault it has now, or a print that ended in one: always shown. */
  if (gcodeIs("FAILED")) return prCancelled || (prKind == PR_BAMBU && !prSaidOther) ? ST_IDLE : ST_ERROR;
  if (!gcodeIs("FINISH")) return ST_IDLE;
  if (doorEndsFinish && doorOpenedAfter) { fill = 0; return ST_IDLE; }   // the print has been seen to
  /* Finished. Both halves of the cool-down as "how much is left"; the bar drains with whichever has further to go. If the bar started up after the print ended it does not know when that was, so only the bed can speak. */
  const float timeLeft = finishedAt && coolMinutes ? max(0.0f, 1.0f - (millis() - finishedAt) / (coolMinutes * 60000.0f)) : 0;
  float bedLeft = 0;
  if (!isnan(prBed) && prBed > coolTarget) {
    const float span = max(1.0f, (isnan(finishedHot) ? prBed : finishedHot) - coolTarget);
    bedLeft = min(1.0f, (prBed - coolTarget) / span);
  }
  const float left = max(timeLeft, bedLeft);
  if (left > 0) { fill = left * 100; return ST_COOLING; }
  /* With Ready switched off, Finished is shown in its place (stateSwitchedOn) for as long as its own time limit says: the two hours below are Ready's. */
  if (!looks[ST_READY].on) return ST_READY;
  /* Nothing reports the part being taken off, so "ready" is not held for ever. */
  const uint32_t since = finishedAt ? finishedAt : finishSeenAt;
  if (since && millis() - since > 2UL * 3600000UL) return ST_IDLE;
  return ST_READY;
}

/* ----------------------------------------------------------- music -- */

/**
 * Music mode: the bar as a sound-level meter, as the stock firmware had it.
 *
 * The microphone is an ES8311 codec: settings over I2C (address 0x18), sound
 * over I2S. The pins are the ones the stock board file names.
 * The register values are the standard ES8311 start-up for a 16 kHz, 16-bit
 * microphone with the chip clocked from our MCLK at 256 x the sample rate.
 *
 * BTT's own description of the stock effect is all there is to go on: the
 * lights "pulse rhythmically with the audio level, changing color from Blue
 * to Green to Yellow to Orange to Red". Here that is a meter that fills along
 * the bar, each LED taking its colour from where it sits on that scale.
 */
static bool codecFound = false;
static bool audioRunning = false;
/* The microphone start-up is the one part of this firmware written without the hardware on the bench. If it ever crashes the chip, the bar must still come back up reachable for another update — so the attempt is written down before it is made, and a build whose last attempt never got as far as running leaves the microphone alone. A new build tries again. */
static bool audioBlocked = false;
static bool audioConfirmed = false;
static volatile float micDb = -90;       // level of the last block, dB relative to full scale
static volatile float musicLevel = 0;    // 0-1, what the meter draws

static bool codecWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(0x18);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

/* Whether the chip is there, on the board where that is not taken for granted. Before its clock runs, as stock sets it up.
   With no answer the two pins are let go, and none of the sound pins is touched. */
static bool codecAnswers() {
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
  for (int i = 0; i < 3; i++) {
    Wire.beginTransmission(0x18);
    if (Wire.endTransmission() == 0) return true;
    delay(10);
  }
  Wire.end();
  return false;
}

static bool codecInit() {
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
  Wire.beginTransmission(0x18);
  if (Wire.endTransmission() != 0) return false;
  codecWrite(0x00, 0x1F);   // reset
  delay(20);
  codecWrite(0x00, 0x00);
  codecWrite(0x00, 0x80);   // power on, the chip follows our clocks
  codecWrite(0x01, 0x3F);   // all clocks on, MCLK from its pin
  codecWrite(0x02, 0x00);   // MCLK 4.096 MHz used as it is
  codecWrite(0x03, 0x10);   // ADC oversampling
  codecWrite(0x04, 0x10);
  codecWrite(0x05, 0x00);
  codecWrite(0x06, 0x03);
  codecWrite(0x07, 0x00);
  codecWrite(0x08, 0xFF);
  codecWrite(0x09, 0x0C);   // 16-bit I2S in both directions
  codecWrite(0x0A, 0x0C);
  codecWrite(0x0D, 0x01);   // analogue section on
  codecWrite(0x0E, 0x02);   // microphone amplifier and ADC on
  codecWrite(0x12, 0x00);
  codecWrite(0x13, 0x10);
  codecWrite(0x1C, 0x6A);   // no ADC equaliser, remove DC
  codecWrite(0x37, 0x08);
  codecWrite(0x17, 0xC8);   // ADC volume
  codecWrite(0x14, 0x1A);   // analogue microphone, amplifier at its top step
  codecWrite(0x16, 0x04);   // +24 dB
  return true;
}

/* No sound output. 0.5.0 drove the chip's DAC for a test tone and nothing
   was heard at any volume, so the P2 appears to have no speaker fitted, and
   the tone was taken out again in 0.5.2. The audio port went back to
   input only (measured). */

static void audioTask(void *) {
  i2s_config_t config = {};
  config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = 16000;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.dma_buf_count = 4;
  config.dma_buf_len = 256;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = PIN_MCLK;
  pins.bck_io_num = PIN_BCK;
  pins.ws_io_num = PIN_WS;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_DIN;
  if (i2s_driver_install(I2S_NUM_0, &config, 0, nullptr) != ESP_OK || i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) vTaskDelete(nullptr);
  /* The codec is set up once its clock is running. */
  codecFound = codecInit();
  audioRunning = true;

  static int16_t block[512];   // 256 frames of left + right
  float floorDb = -60, peakDb = -30;
  /* For the parts: a 256-point FFT in whole numbers (the chip has no hardware for fractions), on every other block, so about 31 a second. 16,000 samples a second makes each step 62.5 Hz. */
  static int16_t twCos[128], twSin[128], hann[256];
  for (int i = 0; i < 128; i++) { twCos[i] = (int16_t)(32767 * cosf(2 * PI * i / 256)); twSin[i] = (int16_t)(-32767 * sinf(2 * PI * i / 256)); }
  for (int i = 0; i < 256; i++) hann[i] = (int16_t)(32767 * (0.5f - 0.5f * cosf(2 * PI * i / 255)));
  /* The parts, as FFT steps: 62-125 Hz, 125-250, 250-440, 440-750, 750-1,250, 1,250-2,100, 2,100-3,600 and 3,600-8,000. */
  static const uint8_t EDGE[BANDS + 1] = {1, 2, 4, 7, 12, 20, 34, 58, 128};
  static int32_t re[256], im[256];
  float bandFloor[BANDS], bandPeak[BANDS], bandNow[BANDS];
  for (int k = 0; k < BANDS; k++) { bandFloor[k] = 0; bandPeak[k] = 30; bandNow[k] = 0; }
  bool odd = false, seeded = false;
  for (;;) {
    size_t got = 0;
    if (i2s_read(I2S_NUM_0, block, sizeof block, &got, pdMS_TO_TICKS(250)) != ESP_OK || got < 8) continue;
    const int frames = got / 4;
    /* The chip is mono and which slot it answers in is not documented for this board, so both are measured and the louder one used. */
    float best = 0;
    int bestChannel = 0;
    int32_t bestMean = 0;
    for (int channel = 0; channel < 2; channel++) {
      long sum = 0;
      for (int i = 0; i < frames; i++) sum += block[i * 2 + channel];
      const float mean = (float)sum / frames;
      if (channel == 0) bestMean = sum / frames;
      float squares = 0;
      for (int i = 0; i < frames; i++) { const float s = block[i * 2 + channel] - mean; squares += s * s; }
      const float rms = sqrtf(squares / frames) / 32768.0f;
      if (rms > best) { best = rms; bestChannel = channel; bestMean = sum / frames; }
    }
    const float db = 20.0f * log10f(best + 1e-6f);
    micDb = db;

    /* What counts as silent and as full, per setting. "auto" lets both drift towards what the room is doing. */
    float low, high;
    if (sensitivity == SENS_AUTO) {
      floorDb = db < floorDb ? db : floorDb + 0.02f;
      peakDb = db > peakDb ? db : peakDb - 0.03f;
      if (peakDb < floorDb + 12) peakDb = floorDb + 12;
      low = floorDb + 3; high = peakDb;
    } else {
      low = sensitivity == SENS_LOW ? -40 : sensitivity == SENS_MEDIUM ? -50 : -60;
      high = low + 35;
    }
    const float level = constrain((db - low) / (high - low), 0.0f, 1.0f);
    /* Up at once, down slowly: a meter that falls as fast as it rises just flickers. */
    musicLevel = level > musicLevel ? level : musicLevel * 0.88f + level * 0.12f;

    odd = !odd;
    if (odd || frames < 256) continue;
    /* The microphone's offset is taken off first: windowed, it would land in the bass part. */
    for (int i = 0; i < 256; i++) { re[i] = ((int32_t)(block[i * 2 + bestChannel] - bestMean) * hann[i]) >> 15; im[i] = 0; }
    for (int i = 1, j = 0; i < 256; i++) {   // bit-reversed order
      int bit = 128;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { const int32_t a = re[i]; re[i] = re[j]; re[j] = a; }
    }
    for (int len = 2; len <= 256; len <<= 1) {
      const int half = len >> 1, step = 256 / len;
      for (int i = 0; i < 256; i += len)
        for (int j = 0; j < half; j++) {
          const int32_t wc = twCos[j * step], ws = twSin[j * step];
          const int32_t xr = re[i + j + half], xi = im[i + j + half];
          const int32_t tr = (int32_t)(((int64_t)xr * wc - (int64_t)xi * ws) >> 15), ti = (int32_t)(((int64_t)xr * ws + (int64_t)xi * wc) >> 15);
          re[i + j + half] = re[i + j] - tr; im[i + j + half] = im[i + j] - ti;
          re[i + j] += tr; im[i + j] += ti;
        }
    }
    /* Each part's loudness in dB, measured against what that part has been doing lately: its quietest is empty, its loudest full. Silence by the sensitivity setting empties them all, so a quiet room does not dance to its own hiss. */
    const bool silent = level < 0.03f;
    for (int k = 0; k < BANDS; k++) {
      int64_t power = 0;
      for (int b = EDGE[k]; b < EDGE[k + 1]; b++) power += (int64_t)re[b] * re[b] + (int64_t)im[b] * im[b];
      const float d = 10.0f * log10f((float)power / (EDGE[k + 1] - EDGE[k]) + 1);
      /* The first measurement sets where each part starts, so the bar does not sit at full for minutes while the floor climbs from nothing. The peak settles about 3 dB a second after a loud passage. */
      if (!seeded) { bandFloor[k] = d; bandPeak[k] = d + 12; }
      bandFloor[k] = d < bandFloor[k] ? d : bandFloor[k] + 0.02f;
      bandPeak[k] = d > bandPeak[k] ? d : bandPeak[k] - 0.1f;
      if (bandPeak[k] < bandFloor[k] + 12) bandPeak[k] = bandFloor[k] + 12;
      const float v = silent ? 0 : constrain((d - bandFloor[k] - 3) / (bandPeak[k] - bandFloor[k] - 3), 0.0f, 1.0f);
      bandNow[k] = v > bandNow[k] ? v : bandNow[k] * 0.8f;
      bandOwn[k] = (uint8_t)(bandNow[k] * 255);
    }
    seeded = true;
  }
}

static void meterColour(float at, uint8_t &r, uint8_t &g, uint8_t &b) {
  static const uint8_t STOPS[5][3] = {{0, 0, 255}, {0, 255, 0}, {255, 255, 0}, {255, 128, 0}, {255, 0, 0}};
  const float x = constrain(at, 0.0f, 1.0f) * 4;
  const int i = x >= 4 ? 3 : (int)x;
  const float f = x - i;
  r = STOPS[i][0] + (STOPS[i + 1][0] - STOPS[i][0]) * f;
  g = STOPS[i][1] + (STOPS[i + 1][1] - STOPS[i][1]) * f;
  b = STOPS[i][2] + (STOPS[i + 1][2] - STOPS[i][2]) * f;
}

/* A short message on the LEDs after a button press: how many quarters of the bar to light, in white, and until when. */
static uint32_t noticeUntil = 0;
static uint8_t noticeQuarters = 0;

/* -------------------------------------------------------- schedule -- */

/**
 * A dark spell by the clock, kept on the bar itself so it works with nothing
 * else running.
 *
 * The bar has no clock of its own: the time comes from the internet (NTP)
 * once Wi-Fi is up, and the time zone is a POSIX rule string, which is what
 * the chip's C library understands and which carries the daylight-saving
 * dates with it. The page works that string out from the browser's zone.
 * Until the time is known the schedule does nothing — a bar that guessed the
 * time and went dark at the wrong hour would look broken.
 *
 * It does not change the brightness setting; it overrides it while the dark
 * spell lasts. So nothing has to remember what to put back in the morning.
 */
static bool schedOn = false;
static uint16_t schedFrom = 21 * 60, schedTo = 9 * 60;   // minutes after midnight, local time
static uint8_t schedLevel = 0;                           // brightness during the dark spell
/* Dark when the printer's light is off (1.1): the bar goes dark while a Bambu printer's chamber light is off, and comes
   back when it is on. Off unless the owner turns it on. Errors still show, as do a look being tried on the page, the
   button's notices and an update's progress. Kept with the schedule, so linked bars share it. */
static bool lightFollow = false;
/* Dim, not dark, when time is up (1.2): Idle and Offline past their time limit (set on each look) dim to this brightness instead of going dark. 0, the default, is dark, as before. */
static uint8_t timeUpLevel = 0;
static char timeTz[48] = "UTC0";
static char timeZone[40] = "UTC";                        // the zone's ordinary name, for the page only

static bool timeKnown() { return time(nullptr) > 1700000000; }

static int minutesNow() {
  time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  return local.tm_hour * 60 + local.tm_min;
}

static bool schedActive() {
  if (!schedOn || !timeKnown() || schedFrom == schedTo) return false;
  const int now = minutesNow();
  return schedFrom < schedTo ? (now >= schedFrom && now < schedTo) : (now >= schedFrom || now < schedTo);
}

static bool printerFresh();
/* Whether the bar is dark now because the printer's light is off. Only while the printer is heard from: a printer that
   has gone quiet shows Offline, as it would without this. */
static bool lightDarkNow() { return lightFollow && prKind == PR_BAMBU && prLight == 0 && printerFresh(); }

static void applyTimeZone() { configTzTime(timeTz, "pool.ntp.org", "time.google.com", "time.cloudflare.com"); }

static bool parseClock(const char *text, uint16_t &out) {
  if (!text || strlen(text) != 5 || text[2] != ':') return false;
  if (!isdigit((unsigned char)text[0]) || !isdigit((unsigned char)text[1]) || !isdigit((unsigned char)text[3]) || !isdigit((unsigned char)text[4])) return false;
  const int hours = (text[0] - '0') * 10 + (text[1] - '0'), minutes = (text[3] - '0') * 10 + (text[4] - '0');
  if (hours > 23 || minutes > 59) return false;
  out = hours * 60 + minutes;
  return true;
}

static String clockText(uint16_t minutes) {
  char text[6];
  snprintf(text, sizeof text, "%02u:%02u", minutes / 60, minutes % 60);
  return String(text);
}

/* --------------------------------------------------------- add-ons -- */

/**
 * Add-ons: anything else that wants to use the bar, so anyone can build on
 * it — for example, a meter of an AI
 * assistant's usage for when the printer is doing nothing).
 *
 * An add-on is a program somewhere on the network, not code on the bar: it
 * introduces itself by posting what it wants shown (POST /api/addon), and
 * keeps posting. Each post is good for its "ttl" and then lapses, so a
 * script that has died stops being shown without anyone tidying up. The bar
 * remembers only which add-on its owner picked and when it may show.
 *
 * Three ways to say what to show, from least work to most control:
 *   look   - a colour and one of the bar's own effects, with a fill level
 *   meters - up to four values, each a section of the bar in its own colour
 *   frame  - all 25 LEDs, one colour each; post again to animate
 */
enum AddonKind : uint8_t { ADDON_LOOK, ADDON_METERS, ADDON_FRAME };
static const char *ADDON_KINDS[] = {"look", "meters", "frame"};
struct Addon {
  bool used;
  char id[16];
  char name[28];
  uint32_t at, ttlMs;
  uint8_t kind;
  Look look; float fill;
  uint8_t meterCount; float meterValue[4]; uint32_t meterColour[4];
  uint8_t pixels[LED_COUNT][3];
  bool duringPrint;   // shown over a print too, whatever "show it" says: it is about the print (time left, heating up)
};
static const int ADDON_SLOTS = 4;
static Addon addons[ADDON_SLOTS];
static char addonShow[16] = "";                 // the add-on the owner picked; empty for none
enum AddonWhen : uint8_t { WHEN_IDLE, WHEN_ALWAYS, WHEN_COUNT };
static const char *WHEN_NAMES[WHEN_COUNT] = {"idle", "always"};
static uint8_t addonWhen = WHEN_IDLE;
/* Taking turns (0.7.22): kept add-ons the bar moves between, each shown for addonEvery seconds. Two or more to take turns. */
static const int ROTATE_MAX = 6;
static char addonRotate[ROTATE_MAX][16];
static uint8_t rotateCount = 0;
static uint16_t addonEvery = 20;

static bool addonFresh(const Addon &a) { return a.used && millis() - a.at < a.ttlMs; }

static Addon *addonById(const char *id) {
  for (int i = 0; i < ADDON_SLOTS; i++) if (addons[i].used && strcmp(addons[i].id, id) == 0) return &addons[i];
  return nullptr;
}

/* The picked add-on, if it is still posting and this is a moment it may show. "idle" means the printer is not busy with a print: printing, paused, cooling and errors keep the bar. */
static const Addon *addonNow(State state) {
  if (!addonShow[0]) return nullptr;
  const Addon *a = addonById(addonShow);
  if (!a || !addonFresh(*a)) return nullptr;
  if (addonWhen == WHEN_ALWAYS || a->duringPrint) return a;
  return state == ST_IDLE || state == ST_READY || state == ST_FINISHED || state == ST_OFFLINE || state == ST_OFF ? a : nullptr;
}

static void extraConfigToJson(JsonObject doc) {
  JsonObject schedule = doc["schedule"].to<JsonObject>();
  schedule["enabled"] = schedOn;
  schedule["from"] = clockText(schedFrom);
  schedule["to"] = clockText(schedTo);
  schedule["level"] = schedLevel;
  schedule["light"] = lightFollow;
  schedule["timeUp"] = timeUpLevel;
  doc["time"]["tz"] = timeTz;
  doc["time"]["zone"] = timeZone;
  doc["addon"]["show"] = addonShow;
  doc["addon"]["when"] = WHEN_NAMES[addonWhen];
  JsonArray turns = doc["addon"]["rotate"].to<JsonArray>();
  for (int i = 0; i < rotateCount; i++) turns.add(addonRotate[i]);
  doc["addon"]["every"] = addonEvery;
}

static const char *applyExtraConfig(JsonVariantConst doc) {
  JsonVariantConst schedule = doc["schedule"];
  if (!schedule["enabled"].isNull()) schedOn = schedule["enabled"].as<bool>();
  if (!schedule["light"].isNull()) lightFollow = schedule["light"].as<bool>();
  if (!schedule["timeUp"].isNull()) {
    int value;
    if (!intIn(schedule["timeUp"], 0, 100, value)) return "Brightness is 0-100";
    timeUpLevel = value;
  }
  if (!schedule["from"].isNull() && !parseClock(schedule["from"].as<const char *>(), schedFrom)) return "Times are HH:MM, 24-hour";
  if (!schedule["to"].isNull() && !parseClock(schedule["to"].as<const char *>(), schedTo)) return "Times are HH:MM, 24-hour";
  if (!schedule["level"].isNull()) {
    int value;
    if (!intIn(schedule["level"], 0, 100, value)) return "Brightness is 0-100";
    schedLevel = value;
  }
  if (!doc["time"]["tz"].isNull()) {
    const char *tz = doc["time"]["tz"].as<const char *>();
    if (!tz || !*tz || strlen(tz) >= sizeof timeTz) return "The time zone rule is 1-47 characters";
    const bool changed = strcmp(timeTz, tz) != 0;   // the page sends the zone along with every change to the schedule
    strlcpy(timeTz, tz, sizeof timeTz);
    const char *zone = doc["time"]["zone"].as<const char *>();
    strlcpy(timeZone, zone && *zone ? zone : tz, sizeof timeZone);
    applyTimeZone();
    if (changed) faZoneChanged();
  }
  if (!doc["addon"]["show"].isNull()) {
    const char *id = doc["addon"]["show"].as<const char *>();
    if (!id || strlen(id) >= sizeof addonShow) return "Unknown add-on";
    strlcpy(addonShow, id, sizeof addonShow);
  }
  if (!doc["addon"]["when"].isNull()) {
    int at = findName(WHEN_NAMES, WHEN_COUNT, doc["addon"]["when"].as<const char *>());
    if (at < 0) return "When is idle or always";
    addonWhen = at;
  }
  if (!doc["addon"]["every"].isNull()) {
    int value;
    if (!intIn(doc["addon"]["every"], 5, 3600, value)) return "Each add-on is shown for 5-3600 seconds at a time";
    addonEvery = value;
  }
  if (!doc["addon"]["rotate"].isNull()) {
    JsonArrayConst list = doc["addon"]["rotate"].as<JsonArrayConst>();
    if (list.isNull() || list.size() > ROTATE_MAX) return "rotate is a list of up to 6 add-on ids";
    uint8_t n = 0;
    for (JsonVariantConst one : list) {
      const char *id = one.as<const char *>();
      if (!id || !*id || strlen(id) >= sizeof addonRotate[0]) return "rotate is a list of add-on ids";
      strlcpy(addonRotate[n++], id, sizeof addonRotate[0]);
    }
    rotateCount = n;
  }
  return nullptr;
}

/* ------------------------------------------------------------ LEDs -- */

enum Source : uint8_t { SRC_NONE, SRC_PREVIEW, SRC_CONTROLLER, SRC_PRINTER };
/* The look a state is drawn with. Error takes the look of the kind of error the printer reports, when that kind has one of its own; a kind being tried shows whether it is on or not. */
static Look stateLook(State state, Source source) {
  Look look = looks[state];
  if (state != ST_ERROR) return look;
  const ErrKind k = source == SRC_PREVIEW ? previewKind : source == SRC_PRINTER ? errKindNow() : EK_NONE;
  if (k != EK_NONE && (source == SRC_PREVIEW || kinds[k].on)) { look.colour = kinds[k].colour; look.effect = kinds[k].effect; look.colour2 = AUTO; }
  return look;
}
static const char *SRC_NAMES[] = {"none", "preview", "controller", "printer"};

/* A state switched off on the page gives way to the next one that is on: cooling off goes straight to finished (or ready), preparing off shows printing. Ready off stays on finished, if that is on: the print is still there to be taken off (issue 30; it went to idle, whatever Finished's time limit said). A look being tried is always shown as it is. */
static State stateSwitchedOn(State state) {
  if (state == ST_READY && !looks[ST_READY].on && looks[ST_FINISHED].on) return ST_FINISHED;
  for (int hops = 0; hops < ST_COUNT && state < ST_OFF && !looks[state].on; hops++) state = (State)ST_INSTEAD[state];
  return state < ST_OFF && !looks[state].on ? ST_OFF : state;
}

/* What to show, how full "fill" is, and who decided. A controller that is speaking wins over the bar's own printer link: it is assumed to know more. */
static State shownAsTold(float &fill, Source &source) {
  static State lastState = ST_OFFLINE;
  static float lastFill = 0;
  if (previewUntil && millis() < previewUntil) { fill = previewProgress; source = SRC_PREVIEW; return previewState; }
  previewUntil = 0;
  State state;
  if (everPushed && millis() - lastPushAt <= LINK_TIMEOUT_MS) { fill = progress; source = SRC_CONTROLLER; state = current; }
  else if (printerFresh()) { source = SRC_PRINTER; state = printerState(fill); lastFill = fill; lastState = state; }
  /* The link let go on purpose for a download (an update check) is not the printer going away: what was shown stays until it is back, up to half a minute after. */
  else if (lastState != ST_OFFLINE && (prHold || (prHeldAt && millis() - prHeldAt < 30000))) { fill = lastFill; source = SRC_PRINTER; state = lastState; }
  else { fill = 0; source = SRC_NONE; state = ST_OFFLINE; }
  return stateSwitchedOn(state);
}

/* The state now told and since when. Kept by the loop task alone (trackState); shown() is also asked from Home Assistant's task and only reads them. */
static volatile uint8_t stateNow = ST_COUNT;
static volatile uint32_t stateSince = 0;

/* Print time, counted whenever the bar is told a print is running, and kept across restarts (saved every 10 minutes of it). */
static volatile uint32_t printSeconds = 0;
static volatile uint32_t maintFrom = 0;          // printSeconds when maintenance was last marked done
static uint32_t printSecondsSaved = 0;

static void trackState() {
  float fill;
  Source source;
  const State state = shownAsTold(fill, source);
  if (source == SRC_PREVIEW) return;   // a look being tried says nothing about the printer
  /* Counted from what the printer says too, so switching the printing look off does not stop the maintenance count. */
  if (state == ST_PRINTING || state == ST_PREPARING || (source == SRC_PRINTER && gcodeIs("RUNNING"))) {
    printSeconds = printSeconds + 1;
    if (printSeconds - printSecondsSaved >= 600) { prefs.putUInt("printsec", printSeconds); printSecondsSaved = printSeconds; }
  }
  if (state != stateNow) { stateSince = 0; stateNow = state; }
  if (!stateSince) stateSince = millis() | 1;
}

/* Whether the state now told has been shown for longer than its look's limit. */
static bool stateOverLimit(State state) {
  const uint16_t limit = looks[state].limit;
  const uint32_t since = stateSince;
  return limit && stateNow == state && since && millis() - since > limit * 60000UL;
}

/* The same, except that a state shown for longer than its limit gives way: idle and offline go dark, the rest to the idle look (and an add-on, if one shows then) until the state changes. A failed print stays "failed" on the printer until the next one starts, which kept the error flashing for hours. A look being tried is always shown as it is. */
static State shown(float &fill, Source &source) {
  const State state = shownAsTold(fill, source);
  if (source == SRC_PREVIEW || state >= ST_OFF || !stateOverLimit(state)) return state;
  fill = 0;
  /* Idle and Offline go dark, or stay and dim when the owner chose a brightness for that (render dims them). */
  return state == ST_IDLE || state == ST_OFFLINE ? (timeUpLevel ? state : ST_OFF) : stateSwitchedOn(ST_IDLE);
}

static void hsv(float h, uint8_t &r, uint8_t &g, uint8_t &b) {
  float x = h * 6.0f;
  int sector = (int)x % 6;
  float f = x - (int)x;
  float q = 1 - f;
  float rr = 0, gg = 0, bb = 0;
  switch (sector) {
    case 0: rr = 1; gg = f; break;
    case 1: rr = q; gg = 1; break;
    case 2: gg = 1; bb = f; break;
    case 3: gg = q; bb = 1; break;
    case 4: rr = f; bb = 1; break;
    default: rr = 1; bb = q; break;
  }
  r = rr * 255; g = gg * 255; b = bb * 255;
}

/* ------------------------------------------------- the lamp effects -- */

/* One colour per LED (0-255 floats) and how bright each is (0-1), for the lamp effects. Drawn once a frame, before the LEDs are filled in, because several of them keep memory between frames. */
static float fxColour[LED_COUNT][3];
static float fxLevel[LED_COUNT];

static float rnd() { return (esp_random() & 0xFFFFFF) / 16777216.0f; }

static void mix(const float a[3], const float b[3], float k, float out[3]) {
  for (int c = 0; c < 3; c++) out[c] = a[c] + (b[c] - a[c]) * k;
}

/* Smoothly round the two colours and back: x in any range, 1 = one trip. */
static void along(const float pal[2][3], float x, float out[3]) {
  const float f = fmodf(fmodf(x, 1) + 1, 1) * 2;
  const int i = (int)f;
  mix(pal[i % 2], pal[(i + 1) % 2], f - i, out);
}

/* x reduced to [0, period), worked in double and handed back as a float. The lamp effects' phases are taken this way so they stay exact however long the bar has been on, and do not jump when a shorter clock starts again (they did, every 2 h 47 min, 0.7.12). */
static float cyc(double x, double period) { return (float)fmod(x, period); }

/* What an effect remembers from one frame to the next. The bar has one, and so has each segment with an effect of its own. */
struct FxMemory {
  float heat[LED_COUNT], glow[LED_COUNT], tint[LED_COUNT][3], flick[LED_COUNT], dis[LED_COUNT], drops[8], flickAll, bolt;
  int dropCount, boltFrom, boltTo;
  bool disTo[LED_COUNT];
};
static FxMemory fxMemory;

static void paintEffect(uint8_t effect, uint32_t colour, uint32_t colour2, uint8_t speed, double t, float dt, FxMemory &m) {
  const float pal[2][3] = {
    {(float)((colour >> 16) & 255), (float)((colour >> 8) & 255), (float)(colour & 255)},
    {(float)((colour2 >> 16) & 255), (float)((colour2 >> 8) & 255), (float)(colour2 & 255)},
  };
  static const float WHITE[3] = {255, 255, 255};
  /* The lamp effects run at a speed of about 1-8 (4 is middling); the page's 1-100 maps onto that. */
  const float s = 0.5f + speed / 100.0f * 7.5f;
  const int N = LED_COUNT;
  float *heat = m.heat, *glow = m.glow, *drops = m.drops, *flick = m.flick, *dis = m.dis, (*tint)[3] = m.tint;
  bool *disTo = m.disTo;
  float &flickAll = m.flickAll, &bolt = m.bolt;
  int &dropCount = m.dropCount, &boltFrom = m.boltFrom, &boltTo = m.boltTo;
  /* Each effect's phases, once per frame: the work in double is ten calls, not ten for every LED. */
  const double TAU = 6.283185307179586, sd = s;
  const float waveDrift = cyc(t * 0.05 * sd, 1), waveBend = cyc(t * 0.6 * sd, TAU), waveLevel = cyc(t * 0.9 * sd, TAU);
  const float scroll = cyc(t * 0.07 * sd, 1), scanner = cyc(t * sd * 1.5, TAU), meteor = cyc(t * sd * 2.6, N + 14);
  const int theatre = (int)cyc(t * sd * 3, 3);
  const float aurora1 = cyc(t * sd * 0.35, TAU), aurora2 = cyc(t * sd * 0.25, TAU), auroraDrift = cyc(t * 0.02 * sd, 1);
  const float heart = cyc(t * sd * 0.25, 1), strobe = cyc(t * sd * 0.6, 1), ripple = cyc(t * sd * 1.6, TAU), stack = cyc(t * sd * 0.12, 2);
  /* 0.7.21's. */
  const float fade = cyc(t * sd * 0.4, TAU), plasma1 = cyc(t * sd * 0.9, TAU), plasma2 = cyc(t * sd * 0.6, TAU), plasmaDrift = cyc(t * 0.03 * sd, 1);
  const float lava1 = cyc(t * sd * 0.15, TAU), lava2 = cyc(t * sd * 0.11, TAU), drip = cyc(t * sd * 0.2, 1);
  const float xmasDrift = cyc(t * sd * 0.15, 2);
  float juggle[3], bounce[3];
  for (int n = 0; n < 3; n++) {
    juggle[n] = (N - 1) * (0.5f + 0.5f * sinf(cyc(t * sd * (0.55 + 0.21 * n) + n * 2.1, TAU)));
    /* A ball's height is |sin|: a bounce off the end of the bar, quickest there and slowest at the top, each ball with its own rhythm. */
    bounce[n] = (N - 1) * fabsf(sinf(cyc(t * sd * (0.45 + 0.13 * n) + n * 0.9, TAU / 2)));
  }

  for (int i = 0; i < N; i++) {
    float *c = fxColour[i];
    float &k = fxLevel[i];
    k = 1;
    switch (effect) {
      case FX_GRADIENT: mix(pal[0], pal[1], (float)i / (N - 1), c); break;
      case FX_WAVES:
        along(pal, (float)i / N + waveDrift + 0.12f * sinf(waveBend + i / 3.0f), c);
        k = 0.55f + 0.45f * sinf(i / 2.5f - waveLevel);
        break;
      case FX_SCROLL: along(pal, (float)i / N + scroll, c); break;
      case FX_THEATRE: {
        const bool on = (i + theatre) % 3 == 0;
        memcpy(c, on ? pal[0] : pal[1], sizeof(float) * 3);
        k = on ? 1 : 0.25f;
        break;
      }
      case FX_SCANNER: {
        const float pos = (N - 1) * (0.5f - 0.5f * cosf(scanner));
        const float m = constrain(1 - fabsf(i - pos) / 3, 0.0f, 1.0f);
        mix(pal[1], pal[0], m, c);
        k = 0.25f + 0.75f * m;
        break;
      }
      case FX_METEOR: {
        /* A soft wide head and a long tail behind it; placed between LEDs so it glides rather than hops (a hop between LEDs reads as flicker). */
        const float pos = meteor;
        const float behind = pos - i;
        const float glowAt = behind < 0 ? expf(-(behind * behind) / 2.2f) : expf(-behind / 4.5f);
        along(pal, 1 - (float)i / N * 0.6f, c);
        k = sqrtf(constrain(glowAt, 0.0f, 1.0f));   // the bar squares levels later; this keeps the lamp's fall-off
        break;
      }
      case FX_AURORA: {
        const float v = constrain(0.5f + 0.5f * sinf(i * 0.35f + aurora1) * sinf(i * 0.17f - aurora2 + 1.7f) + 0.15f, 0.0f, 1.0f);
        along(pal, 0.5f * v + (float)i / N * 0.3f + auroraDrift, c);
        k = 0.5f + 0.5f * v;
        break;
      }
      case FX_HEARTBEAT: {
        /* Two beats close together, then a rest: about one a second at the middle speed. */
        auto beat = [](float x, float at) { const float d = (x - at) / 0.045f; return expf(-d * d); };
        const float b = max(beat(heart, 0.08f), 0.7f * beat(heart, 0.28f));
        mix(pal[1], pal[0], b, c);
        k = sqrtf(0.04f + 0.96f * b);
        break;
      }
      case FX_STROBE: {
        const bool on = strobe < 0.12f;
        memcpy(c, on ? pal[0] : pal[1], sizeof(float) * 3);
        k = on ? 1 : 0;
        break;
      }
      case FX_RIPPLE: {
        /* Rings running out from the middle of the bar. */
        const float w = 0.5f + 0.5f * sinf(fabsf(i - (N - 1) / 2.0f) * 0.9f - ripple);
        mix(pal[1], pal[0], w, c);
        k = 0.3f + 0.7f * w;
        break;
      }
      case FX_STACK: {
        /* The bar fills one LED after another in the first colour, then empties back into the second. */
        const float edge = stack < 1 ? stack * N : (2 - stack) * N;
        const float on = constrain(edge - i, 0.0f, 1.0f);
        mix(pal[1], pal[0], on, c);
        k = 0.35f + 0.65f * on;
        break;
      }
      case FX_FADE: {
        /* The whole bar, slowly from one colour to the other and back. */
        mix(pal[0], pal[1], 0.5f - 0.5f * cosf(fade), c);
        break;
      }
      case FX_PLASMA: {
        const float x = 0.5f + 0.25f * (sinf(i * 0.4f + plasma1) + sinf(i * 0.23f - plasma2));
        along(pal, 0.5f * x + plasmaDrift, c);
        k = 0.55f + 0.45f * x;
        break;
      }
      case FX_LAVA: {
        /* Slow blobs of the first colour drifting through the second, with soft edges. */
        const float raw = 0.5f + 0.5f * sinf(i * 0.31f + lava1) * cosf(i * 0.13f - lava2);
        const float m = constrain((raw - 0.35f) / 0.3f, 0.0f, 1.0f);
        const float sm = m * m * (3 - 2 * m);
        mix(pal[1], pal[0], sm, c);
        k = 0.45f + 0.55f * sm;
        break;
      }
      case FX_JUGGLE: {
        /* Three dots weaving past one another. */
        k = 0;
        for (int n = 0; n < 3; n++) {
          const float d = (i - juggle[n]) / 1.3f, g = expf(-d * d);
          if (g > k) { k = g; along(pal, n / 3.0f, c); }
        }
        k = sqrtf(k);
        break;
      }
      case FX_BOUNCE: {
        k = 0;
        for (int n = 0; n < 3; n++) {
          const float d = (i - bounce[n]) / 0.8f, g = expf(-d * d);
          if (g > k) { k = g; along(pal, n / 3.0f, c); }
        }
        k = sqrtf(k);
        break;
      }
      case FX_DRIP: {
        /* A drop gathers at the far end, falls faster and faster, and splashes at the start. */
        memcpy(c, pal[0], sizeof(float) * 3);
        k = 0;
        if (drip < 0.5f) { if (i == N - 1) k = sqrtf(drip * 2); }
        else {
          const float f = (drip - 0.5f) * 2, pos = (N - 1) * (1 - f * f);
          const float behind = i - pos;
          k = behind < -0.5f ? 0 : behind < 0.5f ? 1 : behind < 3 ? 1 - behind / 3 : 0;
          if (f > 0.9f && i < 3) { k = max(k, (1 - (f - 0.9f) * 10) * (1 - i / 3.0f)); mix(pal[0], pal[1], 0.5f, c); }
        }
        k = sqrtf(constrain(k, 0.0f, 1.0f));
        break;
      }
      case FX_CHRISTMAS: {
        /* Its own colours, like fire: red and green in soft bands of three drifting along, and now and then an LED flashes white. Each LED twinkles on its own rhythm, worked out from its number, so nothing random has to be kept. */
        static const float RED[3] = {255, 24, 12}, GREEN[3] = {20, 210, 45};
        const float p = fmodf(i / 3.0f + xmasDrift, 2), w = 0.5f - 0.5f * cosf(PI * p);
        mix(RED, GREEN, w, c);
        k = 0.85f;
        const float h = sinf(i * 12.9898f) * 43758.5453f, seed = h - floorf(h);
        const float tw = cyc(t * sd * (0.12 + 0.05 * seed) + seed * 7, 1);
        if (tw < 0.06f) { const float g = sinf(tw / 0.06f * PI); mix(c, WHITE, g, c); k = 0.85f + 0.15f * g; }
        break;
      }
      case FX_HALLOWEEN: {
        /* Orange and purple in bands of four, drifting slowly, and now and then an LED flickers nearly out, like a candle in a pumpkin. */
        static const float ORANGE[3] = {255, 80, 0}, PURPLE[3] = {110, 0, 190};
        const float p = fmodf(i / 4.0f + cyc(t * sd * 0.1f, 2), 2), w = 0.5f - 0.5f * cosf(PI * p);
        mix(ORANGE, PURPLE, w, c);
        const float h = sinf(i * 78.233f) * 43758.5453f, seed = h - floorf(h);
        const float fl = cyc(t * sd * (0.2f + 0.1f * seed) + seed * 5, 1);
        k = fl < 0.08f ? 0.8f * (1 - 0.85f * sinf(fl / 0.08f * PI)) : 0.8f;
        break;
      }
      case FX_NEWYEAR: {
        /* A low gold glow, and each LED bursts bright on its own rhythm and fades, like sparklers. */
        static const float GOLD[3] = {255, 175, 40};
        const float h = sinf(i * 39.3467f) * 43758.5453f, seed = h - floorf(h);
        const float b = cyc(t * sd * (0.15f + 0.08f * seed) + seed * 9, 1);
        const float g = b < 0.15f ? 1 - b / 0.15f : 0;
        mix(GOLD, WHITE, g * 0.6f, c);
        k = 0.35f + 0.65f * g;
        break;
      }
      default: break;   // the effects below are drawn for the whole bar at once
    }
  }

  if (effect == FX_FIRE) {
    /* Heat rises from the start of the bar, cools as it goes, and is fed at random near the base. Its own colours, like rainbow: fire is not fire in blue. */
    const int ticks = max(1, (int)roundf(dt * 30 * max(0.5f, s / 4)));
    for (int n = 0; n < ticks; n++) {
      for (int i = 0; i < N; i++) heat[i] = max(0.0f, heat[i] - rnd() * ((55.0f * 10 / N + 2) / 255));
      for (int i = N - 1; i >= 2; i--) heat[i] = (heat[i - 1] + heat[i - 2] + heat[i - 2]) / 3;
      if (rnd() < 0.65f) { const int at = (int)(rnd() * 4); heat[at] = min(1.0f, heat[at] + 0.6f + rnd() * 0.4f); }
    }
    for (int i = 0; i < N; i++) {
      const float x = constrain(heat[i], 0.0f, 1.0f) * 3;
      fxColour[i][0] = x < 1 ? x * 255 : 255;
      fxColour[i][1] = x < 1 ? 0 : x < 2 ? (x - 1) * 255 : 255;
      fxColour[i][2] = x < 2 ? 0 : (x - 2) * 255;
      fxLevel[i] = 1;
    }
  } else if (effect == FX_CANDLE) {
    /* A warm flicker: the whole flame wavers, and each LED a little on its own. Between the two colours, the first at the brightest. */
    flickAll = constrain(flickAll + (rnd() - 0.5f) * dt * s * 2.2f, 0.55f, 1.0f);
    flickAll += (0.85f - flickAll) * min(1.0f, dt * 1.5f);
    for (int i = 0; i < N; i++) {
      if (flick[i] <= 0) flick[i] = 0.8f;
      flick[i] = constrain(flick[i] + (rnd() - 0.5f) * dt * s * 1.6f, 0.5f, 1.0f);
      const float v = constrain(flickAll * flick[i], 0.0f, 1.0f);
      mix(pal[1], pal[0], v, fxColour[i]);
      fxLevel[i] = v;
    }
  } else if (effect == FX_TWINKLE) {
    for (int i = 0; i < N; i++) {
      glow[i] = max(0.0f, glow[i] - dt * 0.9f * s / 4);
      if (rnd() < dt * s * 0.5f) { glow[i] = 1; along(pal, rnd(), tint[i]); }
      memcpy(fxColour[i], tint[i], sizeof(float) * 3);
      fxLevel[i] = glow[i];
    }
  } else if (effect == FX_SPARKLE) {
    for (int i = 0; i < N; i++) {
      glow[i] = max(0.0f, glow[i] - dt * 6);
      if (rnd() < dt * s * 0.8f) glow[i] = 1;
      mix(pal[0], WHITE, glow[i], fxColour[i]);
      fxLevel[i] = 0.55f + 0.45f * glow[i];
    }
  } else if (effect == FX_DISSOLVE) {
    /* LEDs change from one colour to the other one at a time, at random, until the bar has turned over, and back. */
    for (int i = 0; i < N; i++) {
      if (rnd() < dt * s * 0.25f) disTo[i] = !disTo[i];
      dis[i] += ((disTo[i] ? 1.0f : 0.0f) - dis[i]) * min(1.0f, dt * 4);
      mix(pal[0], pal[1], dis[i], fxColour[i]);
      fxLevel[i] = 1;
    }
  } else if (effect == FX_FIREWORKS) {
    /* Bursts at random places along the bar, in either colour or between them, spreading a little and fading. */
    if (rnd() < dt * s * 0.6f) {
      const int at = (int)(rnd() * N);
      float col[3];
      along(pal, rnd(), col);
      for (int j = -2; j <= 2; j++) {
        const int i = at + j;
        if (i < 0 || i >= N) continue;
        const float v = j == 0 ? 1 : fabsf(j) == 1 ? 0.6f : 0.25f;
        if (v >= glow[i]) { glow[i] = v; memcpy(tint[i], col, sizeof col); }
      }
    }
    for (int i = 0; i < N; i++) {
      glow[i] = max(0.0f, glow[i] - dt * 1.4f);
      mix(tint[i], WHITE, glow[i] > 0.85f ? (glow[i] - 0.85f) * 4 : 0, fxColour[i]);
      fxLevel[i] = glow[i];
    }
  } else if (effect == FX_LIGHTNING) {
    /* A dim sky in the second colour; now and then a stretch of it lights up, sometimes twice. */
    if (bolt > 0) bolt = max(0.0f, bolt - dt * 7);
    else if (rnd() < dt * s * 0.25f) {
      bolt = 1;
      boltFrom = (int)(rnd() * N);
      boltTo = min(N, boltFrom + 4 + (int)(rnd() * 14));
    } else if (rnd() < dt * 1.2f && boltTo > boltFrom) { bolt = 0.7f; }   // the flicker after
    if (bolt == 0 && rnd() < dt * 1.5f) boltTo = boltFrom;   // and then it is over
    for (int i = 0; i < N; i++) {
      const bool lit = bolt > 0 && i >= boltFrom && i < boltTo;
      if (lit) mix(pal[0], WHITE, 0.5f, fxColour[i]); else memcpy(fxColour[i], pal[1], sizeof(float) * 3);
      fxLevel[i] = lit ? bolt : 0.25f;
    }
  } else if (effect == FX_HIGHLIGHT) {
    /* The first colour all along; LEDs here and there rise into the second and settle back. */
    for (int i = 0; i < N; i++) {
      if (glow[i] <= 0 && rnd() < dt * s * 0.12f) glow[i] = 2;
      if (glow[i] > 0) glow[i] = max(0.0f, glow[i] - dt * 0.8f);
      const float w = glow[i] > 1 ? 2 - glow[i] : glow[i];   // up, then down
      mix(pal[0], pal[1], w, fxColour[i]);
      fxLevel[i] = 0.7f + 0.3f * w;
    }
  } else if (effect == FX_RAIN) {
    /* Drops run from the far end of the bar back to the start, each with a short fading tail. */
    for (int d = dropCount - 1; d >= 0; d--) {
      drops[d] -= dt * s * 5;
      if (drops[d] < -4) drops[d] = drops[--dropCount];
    }
    if (dropCount < 8 && rnd() < dt * s * 0.9f) drops[dropCount++] = N - 1;
    for (int i = 0; i < N; i++) { memcpy(fxColour[i], pal[0], sizeof(float) * 3); fxLevel[i] = 0; }
    for (int d = 0; d < dropCount; d++)
      for (int j = 0; j < 4; j++) {
        const int i = (int)roundf(drops[d] + j);
        if (i >= 0 && i < N) fxLevel[i] = max(fxLevel[i], 1 - j / 4.0f);
      }
  }
}

/* 0-100 while new firmware is being written, -1 otherwise. While it is set the bar shows nothing but the progress: blue filling from LED 0, with a soft highlight running through the lit part so a slow download still looks alive. Never fully dark, even inside the schedule's dark spell: an update is exactly when the owner wants to see the bar. */
static volatile int8_t barProgress = -1;
static const uint32_t PROGRESS_COLOUR = 0x3B82F6;

/* Home Assistant can switch the light off, which darkens everything except an update's progress. Defined with the rest of Home Assistant, below. */
static volatile bool haOff = false;
static volatile bool haManual = false;
static Look haLook(0xFFFFFF, FX_SOLID, 50);

/* The one place the 25-LED picture in frame[] reaches the hardware, so every board shares every effect. */
static void wireOrder(uint8_t r, uint8_t g, uint8_t b, uint8_t wire[3]) {
  for (int c = 0; c < 3; c++) wire[c] = order[c] == 'R' ? r : order[c] == 'G' ? g : b;
}

static void outBegin() {
  if (myBoard == BD_NONE) return;   // which pins are the lights is not known yet, so none is touched
  if (isRgb()) {
    for (int s = 0; s < 2; s++) {
      pinMode(RGB_ENABLE_PINS[s], OUTPUT);
      digitalWrite(RGB_ENABLE_PINS[s], HIGH);
      for (int c = 0; c < 3; c++) {
        /* 5 kHz, 8 bits: above anything a camera or an eye picks up as flicker, and 8 bits is all the picture carries. */
        ledcSetup(s * 3 + c, 5000, 8);
        ledcAttachPin(RGB_PINS[s][c], s * 3 + c);
        ledcWrite(s * 3 + c, 0);
      }
    }
    return;
  }
  if (fourBytes()) strip.updateType((isOwn() && STRIPS[ownKind].white == WHITE_FIRST ? NEO_W_RGB : NEO_RGBW) + NEO_KHZ800);
  strip.updateLength(sentLeds());
  if (isOwn()) {
    if (ownPower != NO_PIN) { pinMode(ownPower, OUTPUT); digitalWrite(ownPower, HIGH); }
    strip.setPin(ownPin);
  }
  if (isAura()) {
    strip.setPin(AURA_PIN);
    strip2.begin();
    strip2.clear();
    strip2.show();
  }
  strip.begin();
  strip.clear();
  strip.show();
}

/* The 25-LED picture on a strip of any length: the nearest of the 25 for each LED, so a longer strip shows the same picture, stretched.
   A strip whose length is set is sent a few more LEDs than that, always dark: a strip longer than the length set would otherwise
   leave its last LEDs showing whatever they last caught. A bar told it has fewer than it comes with is sent all of its own. */
struct SegPlan { int size[SEG_MAX], start[SEG_MAX], whole[SEG_MAX], first[SEG_MAX]; };
/* How long each stretch of n LEDs is; and for each, how many LEDs its picture is over and where in it this stretch begins. */
static void segPlan(SegPlan &p, int n) {
  for (int k = 0, at = 0, lead = -1; k < segCount; k++) {
    p.size[k] = k == segCount - 1 ? n - at : min<int>(segments[k].leds, n - at);
    at += p.size[k];
    p.start[k] = 0; p.whole[k] = p.size[k]; p.first[k] = k;
    if (segments[k].show == SG_BAR || (segments[k].show == SG_MORE && lead < 0)) lead = k;
    else if (segments[k].show == SG_MORE) { p.first[k] = lead; p.start[k] = p.whole[lead]; p.whole[lead] += p.size[k]; }
  }
}
/* What LED j of stretch k shows: red, green, blue. */
static const uint8_t *segLed(const SegPlan &p, int k, int j) {
  static const uint8_t DARK[3] = {0, 0, 0};
  const Segment &seg = segments[k];
  if (seg.show == SG_STATE) return segState;
  if (seg.show == SG_OFF) return DARK;
  const int over = p.whole[p.first[k]], in = p.start[k] + (seg.reversed ? p.size[k] - 1 - j : j);
  const int i = over == LED_COUNT ? in : min(LED_COUNT - 1, in * LED_COUNT / over);
  return seg.show == SG_BAR || seg.show == SG_MORE ? frame[i] : segPicture[k][i];
}
/* What is on the strip now, at 25 places along it, for the page: the bar's picture, or the segments'. */
static void stripPicture(uint8_t out[LED_COUNT][3]) {
  if (!segsOn()) { memcpy(out, frame, sizeof frame); return; }
  const int n = litLeds();
  SegPlan p;
  segPlan(p, n);
  for (int i = 0, k = 0, from = 0; i < LED_COUNT; i++) {
    const int at = (2 * i + 1) * n / (2 * LED_COUNT);
    while (k < segCount - 1 && at >= from + p.size[k]) from += p.size[k++];
    memcpy(out[i], segLed(p, k, at - from), 3);
  }
}
/* A weak supply. When the lights draw more than the supply or its cable can give, the voltage dips and the chip restarts
   (a brownout), comes back, lights up and dips again. Nothing here can measure the supply, so the restarts are what is
   gone by: DIPS_MANY of them, with less than a day of running between one and the next, and the lights are held to a
   part of what they would be, on every board and whatever they are showing; as many again, and to less. They stay so
   until the owner asks for full brightness, on the page: a power cut is no sign of a better supply, as many a bar goes
   off with its printer. The brightness setting itself is left alone, and frame[] and the page's picture with it. */
static const uint8_t DIPS_MANY = 3;
static const uint32_t DIPS_FORGET_MS = 86400000UL;
static const uint8_t DIM_TO[] = {100, 35, 12};   // percent of what each LED would be sent
static uint8_t dimStep = 0;   // which of DIM_TO
static uint8_t dipCount = 0;  // dips since the last step, or since a day without one
static inline uint8_t dimmed(uint8_t v) { return dimStep ? (v * DIM_TO[dimStep] + 99) / 100 : v; }   // rounded up: what is lit stays lit
/* One LED of a strip. The Lux has a white LED beside each three colours, and its white is that LED alone with the colours off, as
   BTT's own firmware does it: whiter than the three mixed, and the two are never lit together. Greys are white turned down, so
   they go the same way and a white that fades stays on the one LED. Any other colour leaves the white one dark, and so does every
   other board, an own strip with white LEDs included. */
static void outLed(Adafruit_NeoPixel &s, int at, const uint8_t c[3]) {
  if (isLux() && c[0] == c[1] && c[1] == c[2]) { s.setPixelColor(at, (uint32_t)dimmed(c[0]) << 24); return; }
  uint8_t wire[3];
  wireOrder(dimmed(c[0]), dimmed(c[1]), dimmed(c[2]), wire);
  s.setPixelColor(at, wire[0], wire[1], wire[2]);
}
static void outSegments(Adafruit_NeoPixel &s, int n) {
  SegPlan p;
  segPlan(p, n);
  for (int k = 0, at = 0; k < segCount; k++) for (int j = 0; j < p.size[k]; j++, at++) {
    outLed(s, reversed ? n - 1 - at : at, segLed(p, k, j));
  }
}
static void outStrip(Adafruit_NeoPixel &s) {
  const int sent = s.numPixels(), n = &s == &strip ? min<int>(litLeds(), sent) : sent;
  if (segsOn() && &s == &strip) outSegments(s, n);
  else for (int j = 0; j < n; j++) {
    const int i = n == LED_COUNT ? j : min(LED_COUNT - 1, j * LED_COUNT / n);
    outLed(s, reversed ? n - 1 - j : j, frame[i]);
  }
  for (int j = n; j < sent; j++) s.setPixelColor(j, 0);
  s.show();
}
static void outShow() {
  if (myBoard == BD_NONE) return;
  if (isRgb()) {
    for (int s = 0; s < 2; s++) {
      /* An average, so a half-full progress bar is half as bright rather than a guess at one LED. */
      int from = 0, to = LED_COUNT;
      if (rgbSplit) { from = s == 0 ? 0 : LED_COUNT / 2; to = s == 0 ? (LED_COUNT + 1) / 2 : LED_COUNT; }
      if (reversed && rgbSplit) { const int f = LED_COUNT - to, t = LED_COUNT - from; from = f; to = t; }
      uint32_t sum[3] = {0, 0, 0};
      for (int i = from; i < to; i++) for (int c = 0; c < 3; c++) sum[c] += frame[i][c];
      const int n = max(1, to - from);
      uint8_t wire[3];
      wireOrder(dimmed(sum[0] / n), dimmed(sum[1] / n), dimmed(sum[2] / n), wire);
      for (int c = 0; c < 3; c++) ledcWrite(s * 3 + c, wire[c]);
    }
    return;
  }
  if (strip.numPixels() != sentLeds()) { strip.clear(); strip.show(); strip.updateLength(sentLeds()); }
  outStrip(strip);   // the P2's own 25, the PopStatus's 27, the Aura's 60 or 42, the length set for a strip that is plugged in, or the owner's own number
  if (isAura()) outStrip(strip2);
}

/* The bar and every segment dark. */
static void outDark() {
  memset(frame, 0, sizeof frame);
  memset(segState, 0, sizeof segState);
  memset(segPicture, 0, sizeof segPicture);
  segLevel = 0;
  segAside = false;
  outShow();
}

static void renderProgress() {
  const float lit = barProgress / 100.0f * LED_COUNT;
  const float level = max((schedActive() ? schedLevel : brightness) / 100.0f, 0.5f);
  const float head = (millis() % ((LED_COUNT + 6) * 100UL)) / 100.0f - 3.0f;   // ten LEDs a second; the remainder is taken in whole milliseconds, which a float of the uptime cannot hold after a few days
  for (int i = 0; i < LED_COUNT; i++) {
    float v = lit - i >= 1 ? 0.75f : lit - i > 0 ? max(lit - i, 0.2f) * 0.75f : 0.12f;
    if (i < lit) v += 0.25f * max(0.0f, 1 - fabsf(i - head) / 3.0f);
    const float scale = v * v * level;
    const uint8_t r = ((PROGRESS_COLOUR >> 16) & 255) * scale, g = ((PROGRESS_COLOUR >> 8) & 255) * scale, b = (PROGRESS_COLOUR & 255) * scale;
    frame[i][0] = r; frame[i][1] = g; frame[i][2] = b;
  }
  for (int c = 0; c < 3; c++) segState[c] = ((PROGRESS_COLOUR >> (16 - 8 * c)) & 255) * level;
  segLevel = level;
  memset(segPicture, 0, sizeof segPicture);   // the effects and the music wait: an update needs the time they take
  segAside = !segShowsBar();
  outShow();
}

/* ----------------------------------------------------- music together -- */
/* The parts this bar follows, as a share of the eight: [from, to). */
static void musicSlice(float &from, float &to) {
  switch (musicPart) {
    case MP_WHOLE: from = 0; to = BANDS; return;
    case MP_BASS: from = 0; to = 2.5f; return;
    case MP_MIDS: from = 2.5f; to = 5.5f; return;
    case MP_HIGHS: from = 5.5f; to = BANDS; return;
    default: from = (float)BANDS * musicPos / musicOf; to = (float)BANDS * (musicPos + 1) / musicOf; return;
  }
}
/* The eight parts now, from this bar's microphone or the group's. */
static void musicBands(float out[BANDS]) {
  const bool own = hasMic() && audioRunning;
  for (int k = 0; k < BANDS; k++) out[k] = (own ? bandOwn[k] : bandInLive() ? bandIn[k] : 0) / 255.0f;
}
static float sliceLevel(const float bands[BANDS], float from, float to) {
  float sum = 0, weight = 0;
  for (int k = 0; k < BANDS; k++) {
    const float w = max(0.0f, min(to, k + 1.0f) - max(from, (float)k));
    sum += bands[k] * w; weight += w;
  }
  return weight > 0 ? sum / weight : 0;
}
/* What a frame of music works from, set once a frame by musicFrame. */
static float mLevel = 0, mPeak = 0, mPulse = 0;
static float mWaves[4] = {-100, -100, -100, -100};   // seconds since each recent beat on the low parts, for Wave
static float mRings[4] = {9, 9, 9, 9};               // seconds since each recent hit in this bar's part, for Ripple
static float mFlow[LED_COUNT], mSpark[LED_COUNT], mSoft = 0;   // Flow's history, Sparkle's LEDs, Glow's slow level
static void musicFrame(float dt) {
  /* The styles' own movement runs at the chosen speed; telling a beat from the sound does not. */
  const float ds = dt * (0.25f + musicSpeed / 100.0f * 1.5f);
  /* Music starting again after a while: last time's peak, trail and sparkles are let go. */
  static uint32_t lastAt = 0;
  if (!lastAt || millis() - lastAt > 1000) {
    mPeak = mPulse = mSoft = 0;
    for (float &w : mWaves) w = -100;
    for (float &g : mRings) g = 9;
    memset(mFlow, 0, sizeof mFlow); memset(mSpark, 0, sizeof mSpark);
  }
  lastAt = millis() | 1;
  float bands[BANDS], from, to;
  musicBands(bands);
  musicSlice(from, to);
  /* Alone and on its own microphone, the whole sound is the meter the bar always had. */
  const bool whole = from <= 0 && to >= BANDS;
  mLevel = whole && hasMic() && audioRunning ? musicLevel : sliceLevel(bands, from, to);
  /* The peak sits on the highest point reached and settles back slowly after a moment. */
  static float hold = 0;
  if (mLevel >= mPeak) { mPeak = mLevel; hold = 0.4f; }
  else if ((hold -= ds) < 0) mPeak = max(mLevel, mPeak - ds * 0.35f);
  /* A beat in this bar's part: a jump well above what the part has been doing lately. */
  static float avg = 0, since = 1;
  since += dt;
  for (float &g : mRings) g += ds;
  if (mLevel > avg + 0.18f && mLevel > 0.3f && since > 0.18f) {
    mPulse = 1; since = 0;
    int oldest = 0;
    for (int n = 1; n < 4; n++) if (mRings[n] > mRings[oldest]) oldest = n;
    mRings[oldest] = 0;
  }
  /* Flow: the level goes in at the start and moves along, 25 LEDs a second. */
  static float flowAcc = 0;
  for (flowAcc += ds; flowAcc >= 0.04f; flowAcc -= 0.04f) { memmove(mFlow + 1, mFlow, sizeof(float) * (LED_COUNT - 1)); mFlow[0] = mLevel; }
  /* Sparkle: LEDs catch at random, more of them the louder it is, and fade. */
  const float sparkFade = expf(-ds * 6);
  for (int i = 0; i < LED_COUNT; i++) {
    mSpark[i] *= sparkFade;
    if ((esp_random() & 0xFFFF) / 65536.0f < mLevel * mLevel * ds * 14) mSpark[i] = 1;
  }
  mSoft += (mLevel - mSoft) * min(1.0f, ds * 4);
  avg += (mLevel - avg) * min(1.0f, dt * 3);
  mPulse *= expf(-ds * 5);
  /* Wave goes by the lowest parts for every bar alike, so the whole group sees the same beats. */
  const float low = sliceLevel(bands, 0, 2);
  static float lowAvg = 0, lowSince = 1;
  lowSince += dt;
  for (float &w : mWaves) w += ds;
  if (low > lowAvg + 0.18f && low > 0.3f && lowSince > 0.25f) {
    lowSince = 0;
    int oldest = 0;
    for (int n = 1; n < 4; n++) if (mWaves[n] > mWaves[oldest]) oldest = n;
    mWaves[oldest] = 0;
  }
  lowAvg += (low - lowAvg) * min(1.0f, dt * 3);
}
static void musicColour(int i, float t, uint8_t &r, uint8_t &g, uint8_t &b) {
  const float along = (float)i / (LED_COUNT - 1);
  switch (musicColours) {
    /* Across the group: each bar its own hue, from red at the low end of the sound to violet at the top. */
    case MC_ACROSS: hsv(0.78f * (musicPos + 0.25f * along) / max(1, (int)musicOf), r, g, b); return;
    case MC_OWN: {
      const float k = (musicPos + along) / max(1, (int)musicOf);
      r = ((musicC1 >> 16) & 255) + ((int)((musicC2 >> 16) & 255) - (int)((musicC1 >> 16) & 255)) * k;
      g = ((musicC1 >> 8) & 255) + ((int)((musicC2 >> 8) & 255) - (int)((musicC1 >> 8) & 255)) * k;
      b = (musicC1 & 255) + ((int)(musicC2 & 255) - (int)(musicC1 & 255)) * k;
      return;
    }
    case MC_CYCLE: hsv(fmodf(t * 0.03f * (0.25f + musicSpeed / 100.0f * 1.5f) + 0.25f * musicPos / max(1, (int)musicOf) + 0.1f * along, 1), r, g, b); return;
    default: meterColour(along, r, g, b); return;
  }
}
static void musicLed(int i, float t, uint8_t style, uint8_t &r, uint8_t &g, uint8_t &b, float &v) {
  musicColour(i, t, r, g, b);
  switch (style) {
    case MS_PULSE: v = 0.08f + 0.92f * max(mPulse, mLevel * 0.35f); return;
    case MS_CENTRE: {
      const float lit = mLevel * (LED_COUNT / 2.0f + 0.5f) - fabsf(i - (LED_COUNT - 1) / 2.0f);
      v = lit >= 1 ? 1 : lit > 0 ? lit : 0;
      return;
    }
    case MS_FLOW: v = mFlow[i]; return;
    case MS_RIPPLE: {
      /* Each hit sends a ring out from the middle to both ends, fading as it goes. */
      const float d = fabsf(i - (LED_COUNT - 1) / 2.0f);
      float w = 0;
      for (float age : mRings) {
        if (age > 1.2f) continue;
        const float off = fabsf(d - age * 20);
        if (off < 1.5f) w = max(w, (1 - off / 1.5f) * (1 - age / 1.2f));
      }
      v = max(w, mLevel * 0.15f);
      return;
    }
    case MS_SPARKLE: v = max(mSpark[i], mLevel * 0.1f); return;
    case MS_GLOW: v = 0.06f + 0.94f * mSoft; return;
    case MS_WAVE: {
      /* Each beat sends a band of light down the group in name order, about two thirds of a second end to end; this bar draws its own stretch of it. */
      const float span = (float)LED_COUNT * musicOf, at = (float)LED_COUNT * musicPos + i, speed = span / 0.65f;
      float w = 0;
      for (float since : mWaves) {
        const float behind = since * speed - at;
        if (behind > -2 && behind < 8) w = max(w, behind < 0 ? 1 + behind / 2 : 1 - behind / 8);
      }
      v = max(w, mLevel * 0.25f);
      return;
    }
    default: {
      const float lit = mLevel * LED_COUNT - i;
      v = lit >= 1 ? 1 : lit > 0 ? lit : 0;
      if (mPeak > 0.04f && i == min(LED_COUNT - 1, (int)(mPeak * LED_COUNT))) v = 1;
      return;
    }
  }
}

/* Whether the bar is dancing to music now: Music mode, or Music between prints while the printer is not busy with a
   print. A colour from Home Assistant and a look being tried from the page go over both. */
static bool musicShowing(State state, Source source) {
  if (source == SRC_PREVIEW || haManual) return false;
  const bool sound = hasMic() || bandInLive();
  if (mode == MODE_MUSIC) return sound;
  return musicIdle && sound && (state == ST_IDLE || state == ST_READY || state == ST_FINISHED || state == ST_OFFLINE);
}

/* The effects that are drawn for the whole bar at once (paintEffect), ahead of asking lookLed for each LED. */
static bool isLamp(uint8_t effect) { return effect >= FX_GRADIENT && effect != FX_MARQUEE; }
/* One LED of a look: its colour, and how bright it is before the level. fillTo is how far Fill and its like go, 0 to 25. */
static void lookLed(int i, const Look &look, float fillTo, float t, uint8_t &r, uint8_t &g, uint8_t &b, float &v) {
  /* 1-100 on the page is 0.1 to 2 cycles a second. */
  const float rate = 0.1f + look.speed / 100.0f * 1.9f, unlit = glow ? 0.2f : 0;   // what an unlit LED shows: see render
  const uint8_t baseR = (look.colour >> 16) & 255, baseG = (look.colour >> 8) & 255, baseB = look.colour & 255;
  r = baseR; g = baseG; b = baseB; v = 1;
  switch (look.effect) {
    case FX_BREATHE: v = (glow ? 0.10f : 0) + (glow ? 0.90f : 1) * (0.5f - 0.5f * cosf(2 * PI * t * rate * 0.5f)); break;
    case FX_FILL: case FX_MARQUEE: {
      /* The LED the edge is in is lit in proportion, so progress moves smoothly rather than a whole LED at a time. The rest stay faintly lit so the bar never looks switched off mid-print. */
      float lit = fillTo - i;
      /* Marquee: the filled part sits a little lower and a band three LEDs either side runs through it from the start to the edge, faster with the speed. */
      float m = 1;
      if (look.effect == FX_MARQUEE && lit > 0) {
        const float head = fmodf(t * rate * 8, fillTo + 6) - 3;
        m = 0.55f + 0.45f * max(0.0f, 1 - fabsf(i - head) / 3.0f);
      }
      v = lit >= 1 ? m : lit > 0 ? max(lit * m, unlit) : unlit;
      /* A second colour the owner chose is the background: at 12% (0.1225 = 0.35 squared), enough to tell its colour, with the edge LED blending from it to the first. */
      if (look.colour2 != AUTO && look.colour2 != NONE) {
        const float k = constrain(lit, 0.0f, 1.0f) * m, under = (1 - constrain(lit, 0.0f, 1.0f)) * 0.1225f;
        r = baseR * k + ((look.colour2 >> 16) & 255) * under;
        g = baseG * k + ((look.colour2 >> 8) & 255) * under;
        b = baseB * k + (look.colour2 & 255) * under;
        v = 1;
      }
      break;
    }
    case FX_FLASH: v = fmodf(t * rate * 2, 1) < 0.5f ? 1 : (glow ? 0.15f : 0); break;
    case FX_CHASE: {
      float head = fmodf(t * rate * LED_COUNT * 0.5f, LED_COUNT);
      float behind = fmodf(head - i + LED_COUNT, LED_COUNT);
      v = behind < 6 ? 1 - behind / 6 : unlit;
      if (v < unlit) v = unlit;
      break;
    }
    case FX_RAINBOW: hsv(fmodf((float)i / LED_COUNT + t * rate * 0.2f, 1), r, g, b); break;
    default:
      if (isLamp(look.effect)) {
        r = constrain(fxColour[i][0], 0.0f, 255.0f); g = constrain(fxColour[i][1], 0.0f, 255.0f); b = constrain(fxColour[i][2], 0.0f, 255.0f);
        v = fxLevel[i];
      }
      break;
  }
}

/* The pictures of the segments that have an effect or a music style of their own. After the bar's own, which uses the same
   workings, and even with no segments at all, so that what one remembered is let go. heard: the music has been listened to
   for this frame already. */
static void drawSegments(float fillTo, float t, float dt, bool heard) {
  static FxMemory *memory[SEG_MAX];
  for (int k = 0; k < SEG_MAX; k++) {
    const Segment &seg = segments[k];
    const bool here = k < segCount && !isRgb(), own = here && seg.show == SG_EFFECT, lamp = own && isLamp(seg.effect);
    if (!lamp && memory[k]) { free(memory[k]); memory[k] = nullptr; }
    if (!own && !(here && seg.show == SG_MUSIC)) continue;
    if (lamp && !memory[k]) memory[k] = (FxMemory *)calloc(1, sizeof(FxMemory));
    if (segLevel <= 0 || (lamp && !memory[k])) { memset(segPicture[k], 0, sizeof segPicture[k]); continue; }
    const Look look(seg.colour, seg.effect, seg.speed, seg.colour2);
    if (lamp) paintEffect(look.effect, look.colour, secondColour(look), look.speed, esp_timer_get_time() / 1e6, dt, *memory[k]);
    if (!own && !heard) { musicFrame(dt); heard = true; }
    for (int i = 0; i < LED_COUNT; i++) {
      uint8_t r, g, b;
      float v = 0;
      if (own) lookLed(i, look, fillTo, t, r, g, b, v); else musicLed(i, t, seg.style, r, g, b, v);
      const float scale = v * v * segLevel;
      segPicture[k][i][0] = r * scale; segPicture[k][i][1] = g * scale; segPicture[k][i][2] = b * scale;
    }
  }
}
/* How bright the segments that are not the bar are: the bar's own brightness, whatever a state's look has, so a steady light
   stays steady; but dark or dim with the schedule, and with Idle or Offline once their time is up. */
static float plainLevel(bool timeUp) { return (schedActive() ? schedLevel : timeUp ? min(brightness, timeUpLevel) : brightness) / 100.0f; }

/* Early in the start, before the lights and the radio take their power: a supply that is too weak may not last much longer.
   Each count is written down before anything else happens, for the same reason. */
static void dipsBegin() {
  dimStep = min<uint8_t>(prefs.getUChar("dimstep", 0), sizeof DIM_TO - 1);
  dipCount = prefs.getUChar("dips", 0);
  if (esp_reset_reason() == ESP_RST_BROWNOUT) {
    const bool last = dimStep == sizeof DIM_TO - 1;
    if (++dipCount >= DIPS_MANY && !last) {
      dimStep++;
      dipCount = 0;
      prefs.putUChar("dimstep", dimStep);
      logLine("Power: dipped %u times, lights held to %u%%", (unsigned)DIPS_MANY, (unsigned)DIM_TO[dimStep]);
    }
    if (last && dipCount > DIPS_MANY) dipCount = DIPS_MANY;   // as dim as it goes: nothing more to count to
    if (prefs.getUChar("dips", 0) != dipCount) prefs.putUChar("dips", dipCount);
  }
}
/* A day without a dip: the ones before it were not the start of a run. */
static void dipsWatch() {
  if (dipCount && millis() > DIPS_FORGET_MS) { dipCount = 0; prefs.remove("dips"); }
}
static void render() {
  if (barProgress >= 0) return renderProgress();
  /* Seconds, starting again every 10,000 of them. A float of the whole uptime runs out of digits: the effects went jerky after a couple of weeks and the error flash stopped after 39 days (0.7.11). At 10,000 s every speed on the page has done a whole number of breathe, flash, chase and rainbow cycles, so nothing jumps there. */
  const float t = (millis() % 10000000UL) / 1000.0f;
  static uint32_t lastFrameMs = 0;
  const float dt = lastFrameMs ? min(0.1f, (millis() - lastFrameMs) / 1000.0f) : 0.025f;
  lastFrameMs = millis();
  /* Another bar's lights, when this one mirrors it; the button's own notice still shows over them. */
  if (mirrorLive() && !(noticeUntil && millis() < noticeUntil)) {
    memcpy(frame, mirrorFrame, sizeof frame);
    /* Only the other bar's picture comes across, so its brightest LED stands for its colour, followed slowly: in a picture of many
       colours another LED is the brightest each moment. A black picture is not a bar that is off (a print at 0%, music in a quiet
       room): it says which. One before 1.7 does not, and there 5 s of black is taken for off. */
    static uint32_t litAt = 0;
    static float hue[3];
    int most = 0, best = 0;
    for (int i = 0; i < LED_COUNT; i++) { const int sum = frame[i][0] + frame[i][1] + frame[i][2]; if (sum > most) { most = sum; best = i; } }
    if (most) { litAt = millis() | 1; for (int c = 0; c < 3; c++) hue[c] += (frame[best][c] - hue[c]) * min(1.0f, dt * 2); }
    const bool on = mirrorLevel ? mirrorLevel > 1 : litAt && millis() - litAt < 5000;
    for (int c = 0; c < 3; c++) segState[c] = on ? hue[c] : 0;
    segLevel = !on ? 0 : mirrorLevel ? (mirrorLevel - 1) / 100.0f : plainLevel(false);
    float fill = 0;
    if (segCount) { Source source; shown(fill, source); }
    drawSegments(fill / 100.0f * LED_COUNT, t, dt, false);
    segAside = false;
    outShow();
    mirrorSend();
    return;
  }
  float fill;
  Source source;
  const State state = shown(fill, source);
  /* Music mode takes the bar over, except while a look is being tried from the page. */
  /* A colour or effect chosen in Home Assistant holds the bar until it is handed back ("Follow the printer"); only a look being tried from the page goes over it. */
  const bool manual = haManual && source != SRC_PREVIEW;
  const bool music = musicShowing(state, source);
  const bool notice = noticeUntil && millis() < noticeUntil;
  if (!notice) noticeUntil = 0;
  /* Dark with the printer's light: everything but an error, a look being tried and the button's notices. */
  if (lightDarkNow() && state != ST_ERROR && source != SRC_PREVIEW && !notice) {
    outDark();
    mirrorSend();
    return;
  }
  /* An add-on gets the bar only in the mode that follows the printer, and never over a look being tried. */
  const Addon *addon = manual || music || source == SRC_PREVIEW ? nullptr : addonNow(state);
  /* An add-on that sends a "look" is drawn by the same effects as the bar's own states. */
  const Look look = manual ? haLook : addon && addon->kind == ADDON_LOOK ? addon->look : stateLook(state, source);
  if (addon && addon->kind == ADDON_LOOK) fill = addon->fill;
  if (manual) fill = 100;
  const bool dark = state == ST_OFF && !addon && !manual;
  const float fillTo = fill / 100.0f * LED_COUNT;
  /* The dark spell's level wins; otherwise the state's own brightness, where it has one. Only the bar's own looks have one: a look from Home Assistant or an add-on keeps the bar's. */
  const uint8_t ownLevel = manual || (addon && addon->kind == ADDON_LOOK) ? 0 : looks[state].level;
  uint8_t lit = schedActive() ? schedLevel : ownLevel ? ownLevel : brightness;
  /* Idle or Offline past its time limit, with a dim level chosen: dimmed, never brightened. The dark spell's level already wins. */
  const bool timeUp = !schedActive() && timeUpLevel && (state == ST_IDLE || state == ST_OFFLINE) && source != SRC_PREVIEW && stateOverLimit(state);
  if (timeUp) lit = min(lit, timeUpLevel);
  const float level = lit / 100.0f;
  const uint8_t baseR = (look.colour >> 16) & 255, baseG = (look.colour >> 8) & 255, baseB = look.colour & 255;
  /* Meters share the bar equally, with one dark LED between neighbours so two full meters do not read as one. */
  const int meters = addon && addon->kind == ADDON_METERS ? addon->meterCount : 0;
  const float meterSpan = meters ? (LED_COUNT - (meters - 1)) / (float)meters : 0;
  /* What an unlit LED shows: 0.2 squared below is a 4% glow (0.05 came out as nothing at all on the real LEDs, 0.1.0), or fully off when the owner turned the glow off (0.7.17: "the LEDs that should be off sit at 1%"). */
  const float unlit = glow ? 0.2f : 0;
  const bool lampFx = !dark && !music && isLamp(look.effect);
  if (music) musicFrame(dt);
  if (lampFx) paintEffect(look.effect, look.colour, secondColour(look), look.speed, esp_timer_get_time() / 1e6, dt, fxMemory);   // microseconds since start in 64 bits: no wrap for centuries

  for (int i = 0; i < LED_COUNT; i++) {
    uint8_t r = baseR, g = baseG, b = baseB;
    float v = 1;
    if (notice) {
      r = g = b = 255;
      v = i < noticeQuarters * LED_COUNT / 4 ? 0.7f : 0;
    } else if (music) {
      musicLed(i, t, musicStyle, r, g, b, v);
    } else if (addon && addon->kind == ADDON_FRAME) {
      r = addon->pixels[i][0]; g = addon->pixels[i][1]; b = addon->pixels[i][2];
    } else if (meters) {
      const int which = min(meters - 1, (int)(i / (meterSpan + 1)));
      const float within = i - which * (meterSpan + 1);
      const uint32_t colour = addon->meterColour[which];
      r = (colour >> 16) & 255; g = (colour >> 8) & 255; b = colour & 255;
      if (within >= meterSpan) v = 0;   // the gap
      else {
        const float lit = addon->meterValue[which] / 100.0f * meterSpan - within;
        v = lit >= 1 ? 1 : lit > 0 ? max(lit, unlit) : unlit;
      }
    } else lookLed(i, look, fillTo, t, r, g, b, v);
    if ((dark && !music && !notice) || haOff) v = 0;
    /* Squared: LEDs are far from linear, and without it "breathe" spends most of its time looking fully on. */
    const float scale = v * v * level;
    r = r * scale; g = g * scale; b = b * scale;
    frame[i][0] = r; frame[i][1] = g; frame[i][2] = b;
  }
  const bool out = (dark && !music && !notice) || haOff;
  segState[0] = out ? 0 : baseR * level; segState[1] = out ? 0 : baseG * level; segState[2] = out ? 0 : baseB * level;
  segLevel = out ? 0 : plainLevel(timeUp);
  drawSegments(fillTo, t, dt, music);
  segAside = (notice || source == SRC_PREVIEW) && !segShowsBar();
  outShow();
  mirrorSend();
}

/* ----------------------------------------------------------- Wi-Fi -- */

static String wifiSsid, wifiPass;
static bool apUp = false;
static uint32_t scanHoldAt = 0;   // set while a scan has the saved network's retries held back (see scanStart)
/* The last scan's answer, kept. While someone is on the hotspot they get this instead of a new scan: a scan takes the
   radio off the hotspot's channel for a moment, and a phone on it lost the hotspot and closed the page. */
static String scanCache;
static uint32_t scanCacheAt = 0;
static uint8_t sameNames = 0;     // access points with the bar's own network's name in the last scan
static int8_t sameBest = 0;       // and the strongest one's signal
static void scanStart();
static void scanCollect();
static bool apByButton = false;       // asked for by hand, so it is not taken down again just because Wi-Fi is fine
static uint32_t connectedSince = 0;   // 0 while not connected
static uint32_t lastTryAt = 0;

/* New Wi-Fi details given while the bar is on a working network are tried before they are kept (after 1.0.0). If the bar cannot
   join within TRY_MS it goes back to the network it was on and the page says why, so a typo or a name typed into the wrong
   box no longer takes the bar off the network. */
static String trySsid, tryPass;       // being tried; empty when nothing is
static uint32_t tryFrom = 0;
static const uint32_t TRY_MS = 30000;
static String triedSsid;              // the last one tried, for the page
static int8_t triedState = 0;         // 0 none, 1 trying, 2 joined, -1 not joined
static uint8_t triedReason = 0;
static uint32_t triedAt = 0;

static const char *tryWhy(uint8_t reason) {
  switch (reason) {
    case 201: return "the bar could not find that network";
    case 2: case 15: case 202: case 204: return "the password looks wrong";
    case 200: return "its signal was too weak";
    default: return "it did not let the bar join";
  }
}

/* Read back rather than trusting the write: a full settings store refuses it without a word, and half of a new network
   (its name with the old password) would leave the bar on neither. What was there is put back. */
static bool saveWifi(const char *ssid, const char *pass) {
  const bool had = prefs.isKey("ssid");
  const String oldSsid = prefs.getString("ssid", ""), oldPass = prefs.getString("pass", "");
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  if (prefs.getString("ssid", "") == ssid && prefs.getString("pass", "") == pass) return true;
  if (had) { prefs.putString("ssid", oldSsid); prefs.putString("pass", oldPass); }
  else { prefs.remove("ssid"); prefs.remove("pass"); }
  return false;
}

/**
 * The Wi-Fi the bar was already on, read from stock's own settings.
 *
 * Stock keeps it in one 228-byte record (namespace app_nvs, key wifi_info):
 * network name at byte 0 (33 bytes), password at byte 33 (64 bytes). The
 * layout was worked out from where the fields sit in the backup, without the
 * values being looked at. Reading it here means nobody has to type the
 * password into anything for the first boot.
 *
 * The RGB Controller's stock firmware leaves more room for the name, so its
 * password starts later, and the record's size says which it is, as the
 * version does not (there are two V1.0.0s): 230 bytes has it at byte 34, 232
 * at byte 35. Read at 33 it came out empty, and the bar never joined (up to
 * 1.7.16). Every other stock image that has been read has it at 33.
 */
static bool readStockWifi(String &ssid, String &pass) {
  nvs_handle_t handle;
  if (nvs_open("app_nvs", NVS_READONLY, &handle) != ESP_OK) return false;
  uint8_t blob[256];   // 228 bytes on the P2, 244 on the Panda Aura, 230 or 232 on the RGB Controller: the same two fields first
  size_t length = sizeof blob;
  esp_err_t result = nvs_get_blob(handle, "wifi_info", blob, &length);
  nvs_close(handle);
  if (result != ESP_OK || length < 97) return false;
  const size_t passAt = length == 230 ? 34 : length == 232 ? 35 : 33;
  blob[32] = 0;
  blob[passAt + 63] = 0;
  ssid = String((const char *)blob);
  pass = String((const char *)blob + passAt);
  return ssid.length() > 0;
}

/* The hotspot's default password: the same on every bar and written in the README, as a router's default is, so an owner
   locked out of a bar inside a case or behind a big printer needs no label, button or plug to get back in (up to 1.0.0
   it was made from the MAC address). The hotspot is only up while the bar is off its Wi-Fi, unless the owner keeps it on,
   and the page asks those owners to set their own. */
static const char AP_DEFAULT_PASS[] = "pandastate";
static String apPassword() { return String(AP_DEFAULT_PASS); }

/**
 * The bar's own Wi-Fi network (access point), as stock had: the way in when
 * the home network is gone, renamed or mistyped. By default it comes up by
 * itself after a minute without Wi-Fi and goes away a minute after Wi-Fi is
 * back; it can be kept on all the time instead. It cannot be switched off for
 * good: a bar with no Wi-Fi and no hotspot could only be reached over USB.
 */
static String apSsid, apPass;
static bool apAlways = false;

static void loadAp() {
  apSsid = prefs.getString("apssid", BOARDS[myBoard].apSsid);
  apPass = prefs.getString("appass", "");
  if (apPass.length() < 8) apPass = apPassword();
  apAlways = prefs.getBool("apalways", false);
}

/* The hotspot's address. 192.168.4.1 as stock had, and as the README says, whenever the bar is off its Wi-Fi: that is when
   the hotspot is the way in. Some home routers hand out 192.168.4.x themselves, and a bar on such a network with its
   hotspot up had the same addresses on both sides: answers meant for the home network could leave by the hotspot, and
   the bar dropped off the home network while the hotspot was up. So while the bar is on a network that overlaps
   192.168.4.0/24, the hotspot takes the first of the others that does not overlap it. */
static const uint8_t AP_NETS[][4] = {{192, 168, 4, 1}, {10, 42, 0, 1}, {172, 16, 42, 1}};
static const IPAddress AP_MASK(255, 255, 255, 0);

static bool apOverlaps(const IPAddress &ap, const IPAddress &net, const IPAddress &mask) {
  const uint32_t m = (uint32_t)mask & (uint32_t)AP_MASK;   // the wider of the two networks decides
  return ((uint32_t)ap & m) == ((uint32_t)net & m);
}

/* The address the hotspot should have with the bar as it is now: the first one clear of the home network, if it is on one. */
static IPAddress apAddressNow() {
  const bool onWifi = WiFi.status() == WL_CONNECTED && (uint32_t)WiFi.localIP() != 0;
  for (const auto &n : AP_NETS) {
    const IPAddress ip(n[0], n[1], n[2], n[3]);
    if (!onWifi || !apOverlaps(ip, WiFi.localIP(), WiFi.subnetMask())) return ip;
  }
  return IPAddress(AP_NETS[0][0], AP_NETS[0][1], AP_NETS[0][2], AP_NETS[0][3]);   // a home network wider than all three: nothing better to pick
}

/* Gives the hotspot this address, if it does not have it already. Setting it restarts the hotspot's address handout, so
   it is only done when the address really changes. */
static bool apSetAddress(const IPAddress &ip) {
  if (WiFi.softAPIP() == ip) return false;
  WiFi.softAPConfig(ip, ip, AP_MASK);
  return true;
}

static void startAp() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSsid.c_str(), apPass.c_str());
  apSetAddress(apAddressNow());
  apUp = true;
}

/* A hotspot that is up when the bar joins a network on its addresses moves out of the way. Not while someone is on the
   hotspot, who would lose the page mid-step, unless that has gone on for two minutes: a device left on the hotspot must
   not keep the bar off its home network for good. It does not move back when Wi-Fi drops: that would only move it again
   when Wi-Fi returns. */
/* The page opens by itself when a phone or computer joins the hotspot, as a hotel's Wi-Fi sign-in does. Joining a
   network, a device asks a known address whether it has reached the internet. On the hotspot every name is answered
   with the bar's own address, so that question reaches the bar, which answers it by sending the device to its page:
   the device shows it at once. Only on the hotspot: a request that came in over the home network is never redirected. */
static DNSServer portalDns;
static uint32_t portalAt = 0;   // the address the name answers point to; 0 while they are off

static void portalLoop() {
  const uint32_t want = apUp ? (uint32_t)WiFi.softAPIP() : 0;
  if (want != portalAt) {
    if (portalAt) portalDns.stop();
    if (want) portalDns.start(53, "*", WiFi.softAPIP());
    portalAt = want;
  }
  if (portalAt) portalDns.processNextRequest();
}

/* A request that came over the hotspot for some other name (a device checking for the internet) is sent to the page. */
static bool portalSend() {
  if (!apUp || server.client().localIP() != WiFi.softAPIP()) return false;
  const String ap = WiFi.softAPIP().toString();
  if (server.hostHeader() == ap) return false;
  server.sendHeader("Location", "http://" + ap + "/");
  server.sendHeader("Cache-Control", "no-store");
  server.send(302, "text/plain", "");
  return true;
}

static void apKeepClear() {
  static uint32_t clashSince = 0;
  if (!apUp || WiFi.status() != WL_CONNECTED || (uint32_t)WiFi.localIP() == 0
      || !apOverlaps(WiFi.softAPIP(), WiFi.localIP(), WiFi.subnetMask())) { clashSince = 0; return; }
  if (!clashSince) clashSince = millis() | 1;
  if (WiFi.softAPgetStationNum() && millis() - clashSince < 120000) return;
  const IPAddress was = WiFi.softAPIP();
  if (!apSetAddress(apAddressNow())) return;
  clashSince = 0;
  logLine("Setup hotspot: the home network uses its addresses (%s), so it moved from %s to %s",
          WiFi.localIP().toString().c_str(), was.toString().c_str(), WiFi.softAPIP().toString().c_str());
}

static void stopAp() {
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apUp = false;
}

/* A fixed address (1.2), for owners who want the bar at one address without setting it up in the router. Off unless
   the owner turns it on. A wrong one leaves the bar on Wi-Fi but out of everyone's reach, so it is tried before it is
   kept: the page has to open the bar at the new address within FIXED_TRY_MS, or the bar goes back to an address from
   the router. A kept one that stops working later (a new router, a different range) is caught at start-up: if, within
   FIXED_CHECK_MS of joining, the bar has neither got the time from the internet, nor reached its printer, nor been
   opened at that address, it takes an address from the router until the next restart, and the page says so. */
static char pagePwHash[65] = "";   // the page password (see "page password" below): hex SHA-256 of "panda-state:" + it; empty: none
static const uint32_t FIXED_TRY_MS = 90000, FIXED_CHECK_MS = 180000;
static uint32_t fixedIp = 0, fixedGw = 0, fixedMask = 0, fixedDns = 0;   // kept; 0: from the router
static uint32_t tryIp = 0, tryGw = 0, tryMask = 0, tryDns = 0, fixedTryAt = 0;   // being tried
static bool fixedGaveUp = false;           // this start: the kept one did not work, so the router's is used
static uint8_t fixedTryResult = 0;         // 1 kept, 2 undone: nothing opened the bar at it in time
static uint32_t fixedJoinedAt = 0, lanSeenAt = 0;   // when Wi-Fi came up with the fixed address; the last page request over Wi-Fi at it

/* Only ever a fixed address, set while running. Going back to the router's is never done that way: on this framework
   it left the bar on Wi-Fi with no address at all, out of reach until it was unplugged. A restart does it instead,
   with nothing fixed kept, or with the start-up told to leave the kept one out once (fixedSkip). */
static void applyAddress(uint32_t ip, uint32_t gw, uint32_t mask, uint32_t dns) {
  WiFi.config(IPAddress(ip), IPAddress(gw), IPAddress(mask), IPAddress(dns ? dns : gw));
}
static const uint32_t FIXED_SKIP = 0x5EF1D0FF;
RTC_NOINIT_ATTR static uint32_t fixedSkip;   // survives the restart below, not a power cut
static bool onTrial = false;
static void restartForRouterAddress(const char *why) {
  logLine("%s: restarting to take an address from the router", why);
  outDark();
  delay(300);
  ESP.restart();
}

static void loadFixed() {
  fixedIp = prefs.getUInt("sip", 0); fixedGw = prefs.getUInt("sgw", 0); fixedMask = prefs.getUInt("smask", 0); fixedDns = prefs.getUInt("sdns", 0);
  if (!fixedIp || !fixedGw || !fixedMask) fixedIp = 0;
}

/* With several access points of one name, the strongest. The framework's own choice is the first one it hears: a bar
   beside one of two joined the other, lost a third of what it sent, and its lights stuttered (1.7.25). Should the
   strongest not let the bar on, every second try takes the first one heard, as before. */
static uint8_t joinTries = 0;   // since it was last on
static void joinSaved() {
  WiFi.setScanMethod(joinTries++ & 1 ? WIFI_FAST_SCAN : WIFI_ALL_CHANNEL_SCAN);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
}

static void startWifi() {
  WiFi.persistent(false);   // our settings live in our own namespace, not the driver's
  WiFi.setHostname(boardHost());   // the name stock used, so the router sees the same device. Before mode(): the name is only taken up when the mode changes
  WiFi.mode(WIFI_STA);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.setAutoReconnect(true);
  static bool watching = false;
  if (!watching) {
    watching = true;
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
      const uint8_t why = info.wifi_sta_disconnected.reason;
      wifiLastReason = why;
      /* Only a link that was up counts as a drop. Each failed attempt to join also ends here, and the framework retries
         at once, so a network that was out of reach, or a new one tried with a wrong password, counted as tens of drops. */
      if (wifiLinked) { wifiLinked = false; if (why != WIFI_REASON_ASSOC_LEAVE) { wifiDropReason = why; wifiDropCount = wifiDropCount + 1; } }
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { wifiLinked = true; }, ARDUINO_EVENT_WIFI_STA_CONNECTED);
  }
  loadAp();
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  if (!wifiSsid.length()) readStockWifi(wifiSsid, wifiPass);
  loadFixed();
  if (fixedSkip == FIXED_SKIP) { fixedSkip = 0; if (fixedIp) fixedGaveUp = true; }   // the kept one did not work last time: the router's, until the next restart
  if (fixedIp && !fixedGaveUp) applyAddress(fixedIp, fixedGw, fixedMask, fixedDns);
  if (wifiSsid.length()) joinSaved();
  lastTryAt = millis();
}

/* Once a second: the address on trial, and the start-up check of a kept one. */
static void watchFixed() {
  const bool onWifi = WiFi.status() == WL_CONNECTED;
  if (tryIp) {
    if (lanSeenAt && WiFi.localIP() == IPAddress(tryIp)) {
      fixedIp = tryIp; fixedGw = tryGw; fixedMask = tryMask; fixedDns = tryDns;
      prefs.putUInt("sip", fixedIp); prefs.putUInt("sgw", fixedGw); prefs.putUInt("smask", fixedMask); prefs.putUInt("sdns", fixedDns);
      tryIp = 0; fixedTryResult = 1; fixedGaveUp = false; fixedJoinedAt = millis();
      logLine("Fixed address kept: the page opened the bar at it");
    } else if (millis() - fixedTryAt > FIXED_TRY_MS) {
      tryIp = 0; fixedTryResult = 2;
      logLine("Fixed address undone: nothing opened the bar at it within %u s", (unsigned)(FIXED_TRY_MS / 1000));
      if (fixedIp && !fixedGaveUp) applyAddress(fixedIp, fixedGw, fixedMask, fixedDns);   // back to the fixed one it had: set while running, as the new one was
      else restartForRouterAddress("Fixed address undone");   // nothing of it was kept, so the start-up asks the router
    }
    return;
  }
  if (!fixedIp || fixedGaveUp) return;
  if (!onWifi) { fixedJoinedAt = 0; return; }
  if (!fixedJoinedAt) { fixedJoinedAt = millis(); lanSeenAt = 0; return; }
  if (timeKnown() || prConnected || lanSeenAt) { fixedJoinedAt = millis(); return; }   // working: check again only after a fresh join
  if (millis() - fixedJoinedAt > FIXED_CHECK_MS && !onTrial) {   // on trial, a restart could undo the update: the trial's own check decides first
    fixedSkip = FIXED_SKIP;
    restartForRouterAddress("Fixed address not working (no internet time, no printer, no page)");
  }
}

/* ------------------------------------------------- staying recoverable -- */

static const uint32_t TRIAL_GIVE_UP_MS = 120000;
static const uint32_t TRIAL_SETUP_MS = 600000;   // with no network to join there is nothing to prove until someone gives it one: the setup network is offered for this long first
static const uint32_t TRIAL_PROVEN_MS = 20000;
static uint32_t trialFrom = 0;                    // the wait for Wi-Fi is counted from here: the start, or the moment new Wi-Fi details were given
static uint32_t trialAllow = TRIAL_GIVE_UP_MS;    // and lasts this long
static const char TRIAL_NO_UPDATE[] = "This version is still on trial, and the other slot is its way back, so nothing is written there yet. Try again once it has been on Wi-Fi for 20 seconds.";
static const uint32_t AP_AFTER_MS = 60000;

static bool otherSlot(const esp_partition_t *&part, esp_app_desc_t &desc) {
  part = esp_ota_get_next_update_partition(nullptr);
  /* An update writes the first bytes last, so without them it was cut off half way: the rest already says which version it
     would have been, and the page offered to go back to it. */
  uint8_t first = 0;
  return part && esp_partition_read(part, 0, &first, 1) == ESP_OK && first == ESP_IMAGE_HEADER_MAGIC && esp_ota_get_partition_description(part, &desc) == ESP_OK;
}
/* An update that arrived whole but does not check out: wiped at its start, so it is not offered as a version to go back to. */
static void spoilOtherSlot() {
  const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);
  if (part && part != esp_ota_get_running_partition()) esp_partition_erase_range(part, 0, 4096);
}

/* The board and build an image was made for, from its tag; the board is "all" for an image for every board, and both are empty for an image without a tag (stock, or Panda State before 0.7.14). The tag sits a few hundred bytes in, so the first part of an image is enough. */
static void imageTag(const uint8_t *data, size_t length, char *board, size_t boardSize, char *build, size_t buildSize) {
  board[0] = build[0] = 0;
  const size_t look = min(length, (size_t)640);
  for (size_t at = 0; at + BOARD_TAG_PREFIX < look; at++) {
    if (memcmp(data + at, PANDA_BOARD_TAG, BOARD_TAG_PREFIX) && memcmp(data + at, OLD_BOARD_TAG, BOARD_TAG_PREFIX)) continue;
    size_t i = 0, j = at + BOARD_TAG_PREFIX;
    for (; j < look && data[j] != ';'; j++) {
      if ((!islower(data[j]) && !isdigit(data[j])) || i + 1 >= boardSize) { board[0] = 0; return; }   // not a tag after all
      board[i++] = (char)data[j];
    }
    if (j >= look || !i) { board[0] = 0; return; }   // no ";": not a tag after all
    board[i] = 0;
    for (i = 0, j++; j < look && data[j] && data[j] >= ' ' && i + 1 < buildSize; j++) build[i++] = (char)data[j];
    build[i] = 0;
    return;
  }
}

/* The other slot's tag, read straight from the flash. */
static void otherSlotTag(const esp_partition_t *part, char *board, size_t boardSize, char *build, size_t buildSize) {
  static uint8_t head[640];
  board[0] = build[0] = 0;
  if (part && esp_partition_read(part, 0, head, sizeof head) == ESP_OK) imageTag(head, sizeof head, board, boardSize, build, buildSize);
}

/* Whether an image description's project name is a board's stock one: the whole name, or for one ending in '*' its start. */
static bool stockIs(const char *project, size_t size, const char *stock) {
  const size_t len = strlen(stock);
  if (!len) return false;   // the owner's own board has no stock firmware
  if (stock[len - 1] == '*') return !strncmp(project, stock, min(len - 1, size));
  return !strncmp(project, stock, size);
}

static int boardFind(const char *id) {
  for (int i = BD_NONE + 1; i < BD_COUNT; i++) if (!strcmp(id, BOARDS[i].id)) return i;
  return BD_NONE;
}

/* Whether an image with this tag belongs on this bar: one for every board, one with no tag (nothing to go by), or an earlier per-board image for this board. */
static bool imageFits(const char *id) {
  return !id[0] || !strcmp(id, IMAGE_FOR) || !strcmp(id, boardId());
}

static const char *boardHowText() {
  if (myBoardHow == HOW_STOCK) return "named by the stock firmware in the other slot";
  if (myBoardHow == HOW_PANDA) return "carried over from the Panda State this was installed over";
  if (myBoardHow == HOW_OWNER) return "chosen by the owner";
  return "nothing on the bar says which, so the lights are off until the owner does";
}

/* The board and what said so, as one byte under one key: a single entry in a settings store that some bars have had
   full. The numbers are the enums' own, so those keep their order. Half a byte holds boards 1 to 14; from 15 on the
   board's own half says 15, "in bdx", and its number goes under a second key. Every board before 15 is kept exactly as
   earlier versions kept it, so going back to one of them leaves the board known; a board one of those does not
   know reads to it as out of range, and it works the board out as it always has. */
static const uint8_t BOARD_IN_BDX = 15;
static_assert(BD_COUNT <= 255, "a board number is one byte");
static_assert(HOW_COUNT <= 16, "what said so is half a byte");
static bool boardSave(uint8_t is, uint8_t how) {
  if (is < BOARD_IN_BDX) {
    if (prefs.isKey("bdx")) prefs.remove("bdx");
    return prefs.putUChar("bd", is | how << 4) == 1;
  }
  return prefs.putUChar("bdx", is) == 1 && prefs.putUChar("bd", BOARD_IN_BDX | how << 4) == 1;
}
static int boardKept(uint8_t kept) {
  const int is = kept & 15;
  return is == BOARD_IN_BDX ? prefs.getUChar("bdx", 0) : is;
}
/* The owner's own board: its pin, and 128 more for a white channel, as 1.6 kept it and still reads it; and beside that the kind
   of strip (1.7). Kept with the board and through a reset of the settings, as the board is: it is how the board is wired. */
static const uint8_t OWN_WHITE = 128, OWN_UNSET = 255;
static bool ownSave(int pin, uint8_t kind, uint8_t power) {
  if (power == NO_PIN) { if (prefs.isKey("bdpower")) prefs.remove("bdpower"); }
  else if (prefs.putUChar("bdpower", power) != 1) return false;
  return prefs.putUChar("bdstrip", kind) == 1 && prefs.putUChar("bdown", pin | (STRIPS[kind].white != WHITE_NONE ? OWN_WHITE : 0)) == 1;
}
static bool ownLoad() {
  const uint8_t kept = prefs.getUChar("bdown", OWN_UNSET);
  if (kept == OWN_UNSET || !ownPinOk(kept & 127)) return false;
  ownPin = kept & 127;
  /* No kind kept (from 1.6), or one that does not go with the rest (1.6 has been back since): the usual one with or without white. */
  const bool white = kept & OWN_WHITE;
  ownKind = prefs.getUChar("bdstrip", LS_COUNT);
  if (ownKind >= LS_COUNT || ownWhite() != white) ownKind = white ? LS_SK6812W : LS_WS2812;
  ownPower = prefs.getUChar("bdpower", NO_PIN);
  if (!ownPinOk(ownPower) || ownPower == ownPin) ownPower = NO_PIN;
  return true;
}

/* Panda State before 0.7.14 said nothing in its image about the board it was built for. Every image of those
   versions is known, though, and each carries the hash of its own build in its description: the first four bytes
   of each are listed here, by board, so a bar updating straight from one of them still knows what it is.
   (Written out by a script from the release files; 0.5.2 to 0.7.13.) */
struct OldBuild { uint8_t hash[4]; uint8_t board; };
static const OldBuild OLD_BUILDS[] = {
  {{0xa8, 0xfb, 0x70, 0x29}, BD_P2}, {{0xfe, 0xdd, 0xda, 0x8c}, BD_P2}, {{0xcf, 0x57, 0xf7, 0x9e}, BD_P2}, {{0xcb, 0x9b, 0x95, 0x8f}, BD_P2},
  {{0x73, 0x14, 0x06, 0xe3}, BD_P2}, {{0xce, 0x21, 0xba, 0x4d}, BD_P2}, {{0x03, 0x0a, 0xc6, 0xbf}, BD_P2}, {{0x9b, 0x87, 0xe4, 0xaa}, BD_P2},
  {{0xbf, 0xcb, 0xa8, 0x12}, BD_P2}, {{0xed, 0x59, 0x2a, 0x63}, BD_P2}, {{0xf0, 0x6e, 0x55, 0x5a}, BD_P2}, {{0x0c, 0x98, 0x8f, 0x22}, BD_P2},
  {{0x3d, 0x9e, 0xad, 0x05}, BD_P2}, {{0xf9, 0x0f, 0xf0, 0xf3}, BD_P2}, {{0x89, 0xe7, 0xf6, 0xe0}, BD_P2}, {{0xb3, 0xab, 0xc7, 0x1b}, BD_P2},
  {{0x16, 0xc9, 0x46, 0xfe}, BD_P2}, {{0x8f, 0xef, 0x0b, 0x1f}, BD_P2}, {{0x48, 0x3b, 0xd9, 0xa4}, BD_P2}, {{0xc6, 0xa5, 0x7d, 0x46}, BD_P2},
  {{0x69, 0x46, 0x7f, 0x1a}, BD_P2},
  {{0xcb, 0x5d, 0x91, 0x3b}, BD_STATUS}, {{0xf2, 0x18, 0xbd, 0xef}, BD_STATUS}, {{0xce, 0x16, 0x05, 0x01}, BD_STATUS}, {{0x03, 0xfd, 0x9a, 0x39}, BD_STATUS},
  {{0x0a, 0x65, 0xe4, 0xfd}, BD_STATUS}, {{0xe2, 0x1c, 0x05, 0x17}, BD_STATUS}, {{0x2e, 0x3c, 0x76, 0x84}, BD_STATUS}, {{0xb7, 0x69, 0x2e, 0x5f}, BD_STATUS},
  {{0xf2, 0xcd, 0x38, 0xab}, BD_STATUS}, {{0xb5, 0xa2, 0x07, 0x77}, BD_STATUS}, {{0xa1, 0x1e, 0x2e, 0x17}, BD_STATUS}, {{0x38, 0x59, 0x90, 0x70}, BD_STATUS},
  {{0x62, 0x03, 0x62, 0x8f}, BD_STATUS},
  {{0xe7, 0xc9, 0xda, 0x61}, BD_LUX}, {{0xde, 0x41, 0x59, 0xfe}, BD_LUX}, {{0x2a, 0xe5, 0x11, 0x1d}, BD_LUX}, {{0x0e, 0xdf, 0xfe, 0x4b}, BD_LUX},
  {{0xd1, 0xdd, 0x99, 0x4f}, BD_LUX}, {{0x9b, 0xb1, 0x2c, 0xf4}, BD_LUX}, {{0x50, 0xa1, 0x3e, 0x97}, BD_LUX}, {{0xc2, 0xfd, 0xed, 0xae}, BD_LUX},
  {{0xe4, 0x52, 0xf3, 0x8c}, BD_LUX}, {{0x30, 0x85, 0x40, 0x84}, BD_LUX}, {{0xf0, 0x8d, 0x74, 0x27}, BD_LUX}, {{0x5b, 0xd3, 0xee, 0xbf}, BD_LUX},
  {{0x20, 0x64, 0x52, 0x56}, BD_LUX},
  {{0xae, 0xf9, 0x32, 0x37}, BD_RGB}, {{0xa3, 0xd0, 0x1b, 0x0f}, BD_RGB}, {{0xcc, 0x48, 0xcd, 0x2e}, BD_RGB}, {{0xb3, 0x35, 0x42, 0x9c}, BD_RGB},
  {{0x8e, 0x47, 0xc2, 0xe6}, BD_RGB}, {{0x19, 0x17, 0x84, 0x56}, BD_RGB}, {{0x47, 0xf0, 0xed, 0xcc}, BD_RGB}, {{0x5c, 0x2f, 0xba, 0x85}, BD_RGB},
  {{0xad, 0xab, 0x4e, 0xd1}, BD_RGB}, {{0xbd, 0x95, 0x72, 0xc6}, BD_RGB}, {{0x32, 0x7f, 0xf8, 0x23}, BD_RGB}, {{0xcc, 0x0e, 0x2d, 0x43}, BD_RGB},
  {{0x0b, 0x7e, 0x00, 0x84}, BD_RGB},
};
/* Whether the other slot holds an earlier Panda State, rather than something else, normally stock. The project's name does not
   tell: it is the build tool's own, the same in other people's firmware made with it. Every Panda State since 0.7.14 says so in
   its tag, and the ones before are known by their hash. */
static bool slotIsPanda(const esp_partition_t *part, const esp_app_desc_t &desc) {
  char board[16], build[48];
  otherSlotTag(part, board, sizeof board, build, sizeof build);
  if (board[0]) return true;
  for (const OldBuild &old : OLD_BUILDS) if (!memcmp(desc.app_elf_sha256, old.hash, sizeof old.hash)) return true;
  return false;
}

/* Which board this is. Settled once and kept in the settings store, where a reset of the settings leaves it:
 *   - the other slot holds BTT's own firmware, which names its board: so on the first start after an install from stock;
 *   - or it holds an earlier Panda State, built for one board and tagged with it: so on the first start after an
 *     update from one. That can be wrong, where such an image had been put on the wrong board: it says what it was
 *     built for, not what it ran on;
 *   - or the owner says, on the page (handleBoard), which is also how a wrong answer is put right.
 * With none of those it stays unknown and no LED or microphone pin is touched: Wi-Fi, the page and the button's hold
 * for the setup network (GPIO 9 on every board) are all that run. Nothing is probed for: what is on the other pins
 * of a board that is not the one assumed is exactly what is not known.
 */
static void boardBegin() {
  const uint8_t kept = prefs.getUChar("bd", 0);
  int found = boardKept(kept), how = kept >> 4;
  if (found > BD_NONE && found < BD_COUNT && how > HOW_NONE && how < HOW_COUNT) {
    boardSaved = true;
  } else {
    found = BD_NONE;
    how = HOW_NONE;
    const esp_partition_t *part;
    esp_app_desc_t desc;
    if (otherSlot(part, desc)) {
      char id[16], build[48];
      otherSlotTag(part, id, sizeof id, build, sizeof build);
      if (id[0]) {
        found = boardFind(id);   // IMAGE_FOR, an image like this one, says nothing
        how = HOW_PANDA;
      } else {
        for (int i = BD_NONE + 1; i < BD_COUNT; i++) {
          if (stockIs(desc.project_name, sizeof desc.project_name, BOARDS[i].stock)) { found = i; how = HOW_STOCK; }
        }
        if (found == BD_NONE) {
          for (const OldBuild &old : OLD_BUILDS) {
            if (!memcmp(desc.app_elf_sha256, old.hash, sizeof old.hash)) { found = old.board; how = HOW_PANDA; }
          }
        }
      }
    }
    if (found == BD_NONE) how = HOW_NONE;
    else boardSaved = boardSave(found, how);
  }
  if (!boardHere(found)) { found = BD_NONE; how = HOW_NONE; boardSaved = false; }
  /* The owner's own board without a pin to drive is a board not known: the page asks again. */
  if (found == BD_OWN && !ownLoad()) { found = BD_NONE; how = HOW_NONE; boardSaved = false; }
  myBoard = found;
  myBoardHow = how;
  boardHow = HOW_NAMES[how];
  if (isRgb()) strcpy(order, "RGB");
  if (isOwn()) strcpy(order, STRIPS[ownKind].order);   // the kind is kept through a reset of the settings, and the order it starts with goes with it
  if (isLux()) stripLength = 16;
  strlcpy(hostName, DEFAULT_HOST, sizeof hostName);
  logLine("Board: %s, %s", boardName(), boardHowText());
  if (isOwn()) logLine("Board: the strip is on GPIO %u, %s", (unsigned)ownPin, STRIPS[ownKind].name);
  if (isOwn() && ownPower != NO_PIN) logLine("Board: GPIO %u is on, for the strip's power", (unsigned)ownPower);
  /* Worked out again from the other slot at every start until it can be kept, and that slot is written over by the next update. */
  if (found != BD_NONE && !boardSaved) logLine("Board: could not be kept, the settings store is full");
}

/* Hand the bar to the firmware in the other slot. Returns only if there is nothing bootable there. */
static void bootOtherSlot() {
  const esp_partition_t *part;
  esp_app_desc_t desc;
  if (!otherSlot(part, desc)) return;
  if (esp_ota_set_boot_partition(part) != ESP_OK) return;
  outDark();
  delay(200);
  ESP.restart();
}

/* The Arduino core would otherwise mark every new image good before setup() runs, which is exactly the decision this firmware wants to make itself. */
extern "C" bool verifyRollbackLater() { return true; }

/* Whether the boot record already has this image down as good. It is written there when a build proves itself, and a newly installed or switched-to image never starts with it, so it says the same as the "okbuild" note without needing room in the settings store: with that store full the note was never written, and every start was a trial (0.7.12). */
/* The boot record speaks for this image only while it is the one the record selects. If the bootloader ever starts another slot because the selected image would not load, the record's good mark and its "mark as good" both belong to that other image. */
static bool runningIsBootSlot() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  const esp_partition_t *boot = esp_ota_get_boot_partition();
  return running && boot && running->address == boot->address;
}

static bool imageMarkedGood() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  return runningIsBootSlot() && esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_VALID;
}

/* The trial is failed: hand the bar to the other slot. Returns only if there is nothing there to go back to (flashed by USB), and then this build carries on as it is. */
static void failTrial() {
  logLine("Trial failed: handing the bar back to the other slot");
  /* The bootloader's own rollback first, if stock's bootloader has it; our own switch of slots if it does not. */
  esp_ota_mark_app_invalid_rollback_and_reboot();
  bootOtherSlot();
  onTrial = false;
}

static void watchTrial() {
  /* A scan that held the retries back has finished (or never will): the saved network is tried again at once. */
  if (scanHoldAt && (WiFi.scanComplete() != WIFI_SCAN_RUNNING || millis() - scanHoldAt > 20000)) {
    scanHoldAt = 0;
    WiFi.setAutoReconnect(!(apUp && WiFi.status() != WL_CONNECTED));
    if (WiFi.status() != WL_CONNECTED && wifiSsid.length() && !(apUp && WiFi.softAPgetStationNum() > 0)) { joinSaved(); lastTryAt = millis(); }
  }
  const bool connected = WiFi.status() == WL_CONNECTED;
  /* The setup hotspot shares the radio with the search for the saved network. The framework searches again the moment
     an attempt fails, and every search hops across all the channels, taking the hotspot with it: a phone on the hotspot
     was dropped, or could not join at all. So while the hotspot is up and the bar is off Wi-Fi, the saved network is
     only tried every 30 seconds (below), and not at all while someone is on the hotspot: they are there to change it. */
  static bool quiet = false;
  const bool wantQuiet = apUp && !connected && !trySsid.length();   // a new network being tried keeps the usual retries for its 30 seconds
  if (wantQuiet != quiet && !scanHoldAt) { quiet = wantQuiet; WiFi.setAutoReconnect(!quiet); }
  const bool apInUse = apUp && WiFi.softAPgetStationNum() > 0;
  /* While the setup hotspot is up and nobody is on it, the list of networks is kept fresh, so whoever joins gets one at once. */
  scanCollect();
  static uint32_t lastBgScan = 0;
  if (apUp && !apInUse && !connected && !trySsid.length() && WiFi.scanComplete() != WIFI_SCAN_RUNNING
      && (!scanCacheAt || millis() - scanCacheAt > 120000) && (!lastBgScan || millis() - lastBgScan > 120000)) {
    lastBgScan = millis() | 1;
    scanStart();
  }
  /* When the network was last lost (or boot, if it has never been up). Kept apart from lastTryAt, which moves on every retry. */
  static uint32_t lostAt = 0;
  if (connected && !connectedSince) connectedSince = millis();
  if (!connected && (connectedSince || !lostAt)) lostAt = millis();
  if (!connected) connectedSince = 0;

  if (trySsid.length()) {
    /* Joined: the radio is on the new network, not still on the old one for a moment after leaving it. */
    if (connected && millis() - tryFrom > 3000 && WiFi.SSID() == trySsid) {
      const bool kept = saveWifi(trySsid.c_str(), tryPass.c_str());
      wifiSsid = trySsid;
      wifiPass = tryPass;
      triedState = 2;
      logLine(kept ? "Wi-Fi: joined the new network, kept" : "Wi-Fi: joined the new network, but the settings store is full: back to the old one at a restart");
      trySsid = ""; tryPass = "";
    } else if (millis() - tryFrom > TRY_MS) {
      triedState = -1;
      triedReason = wifiLastReason;
      logLine("Wi-Fi: could not join the new network (%s); back to the old one", tryWhy(triedReason));
      trySsid = ""; tryPass = "";
      joinSaved();
      lastTryAt = millis();
    }
    triedAt = millis();
    return;   // no retries of the old network and no hotspot changes while the new one is being tried
  }

  if (onTrial) {
    if (connectedSince && millis() - connectedSince > TRIAL_PROVEN_MS) {
      if (runningIsBootSlot()) esp_ota_mark_app_valid_cancel_rollback();
      prefs.putString("okbuild", BUILD_ID);
      if (prefs.isKey("micblame")) prefs.remove("micblame");
      onTrial = false;
      logLine("Trial passed: this version is kept");
    } else if (!connectedSince && millis() - trialFrom > trialAllow) {
      failTrial();   // if it comes back there is nothing to go back to: carry on and offer the setup network
    } else if (!apUp && !wifiSsid.length()) {
      /* No network name from this firmware or from stock, so there is nothing to join and no other way to be given one: the setup network comes up now rather than after the trial has already been lost (0.7.12). */
      startAp();
    }
    /* The same retry a proven build makes, below. Wi-Fi details given through the setup network are joined by one call, and that call can be refused while the radio is busy: without this they were never tried again before the trial ran out. */
    if (onTrial && !scanHoldAt && !apInUse && !connected && wifiSsid.length() && millis() - lastTryAt > 30000) {
      lastTryAt = millis();
      joinSaved();
    }
    return;
  }

  /* A proven build that has lost the network keeps trying, and after a while also offers its own network so the Wi-Fi details can be changed. */
  /* With no network name saved at all (a bar flashed from new) there is nothing to wait for: the setup network comes up at once. */
  if (!apUp && (apAlways || (!connected && (millis() - lostAt > AP_AFTER_MS || !wifiSsid.length())))) startAp();
  if (connected && apUp && !apByButton && !apAlways && millis() - connectedSince > 60000) stopAp();
  if (!scanHoldAt && !apInUse && !connected && wifiSsid.length() && millis() - lastTryAt > 30000) {
    lastTryAt = millis();
    joinSaved();
  }
}

/* A bar on a weak access point when a much stronger one of the same name is there: after a power cut the far one may be
   the first to come back. Looked at 5 and 20 minutes after joining, then every six hours, and only while the signal is
   weak: the scan and the new join are noticeable for a moment. Never while an update or another download is under way.
   If the move does not work within 20 seconds the bar goes back to the access point it was on, and does not try another
   move until it is restarted. */
static bool fetching();   // with the updates, below
static void watchSignal() {
  static uint32_t joinedAt = 0, asked = 0, movedAt = 0;
  static uint8_t looked = 0, from[6];
  static int32_t fromChannel = 0;
  static bool refused = false;
  const bool on = WiFi.status() == WL_CONNECTED;
  if (on) joinTries = 0;
  if (movedAt) {
    const uint32_t since = millis() - movedAt;
    if (on && since > 5000) { movedAt = 0; logLine("Wi-Fi: moved, now %d dBm", (int)WiFi.RSSI()); }
    else if (!on && since > 20000) {
      movedAt = 0;
      refused = true;
      logLine("Wi-Fi: the stronger access point did not let the bar on; back to the one before");
      WiFi.disconnect();
      delay(100);
      WiFi.begin(wifiSsid.c_str(), wifiPass.c_str(), fromChannel, from);   // the next ordinary try, 30 s on, is free to take any
      lastTryAt = millis();
    }
    return;
  }
  if (!on) { joinedAt = 0; looked = 0; asked = 0; return; }
  if (!joinedAt) { joinedAt = millis() | 1; return; }
  if (refused || onTrial || apUp || trySsid.length() || scanHoldAt || fetching()) { asked = 0; return; }
  const int now = WiFi.RSSI();
  if (asked) {
    if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
    const bool heard = (int32_t)(scanCacheAt - asked) >= 0;   // watchTrial has taken the scan in
    if (!heard && millis() - asked < 20000) return;
    asked = 0;
    const uint8_t *at = WiFi.BSSID();
    if (!heard || sameNames < 2 || now >= 0 || sameBest - now < 12 || !at) return;
    memcpy(from, at, sizeof from);
    fromChannel = WiFi.channel();
    logLine("Wi-Fi: moving from %d dBm to a stronger access point, %d dBm", now, (int)sameBest);
    WiFi.disconnect();
    delay(100);
    joinTries = 0;
    joinSaved();
    lastTryAt = movedAt = millis() | 1;
    return;
  }
  static const uint32_t DUE[] = {5 * 60000UL, 20 * 60000UL};
  if (millis() - joinedAt < (looked < 2 ? DUE[looked] : 6 * 3600000UL)) return;
  if (looked < 2) looked++; else joinedAt = millis() | 1;
  if (now >= -70 || now == 0 || WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  asked = millis() | 1;
  scanStart();
}

/* ---------------------------------------------------------- button -- */

/**
 * The button on the bar.
 *
 * What stock does with it was read from its code only as far as this: one
 * kind of press steps a four-value setting that Music mode reads (taken here
 * to be the sensitivity), a second kind toggles something not identified, and
 * a hold of five seconds raises a system event, also not identified. So the
 * single press matches stock as far as it is known, and the other two are
 * choices made here:
 *   press once   - next Music sensitivity (low, medium, high, auto)
 *   press twice  - switch between Music and following the printer
 *   hold 5 s     - bring up the setup Wi-Fi network
 * Each is answered on the LEDs for a moment so the press is seen to land.
 */
static void buttonAction(uint8_t kind) {
  /* Without a microphone, presses have nothing to do; only the hold for the hotspot means anything. */
  if (!hasMic() && kind != 3) return;
  if (kind == 1) {
    sensitivity = (sensitivity + 1) % SENS_COUNT;
    saveConfig();
    noticeQuarters = sensitivity + 1;
    noticeUntil = millis() + 700;
  } else if (kind == 2) {
    mode = mode == MODE_MUSIC ? MODE_STATUS : MODE_MUSIC;
    saveConfig();
    noticeQuarters = mode == MODE_MUSIC ? 4 : 2;
    noticeUntil = millis() + 400;
  } else if (kind == 3 && !apUp) {
    startAp();
    apByButton = true;
    noticeQuarters = 4;
    noticeUntil = millis() + 1500;
  }
}

static bool buttonDown = false;

static void pollButton() {
  static uint32_t changedAt = 0, pressedAt = 0, releasedAt = 0;
  static bool raw = false, held = false;
  static uint8_t clicks = 0;
  const bool now = digitalRead(PIN_BUTTON) == LOW;
  if (now != raw) { raw = now; changedAt = millis(); }
  /* 30 ms of agreement before a change counts: the contacts bounce. */
  if (millis() - changedAt > 30 && raw != buttonDown) {
    buttonDown = raw;
    if (buttonDown) { pressedAt = millis(); held = false; }
    else { if (!held) { clicks++; releasedAt = millis(); } }
  }
  if (buttonDown && !held && millis() - pressedAt > 5000) { held = true; clicks = 0; buttonAction(3); }
  /* A press is not acted on until it is clear a second one is not following it. */
  if (!buttonDown && clicks && millis() - releasedAt > 400) { buttonAction(clicks >= 2 ? 2 : 1); clicks = 0; }
}

static void onlineToJson(JsonDocument &doc);   // in the online section, below
static void haToJson(JsonDocument &doc);       // in the Home Assistant section, below

/* ------------------------------------------------------------- API -- */

/* Sent as it is written, a piece at a time: the whole text of the status is 5 KB, needed while the page also has the bar's other work going on. */
static void sendJson(int code, JsonDocument &doc) {
  if (doc.overflowed()) return server.send(503, "application/json", "{\"ok\":false,\"message\":\"The bar is short of memory for a moment. Try again\"}");   // never a part of an answer as if it were all of it
  struct Out : Print {
    char piece[512];
    size_t n = 0;
    bool gone = false;   // a piece that cannot be sent is waited on for up to ten seconds: once, not for every piece after it
    void push() { if (n && !gone && server.put((const uint8_t *)piece, n) != n) gone = true; n = 0; }
    size_t write(uint8_t c) override { piece[n++] = (char)c; if (n == sizeof piece) push(); return 1; }
    size_t write(const uint8_t *from, size_t size) override { for (size_t i = 0; i < size; i++) write(from[i]); return size; }
  } out;
  server.setContentLength(measureJson(doc));
  server.send(code, "application/json", "");
  serializeJson(doc, out);
  out.push();
}

static void sendResult(bool ok, const char *message = nullptr) {
  JsonDocument doc;
  doc["ok"] = ok;
  if (message) doc["message"] = message;
  sendJson(ok ? 200 : 400, doc);
}

static bool readBody(JsonDocument &doc) {
  /* The largest the page sends is an add-on file with its address, at most 12,000 characters. The web server has already taken the whole body by now, so this only keeps a huge one from being parsed as well, but that is most of the memory it would cost. */
  if (!server.hasArg("plain")) { sendResult(false, "Body must be JSON"); return false; }
  const String body = server.arg("plain");   // a copy either way: taken once
  if (body.length() > 16384) {
    sendResult(false, "That is far bigger than anything the bar takes");
    return false;
  }
  if (deserializeJson(doc, body)) {
    sendResult(false, "Body must be JSON");
    return false;
  }
  return true;
}

static void groupStatusJson(JsonDocument &doc);   // bars kept in step, below
static void groupChanged(JsonVariantConst doc);
static void handleStatus() {
  /* Opened over Wi-Fi at the address it has: what keeps a fixed address being tried, and shows a kept one still works. */
  if (WiFi.status() == WL_CONNECTED && server.client().localIP() == WiFi.localIP()) lanSeenAt = millis() | 1;
  JsonDocument doc;
  doc["firmware"] = FW_NAME;
  doc["version"] = FW_VERSION;
  doc["chip"] = CHIP_NAME;
#if CONFIG_IDF_TARGET_ESP32
  if (!pins1617()) { doc["noPins"][0] = 16; doc["noPins"][1] = 17; }   // of the list the page has for this chip
#endif
  doc["build"] = BUILD_ID;
  doc["uptime"] = millis() / 1000;
  /* Why the bar last started: a crash or a watchdog says something is wrong, a restart or power-on does not. */
  {
    const esp_reset_reason_t why = esp_reset_reason();
    doc["resetReason"] = why == ESP_RST_POWERON ? "power on" : why == ESP_RST_SW ? "restart" : why == ESP_RST_PANIC ? "crash"
      : (why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT) ? "watchdog" : why == ESP_RST_BROWNOUT ? "brownout" : "other";
  }
  /* The settings store, measured: it is 12 KB shared with stock in the other slot, and a save that does not fit fails without a sound. */
  {
    nvs_stats_t st;
    if (nvs_get_stats(NULL, &st) == ESP_OK) {
      doc["nvs"]["used"] = st.used_entries;
      doc["nvs"]["free"] = st.free_entries;
      doc["nvs"]["total"] = st.total_entries;
    }
    doc["nvs"]["lastSaveOk"] = cfgSaveOk && segSaveOk;
  }
  doc["heap"] = ESP.getFreeHeap();
  /* The largest single piece: a TLS session needs one big block, so this, not the total, says whether HTTPS will start. */
  doc["heapBlock"] = ESP.getMaxAllocHeap();
  doc["ip"] = WiFi.localIP().toString();
  {
    JsonObject a = doc["address"].to<JsonObject>();
    a["fixed"] = fixedIp != 0;
    a["gateway"] = WiFi.gatewayIP().toString();
    a["mask"] = WiFi.subnetMask().toString();
    a["dns"] = WiFi.dnsIP().toString();
    if (fixedIp) { a["ip"] = IPAddress(fixedIp).toString(); a["fixedGateway"] = IPAddress(fixedGw).toString(); a["fixedMask"] = IPAddress(fixedMask).toString(); a["fixedDns"] = IPAddress(fixedDns ? fixedDns : fixedGw).toString(); }
    if (tryIp) { a["trying"] = IPAddress(tryIp).toString(); a["tryLeft"] = (FIXED_TRY_MS - min<uint32_t>(FIXED_TRY_MS, millis() - fixedTryAt)) / 1000; }
    if (fixedTryResult) a["result"] = fixedTryResult == 1 ? "kept" : "undone";
    if (fixedGaveUp) a["gaveUp"] = true;
  }
  doc["hostname"] = hostName;
  doc["barName"] = (const char *)barName;   // as a pointer: a char array here makes the JSON library build a whole second copy of its code (3 KB)
  doc["name"] = shownName();
  doc["pagePassword"] = pagePwHash[0] != 0;
  doc["hostnameDefault"] = DEFAULT_HOST;
  doc["rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
  doc["setupNetwork"] = apUp;
  doc["wifiName"] = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : wifiSsid;
  doc["wifiConnected"] = WiFi.status() == WL_CONNECTED;
  /* The last network given while the bar was on another: being tried, kept, or not joined and why. */
  if (triedState) {
    JsonObject t = doc["wifiTry"].to<JsonObject>();
    t["ssid"] = triedSsid;
    t["state"] = triedState == 1 ? "trying" : triedState == 2 ? "joined" : "failed";
    if (triedState == -1) t["why"] = tryWhy(triedReason);
    t["ago"] = (millis() - triedAt) / 1000;
  }
  /* The hotspot. Its password is sent only while it is still the default (written in the README); one the owner chose is never sent back. */
  JsonObject ap = doc["ap"].to<JsonObject>();
  ap["up"] = apUp;
  ap["always"] = apAlways;
  ap["ssid"] = apSsid;
  /* Where it is, or, while it is down, where it will be when it comes up by itself (off Wi-Fi: always 192.168.4.1). */
  ap["ip"] = apUp ? WiFi.softAPIP().toString() : IPAddress(AP_NETS[0][0], AP_NETS[0][1], AP_NETS[0][2], AP_NETS[0][3]).toString();
  ap["moved"] = apUp && WiFi.softAPIP() != IPAddress(AP_NETS[0][0], AP_NETS[0][1], AP_NETS[0][2], AP_NETS[0][3]);   // away from 192.168.4.1 because the home network uses it
  ap["clients"] = apUp ? WiFi.softAPgetStationNum() : 0;
  if (apPass == apPassword()) ap["defaultPassword"] = apPass;
  else ap["defaultPassword"] = nullptr;
  doc["onTrial"] = onTrial;
  doc["leds"] = LED_COUNT;   // of the picture; the bar's own are in "strip"
  doc["strip"]["lit"] = litLeds();
  doc["strip"]["own"] = ownLeds();
  doc["strip"]["max"] = ownLeds() ? stripMax() : 0;
  doc["strip"]["every"] = frameGap();   // milliseconds from one picture to the next
  doc["board"] = boardId();   // empty while the board is not known
  doc["boardName"] = boardName();
  doc["boardHow"] = boardHow;
  if (isOwn()) { doc["own"]["pin"] = ownPin; doc["own"]["strip"] = STRIPS[ownKind].id; doc["own"]["rgbw"] = ownWhite(); doc["own"]["power"] = ownPower == NO_PIN ? -1 : (int)ownPower; }
  doc["k2Found"] = (bool)k2Found;
  if (dimStep) doc["weakPower"]["dimmedTo"] = DIM_TO[dimStep];   // the supply dipped again and again: the lights are held to this percent
  if (clashWith[0]) { doc["nameClash"]["with"] = clashWith; doc["nameClash"]["free"] = clashFree; }

  float fill;
  Source source;
  const State state = shown(fill, source);
  doc["state"] = ST_NAMES[state];
  doc["source"] = haManual && source != SRC_PREVIEW ? "homeassistant" : SRC_NAMES[source];
  doc["lightOff"] = (bool)haOff;
  groupStatusJson(doc);
  lightsTurn();   // putting all this together takes a while: the lights are not kept waiting for the whole of it
  { JsonObject su = doc["setup"].to<JsonObject>(); su["done"] = prefs.getBool("setupdone", true); su["step"] = prefs.getUChar("setupstep", 1); }
  { JsonObject co = doc["count"].to<JsonObject>(); co["asked"] = prefs.isKey("count"); co["on"] = prefs.getUChar("count", 0) == 1; }
  doc["said"] = ST_NAMES[current];
  doc["progress"] = fill;
  doc["previewing"] = source == SRC_PREVIEW;
  /* Seconds since a controller last spoke; null if none has since boot. */
  if (everPushed) doc["linkAge"] = (millis() - lastPushAt) / 1000;
  else doc["linkAge"] = nullptr;

  doc["mode"] = MODE_NAMES[mode];

  /* The clock and the dark spell. */
  JsonObject clk = doc["clock"].to<JsonObject>();
  clk["known"] = timeKnown();
  if (timeKnown()) clk["now"] = clockText(minutesNow());
  clk["dark"] = schedActive();
  clk["lightDark"] = lightDarkNow();

  /* Add-ons that have posted, and which one (if any) has the bar at this moment. */
  JsonArray list = doc["addons"].to<JsonArray>();
  for (int i = 0; i < ADDON_SLOTS; i++) {
    if (!addons[i].used) continue;
    JsonObject one = list.add<JsonObject>();
    one["id"] = addons[i].id;
    one["name"] = addons[i].name;
    one["kind"] = ADDON_KINDS[addons[i].kind];
    one["age"] = (millis() - addons[i].at) / 1000;
    one["fresh"] = addonFresh(addons[i]);
  }
  const Addon *onBar = musicShowing(state, source) || source == SRC_PREVIEW ? nullptr : addonNow(state);
  doc["musicNow"] = musicShowing(state, source);
  if (onBar) doc["addonShowing"] = onBar->id;
  else doc["addonShowing"] = nullptr;

  lightsTurn();
  onlineToJson(doc);
  haToJson(doc);

  /* The microphone: whether the chip answered, how loud the last block was (dB below full scale), and what the meter makes of it. */
  JsonObject mic = doc["mic"].to<JsonObject>();
  mic["found"] = codecFound;
  mic["running"] = audioRunning;
  mic["blocked"] = audioBlocked;
  mic["db"] = (float)micDb;
  mic["level"] = (float)musicLevel;
  JsonObject mt = doc["musicGroup"].to<JsonObject>();
  mt["place"] = musicPos + 1; mt["of"] = musicOf; mt["part"] = MP_NAMES[musicPart];
  mt["sound"] = hasMic() && audioRunning ? "own" : bandInLive() ? "group" : "none";
  if (bandInLive()) mt["from"] = bandFrom;
  JsonArray bl = mt["bands"].to<JsonArray>();
  float bands[BANDS];
  musicBands(bands);
  for (int k = 0; k < BANDS; k++) bl.add((int)(bands[k] * 100));
  doc["buttonDown"] = buttonDown;

  /* The bar's own printer link. The access code is never sent back out. */
  JsonObject printer = doc["printer"].to<JsonObject>();
  xSemaphoreTake(prLock, portMAX_DELAY);
  printer["paired"] = prIp.length() > 0 && (prKind == PR_KLIPPER || prSerial.length() > 0);
  printer["type"] = prKind == PR_KLIPPER ? "klipper" : "bambu";
  printer["ip"] = prIp;
  printer["serial"] = prSerial;
  printer["model"] = prProduct;   // what the printer calls itself, "" until it has said (Bambu), or the model worked out for one on Klipper (klName)
  printer["port"] = prPort;
  /* Whether a Moonraker key is set, never the key. */
  printer["hasKey"] = prKind == PR_KLIPPER && prCode.length() > 0;
  xSemaphoreGive(prLock);
  printer["connected"] = (bool)prConnected;
  /* The Bambu Lab printers this bar has heard on the network in the last half minute, so the page can offer them. */
  {
    JsonArray heard = doc["printersFound"].to<JsonArray>();
    for (const auto &f : foundPr) {
      if (!foundFresh(f)) continue;
      JsonObject o = heard.add<JsonObject>();
      o["ip"] = IPAddress(f.ip).toString(); o["serial"] = f.serial; o["name"] = f.name; o["model"] = f.model;
    }
  }
  printer["error"] = prError;
  if (prLight >= 0) printer["light"] = prLight == 1;   // the chamber light, where the printer says
  { const ErrKind k = errKindNow(); printer["errorKind"] = k == EK_NONE ? "" : EK_NAMES[k]; }   // the kind of the error the printer reports, "" for none or one of no kind
  if (printerFresh()) {
    float own;
    printer["gcode"] = prGcode;
    if (prPercent >= 0) printer["percent"] = (int)prPercent;
    if (!isnan(prBed)) printer["bed"] = (float)prBed;
    printer["state"] = ST_NAMES[printerState(own)];
  }
  /* The filament: what is loaded now, or (loaded false) the last one seen loaded. Null if the printer has never said. */
  {
    const int tray = printerFresh() ? filLoadedTray() : -1;
    const FilamentTray *now = tray >= 0 ? filFind(tray) : nullptr;
    const FilamentTray *show = now ? now : filLast.tray != -1 ? &filLast : nullptr;
    if (show) {
      JsonObject fil = printer["filament"].to<JsonObject>();
      fil["colour"] = colourText(show->colour);
      fil["type"] = show->type;
      fil["loaded"] = now != nullptr;
    } else printer["filament"] = nullptr;
    /* Every tray the printer has described, by Bambu Studio's global tray number. */
    JsonArray trays = printer["trays"].to<JsonArray>();
    for (int i = 0; i < filTrayCount; i++) {
      JsonObject one = trays.add<JsonObject>();
      one["tray"] = filTrays[i].tray;
      one["colour"] = colourText(filTrays[i].colour);
      one["type"] = filTrays[i].type;
    }
  }

  const esp_partition_t *running = esp_ota_get_running_partition();
  doc["slot"] = running ? running->label : "?";
  const esp_partition_t *other;
  esp_app_desc_t desc;
  JsonObject otherDoc = doc["otherSlot"].to<JsonObject>();
  if (otherSlot(other, desc)) {
    otherDoc["label"] = other->label;
    otherDoc["project"] = desc.project_name;
    otherDoc["version"] = desc.version;
    otherDoc["built"] = String(desc.date) + " " + desc.time;
    /* What the description cannot say: that it is Panda State, which version, for which board. */
    char board[16], build[48];
    otherSlotTag(other, board, sizeof board, build, sizeof build);
    if (board[0]) { otherDoc["fits"] = imageFits(board); otherDoc["board"] = board; otherDoc["panda"] = build; }
    otherDoc["ours"] = slotIsPanda(other, desc);   // the page offers the backup when it is not
  } else {
    otherDoc["label"] = other ? other->label : "?";
    otherDoc["project"] = nullptr;
  }

  lightsTurn();
  String hex;
  hex.reserve(LED_COUNT * 6);
  char two[7];
  uint8_t now[LED_COUNT][3];
  stripPicture(now);
  for (int i = 0; i < LED_COUNT; i++) {
    snprintf(two, sizeof two, "%02x%02x%02x", now[i][0], now[i][1], now[i][2]);
    hex += two;
  }
  doc["frame"] = hex;

  lightsTurn();
  configToJson(doc["config"].to<JsonObject>());   // straight in: made apart and copied, there were two of it
  JsonArray effects = doc["effects"].to<JsonArray>();
  for (int i = 0; i < FX_COUNT; i++) effects.add(FX_NAMES[i]);
  lightsTurn();
  sendJson(200, doc);
}

/* What a controller sends every few seconds, over HTTP or MQTT: {"state":"printing","progress":42}. */
static const char *applyPushedState(JsonVariantConst doc) {
  if (!controllers) return "Other apps setting the state is switched off on the bar";
  int at = findName(ST_NAMES, ST_COUNT, doc["state"].as<const char *>());
  if (at < 0 || at == ST_OFFLINE) return "Unknown state";
  current = (State)at;
  if (!doc["progress"].isNull()) progress = constrain(doc["progress"].as<float>(), 0.0f, 100.0f);
  lastPushAt = millis();
  everPushed = true;
  return nullptr;
}

static void handleState() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *error = applyPushedState(doc.as<JsonVariantConst>());
  sendResult(!error, error);
}

static void handleConfig() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  {
    String keys;
    for (JsonPairConst field : doc.as<JsonObjectConst>()) { if (keys.length()) keys += ", "; keys += field.key().c_str(); }
    logLine("Settings changed: %s", keys.c_str());
  }
  /* All or nothing: fields are applied one after another, and a bad one used to leave the good ones before it changed on the bar but unsaved. */
  {
    JsonDocument before;
    configToJson(before.to<JsonObject>());
    if (before.overflowed()) return sendResult(false, "The bar is short of memory for a moment. Try again");
    const char *error = applyConfig(doc.as<JsonVariantConst>());
    if (error) { applyConfig(before.as<JsonVariantConst>()); logLine("  refused: %s", error); return sendResult(false, error); }
  }
  saveConfig();
  // Say so when the store refused it: the change works now but would be gone after a restart.
  if (!cfgSaveOk || (!segSaveOk && !doc["segments"].isNull())) { logLine("  not saved: the settings store is full"); return sendResult(false, "Changed, but the bar could not save it: it will be lost on a restart"); }
  groupChanged(doc.as<JsonVariantConst>());
  sendResult(true);
}

/* ------------------------------------------------- bars kept in step -- */

/*
 * Bars kept in step (1.0). Bars on one network can be linked, and then a
 * change to how they look, made on any of them, reaches all the others.
 * There is no bar in charge: each keeps the whole list of the group and
 * sends its own changes straight to every other member.
 *
 * What is shared is how the bar looks and behaves (SHARED_KEYS). What
 * belongs to one bar never travels: its Wi-Fi, its printer pairing, its
 * board and LED strip, its hotspot, Home Assistant and name.
 *
 * Every change carries groupRev, the time it was made (seconds since 1970,
 * or one more than the last when the clock is not set), and a bar takes
 * only a change newer than what it has. So a change sent twice, or one
 * that crosses another on the way, settles on the newest everywhere. A bar
 * that was off or unreachable is sent it again until it answers, and every
 * few minutes each bar asks the others whether they have anything newer,
 * which catches what retries missed (a sender that restarted, say).
 *
 * The list of who is in the group is kept the same way since 1.7.23: it
 * carries listRev, dated when a bar was last added or taken out, the newest
 * list wins, and the same asking every few minutes carries it to a bar that
 * was off at the time. Before, such a bar kept the old list for good, and
 * the new one, finding itself not on it, dropped that bar from its own.
 *
 * The network work is done by groupTask; the settings are only ever read
 * and changed from the main loop, as the web handlers do, under groupLock
 * for what the two share.
 */
static const int GROUP_MAX = 8;
static const char *SHARED_KEYS[] = {"brightness", "glow", "mode", "music", "states", "errorKinds", "schedule", "time", "addon", "cool"};
struct Peer {
  char id[14]; char name[BAR_NAME_MAX]; char ip[16];
  bool tellList;   // owes this bar the group's member list
  bool tellLook;   // owes this bar the shared settings
  uint32_t retryAt;   // not before this; 0: now (a plain 0 read as "later" once a bar had been on for 25 days, until 1.7.23)
  uint32_t seenAt; uint8_t fails; char why[48];
};
static Peer peers[GROUP_MAX];
static int peerCount = 0;
static SemaphoreHandle_t groupLock = nullptr;
static uint32_t groupRev = 0;
static uint32_t listRev = 0;        // when the member list last changed; 0: before bars dated it (1.7.23)
static bool sharedDirty = false;
static uint32_t sharedDirtyAt = 0;
static String sharedBody;           // what the task sends: {"from","rev","shared"}; let go once nobody is owed it
static volatile bool sharedWanted = false;  // the task needs it made again
static uint32_t sharedGen = 0;      // counts the changes told, so one made while the last is being sent is not taken as delivered
static String pulledBody;           // newer settings the task fetched, for the main loop to apply
/* Asked of the task by the page: find bars, add one, take one out, leave. */
enum GroupJob : uint8_t { GJ_NONE, GJ_ADD, GJ_JOIN, GJ_REMOVE, GJ_LEAVE };
static volatile GroupJob groupJob = GJ_NONE;
static char groupJobArg[40];
static char groupMsg[96] = "";
static volatile bool barScanWanted = false, barScanning = false;
static bool barScanDone = false;
static volatile bool barsLooked = false;  // the first look since the start is done: before it, who answers to a name only for now is not known
static volatile bool hostAgain = false;   // the group task found this bar's own name free again: the main loop takes it back
struct FoundBar { char id[14]; char name[BAR_NAME_MAX]; char ip[16]; char version[24]; char host[33]; bool says; };   // host: what it answers to now; says: it announces its owner's name for it (1.7.21)
static FoundBar foundBars[12];
static int foundCount = 0;
/* For a bar not linked yet: how each bar found is linked, so its page can offer it a place in their group. with: which
   of the others in this list it is linked with, a bit each; links: how many bars it is linked with, found here or not. */
struct NearBar { char id[14]; uint16_t with; uint8_t links; bool locked; };   // locked: it wants a page password
static NearBar nearBars[12];
static int nearCount = 0;
/* Bars this one has found, kept across restarts for the menu under the board's name at the top of the page: one found
   once stays listed, marked as not here when the latest look missed it and it did not answer at its last address,
   until the owner forgets it. */
static const int KNOWN_MAX = 12;
/* host: the .local name its owner gave it, which is not always the one it answers to (see clashCheck). Kept, so the name
   of a bar that is off, or that a look missed, is not offered to another. Empty: not known yet.
   told: it is here only by another bar's word, as this one could not reach it itself (barsAsk). */
struct KnownBar { char id[14]; char name[BAR_NAME_MAX]; char ip[16]; char host[33]; char version[24]; bool here, told; };
static KnownBar knownBars[KNOWN_MAX];
static int knownCount = 0;

static const char *barId() {
  static char id[14] = "";
  if (!id[0]) snprintf(id, sizeof id, "panda_%06x", (uint32_t)(ESP.getEfuseMac() >> 24) & 0xFFFFFF);
  return id;
}
static void groupLockTake() { xSemaphoreTake(groupLock, portMAX_DELAY); }
static void groupLockGive() { xSemaphoreGive(groupLock); }

static void knownLoad();
static void groupSave() {
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  for (int i = 0; i < peerCount; i++) { JsonObject p = list.add<JsonObject>(); p["id"] = peers[i].id; p["name"] = peers[i].name; p["ip"] = peers[i].ip; }
  String text; serializeJson(doc, text);
  prefs.putString("grp", text);
  prefs.putUInt("grprev", groupRev);
  prefs.putUInt("grplrev", listRev);
}
static void groupLoad() {
  groupLock = xSemaphoreCreateMutex();
  groupRev = prefs.getUInt("grprev", 0);
  listRev = prefs.getUInt("grplrev", 0);
  JsonDocument doc;
  if (deserializeJson(doc, prefs.getString("grp", "[]"))) return;
  for (JsonObject p : doc.as<JsonArray>()) {
    if (peerCount >= GROUP_MAX) break;
    Peer &n = peers[peerCount++];
    memset(&n, 0, sizeof n);
    strlcpy(n.id, p["id"] | "", sizeof n.id); strlcpy(n.name, p["name"] | "", sizeof n.name); strlcpy(n.ip, p["ip"] | "", sizeof n.ip);
  }
  knownLoad();
}
static int peerAt(const char *id) { for (int i = 0; i < peerCount; i++) if (!strcmp(peers[i].id, id)) return i; return -1; }
static int knownAt(const char *id) { for (int i = 0; i < knownCount; i++) if (!strcmp(knownBars[i].id, id)) return i; return -1; }
static void knownSave() {
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  for (int i = 0; i < knownCount; i++) { JsonObject b = list.add<JsonObject>(); b["id"] = knownBars[i].id; b["name"] = knownBars[i].name; b["ip"] = knownBars[i].ip; if (knownBars[i].host[0]) b["host"] = knownBars[i].host; }
  String text; serializeJson(doc, text);
  prefs.putString("bars", text);
}
static void knownLoad() {
  JsonDocument doc;
  if (deserializeJson(doc, prefs.getString("bars", "[]"))) return;
  for (JsonObject b : doc.as<JsonArray>()) {
    if (knownCount >= KNOWN_MAX) break;
    KnownBar &k = knownBars[knownCount];
    memset(&k, 0, sizeof k);
    strlcpy(k.id, b["id"] | "", sizeof k.id); strlcpy(k.name, b["name"] | "", sizeof k.name); strlcpy(k.ip, b["ip"] | "", sizeof k.ip); strlcpy(k.host, b["host"] | "", sizeof k.host);
    if (k.id[0]) knownCount++;
  }
}
static uint32_t revAfter(uint32_t last) {
  const time_t now = time(nullptr);
  uint32_t r = now > 1700000000 ? (uint32_t)now : 0;
  return max(r, last + 1);
}
static uint32_t nextRev(uint32_t atLeast = 0) { return revAfter(max(groupRev, atLeast)); }
static void sharedToJson(JsonObject out) {
  configToJson(out);
  for (bool cut = true; cut;) {   // what is not shared is taken out again: a copy of what is needed room for both
    cut = false;
    for (JsonPair field : out) {
      bool shared = false;
      for (const char *k : SHARED_KEYS) if (!strcmp(k, field.key().c_str())) shared = true;
      if (!shared || field.value().isNull()) { out.remove(field.key()); cut = true; break; }
    }
  }
}
/* A shared setting was changed on this bar: the others are told once it has been quiet for a moment, so a slider dragged across sends one change, not fifty. */
static void groupChanged(JsonVariantConst doc) {
  if (!peerCount) return;
  bool shared = false;
  for (const char *k : SHARED_KEYS) if (!doc[k].isNull()) shared = true;
  if (!shared) return;
  groupRev = nextRev();
  prefs.putUInt("grprev", groupRev);
  sharedDirty = true;
  sharedDirtyAt = millis();
}
/* Settings from another bar in the group, newer than this bar's: applied whole or not at all, saved, and not passed on (the bar that made the change tells everyone itself). */
static bool groupApply(JsonVariantConst shared, uint32_t rev, const char *from) {
  if (rev <= groupRev) return false;
  {
    JsonDocument before;
    configToJson(before.to<JsonObject>());
    if (before.overflowed()) return false;   // short of memory: fetched again in a few minutes
    if (const char *error = applyConfig(shared)) { applyConfig(before.as<JsonVariantConst>()); logLine("Group: settings from %s refused: %s", from, error); return false; }
  }
  saveConfig();
  groupRev = rev;
  prefs.putUInt("grprev", groupRev);
  logLine("Group: settings from %s", from);
  return true;
}
/* From the main loop, once a second. */
static void groupLoop() {
  const bool changed = sharedDirty && millis() - sharedDirtyAt > 1500;
  if (changed || sharedWanted) {
    String body;
    {
      JsonDocument doc;
      doc["from"] = barId(); doc["rev"] = groupRev;
      sharedToJson(doc["shared"].to<JsonObject>());
      if (!doc.overflowed()) body = jsonText(doc);   // short of memory: nothing now, and the task asks for it again
    }
    groupLockTake();
    sharedWanted = false;
    sharedBody = std::move(body);
    if (changed) { sharedDirty = false; sharedGen++; for (int i = 0; i < peerCount; i++) { peers[i].tellLook = true; peers[i].retryAt = 0; } }
    groupLockGive();
  }
  String pulled;
  groupLockTake(); pulled = std::move(pulledBody); pulledBody = String(); groupLockGive();
  if (pulled.length()) {
    JsonDocument doc;
    const bool read = !deserializeJson(doc, pulled);
    pulled = String();
    if (read) groupApply(doc["shared"], doc["rev"] | 0u, doc["name"] | "another bar");
  }
}

/* --- what the bars say to each other --- */
static void groupMembersJson(JsonArray list, const char *leaving = nullptr) {
  if (!leaving || strcmp(leaving, barId())) {   // this bar leaving sent a list with itself still on it, until 1.7.23
    JsonObject me = list.add<JsonObject>();
    me["id"] = barId(); me["name"] = shownName(); me["ip"] = WiFi.localIP().toString();
  }
  for (int i = 0; i < peerCount; i++) {
    if (leaving && !strcmp(peers[i].id, leaving)) continue;
    JsonObject p = list.add<JsonObject>(); p["id"] = peers[i].id; p["name"] = peers[i].name; p["ip"] = peers[i].ip;
  }
}
/* The group as another bar has it, in place of this bar's own list; what this bar still owes a member it keeps owing.
   asked: the bar it was read from, which is not in its own list. Under groupLock. */
static void groupTakeList(JsonArrayConst list, uint32_t rev, const char *askedId = "", const char *askedName = "", const char *askedIp = "") {
  /* All but the names, so it fits on the stack: whole copies kept for good took 6 KB of the memory the secure connections need (1.7.23). */
  struct { char id[14]; bool tellLook; uint8_t fails; uint32_t retryAt, seenAt; char why[sizeof Peer::why]; } was[GROUP_MAX];
  const int had = peerCount;
  for (int i = 0; i < had; i++) {
    const Peer &p = peers[i];
    strlcpy(was[i].id, p.id, sizeof was[i].id); strlcpy(was[i].why, p.why, sizeof was[i].why);
    was[i].tellLook = p.tellLook; was[i].fails = p.fails; was[i].retryAt = p.retryAt; was[i].seenAt = p.seenAt;
  }
  peerCount = 0;
  auto take = [&](const char *id, const char *name, const char *ip) {
    if (!*id || !strcmp(id, barId()) || peerAt(id) >= 0 || peerCount >= GROUP_MAX) return;
    Peer &n = peers[peerCount++];
    memset(&n, 0, sizeof n);
    for (int i = 0; i < had; i++) if (!strcmp(was[i].id, id)) {
      n.tellLook = was[i].tellLook; n.fails = was[i].fails; n.retryAt = was[i].retryAt; n.seenAt = was[i].seenAt;
      strlcpy(n.why, was[i].why, sizeof n.why);
    }
    strlcpy(n.id, id, sizeof n.id); strlcpy(n.name, name, sizeof n.name); strlcpy(n.ip, ip, sizeof n.ip);
    if (!n.seenAt) n.seenAt = millis();
  };
  take(askedId, askedName, askedIp);   // the bar that made the change tells everyone, so tellList stays off
  for (JsonVariantConst m : list) take(m["id"] | "", m["name"] | "", m["ip"] | "");
  listRev = rev;
  groupSave();
}
/* GET /api/group: who this bar is, its group, and its shared settings with their time. */
static void handleGroupGet() {
  JsonDocument doc;
  doc["id"] = barId(); doc["name"] = shownName(); doc["host"] = hostName; doc["version"] = FW_VERSION; doc["rev"] = groupRev;
  groupLockTake();
  doc["listRev"] = listRev;
  JsonArray list = doc["members"].to<JsonArray>();
  for (int i = 0; i < peerCount; i++) { JsonObject p = list.add<JsonObject>(); p["id"] = peers[i].id; p["name"] = peers[i].name; p["ip"] = peers[i].ip; }
  groupLockGive();
  sharedToJson(doc["shared"].to<JsonObject>());
  sendJson(200, doc);
}
/* POST /api/group/join from another bar: here is the group now. A list without this bar in it, or an empty one, unlinks it. */
static void handleGroupJoin() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonArrayConst list = doc["members"].as<JsonArrayConst>();
  bool inIt = false;
  for (JsonVariantConst m : list) if (!strcmp(m["id"] | "", barId())) inIt = true;
  const uint32_t rev = doc["listRev"] | 0u;
  groupLockTake();
  /* A list older than this bar's: whoever sent it missed something, and is told when one of them next asks. A bar before 1.7.23 does not date its list, which is taken as new. */
  const bool old = rev && rev < listRev;
  if (!old) groupTakeList(inIt ? list : JsonArrayConst(), rev ? rev : revAfter(listRev));
  const int now = peerCount;
  groupLockGive();
  if (old) logLine("Group: an older list from %s left aside", doc["from"] | "another bar");
  else logLine(now ? "Group: now with %d other bar%s" : "Group: unlinked", now, now == 1 ? "" : "s");
  JsonDocument out;
  out["ok"] = true; out["id"] = barId(); out["name"] = shownName();
  sendJson(200, out);
}
/* POST /api/group/sync from another bar: shared settings, taken if newer. */
static void handleGroupSync() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *from = doc["from"] | "";
  groupLockTake();
  const int at = peerAt(from);
  char name[BAR_NAME_MAX] = "";
  if (at >= 0) { strlcpy(name, peers[at].name, sizeof name); peers[at].seenAt = millis(); }
  groupLockGive();
  if (at < 0) return sendResult(false, "This bar is not in a group with that one");
  groupApply(doc["shared"], doc["rev"] | 0u, name[0] ? name : from);
  JsonDocument out;
  out["ok"] = true; out["rev"] = groupRev;
  sendJson(200, out);
}
/* POST /api/group from the page: {add:"address"}, {join:"address"}, {remove:"id"} or {leave:true}. The asking is done by groupTask; the page follows it in /api/status. */
static void handleGroup() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (groupJob != GJ_NONE) return sendResult(false, "Still busy with the last one");
  const bool join = !doc["join"].isNull();
  if (join || !doc["add"].isNull()) {
    String host = doc[join ? "join" : "add"].as<String>(); host.trim();
    if (host.startsWith("http://")) host.remove(0, 7);
    while (host.endsWith("/")) host.remove(host.length() - 1);
    if (!host.length() || host.length() >= sizeof groupJobArg) return sendResult(false, "Give the bar's address, e.g. 192.168.1.50");
    if (join && peerCount) return sendResult(false, "This bar is linked already: unlink it first");
    if (peerCount >= GROUP_MAX) return sendResult(false, "A group holds up to 9 bars");
    strlcpy(groupJobArg, host.c_str(), sizeof groupJobArg);
    snprintf(groupMsg, sizeof groupMsg, "Asking %s\xe2\x80\xa6", groupJobArg);
    groupJob = join ? GJ_JOIN : GJ_ADD;
  } else if (!doc["remove"].isNull()) {
    strlcpy(groupJobArg, doc["remove"] | "", sizeof groupJobArg);
    if (peerAt(groupJobArg) < 0) return sendResult(false, "That bar is not in the group");
    strlcpy(groupMsg, "Unlinking\xe2\x80\xa6", sizeof groupMsg);
    groupJob = GJ_REMOVE;
  } else if (doc["leave"].as<bool>()) {
    if (!peerCount) return sendResult(false, "This bar is not linked with any other");
    strlcpy(groupMsg, "Leaving the group\xe2\x80\xa6", sizeof groupMsg);
    groupJob = GJ_LEAVE;
  } else {
    return sendResult(false, "Send add, join, remove or leave");
  }
  sendResult(true);
}
/* GET /api/bars: other Panda State bars on the network. The first call starts looking ({scanning:true}); ?again looks afresh. */
static void handleBars() {
  if (server.hasArg("again") || !barScanDone) { if (!barScanning) { barScanDone = false; barScanWanted = true; } }
  JsonDocument doc;
  if (!barScanDone) { doc["scanning"] = true; return sendJson(200, doc); }
  JsonArray list = doc["bars"].to<JsonArray>();
  groupLockTake();
  for (int i = 0; i < foundCount; i++) {
    JsonObject b = list.add<JsonObject>();
    b["id"] = foundBars[i].id; b["name"] = foundBars[i].name; b["ip"] = foundBars[i].ip; b["version"] = foundBars[i].version;
    b["inGroup"] = peerAt(foundBars[i].id) >= 0;
    if (!peerCount) for (int k = 0; k < nearCount; k++) if (!strcmp(nearBars[k].id, foundBars[i].id)) {
      b["links"] = nearBars[k].links;
      if (nearBars[k].locked) b["locked"] = true;
      JsonArray with = b["with"].to<JsonArray>();
      for (int j = 0; j < nearCount; j++) if (nearBars[k].with & (1 << j)) with.add(nearBars[j].id);
    }
  }
  groupLockGive();
  sendJson(200, doc);
}
/* The bars this one knows, for the menu at the top of the page: those it has found, then any linked one it has not. */
static void knownJson(JsonDocument &doc) {
  JsonArray list = doc["known"].to<JsonArray>();
  groupLockTake();
  for (int i = 0; i < knownCount; i++) {
    JsonObject b = list.add<JsonObject>();
    b["id"] = knownBars[i].id; b["name"] = knownBars[i].name; b["ip"] = knownBars[i].ip; b["here"] = knownBars[i].here;
    if (knownBars[i].host[0]) b["host"] = knownBars[i].host;
    if (knownBars[i].version[0]) b["version"] = knownBars[i].version;
    if (knownBars[i].told) b["told"] = true;   // not passed on again by a bar that hears it: a bar long gone would never leave the lists
  }
  for (int i = 0; i < peerCount; i++) {
    if (knownAt(peers[i].id) >= 0) continue;
    JsonObject b = list.add<JsonObject>();
    b["id"] = peers[i].id; b["name"] = peers[i].name; b["ip"] = peers[i].ip; b["here"] = peers[i].seenAt && !peers[i].fails;
  }
  groupLockGive();
}
/* GET /api/bars/known: that list; ?again looks afresh first ({scanning:true} until it has). POST {forget:id} takes one off it. */
static void handleKnown() {
  JsonDocument doc;
  if (server.method() == HTTP_POST) {
    if (!readBody(doc)) return;
    const char *id = doc["forget"] | "";
    groupLockTake();
    const int at = knownAt(id);
    const bool linked = peerAt(id) >= 0;
    if (at >= 0 && !linked) { for (int j = at; j < knownCount - 1; j++) knownBars[j] = knownBars[j + 1]; knownCount--; knownSave(); }
    groupLockGive();
    if (linked) return sendResult(false, "That bar is linked with this one: take it out of the group first");
    if (at < 0) return sendResult(false, "This bar does not know that one");
    return sendResult(true, "Forgotten");
  }
  if (server.hasArg("again") && !barScanning) { barScanDone = false; barScanWanted = true; }
  if (barScanWanted || barScanning) doc["scanning"] = true;
  knownJson(doc);
  sendJson(200, doc);
}
static void groupStatusJson(JsonDocument &doc) {
  doc["id"] = barId();
  doc["barsKnown"] = knownCount;
  JsonObject g = doc["group"].to<JsonObject>();
  g["rev"] = groupRev;
  g["busy"] = groupJob != GJ_NONE;
  g["message"] = groupMsg;
  JsonArray list = g["members"].to<JsonArray>();
  groupLockTake();
  for (int i = 0; i < peerCount; i++) {
    const Peer &p = peers[i];
    JsonObject m = list.add<JsonObject>();
    m["id"] = p.id; m["name"] = p.name; m["ip"] = p.ip;
    m["inStep"] = !p.tellLook && !p.tellList && !p.fails;
    if (p.seenAt) m["seen"] = (millis() - p.seenAt) / 1000;
    if (p.fails) m["why"] = p.why;
  }
  groupLockGive();
  g["mirror"] = mirrorId;            // the bar whose lights this one shows, "" for its own
  g["mirrorLive"] = mirrorLive();    // whether its frames are arriving
}

/* Music together: once a second, where this bar sits in name order; and, on a bar with a microphone in Music mode
   (or Music between prints), its eight parts to every bar in the group, about 30 times a second: "PSM1B", its id in
   14, then the eight levels, one byte each. Sent only while it has a group, and only inside the home network. */
static bool musicSegment() { for (int k = 0; k < segCount; k++) if (segments[k].show == SG_MUSIC) return true; return false; }
static void musicGroupLoop() {
  static uint32_t placedAt = 0;
  static uint32_t peerIp[GROUP_MAX];
  static int ipCount = 0;
  if (!placedAt || millis() - placedAt > 1000) {
    placedAt = millis() | 1;
    uint8_t before = 0;
    groupLockTake();
    ipCount = 0;
    for (int i = 0; i < peerCount; i++) {
      /* Name order, with the id to settle two of the same name. */
      const int c = strcasecmp(peers[i].name, shownName());
      if (c < 0 || (c == 0 && strcmp(peers[i].id, barId()) < 0)) before++;
      IPAddress a;
      if (a.fromString(peers[i].ip)) peerIp[ipCount++] = (uint32_t)a;
    }
    musicOf = peerCount + 1;   // up to 9: the slices are fractions, so more bars than parts still works
    groupLockGive();
    musicPos = min((int)before, musicOf - 1);
  }
  if (mirrorSock < 0 || !ipCount) return;
  static uint32_t sentAt = 0;
  /* A music segment on a bar with no microphone: it asks the others for their sound, which they share by themselves only while
     the group is dancing. Bars before 1.7 do not know the question and let it pass. */
  if (!hasMic() && musicSegment() && millis() - sentAt > 2000) {
    sentAt = millis();
    uint8_t ask[5 + 14] = {};
    memcpy(ask, "PSM1L", 5); strncpy((char *)ask + 5, barId(), 13);
    for (int i = 0; i < ipCount; i++) {
      sockaddr_in to = {};
      to.sin_family = AF_INET; to.sin_port = htons(MIRROR_PORT); to.sin_addr.s_addr = peerIp[i];
      sendto(mirrorSock, ask, sizeof ask, MSG_DONTWAIT, (sockaddr *)&to, sizeof to);
    }
  }
  const bool asked = bandAskedAt && millis() - bandAskedAt < 5000;
  if (!hasMic() || !audioRunning || (mode != MODE_MUSIC && !musicIdle && !asked)) return;
  if (millis() - sentAt < 33) return;
  sentAt = millis();
  uint8_t pkt[5 + 14 + BANDS] = {};
  memcpy(pkt, "PSM1B", 5); strncpy((char *)pkt + 5, barId(), 13);
  for (int k = 0; k < BANDS; k++) pkt[19 + k] = bandOwn[k];
  for (int i = 0; i < ipCount; i++) {
    sockaddr_in to = {};
    to.sin_family = AF_INET; to.sin_port = htons(MIRROR_PORT); to.sin_addr.s_addr = peerIp[i];
    sendto(mirrorSock, pkt, sizeof pkt, MSG_DONTWAIT, (sockaddr *)&to, sizeof to);
  }
}

/* The mirror's listening and asking, from the main loop. Asks are "PSM1S", the asker's id in 14, then the id of the
   bar it wants in 14; only a bar in this one's group is answered. */
static void mirrorLoop() {
  static bool loaded = false;
  if (!loaded) { loaded = true; strlcpy(mirrorId, prefs.getString("mirror", "").c_str(), sizeof mirrorId); }
  if (mirrorSock < 0) {
    if (WiFi.status() != WL_CONNECTED) return;
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return;
    sockaddr_in at = {};
    at.sin_family = AF_INET; at.sin_port = htons(MIRROR_PORT); at.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (sockaddr *)&at, sizeof at) < 0) { close(fd); return; }
    mirrorSock = fd;
  }
  static uint8_t buf[5 + 14 + sizeof frame + 8];
  for (int n = 0; n < 8; n++) {
    sockaddr_in from = {};
    socklen_t fromLen = sizeof from;
    const int got = recvfrom(mirrorSock, buf, sizeof buf, MSG_DONTWAIT, (sockaddr *)&from, &fromLen);
    if (got <= 0) break;
    char who[14] = "";
    if (got >= 19) memcpy(who, buf + 5, 13);
    if (got == 5 + 14 + 14 && !memcmp(buf, "PSM1S", 5)) {
      char want[14] = "";
      memcpy(want, buf + 19, 13);
      if (strcmp(want, barId())) continue;
      groupLockTake();
      const bool linked = peerAt(who) >= 0;
      groupLockGive();
      if (!linked) continue;
      MirrorWant *slot = &mirrorWants[0];
      for (auto &w : mirrorWants) {
        if (w.ip == from.sin_addr.s_addr && w.port == ntohs(from.sin_port)) { slot = &w; break; }
        if (!w.until || (int32_t)(w.until - millis()) <= 0) slot = &w;
      }
      slot->ip = from.sin_addr.s_addr; slot->port = ntohs(from.sin_port); slot->until = (millis() + 5000) | 1;
    } else if (got == 5 + 14 && !memcmp(buf, "PSM1L", 5)) {
      groupLockTake();
      if (peerAt(who) >= 0) bandAskedAt = millis() | 1;
      groupLockGive();
    } else if (got == 5 + 14 + BANDS && !memcmp(buf, "PSM1B", 5)) {
      /* Sound from a bar in the group: the first one heard is followed until it goes quiet for a second and a half. */
      if (hasMic() && audioRunning) continue;
      groupLockTake();
      const bool linked = peerAt(who) >= 0;
      groupLockGive();
      if (!linked || (bandInLive() && strcmp(who, bandFrom))) continue;
      memcpy(bandIn, buf + 19, BANDS);
      strlcpy(bandFrom, who, sizeof bandFrom);
      bandInAt = millis() | 1;
    } else if (got == 5 + 14 + (int)sizeof frame && !memcmp(buf, "PSM1F", 5)) {
      if (!mirrorId[0] || strcmp(who, mirrorId)) continue;
      memcpy(mirrorFrame, buf + 19, sizeof frame);
      mirrorLevel = buf[18];
      mirrorAt = millis() | 1;
    }
  }
  musicGroupLoop();
  static uint32_t askedAt = 0;
  if (!mirrorId[0] || millis() - askedAt < 2000) return;
  askedAt = millis();
  char ip[16] = "";
  groupLockTake();
  const int i = peerAt(mirrorId);
  if (i >= 0) strlcpy(ip, peers[i].ip, sizeof ip);
  groupLockGive();
  /* A bar that has left the group, or this one leaving it, ends the mirror. */
  if (i < 0) { mirrorId[0] = 0; mirrorAt = 0; prefs.remove("mirror"); return; }
  IPAddress addr;
  if (!addr.fromString(ip)) return;
  uint8_t ask[5 + 14 + 14] = {};
  memcpy(ask, "PSM1S", 5); strncpy((char *)ask + 5, barId(), 13); strncpy((char *)ask + 19, mirrorId, 13);
  sockaddr_in to = {};
  to.sin_family = AF_INET; to.sin_port = htons(MIRROR_PORT); to.sin_addr.s_addr = (uint32_t)addr;
  sendto(mirrorSock, ask, sizeof ask, MSG_DONTWAIT, (sockaddr *)&to, sizeof to);
}
/* The usage count. Off until the owner chooses: "count" is absent while they have not been asked, 0 for No thanks,
   1 for Count my bar. The random ID is made the first time they say yes, from the chip's random numbers (nothing to
   do with the MAC), and goes with a factory reset or when they say no. Once a day the fields below, and only these,
   go to app-data.imsammy.com; the page shows them exactly. Saying no sends one last "forget this bar", so its
   record is deleted there. Nothing else waits on it: if the receiver cannot be reached, that day is skipped. */
static const char COUNT_URL[] = "https://app-data.imsammy.com/panda-state/count";
/* Why the bar last started, in a few plain groups. */
static const char *restartKind(esp_reset_reason_t why) {
  return why == ESP_RST_POWERON ? "power on" : why == ESP_RST_SW ? "restart" : why == ESP_RST_PANIC ? "crash"
    : (why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT) ? "watchdog" : why == ESP_RST_BROWNOUT ? "brownout" : "other";
}
/* At each start, with the count on: a crash, a watchdog or a brownout is counted, and the last one's details are
   kept in the settings until a report carrying them has gone. Without this a bar that crashes again before it has
   been up long enough to send never reports at all, and those are the bars that matter most. Only code addresses,
   the part of the firmware that was running, rounded memory and a rough uptime: nothing about the owner. */
static void countNoteStart() {
  if (prefs.getUChar("count", 0) != 1) return;
  const esp_reset_reason_t why = esp_reset_reason();
  const char *kind = restartKind(why);
  if (strcmp(kind, "crash") && strcmp(kind, "watchdog") && strcmp(kind, "brownout")) return;
  const uint8_t n = prefs.getUChar("ccount", 0);
  if (n < 255) prefs.putUChar("ccount", n + 1);
  JsonDocument c;
  c["reason"] = kind;
  const CrashRecord &r = crashRecord;
  if (r.magic == CRASH_MAGIC && r.have && r.start + 1 == logStore.starts) {   // the record belongs to the start just ended
    char a[12];
    c["type"] = crashKind(r.kind);
    c["part"] = r.task;
    c["build"] = r.build;
    snprintf(a, sizeof a, "0x%08x", (unsigned)r.pc); c["at"] = a;
    JsonArray t = c["trace"].to<JsonArray>();
    if (r.ra) { snprintf(a, sizeof a, "0x%08x", (unsigned)r.ra); t.add(a); }
    for (uint32_t i = 0; i < r.stackCount && i < 3; i++) { snprintf(a, sizeof a, "0x%08x", (unsigned)r.stack[i]); t.add(a); }
    const uint32_t up = r.uptime;
    c["upFor"] = up < 60 ? "under a minute" : up < 3600 ? "under an hour" : up < 86400 ? "under a day" : "over a day";
    c["memoryKB"] = (r.freeHeap + 512) / 1024;
    c["largestKB"] = (r.largestBlock + 512) / 1024;
  }
  String out;
  serializeJson(c, out);
  prefs.putString("cpend", out);
}
static String bambuModel();
/* Whether the printer has a chamber heater and says it is off. One that has none gives a target of 0 as well (the P2S), so a
   Bambu printer goes by its model: the X1E, X2D, H2 and H3 series have one, as Bambu Studio's own list has it. A target
   under 40 C does not start it. */
static bool chamberHeaterOff() {
  const float target = prChamberTarget;
  if (isnan(target)) return false;
  if (prKind == PR_KLIPPER) return target <= 0;
  if (target >= 40) return false;
  const String model = bambuModel();
  return model.startsWith("X1E") || model.startsWith("X2D") || model.startsWith("H2") || model.startsWith("H3");
}
/* What the chamber's heater is warming it to, 0 when there is no such heater, it is off, or nothing says. */
static float chamberGoal() {
  const float target = prChamberTarget;
  return isnan(target) || target < (prKind == PR_KLIPPER ? 1 : 40) ? 0 : target;
}
/**
 * Whether the chamber has got to what its heater is set to: within 2 C, as a heater holds it a little under as often as over.
 * It then stays warm until it has dropped 6 C (the door left open), so a reading going up and down does not bring Chamber
 * warm-up back. A new target starts over. On Klipper the heater has a sensor of its own, which is the one it stops at.
 */
static bool chamberWarm(float goal) {
  static float warmAt = 0;   // the target it was reached for, 0 while it has not been
  if (goal <= 0) { warmAt = 0; return false; }
  const float own = prChamberHeater, sensor = prChamber;
  const float now = !isnan(own) && own > sensor ? own : sensor;
  if (warmAt != goal) warmAt = 0;
  if (now >= goal - 2) warmAt = goal;
  else if (now < goal - 6) warmAt = 0;
  return warmAt > 0;
}
static void countFields(JsonObject d) {
  d["id"] = prefs.getString("cid", "");
  d["board"] = boardId()[0] ? boardId() : "unknown";
  d["version"] = FW_VERSION;
  d["boardHow"] = boardHow;
  d["restart"] = restartKind(esp_reset_reason());
  d["crashes"] = prefs.getUChar("ccount", 0);
  const String pend = prefs.getString("cpend", "");
  if (pend.length()) {
    JsonDocument c;
    if (!deserializeJson(c, pend)) d["crash"] = c;
  }
  JsonObject f = d["features"].to<JsonObject>();
  f["music"] = mode == MODE_MUSIC;
  f["homeAssistant"] = prefs.getBool("haon", false);
  f["addOn"] = addonShow[0] != 0;
  f["autoUpdate"] = prefs.getBool("updself", false);
  char known[sizeof prProduct];
  xSemaphoreTake(prLock, portMAX_DELAY);
  strlcpy(known, prProduct, sizeof known);
  xSemaphoreGive(prLock);
  /* On Klipper, a model from this firmware's own list (klName), never what the printer or its owner calls it. */
  d["printer"] = prKind == PR_KLIPPER ? String(known[0] ? known : "Klipper") : prIp.length() ? bambuModel() : String("none");
}
/* GET /api/count: the choice and exactly what is sent; POST {on:true|false}: the owner's choice. */
static void handleCountGet() {
  JsonDocument doc;
  doc["asked"] = prefs.isKey("count");
  doc["on"] = prefs.getUChar("count", 0) == 1;
  doc["to"] = COUNT_URL;
  if (prefs.getUChar("count", 0) == 1) countFields(doc["sends"].to<JsonObject>());
  else {
    JsonObject d = doc["sends"].to<JsonObject>();
    countFields(d);
    d["id"] = "(made when you say yes)";
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}
static void handleCountPost() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  /* {reset:true}: forget the answer, so the page asks again. For trying the question; the random ID and its record are kept. */
  if (doc["reset"].as<bool>()) { prefs.remove("count"); logLine("Usage count: asking again"); return sendResult(true, "The page will ask again"); }
  if (doc["on"].isNull()) return sendResult(false, "on is true or false");
  const bool on = doc["on"].as<bool>();
  prefs.putUChar("count", on ? 1 : 0);
  if (on) {
    prefs.remove("cforget");
    if (!prefs.isKey("cid")) {
      char id[17];
      snprintf(id, sizeof id, "%08x%08x", (unsigned)esp_random(), (unsigned)esp_random());
      prefs.putString("cid", id);
    }
  } else if (prefs.isKey("cid")) {
    prefs.putBool("cforget", true);   // the online task tells the receiver, then lets the ID go
    prefs.remove("cpend"); prefs.remove("ccount");
  }
  logLine("Usage count: %s", on ? "on" : "off");
  sendResult(true, on ? "This bar is counted" : "This bar is not counted");
}
/* POST /api/setup: the first set-up guide's place. {step:n} where it has got to (so it carries on there after the
   bar joins Wi-Fi and the page is opened again on the new network), {done:true} finished or skipped, {again:true}
   from the start. */
static void handleSetup() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (doc["again"].as<bool>()) { prefs.putBool("setupdone", false); prefs.putUChar("setupstep", 1); }
  else if (!doc["done"].isNull()) prefs.putBool("setupdone", doc["done"].as<bool>());
  if (!doc["step"].isNull()) {
    const int n = doc["step"].as<int>();
    if (n < 1 || n > 9) return sendResult(false, "step is 1-9");
    prefs.putUChar("setupstep", n);
  }
  sendResult(true);
}
/* POST /api/mirror {id}: show that linked bar's lights; "" for this bar's own. */
static void handleMirror() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *id = doc["id"] | "";
  if (id[0]) {
    groupLockTake();
    const bool linked = peerAt(id) >= 0;
    groupLockGive();
    if (!linked) return sendResult(false, "Only a bar linked with this one can be mirrored");
  }
  strlcpy(mirrorId, id, sizeof mirrorId);
  mirrorAt = 0;
  if (id[0]) prefs.putString("mirror", id); else prefs.remove("mirror");
  logLine("Mirror: %s", id[0] ? id : "off");
  sendResult(true, id[0] ? "Showing that bar's lights" : "Showing its own lights");
}

/* --- the task that does the talking --- */
static int groupHttp(const char *ip, const char *path, const String *body, String &reply) {
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(5000);
  if (!http.begin(net, String("http://") + ip + path)) return -1;
  int code;
  if (pagePwHash[0]) http.addHeader("X-Bar-Key", pagePwHash);
  if (body) { http.addHeader("Content-Type", "application/json"); code = http.POST(*body); }
  else code = http.GET();
  if (code == 200) reply = http.getString();
  http.end();
  return code;
}
static void groupWhy(Peer &p, int code) {
  if (code < 0) strlcpy(p.why, "Not answering", sizeof p.why);
  else if (code == 404) strlcpy(p.why, "Needs Panda State 1.0", sizeof p.why);
  else if (code == 401) strlcpy(p.why, "Its page password differs", sizeof p.why);
  else snprintf(p.why, sizeof p.why, "Answered %d", code);
}
/* A bar's place in the list of known ones, a new one if it had none; -1: the list is full of bars that are here. Under the lock. */
static int knownPlace(const char *id, bool &changed) {
  int k = knownAt(id);
  if (k >= 0) return k;
  if (knownCount < KNOWN_MAX) k = knownCount++;
  else for (int j = 0; j < knownCount && k < 0; j++) if (!knownBars[j].here) k = j;   // full: in place of one not here
  if (k < 0) return -1;
  memset(&knownBars[k], 0, sizeof knownBars[k]);
  strlcpy(knownBars[k].id, id, sizeof knownBars[k].id);
  changed = true;
  return k;
}
/* The bars announce themselves as _panda-state._tcp; finding one by its id also mends an address DHCP has changed. */
static int groupFind() {
  const int n = MDNS.queryService("panda-state", "tcp");
  int kept = 0;
  FoundBar seen[12];
  char owns[12][33];
  for (int i = 0; i < n && kept < 12; i++) {
    const String id = MDNS.txt(i, "id");
    if (!id.length() || id == barId()) continue;
    FoundBar &b = seen[kept++];
    strlcpy(b.id, id.c_str(), sizeof b.id);
    strlcpy(b.name, MDNS.txt(i, "name").length() ? MDNS.txt(i, "name").c_str() : MDNS.hostname(i).c_str(), sizeof b.name);
    /* A bar answering to this one's own name has its address taken by the library for this one's: it says it itself too. */
    String ip = (uint32_t)MDNS.IP(i) ? MDNS.IP(i).toString() : MDNS.txt(i, "ip");
    if (!ip.length()) { const int k = knownAt(id.c_str()); if (k >= 0) ip = knownBars[k].ip; }
    strlcpy(b.ip, ip.c_str(), sizeof b.ip);
    strlcpy(b.version, MDNS.txt(i, "ver").c_str(), sizeof b.version);
    String host = MDNS.hostname(i);
    if (host.endsWith(".local")) host.remove(host.length() - 6);
    strlcpy(b.host, host.c_str(), sizeof b.host);
    const String own = MDNS.txt(i, "host");
    b.says = own.length() > 0;
    strlcpy(owns[kept - 1], own.c_str(), sizeof owns[0]);
  }
  groupLockTake();
  memcpy(foundBars, seen, sizeof(FoundBar) * kept);
  foundCount = kept;
  for (int i = 0; i < kept; i++) { const int at = peerAt(seen[i].id); if (at >= 0) strlcpy(peers[at].ip, seen[i].ip, sizeof peers[at].ip); }
  bool changed = false;
  for (int k = 0; k < knownCount; k++) knownBars[k].here = knownBars[k].told = false;
  for (int i = 0; i < kept; i++) {
    const int k = knownPlace(seen[i].id, changed);
    if (k < 0) continue;
    KnownBar &b = knownBars[k];
    if (strcmp(b.name, seen[i].name) || strcmp(b.ip, seen[i].ip)) { strlcpy(b.name, seen[i].name, sizeof b.name); strlcpy(b.ip, seen[i].ip, sizeof b.ip); changed = true; }
    if (owns[i][0] && strcmp(b.host, owns[i])) { strlcpy(b.host, owns[i], sizeof b.host); changed = true; }
    strlcpy(b.version, seen[i].version, sizeof b.version);
    b.here = true;
  }
  if (changed) knownSave();
  groupLockGive();
  return kept;
}
/* The name a bar's owner gave it, asked of the bar itself, for a version that does not announce it. Empty: it did not say. */
static void hostOf(const char *ip, char (&host)[33]) {
  host[0] = 0;
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(5000);
  http.useHTTP10(true);   // read as it comes in: the answer is long, and only one word of it is wanted
  if (!http.begin(net, String("http://") + ip + "/api/status")) return;
  if (pagePwHash[0]) http.addHeader("X-Bar-Key", pagePwHash);
  if (http.GET() == 200) {
    JsonDocument want, doc;
    want["hostname"] = true;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(want))) strlcpy(host, doc["hostname"] | "", sizeof host);
  }
  http.end();
}
/* Who a bar says it is, from its answer to /api/group, without the settings that come with it. */
static bool whoIs(const String &reply, JsonDocument &them) {
  JsonDocument want;
  want["id"] = want["name"] = want["host"] = want["version"] = true;
  return !deserializeJson(them, reply, DeserializationOption::Filter(want)) && (them["id"] | "")[0];
}
/* A look on the network can miss a bar that is there: one it missed is asked at its last address, and is shown as
   gone only if it does not answer there as itself. Also fills in the name of each bar that does not announce it. */
static void knownCheck() {
  struct { char id[14]; char ip[16]; bool here; } copy[KNOWN_MAX];
  groupLockTake();
  const int count = knownCount;
  for (int i = 0; i < count; i++) { strlcpy(copy[i].id, knownBars[i].id, sizeof copy[i].id); strlcpy(copy[i].ip, knownBars[i].ip, sizeof copy[i].ip); copy[i].here = knownBars[i].here; }
  groupLockGive();
  for (int i = 0; i < count; i++) {
    if (!copy[i].ip[0]) continue;
    char host[33] = "";
    bool says = false;
    JsonDocument them;
    if (copy[i].here) { for (int k = 0; k < foundCount; k++) if (!strcmp(foundBars[k].id, copy[i].id)) says = foundBars[k].says; }
    else {
      String reply;
      if (groupHttp(copy[i].ip, "/api/group", nullptr, reply) != 200 || !whoIs(reply, them) || strcmp(them["id"] | "", copy[i].id)) continue;
      strlcpy(host, them["host"] | "", sizeof host);
    }
    if (!says && !host[0]) hostOf(copy[i].ip, host);
    groupLockTake();
    const int at = knownAt(copy[i].id);
    if (at >= 0) {
      KnownBar &b = knownBars[at];
      b.here = true;
      const char *name = them["name"] | "";
      bool changed = false;
      if (name[0] && strcmp(b.name, name)) { strlcpy(b.name, name, sizeof b.name); changed = true; }
      if (host[0] && strcmp(b.host, host)) { strlcpy(b.host, host, sizeof b.host); changed = true; }
      if (them["version"].is<const char *>()) strlcpy(b.version, them["version"], sizeof b.version);
      if (changed) knownSave();
    }
    groupLockGive();
  }
}
/* Looks go by messages to everyone at once, which Wi-Fi does not repeat when they are lost, and some networks hold back:
   one bar found three others while one beside it found none. So each bar found is asked which ones it knows. One this bar
   did not know of is asked itself; if it does not answer here, it is listed on the other's word (told). Only what a bar
   has reached itself is taken from it. */
static void barsAsk() {
  char askIp[KNOWN_MAX + GROUP_MAX][16];
  int asks = 0;
  groupLockTake();
  for (int i = 0; i < knownCount; i++) if (knownBars[i].here && knownBars[i].ip[0]) strlcpy(askIp[asks++], knownBars[i].ip, 16);
  for (int i = 0; i < peerCount; i++) { const int k = knownAt(peers[i].id); if ((k < 0 || !knownBars[k].here) && peers[i].ip[0] && !peers[i].fails) strlcpy(askIp[asks++], peers[i].ip, 16); }
  groupLockGive();
  for (int a = 0; a < asks; a++) {
    String reply;
    JsonDocument doc;
    if (groupHttp(askIp[a], "/api/bars/known", nullptr, reply) != 200 || deserializeJson(doc, reply)) continue;
    for (JsonObjectConst o : doc["known"].as<JsonArrayConst>()) {
      const char *id = o["id"] | "", *ip = o["ip"] | "";
      IPAddress valid;
      if (!id[0] || strlen(id) > 13 || !strcmp(id, barId()) || !(o["here"] | false) || (o["told"] | false) || !valid.fromString(ip) || !(uint32_t)valid) continue;
      groupLockTake();
      int k = knownAt(id);
      const bool have = k >= 0 && knownBars[k].here, tried = k >= 0 && !strcmp(knownBars[k].ip, ip);   // knownCheck has just asked it there
      groupLockGive();
      if (have) continue;
      JsonDocument them;
      String said;
      const bool itself = !tried && groupHttp(ip, "/api/group", nullptr, said) == 200 && whoIs(said, them) && !strcmp(them["id"] | "", id);
      const JsonVariantConst from = itself ? them.as<JsonVariantConst>() : JsonVariantConst(o);
      char host[33];
      strlcpy(host, from["host"] | "", sizeof host);
      if (itself && !host[0]) hostOf(ip, host);
      bool changed = false;
      groupLockTake();
      k = knownPlace(id, changed);
      if (k >= 0) {
        KnownBar &b = knownBars[k];
        const char *name = from["name"] | "";
        if (strcmp(b.name, name) || strcmp(b.ip, ip) || (host[0] && strcmp(b.host, host))) changed = true;
        strlcpy(b.name, name, sizeof b.name); strlcpy(b.ip, ip, sizeof b.ip);
        if (host[0]) strlcpy(b.host, host, sizeof b.host);
        strlcpy(b.version, from["version"] | "", sizeof b.version);
        b.here = true; b.told = !itself;
        if (changed) knownSave();
      }
      groupLockGive();
    }
  }
}
/* A whole look: on the network, at the last address of each bar that missed, and by asking the ones found. The bars found
   in the last two ways join the list of found ones, and linked bars get the name they go by now. */
static void barsLook() {
  if (!groupFind()) groupFind();
  knownCheck();
  barsAsk();
  groupLockTake();
  bool renamed = false;
  for (int i = 0; i < knownCount; i++) {
    const KnownBar &k = knownBars[i];
    if (!k.here) continue;
    const int at = peerAt(k.id);
    if (at >= 0 && k.name[0] && strcmp(peers[at].name, k.name)) { strlcpy(peers[at].name, k.name, sizeof peers[at].name); renamed = true; }
    bool found = false;
    for (int j = 0; j < foundCount && !found; j++) found = !strcmp(foundBars[j].id, k.id);
    if (found || foundCount >= 12) continue;
    FoundBar &f = foundBars[foundCount];
    memset(&f, 0, sizeof f);
    strlcpy(f.id, k.id, sizeof f.id); strlcpy(f.name, k.name, sizeof f.name); strlcpy(f.ip, k.ip, sizeof f.ip);
    strlcpy(f.version, k.version, sizeof f.version); strlcpy(f.host, k.host, sizeof f.host);
    f.says = true;
    foundCount++;
  }
  if (renamed) groupSave();
  groupLockGive();
}
/* How the bars just found are linked, for the offer on the page of one that is not linked itself. */
static void groupsNear() {
  if (peerCount) { nearCount = 0; return; }
  static NearBar near[12];   // only the group task comes here
  static char ips[12][16];
  groupLockTake();
  const int count = foundCount;
  memset(near, 0, sizeof near);
  for (int i = 0; i < count; i++) { strlcpy(near[i].id, foundBars[i].id, sizeof near[i].id); strlcpy(ips[i], foundBars[i].ip, sizeof ips[i]); }
  groupLockGive();
  for (int i = 0; i < count; i++) {
    String reply;
    JsonDocument them, want;
    want["id"] = true; want["members"][0]["id"] = true;
    const int code = ips[i][0] ? groupHttp(ips[i], "/api/group", nullptr, reply) : -1;
    near[i].locked = code == 401;
    if (code != 200 || deserializeJson(them, reply, DeserializationOption::Filter(want)) || strcmp(them["id"] | "", near[i].id)) continue;
    for (JsonVariantConst m : them["members"].as<JsonArrayConst>()) {
      near[i].links++;
      for (int j = 0; j < count; j++) if (!strcmp(near[j].id, m["id"] | "")) near[i].with |= 1 << j;
    }
  }
  groupLockTake();
  memcpy(nearBars, near, sizeof near);
  nearCount = count;
  groupLockGive();
}
/* Whether a .local name is another bar's: the one its owner gave it, or, where that is not known, the one it answers to. */
static bool nameIs(const KnownBar &b, const char *name) {
  if (b.host[0]) return !strcasecmp(b.host, name);
  for (int i = 0; i < foundCount; i++) if (!strcmp(foundBars[i].id, b.id)) return !strcasecmp(foundBars[i].host, name);
  return false;
}
/* Whether something else answers to a name that no bar known here has: a bar not found yet, or anything else on the network. */
static bool nameAnswered(const char *name) {
  const IPAddress at = MDNS.queryHost(name, 2000);
  if (!(uint32_t)at || at == WiFi.localIP()) return false;
  const String ip = at.toString();
  bool known = false;
  groupLockTake();
  for (int i = 0; i < knownCount; i++) if (knownBars[i].host[0] && ip == knownBars[i].ip) known = true;   // its own name is another: it is only here for now
  groupLockGive();
  if (known) return false;
  char own[33];
  hostOf(ip.c_str(), own);   // a bar no look has found yet may be there only for now too
  return !own[0] || !strcasecmp(own, name);
}
/* Whether a name cannot be offered: a bar's own, here or not; one that an older bar is answering to for now, which it
   keeps until it restarts; or one that something else on the network answers to. */
static bool nameTaken(const char *name) {
  bool taken = false;
  groupLockTake();
  for (int i = 0; i < knownCount && !taken; i++) taken = nameIs(knownBars[i], name);
  for (int i = 0; i < foundCount && !taken; i++) taken = !foundBars[i].says && !strcasecmp(foundBars[i].host, name);
  groupLockGive();
  return taken || nameAnswered(name);
}
/* Two bars given one .local name. The owner is told, with a free name to take. It goes by the names the owners gave, not
   by what the bars answer to: when two meet on one name, the mDNS library moves one of them on to the next (-2, then -3)
   without a word, and that can push a third bar off its own. So a new pandastate could sit on the pandastate-2 of a bar
   it had pushed to -3, and offer that name as free. */
static void clashCheck() {
  char mine[33], with[BAR_NAME_MAX] = "", spare[33] = "";
  strlcpy(mine, hostName, sizeof mine);
  for (int look = 0; look < 2; look++) {
    with[0] = 0;
    groupLockTake();
    for (int i = 0; i < knownCount && !with[0]; i++) if (knownBars[i].here && nameIs(knownBars[i], mine)) strlcpy(with, knownBars[i].name, sizeof with);
    groupLockGive();
    if (!with[0] || look) break;
    barsLook();   // a name is about to be offered: one more look, for a bar the first one missed
  }
  if (with[0]) {
    char base[33];
    strlcpy(base, mine, sizeof base);
    char *dash = strrchr(base, '-');
    if (dash && dash[1] >= '2' && dash[1] <= '9' && !dash[2]) *dash = 0;   // pandastate-2 offers pandastate-3, not pandastate-2-2
    for (int n = 2; n <= 9 && !spare[0]; n++) {
      char cand[33];
      snprintf(cand, sizeof cand, "%.29s-%d", base, n);
      if (strcasecmp(cand, mine) && !nameTaken(cand)) strlcpy(spare, cand, sizeof spare);
    }
    if (strcmp(mine, hostName)) return;   // renamed meanwhile: another look is on its way
    if (strcmp(clashWith, with)) logLine("Name: another bar (%s) is also at %s.local", with, mine);
  }
  strlcpy(clashFree, spare, sizeof clashFree);
  strlcpy(clashWith, with, sizeof clashWith);
}
/* Pushed off its own name by another bar (clashCheck), this one takes it back once nothing answers to it. Without this it
   stayed at the other name until it was restarted. */
static void hostBack() {
  char mine[33];
  strlcpy(mine, hostName, sizeof mine);
  if (hostAgain || mdns_hostname_exists(mine)) return;
  if ((uint32_t)MDNS.queryHost(mine, 2000)) return;
  if (!strcmp(mine, hostName)) hostAgain = true;
}
static String groupListBody(const char *leaving = nullptr, bool empty = false) {
  JsonDocument doc;
  doc["from"] = barId(); doc["listRev"] = listRev;
  JsonArray list = doc["members"].to<JsonArray>();
  if (!empty) groupMembersJson(list, leaving);
  return doc.overflowed() ? String() : jsonText(doc);
}
/* Ask every member what it has: newer settings, a newer list, or one that is behind this bar's. Also what tells a bar
   that it has been taken out while it was off. */
static void groupAsk() {
  struct { char id[14]; char ip[16]; } copy[GROUP_MAX];
  groupLockTake();
  const int count = peerCount;
  for (int i = 0; i < count; i++) { strlcpy(copy[i].id, peers[i].id, sizeof copy[i].id); strlcpy(copy[i].ip, peers[i].ip, sizeof copy[i].ip); }
  groupLockGive();
  for (int i = 0; i < count; i++) {
    String reply;
    const int code = groupHttp(copy[i].ip, "/api/group", nullptr, reply);
    JsonDocument them, want;
    for (const char *k : {"id", "listRev", "rev", "members"}) want[k] = true;   // the settings are most of the answer, and wanted only when newer
    groupLockTake();
    const int was = peerAt(copy[i].id);
    if (was >= 0) {
      if (code == 200) { peers[was].seenAt = millis(); if (!peers[was].tellLook && !peers[was].tellList) { peers[was].fails = 0; peers[was].why[0] = 0; } }
      else if (!peers[was].fails) { peers[was].fails = 1; groupWhy(peers[was], code); peers[was].retryAt = millis() + 30000; }
    }
    groupLockGive();
    if (was < 0 || code != 200 || deserializeJson(them, reply, DeserializationOption::Filter(want))) continue;
    if (strcmp(them["id"] | "", copy[i].id)) continue;   // someone else at that address now
    bool listsMe = false, shares = false;
    const uint32_t rev = them["listRev"] | 0u;
    groupLockTake();
    const int at = peerAt(copy[i].id);
    char name[BAR_NAME_MAX];
    strlcpy(name, at >= 0 ? peers[at].name : copy[i].id, sizeof name);
    for (JsonVariantConst m : them["members"].as<JsonArrayConst>()) {
      const char *id = m["id"] | "";
      if (!strcmp(id, barId())) listsMe = true;
      else if (peerAt(id) >= 0) shares = true;
    }
    if (at >= 0 && !peers[at].tellList) {   // one still owed the list does not know of this bar yet
      if (listsMe && rev > listRev) {
        groupTakeList(them["members"].as<JsonArrayConst>(), rev, copy[i].id, name, copy[i].ip);
        logLine("Group: %s has a newer list, now with %d other bar%s", name, peerCount, peerCount == 1 ? "" : "s");
      } else if (rev < listRev && !them["listRev"].isNull() && (listsMe || shares)) {
        peers[at].tellList = true; peers[at].retryAt = 0;   // it was off when the group changed
      } else if (!listsMe) {
        /* That bar no longer counts this one in its group (this one was taken out while it was off, or that one left): it goes from this bar's list too. */
        for (int j = at; j < peerCount - 1; j++) peers[j] = peers[j + 1];
        peerCount--; groupSave(); logLine("Group: %s no longer has this bar", name);
      }
    }
    const bool mine = peerAt(copy[i].id) >= 0;
    if (mine && listsMe && (them["rev"] | 0u) > groupRev) pulledBody = std::move(reply);
    groupLockGive();
  }
}
/* Before this bar changes the group: take in what it missed, so its own list and looks, sent to everyone, undo nothing. */
static void groupCatchUp() {
  if (!peerCount) return;
  groupAsk();
  for (int i = 0; i < 30; i++) {   // the main loop takes newer settings, within a second
    groupLockTake(); const bool waiting = pulledBody.length() > 0; groupLockGive();
    if (!waiting) break;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  vTaskDelay(pdMS_TO_TICKS(200));
}
static void groupDoAdd() {
  groupCatchUp();
  if (peerCount >= GROUP_MAX) { strlcpy(groupMsg, "A group holds up to 9 bars", sizeof groupMsg); return; }
  String reply;
  const int code = groupHttp(groupJobArg, "/api/group", nullptr, reply);
  JsonDocument them;
  if (code == 404) { snprintf(groupMsg, sizeof groupMsg, "The bar at %s needs Panda State 1.0 first", groupJobArg); return; }
  if (code != 200 || deserializeJson(them, reply)) { snprintf(groupMsg, sizeof groupMsg, "No Panda State bar answered at %s", groupJobArg); return; }
  const char *id = them["id"] | "";
  if (!strcmp(id, barId())) { strlcpy(groupMsg, "That is this bar", sizeof groupMsg); return; }
  if (peerAt(id) >= 0) { snprintf(groupMsg, sizeof groupMsg, "%s is already in the group", them["name"] | id); return; }
  /* A bar already linked with others would leave them believing it is still theirs: it is unlinked there first. */
  for (JsonVariantConst m : them["members"].as<JsonArrayConst>()) if (peerAt(m["id"] | "") < 0) {
    snprintf(groupMsg, sizeof groupMsg, "%s is linked with other bars. Unlink it on its own page, or link this bar with them instead", them["name"] | id);
    return;
  }
  groupLockTake();
  Peer &n = peers[peerCount++];
  memset(&n, 0, sizeof n);
  strlcpy(n.id, id, sizeof n.id); strlcpy(n.name, them["name"] | "", sizeof n.name);
  IPAddress ip;
  strlcpy(n.ip, ip.fromString(groupJobArg) ? groupJobArg : (them["ip"] | groupJobArg), sizeof n.ip);
  n.seenAt = millis();
  for (int i = 0; i < peerCount; i++) { peers[i].tellList = true; peers[i].retryAt = 0; }   // everyone hears of the new member
  listRev = revAfter(max(listRev, (uint32_t)(them["listRev"] | 0u)));
  groupSave();
  groupLockGive();
  /* The new bar takes this bar's settings, whatever the time on its own: the change is dated after both. */
  groupRev = nextRev(them["rev"] | 0u);
  prefs.putUInt("grprev", groupRev);
  sharedDirty = true; sharedDirtyAt = millis() - 2000;
  snprintf(groupMsg, sizeof groupMsg, "Linked with %s. It takes this bar's looks now.", n.name);
  logLine("Group: added %s (%s)", n.name, n.ip);
}
/* This bar into the group another one is in (or a new group with it): that bar is asked to add this one, as from its own
   page, so any version can do it, and then tells all its members. */
static void groupDoJoin() {
  String reply;
  JsonDocument them;
  const int code = groupHttp(groupJobArg, "/api/group", nullptr, reply);
  if (code == 401) { strlcpy(groupMsg, "That bar has a page password: give this bar the same one first", sizeof groupMsg); return; }
  if (code != 200 || deserializeJson(them, reply)) { snprintf(groupMsg, sizeof groupMsg, "No Panda State bar answered at %s", groupJobArg); return; }
  char id[14], name[49];
  strlcpy(id, them["id"] | "", sizeof id); strlcpy(name, them["name"] | id, sizeof name);
  const size_t others = them["members"].as<JsonArrayConst>().size();
  them.clear(); reply = String();
  if (!id[0] || !strcmp(id, barId())) { strlcpy(groupMsg, "That is this bar", sizeof groupMsg); return; }
  if (others >= (size_t)GROUP_MAX) { strlcpy(groupMsg, "A group holds up to 9 bars, and that one is full", sizeof groupMsg); return; }
  const String body = String("{\"add\":\"") + WiFi.localIP().toString() + "\"}";
  const uint32_t from = millis();
  bool asked = false;
  while (millis() - from < 75000) {
    groupLockTake(); const bool in = peerAt(id) >= 0; groupLockGive();
    if (in) {
      if (others) snprintf(groupMsg, sizeof groupMsg, "Linked with %s and %u more. This bar takes their looks now.", name, (unsigned)others);
      else snprintf(groupMsg, sizeof groupMsg, "Linked with %s. This bar takes its looks now.", name);
      return;
    }
    if (!asked) asked = groupHttp(groupJobArg, "/api/group", &body, reply) == 200;   // turned away while it is busy with another: asked again
    vTaskDelay(pdMS_TO_TICKS(asked ? 300 : 2000));
  }
  snprintf(groupMsg, sizeof groupMsg, "%s did not link this bar. Try again", name);
}
static void groupDoRemove(bool leave) {
  groupCatchUp();
  groupLockTake();
  Peer copy[GROUP_MAX];
  const int count = peerCount;
  memcpy(copy, peers, sizeof(Peer) * count);
  groupLockGive();
  String reply;
  if (leave) {
    groupLockTake(); listRev = revAfter(listRev); groupLockGive();
    const String body = groupListBody(barId());   // the group as it will be: everyone but this bar
    for (int i = 0; i < count; i++) groupHttp(copy[i].ip, "/api/group/join", &body, reply);
    groupLockTake(); peerCount = 0; groupSave(); groupLockGive();
    strlcpy(groupMsg, "This bar is no longer linked", sizeof groupMsg);
    logLine("Group: left");
    return;
  }
  groupLockTake();
  const int at = peerAt(groupJobArg);
  if (at < 0) { groupLockGive(); groupMsg[0] = 0; return; }
  Peer gone = peers[at];
  for (int i = at; i < peerCount - 1; i++) peers[i] = peers[i + 1];
  peerCount--;
  for (int i = 0; i < peerCount; i++) { peers[i].tellList = true; peers[i].retryAt = 0; }
  listRev = revAfter(listRev);
  groupSave();
  groupLockGive();
  const String empty = groupListBody(nullptr, true);
  groupHttp(gone.ip, "/api/group/join", &empty, reply);   // if it is off, it will find out when it next asks
  snprintf(groupMsg, sizeof groupMsg, "%s is no longer linked", gone.name);
  logLine("Group: removed %s", gone.name);
}
static void fleetTick();     // updating every bar from one page, with the updater below
static bool fleetRunning();
static void groupTask(void *) {
  uint32_t pulledAt = 0, onlineAt = 0;
  bool lookedOnce = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(300));
    if (WiFi.status() != WL_CONNECTED) { onlineAt = 0; continue; }
    if (!onlineAt) onlineAt = millis() | 1;
    if (!lookedOnce && millis() - onlineAt > 15000) { lookedOnce = true; if (!barScanning) barScanWanted = true; }
    /* A fresh look every ten minutes as well, so a second bar on the same address is noticed without anyone asking. */
    static uint32_t lookedAt = 0;
    if (lookedOnce && millis() - lookedAt > 600000 && !barScanning) barScanWanted = true;
    if (barScanWanted) { lookedAt = millis(); barScanWanted = false; barScanning = true; barsLook(); clashCheck(); groupsNear(); barsLooked = true; barScanning = false; barScanDone = true; }
    static uint32_t backAt = 0;
    if (lookedOnce && millis() - backAt > 30000) { backAt = millis(); hostBack(); }
    switch (groupJob) {
      case GJ_ADD: groupDoAdd(); groupJob = GJ_NONE; break;
      case GJ_JOIN: groupDoJoin(); groupJob = GJ_NONE; break;
      case GJ_REMOVE: groupDoRemove(false); groupJob = GJ_NONE; break;
      case GJ_LEAVE: groupDoRemove(true); groupJob = GJ_NONE; break;
      default: break;
    }
    fleetTick();
    /* What each member is owed, one at a time, with a growing wait for one that does not answer. */
    for (int i = 0; i < GROUP_MAX; i++) {
      groupLockTake();
      if (i >= peerCount || (!peers[i].tellList && !peers[i].tellLook) || (peers[i].retryAt && (int32_t)(millis() - peers[i].retryAt) < 0)) { groupLockGive(); continue; }
      char ip[16], id[14];
      strlcpy(ip, peers[i].ip, sizeof ip); strlcpy(id, peers[i].id, sizeof id);
      const bool list = peers[i].tellList;
      const uint32_t gen = sharedGen;
      if (!list && !sharedBody.length()) { sharedWanted = true; groupLockGive(); continue; }   // the main loop makes it, within a second
      String body = list ? groupListBody() : std::move(sharedBody);   // taken, not copied, and put back below
      groupLockGive();
      if (list && !body.length()) continue;   // short of memory: the next time round
      String reply;
      const int code = groupHttp(ip, list ? "/api/group/join" : "/api/group/sync", &body, reply);
      groupLockTake();
      const int at = peerAt(id);
      if (at >= 0) {
        Peer &p = peers[at];
        if (code == 200) { if (list) p.tellList = false; else if (gen == sharedGen) p.tellLook = false; p.fails = 0; p.why[0] = 0; p.seenAt = millis(); }
        else { if (p.fails < 250) p.fails++; groupWhy(p, code); p.retryAt = millis() + min(30000u * p.fails, 300000u); }
      }
      if (!list && gen == sharedGen && !sharedBody.length()) for (int k = 0; k < peerCount; k++) if (peers[k].tellLook && !peers[k].retryAt) { sharedBody = std::move(body); break; }   // the next one is owed it too
      const bool lost = at >= 0 && peers[at].fails == 3;
      groupLockGive();
      if (lost) barsLook();   // its address may have changed
    }
    /* Every few minutes, and half a minute after joining the network: has any member something newer? */
    if (peerCount && millis() - onlineAt > 30000 && (!pulledAt || millis() - pulledAt > 180000)) {
      groupAsk();
      pulledAt = millis() | 1;
    }
  }
}

/* Try a look for a few seconds without it being taken for the printer's state. */
static void handlePreview() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  int at = findName(ST_NAMES, ST_COUNT, doc["state"].as<const char *>());
  if (at < 0) return sendResult(false, "Unknown state");
  int seconds = doc["seconds"].isNull() ? 8 : doc["seconds"].as<int>();
  ErrKind kind = EK_NONE;
  if (!doc["kind"].isNull()) {
    int k = findName(EK_NAMES, EK_COUNT, doc["kind"].as<const char *>());
    if (k < 0) return sendResult(false, "Unknown kind of error");
    kind = (ErrKind)k;
  }
  previewState = (State)at;
  previewKind = kind;
  previewProgress = doc["progress"].isNull() ? 60 : constrain(doc["progress"].as<float>(), 0.0f, 100.0f);
  previewUntil = seconds <= 0 ? 0 : millis() + (uint32_t)constrain(seconds, 1, 120) * 1000;
  sendResult(true);
}

/**
 * An add-on saying what it wants shown. See the add-ons note above for the
 * three shapes. {"id":"x","remove":true} takes one away at once.
 */
static const char *addonIdError(const char *id) {
  if (!id || !*id || strlen(id) > 15) return "id is 1-15 characters";
  for (const char *c = id; *c; c++) if (!(islower((unsigned char)*c) || isdigit((unsigned char)*c) || *c == '-' || *c == '_')) return "id uses a-z, 0-9, - and _";
  return nullptr;
}

/* Posted add-ons arrive on the web server's task and file add-ons on the online task; both write the same four slots. */
static SemaphoreHandle_t addonLock;

static Addon *addonSlotFor(const char *id) {
  Addon *slot = addonById(id);
  /* A free place, or failing that one whose add-on has stopped posting. The add-on the owner picked is never pushed out by a stranger. */
  for (int i = 0; i < ADDON_SLOTS && !slot; i++) if (!addons[i].used) slot = &addons[i];
  for (int i = 0; i < ADDON_SLOTS && !slot; i++) if (!addonFresh(addons[i]) && strcmp(addons[i].id, addonShow) != 0) slot = &addons[i];
  return slot;
}

/* Checks an add-on post (or a file add-on's content, which has the same shape) and puts it in its slot. Returns why not, or nullptr. */
/* dryRun: every check, and nothing changed, so a file can be judged before it replaces one that works. */
static const char *addonApply(JsonVariantConst doc, bool *picked, bool dryRun = false) {
  const char *id = doc["id"].as<const char *>();
  if (const char *bad = addonIdError(id)) return bad;
  xSemaphoreTake(addonLock, portMAX_DELAY);
  const char *error = nullptr;
  Addon *slot = addonById(id);
  if (doc["remove"].as<bool>()) {
    if (slot && !dryRun) slot->used = false;
  } else if (!dryRun && !(slot = addonSlotFor(id))) {
    error = "Four add-ons are already posting; remove one first";
  } else {
    error = [&]() -> const char * {
  Addon next = {};
  next.used = true;
  strlcpy(next.id, id, sizeof next.id);
  const char *name = doc["name"].as<const char *>();
  strlcpy(next.name, name && *name ? name : id, sizeof next.name);
  const int ttl = doc["ttl"].isNull() ? 120 : doc["ttl"].as<int>();
  if (ttl < 1 || ttl > 3600) return "ttl is 1-3600 seconds";
  next.ttlMs = (uint32_t)ttl * 1000;
  next.at = millis();

  if (!doc["frame"].isNull()) {
    next.kind = ADDON_FRAME;
    JsonArrayConst list = doc["frame"].as<JsonArrayConst>();
    const char *hex = doc["frame"].as<const char *>();
    for (int i = 0; i < LED_COUNT; i++) {
      uint32_t colour = 0;
      /* Either a list of 25 "#RRGGBB", or the same as one run of 150 hex digits. */
      const bool ok = hex ? (strlen(hex) == LED_COUNT * 6 && parseColour(hex + i * 6, colour))
                          : (list.size() == LED_COUNT && parseColour(list[i].as<const char *>(), colour));
      if (!ok) return "frame is 25 colours: a list of #RRGGBB, or 150 hex digits";
      next.pixels[i][0] = (colour >> 16) & 255; next.pixels[i][1] = (colour >> 8) & 255; next.pixels[i][2] = colour & 255;
    }
  } else if (!doc["meters"].isNull()) {
    next.kind = ADDON_METERS;
    JsonArrayConst list = doc["meters"].as<JsonArrayConst>();
    if (list.size() < 1 || list.size() > 4) return "meters is a list of 1-4";
    for (JsonVariantConst one : list) {
      uint32_t colour = 0xFFFFFF;
      if (!one["colour"].isNull() && !parseColour(one["colour"].as<const char *>(), colour)) return "Colour must be #RRGGBB";
      next.meterColour[next.meterCount] = colour;
      next.meterValue[next.meterCount] = constrain(one["value"].as<float>(), 0.0f, 100.0f);
      next.meterCount++;
    }
  } else if (!doc["look"].isNull()) {
    next.kind = ADDON_LOOK;
    JsonVariantConst look = doc["look"];
    next.look = {0xFFFFFF, FX_SOLID, 50};
    if (!look["colour"].isNull() && !parseColour(look["colour"].as<const char *>(), next.look.colour)) return "Colour must be #RRGGBB";
    if (!look["colour2"].isNull() && !parseColour(look["colour2"].as<const char *>(), next.look.colour2)) return "Second colour must be #RRGGBB";
    if (!look["effect"].isNull()) {
      int fx = findName(FX_NAMES, FX_COUNT, look["effect"].as<const char *>());
      if (fx < 0) return "Unknown effect";
      next.look.effect = fx;
    }
    if (!look["speed"].isNull()) next.look.speed = constrain(look["speed"].as<int>(), 1, 100);
    next.fill = look["progress"].isNull() ? 100 : constrain(look["progress"].as<float>(), 0.0f, 100.0f);
  } else {
    return "Send one of look, meters or frame";
  }
  if (!dryRun) *slot = next;
  return nullptr;
    }();
  }
  xSemaphoreGive(addonLock);
  if (picked) *picked = strcmp(addonShow, id) == 0;
  return error;
}

static void handleAddon() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  bool picked = false;
  if (const char *error = addonApply(doc.as<JsonVariantConst>(), &picked)) return sendResult(false, error);
  JsonDocument answer;
  answer["ok"] = true;
  /* So a script can tell whether it is the one on the bar right now, and say so to whoever runs it. */
  answer["picked"] = picked;
  sendJson(200, answer);
}

/* The page and the API description go out gzip-compressed, as web_gz.py made them from page.h and API_DOC (below) before
   the build: about 74 KB in flash where the two took 256 KB. Every browser asks for gzip, the sign-in windows
   phones open on the hotspot included. A client that does not (curl without --compressed, a script) gets it unpacked
   here as it goes out, with the chip's own inflate code in ROM: no extra flash, and about 19 KB of memory for that
   moment, in two pieces (web_gz.py keeps back-references within WEB_GZ_WINDOW, so the buffer need be no bigger). */
static bool clientTakesGzip() {
  String ae = server.header("Accept-Encoding");
  ae.toLowerCase();
  const int at = ae.indexOf("gzip");
  if (at < 0) return false;
  const int end = ae.indexOf(',', at);
  const String part = ae.substring(at, end < 0 ? ae.length() : end);
  const int q = part.indexOf("q=");
  return q < 0 || part.substring(q + 2).toFloat() > 0;   // "gzip;q=0" is a no
}

static void sendGz(const char *type, const uint8_t *gz, size_t gzLen, size_t rawLen) {
  server.sendHeader("Vary", "Accept-Encoding");
  if (clientTakesGzip()) {
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, type, (PGM_P)gz, gzLen);
    return;
  }
  /* web_gz.py writes a 10-byte gzip header and an 8-byte trailer around the deflate data. */
  tinfl_decompressor *inflator = nullptr;
  uint8_t *window = nullptr;
  static_assert((WEB_GZ_WINDOW & (WEB_GZ_WINDOW - 1)) == 0, "the inflate buffer must be a power of two");
  /* Enough left over afterwards for a TLS handshake to the printer or GitHub, which needs far more. */
  if (ESP.getFreeHeap() > sizeof(tinfl_decompressor) + WEB_GZ_WINDOW + 40960) {
    inflator = (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor));
    window = (uint8_t *)malloc(WEB_GZ_WINDOW);
  }
  if (!inflator || !window) {
    free(inflator);
    free(window);
    server.send(503, "text/plain", "Not enough memory to unpack this right now. Open it in a browser, or ask for it compressed (curl --compressed).\n");
    return;
  }
  tinfl_init(inflator);
  server.setContentLength(rawLen);
  server.send(200, type, "");
  const uint8_t *in = gz + 10;
  size_t inLeft = gzLen - 18, at = 0;
  for (;;) {
    size_t inBytes = inLeft, outBytes = WEB_GZ_WINDOW - at;
    const tinfl_status status = tinfl_decompress(inflator, in, &inBytes, window, window + at, &outBytes, 0);
    in += inBytes;
    inLeft -= inBytes;
    if (outBytes) server.sendContent((const char *)window + at, outBytes);
    if (status != TINFL_STATUS_HAS_MORE_OUTPUT || !server.client().connected()) break;
    at = (at + outBytes) & (WEB_GZ_WINDOW - 1);
  }
  free(window);
  free(inflator);
}

/* What the bar can be asked to do, for anyone writing something to talk to it. Not compiled in as it stands: web_gz.py
   reads it from here and the build sends the compressed copy (sendGz). */
static const char API_DOC[] PROGMEM = R"JSON({"about":"Panda State, open firmware for BIQU Panda Status P2, Panda Status, Panda Lux RGB and Panda RGB Controller (board in /api/status). JSON in, JSON out; every POST answers {ok, message?}. No sign-in unless the owner set a page password (pagePassword in /api/status): then send it as HTTP Basic auth, any user name (curl -u x:PASSWORD).",
"endpoints":[
{"call":"GET /api/log","does":"A report for a bug report: version, chip, both slots, what the LEDs show and why, printer (by model), Wi-Fi drops, memory and stacks, settings, and a log of what the owner did and what went wrong, kept across restarts. Holds no Wi-Fi name or password, access code, serial or Home Assistant login"},
{"call":"GET /api/status","does":"Everything: what is showing and why, printer link, microphone, clock, add-ons, settings, the 25 LEDs as hex"},
{"call":"POST /api/state","body":{"state":"idle|printing|paused|finished|cooling|ready|error|off","progress":"0-100"},"does":"A controller saying what the printer is doing. Repeat at least every 45 s; when it stops, the bar's own printer link takes over"},
{"call":"POST /api/addon","body":{"id":"a-z0-9-_ up to 15","name":"shown on the page","ttl":"seconds this post stays valid, default 120","look":{"colour":"#RRGGBB","colour2":"#RRGGBB","effect":"any effect listed under /api/config","speed":"1-100","progress":"0-100"},"meters":[{"value":"0-100","colour":"#RRGGBB"}],"frame":"25 colours as a list of #RRGGBB or 150 hex digits"},"does":"An add-on saying what it wants shown: send ONE of look, meters (1-4) or frame, and keep posting. Shown only if picked under Add-ons. {id, remove:true} withdraws it"},
{"call":"POST /api/config","body":{"brightness":"0-100","mode":"status|music","music":{"sensitivity":"low|medium|high|auto","idle":"true: music between prints, in the mode that follows the printer","style":"meter|pulse|wave|centre|flow|ripple|sparkle|glow","colours":"meter|across|cycle|own","colour":"#RRGGBB (own)","colour2":"#RRGGBB (own)","speed":"1-100"},"musicPart":"auto|whole|bass|mids|highs: which part of the sound this bar follows (not shared with the group)","states":{"<state>":{"colour":"#RRGGBB","colour2":"#RRGGBB or auto","on":"true|false","effect":"one of the effects listed in GET /api/status (effects)","speed":"1-100"}},"error":{"minutes":"0-1440: how long an error is shown before the idle look returns; 0 until it clears"},"cool":{"minutes":"0-120","target":"20-60"},"schedule":{"enabled":true,"from":"HH:MM","to":"HH:MM","level":"0-100","timeUp":"0-100: Idle and Offline past their time limit dim to this; 0 is dark","light":"true: dark while a Bambu printer's chamber light is off"},"time":{"tz":"POSIX rule","zone":"label"},"addon":{"show":"<id> or empty","when":"idle|always"},"order":"GRB|RGB|...","reversed":false,"stripLength":"LEDs on the strip, from 1 (Panda Status, Lux, Creator Status, custom)","ledOverride":"your own number of LEDs, from 1, on any bar but the RGB Controller; 0: the bar's own (strip in GET /api/status, with the most the chip has memory for)","segments":"a list of up to 8 of {leds, show, reversed, effect, colour, colour2, speed, style}: the strip in stretches from its start, the last with all the LEDs left. show is bar (the whole bar), more (the bar, going on from the last such stretch), state (the colour of what is showing), effect (one of effects in GET /api/status, with colour, colour2 as #RRGGBB and speed 1-100), music (style as in music) or off. An empty list: the whole strip is one bar","glow":"true: unlit LEDs keep a faint glow; false: fully off","controllers":"false: the bar turns away POST /api/state and MQTT state/set and follows the printer","followPrinter":"true (the default): a Bambu Lab printer that has not answered for two minutes and announces itself at a new address is followed there","errorKinds":{"plate|filament|printer":{"colour":"#RRGGBB","effect":"one of the effects","on":"true: errors of this kind have this look instead of Error's"}}},"does":"Change any subset of the settings; saved"},
{"call":"POST /api/preview","body":{"state":"<state>","progress":"0-100","seconds":"1-120","kind":"with state error: plate|filament|printer, to try that kind's look"},"does":"Show a state briefly without it counting as the printer's"},
{"call":"POST /api/printer","body":{"ip":"...","serial":"...","code":"..."},"does":"Pair with a Bambu printer; ip and serial may be left out for a printer in printersFound; {forget:true} unpairs"},
{"call":"POST /api/printer","body":{"type":"klipper","host":"IP or name.local","port":"7125","key":"Moonraker API key, optional"},"does":"Follow a Klipper printer through Moonraker instead (polled every 2 s)"},
{"call":"POST /api/ha","body":{"on":"true|false","host":"broker","port":"1883","user":"...","password":"...","prefix":"homeassistant"},"does":"Home Assistant over MQTT with discovery: a light, sensors and (P2) a Mode select appear by themselves. <topic>/state/set takes the same JSON as POST /api/state. Status in /api/status under homeAssistant"},
{"call":"POST /api/wifi","body":{"ssid":"...","password":"..."},"does":"Save Wi-Fi and restart to join it (joined without a restart while a new version is on trial)"},
{"call":"POST /api/address","body":{"fixed":"true|false","ip":"192.168.1.50","gateway":"192.168.1.1","mask":"255.255.255.0","dns":"optional"},"does":"A fixed address, or back to the router's. A new one is tried first: kept once something opens the bar at it within 90 s, otherwise undone. address in /api/status says which is in use"},
{"call":"POST /api/password","body":{"password":"4-64 characters, or empty to remove it"},"does":"A password for the page and this API (HTTP Basic, any user name). Not asked on the bar's own hotspot, which is the way back in. Linked bars need the same one"},
{"call":"GET /api/bars","does":"Other Panda State bars on the network (mDNS _panda-state._tcp). The first call starts looking and answers {scanning:true}; ask again for {bars:[{id,name,ip,version,inGroup}]}, plus, on a bar not linked itself, links (how many bars that one is linked with), with (their ids) and locked (it has a page password). ?again looks afresh"},
{"call":"GET /api/bars/known","does":"The bars this one has found, kept across restarts, and any linked one: {known:[{id,name,ip,here,host,version,told}]}; host is its .local name, told means only another bar has reached it; here is false when the latest look missed it and it did not answer at its last address. ?again looks afresh, with scanning:true until done"},
{"call":"POST /api/bars/known","body":{"forget":"a bar's id"},"does":"Take a bar off that list (a linked one stays until it leaves the group)"},
{"call":"GET /api/count","does":"Whether the owner has chosen to count this bar, where the count goes, and exactly what it sends"},
{"call":"POST /api/count","body":{"on":"true or false"},"does":"The owner's choice for the usage count. false also asks the receiver to delete this bar's record"},
{"call":"POST /api/setup","body":{"step":"1-9","done":"true or false","again":"true"},"does":"Where the first set-up guide has got to, or that it is finished; again starts it over"},
{"call":"POST /api/mirror","body":{"id":"a linked bar's id, or \"\" for its own"},"does":"Show another linked bar's lights, LED for LED, instead of this bar's own (not shared with the group)"},
{"call":"POST /api/group","body":{"add":"another bar's address","join":"an address: this bar into that one's group, taking its looks","remove":"a member's id","leave":"true"},"does":"Bars kept in step: a change to the looks, brightness, mode, schedule, add-on choices or cool-down made on any member reaches the others. Each keeps its own Wi-Fi, printer, board, strip, hotspot, Home Assistant and name. A bar added takes this bar's settings. Progress in /api/status under group"},
{"call":"POST /api/name","body":{"name":"1-32 characters, or empty"},"does":"The owner's own name for the bar, shown on the page, to other bars and to Home Assistant; empty and the bar goes by its .local name. name in /api/status is the one shown"},
{"call":"GET /api/group","does":"This bar's id, name, group members and shared settings with their time (rev); used by the other bars"},
{"call":"GET /api/wifi/scan","does":"Networks in range. The first call starts a scan and answers {scanning:true}; ask again for {networks:[{ssid,rssi,open}]}, plus hidden: the strongest hidden network's rssi when one is heard (it sends no name). ?again starts a fresh one"},
{"call":"POST /api/ap","body":{"always":"true|false","ssid":"1-32","password":"8-63, or empty for the default"},"does":"The bar's own hotspot: by default it comes up after a minute without Wi-Fi; always keeps it on. At 192.168.4.1; while the bar is on a home network that uses 192.168.4.x it moves to 10.42.0.1 (or 172.16.42.1), and ap.ip in /api/status says where it is"},
{"call":"POST /api/addonfile","body":{"url":"https://... an add-on file to fetch at every start","file":"or the add-on file itself, up to 4000 characters","remove":true},"does":"An add-on the bar runs itself: look, meters or frame as above, or frames {fps, list} for an animation, or source {url, path, min, max, colour, every} for a live meter read from a web address, or filament {effect, speed} for the colour of the filament the printer is using. It is shown as soon as it loads. Its state is in /api/status under addonFile"},
{"call":"POST /api/update","body":{"check":true,"install":true,"auto":"true|false","self":"true|false","from":"HH:MM","to":"HH:MM"},"does":"Look for a newer release on GitHub, or install it (checked against the release's SHA256SUMS, into the other slot, on trial). auto: look once a day and say so on the page. self: also install it, between from and to (HH:MM by the bar's clock, 02:00 to 05:00 unless set), when nothing is printing and the stock firmware is not in the other slot (off unless the owner turns it on). Progress is in /api/status under update"},
{"call":"POST /api/update/all","body":{"look":true,"install":true,"bars":["id"],"self":true,"stop":true},"does":"Update other bars on the network from this one. First look: finds them and asks each what it runs. Then install: one bar at a time, each through its own POST /api/update, waiting until it is back and past its trial; the first failure ends it. bars: which (all that can, without it); self: this bar too, last. stop: no more after the one at hand. Progress is in /api/status under fleet"},
{"call":"POST /update","body":"multipart file","does":"Install a firmware .bin into the other slot and restart into it; a file for another board is refused unless the address ends in ?anyboard=1"},
{"call":"POST /api/board","body":{"board":"p2|status|lux|rgb|popstatus|aura|auramini|creator|custom","pin":"custom only: the strip's GPIO: 0-8, 10, 20 or 21 on an ESP32-C3; 1-5, 12-19, 21-23, 25-27, 32 or 33 on an ESP32","power":"custom only: a GPIO to keep switched on for the strip's power (a controller's relay), or -1 for none","strip":"custom only: ws2812 (also WS2813 and SK6812), ws2815, ws2811 or cob; with a white channel sk6812w, ws2814 or ws2814l (white last)","leds":"custom only: how many LEDs, or chips where one lights several"},"does":"Say which board this is, where the bar could not tell or has it wrong; it restarts. The same firmware file runs on all of them. custom is your own board with a strip on it, and the only one an ESP32 (chip in GET /api/status) can be"},
{"call":"POST /api/power","body":{"full":"true"},"does":"Full brightness again, after the bar dimmed its lights because its power dipped and restarted it several times. weakPower.dimmedTo in /api/status is the percent they are held to; it is there only while they are"},
{"call":"POST /api/slot | /api/reboot | /api/factory","does":"Start the other slot's firmware | restart | clear this firmware's settings"}
]})JSON";

static void handleWifi() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *ssid = doc["ssid"].as<const char *>();
  const char *pass = doc["password"].as<const char *>();
  if (!ssid || !*ssid || strlen(ssid) > 32) return sendResult(false, "Network name is 1-32 characters");
  if (pass && strlen(pass) > 63) return sendResult(false, "Password is at most 63 characters");
  if (trySsid.length()) return sendResult(false, "The bar is still trying the last network it was given. Wait half a minute.");
  /* On a working network, and past its trial: try the new one first and keep it only if the bar gets on. */
  if (!onTrial && WiFi.status() == WL_CONNECTED) {
    trySsid = ssid;
    tryPass = pass ? pass : "";
    tryFrom = millis();
    triedSsid = ssid;
    triedState = 1;
    triedReason = 0;
    triedAt = millis();
    logLine("Wi-Fi details given: trying the new network before keeping it");
    const String old = WiFi.SSID();
    sendResult(true, (String("Trying \"") + ssid + "\" now. If the bar gets on within 30 seconds it keeps it, and is then at http://" + hostName
                      + ".local on that network. If it can't, it goes back to \"" + old + "\" and says why here.").c_str());
    delay(300);   // the answer leaves before the radio moves
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.begin(trySsid.c_str(), tryPass.c_str());
    return;
  }
  if (!saveWifi(ssid, pass ? pass : "")) {
    logLine("Wi-Fi details not saved: the settings store is full");
    return sendResult(false, "The bar could not save that: its settings store is full. Removing an add-on file makes room.");
  }
  logLine("Wi-Fi details changed%s", onTrial ? " (on trial: joining without a restart)" : "; restarting to join");
  if (onTrial) {
    /* On trial a restart may be the end of it: a bootloader that rolls back takes a second start of an unproven image as its failure. So the network is joined as the bar stands, and the wait for it starts again from here. */
    wifiSsid = ssid;
    wifiPass = pass ? pass : "";
    /* At least two minutes from now to join it, and never less than was already left: a mistyped password in the first minute of the ten must not cut the rest of them short. */
    const uint32_t spent = millis() - trialFrom;
    if (spent >= trialAllow || trialAllow - spent < TRIAL_GIVE_UP_MS) { trialFrom = millis(); trialAllow = TRIAL_GIVE_UP_MS; }
    apByButton = false;   // the setup network has done what it was raised for: it goes once the bar has been on Wi-Fi for a minute, as it would have after the restart this path leaves out
    sendResult(true, (String("Saved. Joining it now, without a restart, because this version is still on trial. On that network the bar is at http://") + hostName + ".local").c_str());
    delay(300);   // the answer leaves before the radio moves to the new network's channel
    joinSaved();
    lastTryAt = millis();
    return;
  }
  sendResult(true, "Saved. Restarting to join it.");
  delay(500);
  ESP.restart();
}

static bool parseIp(JsonVariantConst v, uint32_t &out) {
  IPAddress a;
  const char *text = v.as<const char *>();
  if (!text || !a.fromString(text)) return false;
  out = (uint32_t)a;
  return true;
}

/* The fixed address: {"fixed":true,"ip":"192.168.1.50","gateway":"192.168.1.1","mask":"255.255.255.0","dns":"..."} to try
   one, {"fixed":false} to go back to the router's. */
static void handleAddress() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (!doc["fixed"].as<bool>()) {
    if (!fixedIp && !tryIp) return sendResult(true, "The router already gives the bar its address");
    if (onTrial) return sendResult(false, "This version is still on trial. Try again in a couple of minutes.");
    tryIp = 0; fixedIp = fixedGw = fixedMask = fixedDns = 0;
    prefs.remove("sip"); prefs.remove("sgw"); prefs.remove("smask"); prefs.remove("sdns");
    sendResult(true, "Restarting to take an address from the router. It may be a new one: the page finds the bar again at its .local name.");
    restartForRouterAddress("Fixed address off");
    return;
  }
  if (onTrial) return sendResult(false, "This version is still on trial. Try again in a couple of minutes.");
  if (WiFi.status() != WL_CONNECTED || (apUp && server.client().localIP() == WiFi.softAPIP())) return sendResult(false, "Set this from your own network, with the bar on Wi-Fi, so the page can check the new address");
  if (tryIp) return sendResult(false, "The bar is still trying the last address it was given");
  uint32_t ip, gw, mask, dns = 0;
  if (!parseIp(doc["ip"], ip) || !parseIp(doc["gateway"], gw) || !parseIp(doc["mask"], mask)) return sendResult(false, "Address, router and mask are each four numbers, like 192.168.1.50");
  if (!doc["dns"].isNull() && strlen(doc["dns"] | "") && !parseIp(doc["dns"], dns)) return sendResult(false, "The name server is four numbers, like 192.168.1.1");
  const uint32_t m = ntohl(mask), a = ntohl(ip), g = ntohl(gw);
  if (!m || (~m & (~m + 1))) return sendResult(false, "That mask is not one a network uses (255.255.255.0 is the usual one)");
  if ((a & m) != (g & m)) return sendResult(false, "The address and the router are not on the same network: with that mask they must start the same");
  if (a == g) return sendResult(false, "That is the router's own address");
  if ((a & ~m) == 0 || (a & ~m) == ~m) return sendResult(false, "That address is the network's own or its broadcast: pick another");
  tryIp = ip; tryGw = gw; tryMask = mask; tryDns = dns; fixedTryAt = millis(); lanSeenAt = 0; fixedTryResult = 0;
  logLine("Fixed address given: trying it before keeping it");
  sendResult(true, (String("Moving to ") + IPAddress(ip).toString() + " now. Keep this page open: it opens the bar there, and the bar keeps the address once it has. If nothing opens it there within "
                    + (FIXED_TRY_MS / 1000) + " seconds, it goes back to an address from the router.").c_str());
  delay(300);   // the answer leaves before the address changes
  applyAddress(tryIp, tryGw, tryMask, tryDns);
}

/* The bar's own network: {"always":bool, "ssid":"...", "password":"8-63 characters"}, any subset. */
static void handleAp() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (!doc["ssid"].isNull()) {
    const String ssid = doc["ssid"] | "";
    if (!ssid.length() || ssid.length() > 32) return sendResult(false, "The hotspot's name is 1-32 characters");
    /* The page sends the name with every save. The board's own is not stored, so it stays the board's own: stored while
       the board was unknown, it would have stayed "PandaState-Setup" on a P2 after the board was set. */
    if (ssid == BOARDS[myBoard].apSsid) prefs.remove("apssid"); else prefs.putString("apssid", ssid);
  }
  if (!doc["password"].isNull()) {
    const String pass = doc["password"] | "";
    /* WPA2 needs 8; an open hotspot would let anyone nearby change the bar's Wi-Fi. Empty goes back to the default. */
    if (pass.length() && (pass.length() < 8 || pass.length() > 63)) return sendResult(false, "The hotspot's password is 8-63 characters (or empty for the default)");
    if (pass.length()) prefs.putString("appass", pass); else prefs.remove("appass");
  }
  if (!doc["always"].isNull()) prefs.putBool("apalways", doc["always"].as<bool>());
  loadAp();
  /* Applied now. "Always" starts it; back to fallback with Wi-Fi working takes it down; otherwise one that is up restarts with the new name and password. */
  const char *said = "Saved";
  if (apAlways) { startAp(); said = "Saved. The hotspot is on."; }
  else if (apUp && !apByButton && WiFi.status() == WL_CONNECTED) { stopAp(); said = "Saved. The hotspot is off while Wi-Fi works."; }
  else if (apUp) { startAp(); said = "Saved. The hotspot restarted with these settings."; }
  sendResult(true, said);
}

/* Networks in range, for the Wi-Fi card and the set-up. The first call starts a scan; the page asks again until it has
   finished. A hidden network is heard too, but it sends no name and none can be learned from it: the answer gives only
   the strongest one's signal ("hidden"), and the page asks for the name. */
/* Starts a scan. Off Wi-Fi the radio keeps trying the saved network: the framework starts again the moment an attempt
   fails, and a scan cannot start while one is under way, so on the setup hotspot the page only ever got "did not
   finish". The retries are held back for the scan and start again as soon as it is done (watchTrial). Not while a new
   network is being tried: that has its own 30 seconds. With the hotspot up each channel is listened to for less time,
   so the radio is away from the hotspot's channel for about a second rather than four. */
static void scanStart() {
  if (WiFi.status() != WL_CONNECTED && !trySsid.length()) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    delay(100);   // the attempt under way is called off before the scan asks for the radio
    scanHoldAt = millis() | 1;
  }
  WiFi.scanDelete();
  WiFi.scanNetworks(true, true, false, apUp ? 90 : 300);
}

/* A finished scan becomes the kept answer. A hidden network is heard too, but it sends no name and none can be learned
   from it: the answer gives only the strongest one's signal ("hidden"), and the page asks for the name. */
static void scanCollect() {
  const int16_t found = WiFi.scanComplete();
  if (found < 0) return;
  JsonDocument doc;
  JsonArray list = doc["networks"].to<JsonArray>();
  sameNames = 0;
  for (int i = 0; i < found; i++) {
    const String ssid = WiFi.SSID(i);
    if (ssid.length() && ssid == wifiSsid && !sameNames++) sameBest = WiFi.RSSI(i);
    if (!ssid.length()) { if (doc["hidden"].isNull()) doc["hidden"] = WiFi.RSSI(i); continue; }   // strongest first
    bool seen = false;
    for (JsonVariantConst one : list) if (ssid == one["ssid"].as<const char *>()) { seen = true; break; }
    if (seen) continue;   // the same network from several access points: the strongest comes first
    JsonObject one = list.add<JsonObject>();
    one["ssid"] = ssid;
    one["rssi"] = WiFi.RSSI(i);
    one["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  scanCache = "";
  serializeJson(doc, scanCache);
  scanCacheAt = millis() | 1;
}

/* Networks in range, for the Wi-Fi card and the set-up. The page asks until it has an answer; ?again asks for a new
   scan. Someone on the hotspot gets the kept list (with its age, and "held") rather than a new scan, which would drop
   them from it; anyone else gets a new one, or the kept one if it is under a minute old. */
static void handleWifiScan() {
  scanCollect();
  JsonDocument doc;
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) { doc["scanning"] = true; return sendJson(200, doc); }
  const bool viaHotspot = apUp && server.client().localIP() == WiFi.softAPIP();
  const uint32_t age = millis() - scanCacheAt;
  if (scanCacheAt && (viaHotspot || (!server.hasArg("again") && age < 60000))) {
    if (deserializeJson(doc, scanCache)) doc.clear();
    doc["age"] = age / 1000;
    if (viaHotspot) doc["held"] = true;
    return sendJson(200, doc);
  }
  scanStart();
  doc["scanning"] = true;
  sendJson(200, doc);
}

/* Pair with a printer, or {"forget":true} to unpair. The link's task picks the change up by itself. */
static void handlePrinter() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  String ip, serial, code;
  const bool klipper = !doc["forget"].as<bool>() && strcmp(doc["type"] | "bambu", "klipper") == 0;
  logLine("Printer pairing changed: %s", doc["forget"].as<bool>() ? "unpaired" : klipper ? "Klipper" : "Bambu Lab");
  uint16_t port = 7125;
  if (klipper) {
    ip = doc["host"] | "";
    code = doc["key"] | "";
    ip.trim(); code.trim();
    if (!doc["port"].isNull()) {
      const int p = doc["port"].as<int>();
      if (p < 1 || p > 65535) return sendResult(false, "The port is 1-65535");
      port = p;
    }
    if (!ip.length() || ip.length() > 63 || ip.indexOf(' ') >= 0 || ip.indexOf('/') >= 0 || ip.indexOf(':') >= 0)
      return sendResult(false, "Give Klipper's address, e.g. 192.168.1.60 or mainsail.local, without http:// or a port");
    if (code.length() > 64) return sendResult(false, "That API key is too long");
  } else if (!doc["forget"].as<bool>()) {
    ip = doc["ip"].as<const char *>() ? doc["ip"].as<const char *>() : "";
    serial = doc["serial"].as<const char *>() ? doc["serial"].as<const char *>() : "";
    code = doc["code"].as<const char *>() ? doc["code"].as<const char *>() : "";
    ip.trim(); serial.trim(); code.trim();
    /* What the box leaves out is taken from the printer's own announcement: the serial of the printer at that address,
       the address of the printer with that serial, or both when there is only one printer to be heard. */
    if (!ip.length() && !serial.length()) {
      const FoundPrinter *only = nullptr;
      int heard = 0;
      for (const auto &f : foundPr) if (foundFresh(f)) { heard++; only = &f; }
      if (heard == 1) { ip = IPAddress(only->ip).toString(); serial = only->serial; }
      else if (heard > 1) return sendResult(false, "The bar hears more than one printer: pick one above");
    } else if (!ip.length()) {
      if (const FoundPrinter *f = foundSerial(serial)) ip = IPAddress(f->ip).toString();
    }
    IPAddress parsed;
    if (!ip.length()) return sendResult(false, "The bar has not heard from the printer: give its address, from Settings on the printer");
    if (!parsed.fromString(ip)) return sendResult(false, "The printer's address should look like 192.168.1.50");
    if (!serial.length()) {
      if (const FoundPrinter *f = foundAt((uint32_t)parsed)) serial = f->serial;
      else return sendResult(false, "The bar has not heard from a printer at that address: give its serial number too, from Settings on the printer");
    }
    if (serial.length() < 8 || serial.length() > 20) return sendResult(false, "The serial number is 8-20 characters");
    if (code.length() < 4 || code.length() > 16) return sendResult(false, "The access code is 4-16 characters");
  }
  prefs.putString("pip", ip);
  prefs.remove("pmodel");
  prefs.putString("psn", serial);
  prefs.putString("pcode", code);
  prefs.putUChar("ptype", klipper ? PR_KLIPPER : PR_BAMBU);
  prefs.putUShort("pport", port);
  /* Remembered, so an unpaired bar does not quietly pair itself again from the stock firmware's old record. */
  prefs.putBool("pset", true);
  xSemaphoreTake(prLock, portMAX_DELAY);
  prIp = ip; prSerial = serial; prCode = code; prProduct[0] = 0;
  prKind = klipper ? PR_KLIPPER : PR_BAMBU; prPort = port;
  xSemaphoreGive(prLock);
  prGcode[0] = 0; prPercent = -1; prBed = NAN; prLastMsgAt = 0; prConnected = false; prCancelled = prSaidOther = false; prFault = 0; klFault = false; prLight = -1;
  lastGcode[0] = 0; finishedAt = 0; finishSeenAt = 0; finishedHot = NAN;   // the last printer's print is not this one's
  prRestart = true;
  sendResult(true, !ip.length() ? "Unpaired." : klipper ? "Saved. Asking Klipper." : "Saved. Connecting to the printer.");
}

/* The firmware in the other slot, as a file: after the first install that is
   the board's own stock firmware, and a copy of it is the way back if an
   update later writes over that slot. Only the image is sent (its length read
   from its own header), never the settings store, so no Wi-Fi password or
   printer code is in it. Put it back with Install file. */
static void handleOtherSlotDownload() {
  const esp_partition_t *part;
  esp_app_desc_t desc;
  if (!otherSlot(part, desc)) return sendResult(false, "There is no firmware in the other slot");
  const esp_partition_pos_t pos = {part->address, part->size};
  esp_image_metadata_t meta = {};
  if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK || !meta.image_len || meta.image_len > part->size)
    return sendResult(false, "The firmware in the other slot does not check out, so it was not copied");
  String name = String(desc.project_name) + "-" + desc.version + "-backup.bin";
  for (size_t i = 0; i < name.length(); i++) if (!isalnum((unsigned char)name[i]) && name[i] != '.' && name[i] != '-' && name[i] != '_') name.setCharAt(i, '_');
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[4096]);
  if (!buf) return sendResult(false, "Not enough memory right now; try again in a moment");
  server.setContentLength(meta.image_len);
  server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
  server.send(200, "application/octet-stream", "");
  for (uint32_t at = 0; at < meta.image_len;) {
    const uint32_t n = min<uint32_t>(4096, meta.image_len - at);
    if (esp_partition_read(part, at, buf.get(), n) != ESP_OK) break;
    server.sendContent((const char *)buf.get(), n);
    at += n;
  }
}

static void handleSlot() {
  const esp_partition_t *part;
  esp_app_desc_t desc;
  if (!otherSlot(part, desc)) return sendResult(false, "There is no firmware in the other slot");
  {
    char board[16], build[48];
    otherSlotTag(part, board, sizeof board, build, sizeof build);
    if (!imageFits(board)) return sendResult(false, "The other slot holds Panda State for another board, so the bar stays on this one");
  }
  /* Checked in full before promising anything: a slot left half-written by a failed update still has a readable header. */
  if (esp_ota_set_boot_partition(part) != ESP_OK) { logLine("Switch slot refused: the other slot's firmware does not check out"); return sendResult(false, "The firmware in the other slot does not check out, so the bar stays on this one"); }
  logLine("Switching to the other slot (%s %s)", desc.project_name, desc.version);
  sendResult(true, "Restarting into the other slot");
  delay(500);
  /* Not bootOtherSlot(): that sets the boot slot again, and a second write lands on the boot record's other entry, the one for the slot being left. With both entries on the new slot a failed trial there "went back" to itself first, and the slot left behind had lost its good mark (0.7.12). */
  outDark();
  delay(200);
  ESP.restart();
}

/* Forget everything this firmware has saved (looks, mode, pairing, Wi-Fi) and start again. Stock's own settings are a separate namespace and are not touched, so the bar comes back on the Wi-Fi and pairing stock had. */
static void handleFactory() {
  logLine("Settings reset by the owner");
  /* The note that this build has proved itself is not a setting. Without it the restart is a trial again, and a bar reset because its Wi-Fi changed would wait two minutes with no setup network and then hand itself to the other slot. */
  const String proven = prefs.getString("okbuild", "");
  /* Nor is which board this is: it is a fact about the bar, and what told it (the firmware it replaced) may be gone by now. */
  const uint8_t is = prefs.getUChar("bd", 0), isx = prefs.getUChar("bdx", 0), own = prefs.getUChar("bdown", OWN_UNSET), kind = prefs.getUChar("bdstrip", LS_COUNT), power = prefs.getUChar("bdpower", NO_PIN);
  prefs.clear();
  if (proven.length()) prefs.putString("okbuild", proven);
  if (is) prefs.putUChar("bd", is);
  if (isx) prefs.putUChar("bdx", isx);
  if (own != OWN_UNSET) prefs.putUChar("bdown", own);
  if (kind < LS_COUNT) prefs.putUChar("bdstrip", kind);
  if (power != NO_PIN) prefs.putUChar("bdpower", power);
  /* Dark first: the owner's own number of LEDs goes with the settings, and any past the bar's own would stay lit as they were. */
  outDark();
  sendResult(true, "Settings cleared. Restarting.");
  delay(500);
  ESP.restart();
}

/* {"board":"p2|status|lux|rgb|popstatus|aura|auramini|creator"}, or {"board":"custom","pin":2,"strip":"ws2812","leds":60}: the owner says which board this is. For a bar with nothing on it that says, and
   for putting a wrong answer right: the lights of a bar set as the wrong board stay dark or misbehave, and this is
   the way out, where before it took installing another file. It restarts, so the pins are set up from cold. */
static void handleBoard() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const int to = boardFind(doc["board"] | "");
  if (to == BD_NONE) return sendResult(false, "The board is p2, status, lux, rgb, popstatus, aura, auramini, creator or custom");
  if (!boardHere(to)) return sendResult(false, "This is an " CHIP_NAME ", so the only board it can be is custom");
  /* An own board says how it is wired: the pin always, the kind of strip and the number of LEDs if given. 1.6 asked only whether
     the strip has a white channel, and that is still taken. */
  int pin = ownPin, leds = 0, kind = ownKind, power = isOwn() && ownPower != NO_PIN ? ownPower : -1;
  const bool named = !doc["strip"].isNull();
  if (named) {
    if ((kind = stripFind(doc["strip"] | "")) < 0) return sendResult(false, "The strip is ws2812, ws2815, ws2811, cob, sk6812w, ws2814 or ws2814l");
  } else if (doc["rgbw"].is<bool>() && doc["rgbw"].as<bool>() != ownWhite()) kind = doc["rgbw"].as<bool>() ? LS_SK6812W : LS_WS2812;
  if (to == BD_OWN) {
    if (!intIn(doc["pin"], 0, 39, pin) || !ownPinOk(pin)) return sendResult(false, (String("The strip's pin is ") + OWN_PINS + ": the others are the chip's own").c_str());
    if (!doc["power"].isNull() && (!intIn(doc["power"], -1, 39, power) || (power >= 0 && !ownPinOk(power)))) return sendResult(false, (String("The power pin is ") + OWN_PINS + ", or -1 for none").c_str());
    if (power == pin) return sendResult(false, "The power pin and the strip's pin cannot be the same one");
    const int most = STRIP_BYTES / (STRIPS[kind].white != WHITE_NONE ? 4 : 3) - STRIP_SPARE;
    if (!doc["leds"].isNull() && !intIn(doc["leds"], 1, most, leds)) return sendResult(false, (String("The strip is 1 to ") + most + " LEDs: the chip has no memory for more").c_str());
  }
  if (to == myBoard && boardSaved && (to != BD_OWN || (pin == ownPin && kind == ownKind && power == (ownPower == NO_PIN ? -1 : (int)ownPower) && (!leds || leds == litLeds())))) return sendResult(true, "That is what it is set as already");
  /* The one choice that can hurt: an RGB Controller's dimming pins include four of the P2's microphone lines, one of them the chip's own output. The microphone chip answering is enough to say this is not an RGB Controller, which has none. Asked now if it was not asked at start-up (the bar is set as another board, which does not start the microphone). */
  if (to == BD_RGB) {
    bool codec = codecFound;
    if (!codec) {
      Wire.begin(PIN_SDA, PIN_SCL, 100000);
      Wire.beginTransmission(0x18);
      codec = Wire.endTransmission() == 0;
    }
    if (codec) {
      logLine("Board change to Panda RGB Controller refused: the microphone chip answers");
      return sendResult(false, "This bar has a microphone chip, which a Panda RGB Controller does not have, so it is not one. Its pins would drive that chip's lines.");
    }
  }
  outDark();   // dark on the pins it has been using, before they stop being the lights
  /* The two settings whose starting value depends on the board follow it, unless the owner has moved them. From a
     known board that is told by the value: one still at that board's starting value was never chosen. From an unknown
     one there is no such value to compare with, and what the store holds is what this bar ran with on the firmware it
     had before, which was built for it: that is kept, and only a setting the store never held takes the new start.
     An own board's length and colour order were its own strip's, so they stay behind when the bar is set as another. */
  const bool known = myBoard != BD_NONE;
  const bool orderAsBuilt = isOwn() ? to != BD_OWN : known ? !strcmp(order, isRgb() ? "RGB" : "GRB") : !orderGiven;
  const bool lengthAsBuilt = isOwn() ? to != BD_OWN : known ? stripLength == (isLux() ? 16 : 25) : !stripLengthGiven;
  const uint8_t wasBoard = myBoard;
  const uint16_t wasLength = stripLength, wasOverride = ledOverride;
  const uint8_t wasCount = segCount;
  char wasOrder[sizeof order];
  strcpy(wasOrder, order);
  myBoard = to;   // nothing draws between here and the restart: this is the loop's own task
  if (orderAsBuilt) strcpy(order, isRgb() ? "RGB" : "GRB");
  if (lengthAsBuilt) stripLength = isLux() ? 16 : 25;
  if (leds) { stripLength = leds; ledOverride = 0; }
  if (to != wasBoard) segCount = 0;   // the stretches were of the other board's strip
  /* Four bytes a LED hold fewer than three do: a number kept from before is brought within what the new strip may have. */
  const uint16_t room = STRIP_BYTES / (to == BD_LUX || (to == BD_OWN && STRIPS[kind].white != WHITE_NONE) ? 4 : 3) - STRIP_SPARE;
  stripLength = min(stripLength, room);
  ledOverride = min(ledOverride, room);
  /* A kind of strip just chosen starts with its own colour order; the same one again leaves an order the owner has put right. */
  const bool reorder = to == BD_OWN && named && (wasBoard != BD_OWN || kind != ownKind);
  if (reorder) strcpy(order, STRIPS[kind].order);
  saveConfig();
  /* The settings first, as they need the most room, then the board: anything the store has no room for leaves the bar as it was. */
  const bool mustSave = leds || reorder || strcmp(order, wasOrder) || stripLength != wasLength || ledOverride != wasOverride || segCount != wasCount;
  if ((mustSave && !cfgSaveOk) || (to == BD_OWN && !ownSave(pin, kind, power < 0 ? NO_PIN : power)) || !boardSave(to, HOW_OWNER)) {
    myBoard = wasBoard; stripLength = wasLength; ledOverride = wasOverride; segCount = wasCount; strcpy(order, wasOrder);
    if (isOwn()) ownSave(ownPin, ownKind, ownPower);
    saveConfig();
    return sendResult(false, "That could not be saved: the settings store is full");
  }
  logLine("Board set by the owner: %s (it was: %s)", BOARDS[to].name, BOARDS[wasBoard].name);
  /* A build still on trial would be dropped at this restart by a start-up program that goes back from one, and the bar would
     be on its old firmware again. The owner has just opened the page and used it, which is what the trial is there to find out. */
  if (onTrial && runningIsBootSlot() && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) logLine("Trial passed: the owner set the board");
  sendResult(true, "Saved. Restarting.");
  delay(500);
  ESP.restart();
}

/* ------------------------------------------------- page password -- */

/* A password for the page and the API (1.2), off unless the owner sets one. The browser asks for it (any user name).
   Not asked on the bar's own hotspot: joining that needs the bar in reach (or its button), so it is the way back in
   for an owner who forgot it, along with a factory reset. Linked bars prove themselves to each other with the
   password's hash in X-Bar-Key, so bars with the same password stay linked. The store keeps only the hash. */
static uint8_t pwFails = 0;
static uint32_t pwFailFrom = 0;

static void pwHashOf(const char *password, char out[65]) {
  uint8_t sum[32];
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts_ret(&sha, 0);
  mbedtls_sha256_update_ret(&sha, (const uint8_t *)"panda-state:", 12);
  mbedtls_sha256_update_ret(&sha, (const uint8_t *)password, strlen(password));
  mbedtls_sha256_finish_ret(&sha, sum);
  mbedtls_sha256_free(&sha);
  for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", sum[i]);
}

static bool sameHash(const char *a, const char *b) {
  if (strlen(a) != 64 || strlen(b) != 64) return false;
  uint8_t diff = 0;
  for (int i = 0; i < 64; i++) diff |= a[i] ^ b[i];
  return !diff;
}

/* Whether this request may go on: no password, the hotspot, a linked bar's key, or the right password. */
static bool pageAllowed() {
  if (!pagePwHash[0]) return true;
  if (apUp && server.client().localIP() == WiFi.softAPIP()) return true;
  const String key = server.header("X-Bar-Key");
  if (key.length() && sameHash(key.c_str(), pagePwHash)) return true;
  const String auth = server.header("Authorization");
  if (!auth.startsWith("Basic ")) return false;
  uint8_t plain[160];
  size_t n = 0;
  const String b64 = auth.substring(6);
  if (mbedtls_base64_decode(plain, sizeof plain - 1, &n, (const uint8_t *)b64.c_str(), b64.length()) != 0) return false;
  plain[n] = 0;
  const char *colon = strchr((const char *)plain, ':');
  char given[65];
  pwHashOf(colon ? colon + 1 : (const char *)plain, given);
  return sameHash(given, pagePwHash);
}

static void pageRefuse() {
  const bool tried = server.header("Authorization").length() > 0;
  if (tried) {
    if (millis() - pwFailFrom > 60000) { pwFailFrom = millis(); pwFails = 0; }
    if (pwFails < 255) pwFails++;
  }
  if (pwFails > 5 && millis() - pwFailFrom < 60000) { server.send(429, "application/json", "{\"ok\":false,\"message\":\"Too many wrong passwords: wait a minute\"}"); return; }
  server.sendHeader("WWW-Authenticate", "Basic realm=\"Panda State\", charset=\"UTF-8\"");
  server.send(401, "application/json", "{\"ok\":false,\"message\":\"This bar's page has a password\"}");
}

/* The last page request, for the memory lines in the log: by the time the log is written the web server has finished
   with it, and its own record of the address is empty. Only the path is kept (no query, nothing sent with it). */
static char lastRequest[40] = "";
static void noteRequest(const String &uri) { strlcpy(lastRequest, uri.c_str(), sizeof lastRequest); }

/* First in line for every request (asked about each one, so it notes it); while a password is set, checks it, then hands the request to the route it is for. */
class PasswordGate : public RequestHandler {
  bool uploadAllowed = false;
  RequestHandler *routeFor(HTTPMethod method, const String &uri) {
    for (RequestHandler *h = next(); h; h = h->next()) if (h->canHandle(method, uri)) return h;
    return nullptr;
  }
public:
  bool canHandle(HTTPMethod, String uri) override { noteRequest(uri); return pagePwHash[0] != 0; }
  bool canUpload(String) override { return pagePwHash[0] != 0; }
  bool handle(WebServer &s, HTTPMethod method, String uri) override {
    if (!pageAllowed()) { pageRefuse(); return true; }
    RequestHandler *h = routeFor(method, uri);
    return h ? h->handle(s, method, uri) : false;
  }
  void upload(WebServer &s, String uri, HTTPUpload &up) override {
    if (up.status == UPLOAD_FILE_START) uploadAllowed = pageAllowed();
    if (!uploadAllowed) return;
    for (RequestHandler *h = next(); h; h = h->next()) if (h->canUpload(uri)) { h->upload(s, uri, up); return; }
  }
};
static PasswordGate passwordGate;

/* {"password":"..."} sets it, 4-64 characters; {"password":""} takes it away. */
static void handlePassword() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *pw = doc["password"] | "";
  if (!*pw) {
    pagePwHash[0] = 0;
    prefs.remove("pagepw");
    logLine("Page password removed");
    return sendResult(true, "The page has no password now");
  }
  if (strlen(pw) < 4 || strlen(pw) > 64) return sendResult(false, "The password is 4-64 characters");
  char hash[65];
  pwHashOf(pw, hash);
  if (prefs.putString("pagepw", hash) != 64) return sendResult(false, "The bar could not save it: its settings store is full");
  strlcpy(pagePwHash, hash, sizeof pagePwHash);
  logLine("Page password set");
  sendResult(true, "Saved. Your browser now asks for it: any user name, and this password.");
}

/* POST /api/power {full:true}: the owner has seen to the supply. The count starts again, so a supply that is still weak dims the lights again. */
static void handlePower() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (!doc["full"].as<bool>()) return sendResult(false, "full is true, for full brightness again");
  dimStep = dipCount = 0;
  prefs.remove("dimstep"); prefs.remove("dips");
  logLine("Power: full brightness again, asked for from the page");
  if (prefs.isKey("dimstep")) return sendResult(false, "Full brightness, but the bar could not save it: it dims again at a restart");
  sendResult(true, "Full brightness again");
}

static void handleReboot() {
  logLine("Restart asked for from the page");
  sendResult(true, "Restarting");
  delay(500);
  ESP.restart();
}

static bool uploadOk = false;   // this upload began an update and nothing has gone wrong with it
static bool uploadOnTrial = false;   // it was turned away because the running build has not proved itself yet
static bool uploadFirst = false;     // the next piece is the start of the file
static bool uploadNoApp = false;     // the file was turned away for not being firmware the bar can start
static char uploadBoard[16] = "";    // the board the file was made for, when it was turned away for being another one's
static int uploadChip = -1;          // the chip the file was made for, when it was turned away for being another one's
static bool uploadAnyBoard = false;  // the owner confirmed on the page: install it even though it is for another board (a bar flashed with the wrong board's image cannot get out of it any other way)
static void handleUpdateDone() {
  const bool ok = uploadOk;
  uploadOk = false;
  if (!ok && uploadOnTrial) { uploadOnTrial = false; logLine("Firmware upload refused: this version is on trial"); return sendResult(false, TRIAL_NO_UPDATE); }
  if (!ok && uploadNoApp) {
    uploadNoApp = false;
    logLine("Firmware upload refused: not firmware that can be installed here");
    return sendResult(false, "That file is not firmware this bar can start. Use " FILE_IS);
  }
  if (!ok && uploadChip >= 0) {
    const String why = String("That file is for ") + (strncmp(chipNamed(uploadChip), "ESP", 3) ? "" : "an ") + chipNamed(uploadChip) + ", and this is an " CHIP_NAME ". Nothing was written. Use " FILE_IS;
    logLine("Firmware upload refused: made for chip %d", uploadChip);
    uploadChip = -1;
    return sendResult(false, why.c_str());
  }
  if (!ok && uploadBoard[0]) {
    const String why = String("That file is Panda State for another board (") + uploadBoard + (myBoard == BD_NONE ? String("), and which board this is has not been set yet.") : String("); this is a ") + boardName() + ".") + " Nothing was written.";
    logLine("Firmware upload refused: made for the %s board", uploadBoard);
    uploadBoard[0] = 0;
    return sendResult(false, why.c_str());
  }
  if (!ok) { logLine("Firmware upload failed: %s", Update.hasError() ? Update.errorString() : "no file, or another update running"); return sendResult(false, Update.hasError() ? Update.errorString() : "No firmware file arrived, or another update is already running"); }
  logLine("Firmware uploaded: restarting into it");
  sendResult(true, "Installed. Restarting into it.");
  delay(800);
  ESP.restart();
}

static void handleUpdateChunk() {
  if (!server.uploading()) return;   // a POST without a form around the file comes here with no upload behind it
  HTTPUpload &upload = server.upload();
  /* The whole upload arrives inside this one handler, so the loop that draws the LEDs does not run meanwhile: the progress is drawn from here. The request's size includes the form around the file, close enough for a progress bar. */
  static uint32_t drawnAt = 0, heardAt = 0;
  const size_t whole = server.clientContentLength();
  loopAlive();
  /* What the loop otherwise reads, the printers' announcements and the linked bars' messages: left lying, each holds one of
     the Wi-Fi driver's packets for the length of the upload. With the twelve that 1.7.26 allowed, both queues full took them
     all, and the bar heard nothing more, the rest of the upload included. */
  if (millis() - heardAt > 50) { heardAt = millis(); listenForPrinters(); mirrorLoop(); }
  if (upload.status == UPLOAD_FILE_START) {
    uploadFd = server.client().fd();   // for the watch on the loop, which ends one that stalls
    /* Refused, without an error of its own, while an update from GitHub is being written: there is one updater and it is busy. */
    /* Not while this build is on trial either: the other slot holds the last firmware known to work, and it is where a failed trial goes back to. */
    uploadOnTrial = onTrial;
    uploadFirst = true;
    uploadNoApp = false;
    uploadBoard[0] = 0;
    uploadChip = -1;
    uploadAnyBoard = server.hasArg("anyboard");
    uploadOk = !onTrial && Update.begin(UPDATE_SIZE_UNKNOWN);
    barProgress = uploadOk ? 0 : -1;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    /* The first piece (1,436 bytes) holds the board tag, if the file has one. It is read before anything is written, so a file for another board leaves the other slot as it was: the updater only writes once it has 4 KB. */
    if (uploadOk && uploadFirst) {
      uploadFirst = false;
      char board[16], build[48];
      imageTag(upload.buf, upload.currentSize, board, sizeof board, build, sizeof build);
      /* Every firmware a bar can start says so right after its first header. A copy of a whole board (a full USB backup, say) begins
         with the start-up program instead, which is an image of its own and passed every other check: it was "installed", and
         nothing had changed. */
      uint32_t says = 0;
      if (upload.currentSize >= 36) memcpy(&says, upload.buf + 32, sizeof says);
      /* And which chip it is for, whatever board: no owner can want another chip's, and the chip would not start it. */
      const uint16_t chip = upload.currentSize >= 36 ? upload.buf[12] | upload.buf[13] << 8 : CHIP_ID;
      if (says != ESP_APP_DESC_MAGIC_WORD) { Update.abort(); uploadOk = false; uploadNoApp = true; barProgress = -1; }
      else if (chip != CHIP_ID) { Update.abort(); uploadOk = false; uploadChip = chip; barProgress = -1; }
      else if (!imageFits(board) && uploadAnyBoard) logLine("Firmware upload: a file for the %s board, installed on a %s as asked", board, boardName());
      else if (!imageFits(board)) { Update.abort(); uploadOk = false; strlcpy(uploadBoard, board, sizeof uploadBoard); barProgress = -1; }
    }
    if (uploadOk && Update.progress() + upload.currentSize > imageLimit()) { Update.abort(); uploadOk = false; barProgress = -1; }   // would reach the add-on library
    if (uploadOk && !Update.hasError()) Update.write(upload.buf, upload.currentSize);
    if (uploadOk && whole) barProgress = (int8_t)min<uint64_t>(99, (uint64_t)upload.totalSize * 100 / whole);
  } else if (upload.status == UPLOAD_FILE_END) {
    uploadFd = -1;
    if (uploadOk && !Update.end(true)) { uploadOk = false; spoilOtherSlot(); }
    barProgress = uploadOk ? 100 : -1;
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    uploadFd = -1;
    logLine("Firmware upload broke off at %u KB", (unsigned)(upload.totalSize / 1024));
    if (uploadOk) Update.abort();   // only an update this upload began: the one from GitHub is not ours to stop
    uploadOk = false;
    uploadOnTrial = false;
    barProgress = -1;
  }
  if (barProgress >= 0 && millis() - drawnAt > max<uint32_t>(150, 2 * frameGap())) { drawnAt = millis(); renderProgress(); }
}

/* ---------------------------------------------------------- online -- */

/**
 * Everything that reaches out to the internet: checking GitHub for a newer
 * release and installing it, and add-ons that are a file rather than a
 * program on the network. One task does all of it, so a slow server never
 * freezes the LEDs or the page, and only one HTTPS session runs at a time.
 *
 * HTTPS is checked against the root certificates in roots.h, never skipped:
 * a firmware image from a server that could not prove who it is would be the
 * one thing worse than no update at all. The image is also checked against
 * the release's SHA256SUMS.txt before it is allowed to boot.
 *
 * The roots are used in the short form in roots_bundle.h (each one's name and
 * public key, made from roots.h by tools/make_roots_bundle.py). Handing the
 * connection the certificates themselves had it unpack all 19 on every
 * download, some 30 KB of the 90 KB a download took; measured on a P2 at
 * 0.7.32, with 95 KB free while the printer is linked.
 */

/* What a secure download is given before it is tried beside the printer's
   link: this much free, and this much of it in one piece. With less, the link
   is let go first. Trying anyway and letting go only once it failed is what
   0.7.32 and earlier did, and each such try ran the bar down to a few hundred
   bytes free for a moment, with nothing left for the page, Wi-Fi or Home
   Assistant to work in.

   Measured on a P2 with the short roots: a download takes 65 KB at its peak,
   and the page asking for the status as it does takes up to 30 KB more at the
   same moment. A P2 linked to a Bambu printer and to Home Assistant has 96 KB
   free, so there the link is always let go first (it is 41 KB), which leaves
   some 70 KB spare during the download; tried beside the link with 80 KB as
   the bar here, a download with the page open went down to 3 KB. */
static const uint32_t FETCH_FREE = 115000, FETCH_BLOCK = 40000;
/* What the printer's link takes once it is up. A link that is down is not using it, but comes back by itself within a
   second or so and takes it then, in the middle of the download. Right after one download let the link go, the next
   one saw that memory free, went ahead beside the link, and the link came back during its handshake: two secure
   connections at once, 2 KB free (1.2.0-test30, update checks asked for back to back; 504 bytes once when one landed
   on the daily check). So while the link is down its share counts as taken. */
static const uint32_t PR_LINK_BYTES = 41000;

/**
 * An HTTP(S) GET that follows redirects. GitHub's downloads always redirect,
 * from github.com to a different file server. The Arduino client's own
 * redirect handling reuses the first connection for the second host, and
 * measured on 0.6.0 that failed every time ("could not connect") while both
 * hosts worked when asked directly; so each hop here is a fresh connection.
 */
static bool prPaired() {
  xSemaphoreTake(prLock, portMAX_DELAY);
  const bool paired = prIp.length() && prSerial.length();
  xSemaphoreGive(prLock);
  return paired;
}

/* A String that stops growing at cap: the HTTP client's copy then ends with a write error instead of reading on until the memory runs out. getString() had no ceiling for an answer sent without a length (chunked), which is how many APIs answer. */
struct CappedString : StreamString {
  size_t cap;
  bool overCap = false;      // refused because the answer is bigger than cap
  bool noMemory = false;     // refused because the memory to grow into was not there in one piece
  explicit CappedString(size_t c) : cap(c) {}
  size_t write(const uint8_t *data, size_t size) override {
    if (length() + size > cap) { overCap = true; return 0; }
    const size_t done = StreamString::write(data, size);
    if (!done && size) noMemory = true;
    return done;
  }
  size_t write(uint8_t c) override { return write(&c, 1); }
};

/* The TLS library's error texts, in place of its own table of every one (16 KB; platformio.ini wraps mbedtls_strerror).
   The ones a bar meets in practice, in words; any other by its number, which the TLS library's documentation lists.
   A code can join a high-level part (the TLS or certificate step) and a low-level one (the network or the maths). */
extern "C" void __wrap_mbedtls_strerror(int ret, char *buf, size_t buflen) {
  static const struct { int16_t code; const char *text; } KNOWN[] = {
    {-0x2700, "the server's certificate did not check out"}, {-0x2780, "the server's certificate could not be read"},
    {-0x2180, "the server's certificate could not be read"}, {-0x2880, "not enough memory for the certificate"},
    {-0x3F80, "not enough memory for the key"}, {-0x7F00, "not enough memory"}, {-0x0010, "not enough memory"},
    {-0x7780, "the server turned the connection down"}, {-0x7980, "the server's greeting could not be read"},
    {-0x6980, "the server and the bar share no cipher"}, {-0x7880, "the server closed the connection"},
    {-0x7280, "the connection closed early"}, {-0x6800, "timed out"}, {-0x7100, "bad input"},
    {-0x0044, "could not connect"}, {-0x0050, "the connection was reset"}, {-0x004C, "receiving failed"},
    {-0x004E, "sending failed"}, {-0x0052, "the server's name could not be looked up"},
  };
  if (!buf || !buflen) return;
  const int code = ret < 0 ? ret : -ret;
  const char *high = nullptr, *low = nullptr;
  for (const auto &k : KNOWN) {
    if (k.code == code) { high = k.text; break; }
    if (k.code == -((-code) & 0xFF80)) high = k.text;
    if (k.code == -((-code) & 0x007F)) low = k.text;
  }
  if (high && low && high != low) snprintf(buf, buflen, "%s: %s (-0x%04X)", high, low, (unsigned)-code);
  else if (high || low) snprintf(buf, buflen, "%s (-0x%04X)", high ? high : low, (unsigned)-code);
  else snprintf(buf, buflen, "TLS error -0x%04X", (unsigned)-code);
}

struct Fetch {
  WiFiClientSecure tls;
  WiFiClient plain;
  HTTPClient http;
  String host;                 // the server of the last hop, for the error message
  bool held = false;           // the printer link was let go for this download; picked up again when it is done
  bool holdFirst = false;      // let the printer link go before the first try, not after it fails: a failed handshake costs seconds someone is watching
  bool http10 = false;         // ask in HTTP/1.0, so the answer is never chunked and can be parsed straight off the connection
  void hold() {
    held = true;
    prHoldAck = false;
    prHold = true;
    prRestart = true;
    for (int i = 0; i < 150 && !prHoldAck; i++) delay(100);
    delay(300);
  }
  int begin(String url, uint32_t timeoutMs = 15000) {
    if (!held && url.startsWith("https://") && prKind == PR_BAMBU && prPaired()
        && (holdFirst || ESP.getFreeHeap() < FETCH_FREE + (prConnected ? 0 : PR_LINK_BYTES) || ESP.getMaxAllocHeap() < FETCH_BLOCK)) hold();
    static const char *keep[] = {"Location"};
    http.useHTTP10(http10);
    for (int hop = 0; hop < 5; hop++) {
      http.end();
      tls.stop();
      plain.stop();
      const bool secure = url.startsWith("https://");
      const int hostAt = url.indexOf("://") + 3;
      host = url.substring(hostAt, url.indexOf('/', hostAt));
      if (secure) { tls.setCACertBundle(ROOT_BUNDLE); tls.setHandshakeTimeout(12); }
      http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      http.setTimeout(timeoutMs);
      http.setUserAgent("panda-p2-firmware/" FW_VERSION);
      if (!(secure ? http.begin(tls, url) : http.begin(plain, url))) return -100;
      http.addHeader("Accept", "application/json, */*");
      http.collectHeaders(keep, 1);
      int code = http.GET();
      /* Two secure sessions at once (the printer's and this one) can leave
         too little memory in one piece, and that fails as "certificate
         verification failed": measured on the P2 with 38 KB as the largest
         free block, where 80-90 KB had always worked. The check at the top
         keeps most of those from being tried at all; one that still cannot
         connect while the Bambu link is up lets the link go for those few
         seconds and tries again.
         "Up" means paired, not just connected: a link in the middle of
         reconnecting holds a handshake's worth of memory too, and checking
         prConnected alone let exactly that case fail (a live meter showing
         X509 errors on and off). It waits for the printer task to say it has
         let go, which can take a handshake timeout, rather than guessing. */
      if (code < 0 && secure && !held && prKind == PR_BAMBU && prPaired()) {
        hold();
        http.end();
        tls.stop();
        tls.setCACertBundle(ROOT_BUNDLE);
        if (!http.begin(tls, url)) return -100;
        http.addHeader("Accept", "application/json, */*");
        http.collectHeaders(keep, 1);
        code = http.GET();
      }
      if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) return code;
      String next = http.header("Location");
      if (next.startsWith("//")) next = String(secure ? "https:" : "http:") + next;   // another server, same scheme
      else if (next.startsWith("/")) next = String(secure ? "https://" : "http://") + host + next;   // a path on the same server
      /* Never from a secure connection to a plain one: what came back over it could not be trusted. It shows as the redirect it was. */
      if (!next.length() || (secure && !next.startsWith("https://"))) return code;
      url = next;
    }
    return -1;
  }
  /* A small JSON body sent with POST, no redirects followed: the usage count. Makes room beside the printer's link as begin() does. */
  int post(const String &url, const String &json, uint32_t timeoutMs = 15000) {
    if (!held && prKind == PR_BAMBU && prPaired()
        && (holdFirst || ESP.getFreeHeap() < FETCH_FREE + (prConnected ? 0 : PR_LINK_BYTES) || ESP.getMaxAllocHeap() < FETCH_BLOCK)) hold();
    const int hostAt = url.indexOf("://") + 3;
    host = url.substring(hostAt, url.indexOf('/', hostAt));
    for (int attempt = 0; attempt < 2; attempt++) {
      http.end();
      tls.stop();
      tls.setCACertBundle(ROOT_BUNDLE);
      tls.setHandshakeTimeout(12);
      http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      http.setTimeout(timeoutMs);
      http.setUserAgent("panda-state/" FW_VERSION);
      if (!http.begin(tls, url)) return -100;
      http.addHeader("Content-Type", "application/json");
      const int code = http.POST(json);
      if (code >= 0 || held || prKind != PR_BAMBU || !prPaired()) return code;
      hold();
    }
    return -1;
  }
  /* The answer, at most cap bytes of it. 0 with all of it in out; HTTPC_ERROR_STREAM_WRITE when it is bigger than that; another negative code when the connection failed on the way. */
  int body(String &out, size_t cap) {
    const int size = http.getSize();
    if (size > 0 && (size_t)size > cap) return HTTPC_ERROR_STREAM_WRITE;
    CappedString got(cap);
    if (size > 0) got.reserve(size + 1);
    const int result = http.writeToStream(&got);
    /* The client gives the same error for a reader that would take no more, for one that had no memory left, and for an answer cut short; the reader knows which. 0.7.14 called a shortage of memory "connection lost". */
    if (result == HTTPC_ERROR_STREAM_WRITE) return got.overCap ? HTTPC_ERROR_STREAM_WRITE : got.noMemory ? HTTPC_ERROR_TOO_LESS_RAM : HTTPC_ERROR_CONNECTION_LOST;
    if (result < 0) return result;
    out = std::move(static_cast<String &>(got));
    return 0;
  }
  /* What went wrong, in enough detail to act on: which server, which step, and what the secure connection itself reported. */
  String error(int code) {
    if (code > 0) return host + " answered " + String(code);
    if (code == -100) return "The address could not be read";
    if (code == HTTPC_ERROR_TOO_LESS_RAM) return host + ": not enough memory in one piece for the answer (largest free block " + String(ESP.getMaxAllocHeap() / 1024) + " KB); it is tried again later";
    char tlsWhy[96] = "";
    const int tlsCode = tls.lastError(tlsWhy, sizeof tlsWhy);
    String why = host + ": " + HTTPClient::errorToString(code);
    if (tlsCode) why += " (secure connection: " + String(tlsWhy) + ")";
    return why;
  }
  ~Fetch() { http.end(); tls.stop(); if (held) { prHold = false; prHoldAck = false; prHeldAt = millis() | 1; } }
};

/* "v0.6.1" against "0.6.0": numbers compared part by part. */
static bool versionNewer(const char *latest, const char *current) {
  int a[3] = {0, 0, 0}, b[3] = {0, 0, 0};
  sscanf(latest + (latest[0] == 'v' || latest[0] == 'V'), "%d.%d.%d", &a[0], &a[1], &a[2]);
  sscanf(current, "%d.%d.%d", &b[0], &b[1], &b[2]);
  for (int i = 0; i < 3; i++) if (a[i] != b[i]) return a[i] > b[i];
  return false;
}

enum UpdPhase : uint8_t { UPD_IDLE, UPD_CHECKING, UPD_CURRENT, UPD_AVAILABLE, UPD_DOWNLOADING, UPD_DONE, UPD_FAILED };
static const char *UPD_NAMES[] = {"idle", "checking", "current", "available", "downloading", "installed", "failed"};
static volatile uint8_t updPhase = UPD_IDLE;
static volatile uint8_t updPercent = 0;
static volatile uint8_t updWant = 0;              // 1 check, 2 install: asked for by the page, done by the online task
static char updLatest[24] = "";
static String updAssetName, updAssetUrl, updSumsUrl, updPageUrl, updMessage;
static uint32_t updCheckedAt = 0;                // millis() of the last answer from GitHub; 0 never
static bool updAuto = true;                      // look once a day and say so on the page
static bool updSelf = false;                     // and install it too, if the owner turned that on: see updMayInstallNow
static uint16_t updFrom = 2 * 60, updTo = 5 * 60; // when it may install by itself: minutes after midnight, the bar's clock

static bool updCheck() {
  updPhase = UPD_CHECKING;
  Fetch f;
  f.http10 = true;   // the answer is parsed as it arrives, below, which a chunked one would garble
  const int code = f.begin(UPDATE_API);
  if (code != 200) { updMessage = code == 404 ? String("No release published yet") : f.error(code); updPhase = UPD_FAILED; return false; }
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["html_url"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["browser_download_url"] = true;
  /* Parsed as it arrives, keeping only the fields above: the whole answer (12.6 KB in 0.7.14) never has to fit in memory at once. Collecting it first needed that much in one piece beside two secure connections, and failed when it was not there. */
  JsonDocument doc;
  const DeserializationError bad = deserializeJson(doc, f.http.getStream(), DeserializationOption::Filter(filter));
  if (bad) { updMessage = String("GitHub's answer could not be read (") + bad.c_str() + ")"; updPhase = UPD_FAILED; return false; }
  strlcpy(updLatest, doc["tag_name"] | "", sizeof updLatest);
  updPageUrl = doc["html_url"] | "";
  updAssetName = updAssetUrl = updSumsUrl = "";
  for (JsonVariantConst a : doc["assets"].as<JsonArrayConst>()) {
    String name = a["name"] | "";
    if (name.startsWith(RELEASE_FILE) && name.endsWith(".bin")) { updAssetName = name; updAssetUrl = a["browser_download_url"] | ""; }
    if (name == "SHA256SUMS.txt") updSumsUrl = a["browser_download_url"] | "";
  }
#if CONFIG_IDF_TARGET_ESP32
  /* From beside the install page, as it was at that release. */
  updAssetName = String(RELEASE_FILE) + (updLatest + (updLatest[0] == 'v')) + ".bin";
  updAssetUrl = String(UPDATE_RAW) + updLatest + "/docs/install/" + updAssetName;
  updSumsUrl = String(UPDATE_RAW) + updLatest + "/docs/install/esp32.txt";
#endif
  updCheckedAt = millis();
  if (!versionNewer(updLatest, FW_VERSION)) { updMessage = ""; updPhase = UPD_CURRENT; return true; }
  if (!updAssetUrl.length() || !updSumsUrl.length()) { updMessage = String("Release ") + updLatest + " has no firmware file or checksum list"; updPhase = UPD_FAILED; return false; }
  updMessage = "";
  updPhase = UPD_AVAILABLE;
  return true;
}

static bool fetching() { return barProgress >= 0 || Update.isRunning() || prPaused || prHold || updPhase == UPD_CHECKING || updPhase == UPD_DOWNLOADING; }

static bool updFail(const String &why) {
  barProgress = -1;
  updMessage = why;
  updPhase = UPD_FAILED;
  prPaused = false;
  prRestart = true;
  return false;
}

static bool updInstall() {
  if (updPhase != UPD_AVAILABLE && !updCheck()) return false;
  if (updPhase != UPD_AVAILABLE) return updFail("Already on the newest release");

  /* The expected checksum first: a list a few lines long. */
  String expected;
  {
    Fetch f;
    const int code = f.begin(updSumsUrl);
    if (code != 200) return updFail("Checksum list: " + f.error(code));
    String sums;
    if (f.body(sums, 4096) < 0) return updFail("The checksum list could not be read");
    const int at = sums.indexOf(updAssetName);
    if (at < 0) return updFail("The checksum list does not mention " + updAssetName);
    const int lineStart = sums.lastIndexOf('\n', at) + 1;
    expected = sums.substring(lineStart, lineStart + 64);
    expected.toLowerCase();
    if (expected.length() != 64) return updFail("The checksum list could not be read");
  }

  updPhase = UPD_DOWNLOADING;
  updPercent = 0;
  barProgress = 0;
  prPaused = true;
  prRestart = true;
  vTaskDelay(pdMS_TO_TICKS(1500));   // let the printer link close and give its memory back

  Fetch f;
  const int code = f.begin(updAssetUrl, 20000);
  if (code != 200) return updFail("Download: " + f.error(code));
  const int total = f.http.getSize();
  if (total <= 0) return updFail("The download did not say how big it is");
  if ((uint32_t)total > imageLimit()) return updFail("The download is bigger than this bar takes (" + String(imageLimit() / 1048576.0f, 2) + " MB)");
  if (!Update.begin(total)) return updFail(String("Will not fit: ") + Update.errorString());

  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts_ret(&sha, 0);
  WiFiClient *stream = f.http.getStreamPtr();
  static uint8_t buf[1024];
  int written = 0;
  uint32_t lastByteAt = millis();
  while (written < total) {
    const int ready = stream->available();
    if (ready <= 0) {
      if (millis() - lastByteAt > 20000) { Update.abort(); mbedtls_sha256_free(&sha); return updFail("The download stalled"); }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    const int n = stream->readBytes(buf, min(ready, (int)sizeof buf));
    if (n <= 0) continue;
    lastByteAt = millis();
    mbedtls_sha256_update_ret(&sha, buf, n);
    if (Update.write(buf, n) != (size_t)n) { Update.abort(); mbedtls_sha256_free(&sha); return updFail(String("Writing failed: ") + Update.errorString()); }
    written += n;
    updPercent = (uint8_t)((int64_t)written * 100 / total);
    barProgress = updPercent;
  }
  uint8_t digest[32];
  mbedtls_sha256_finish_ret(&sha, digest);
  mbedtls_sha256_free(&sha);
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);
  if (expected != hex) { Update.abort(); return updFail("The download did not match its checksum, so it was not installed"); }
  /* Writes the boot record: the new build starts next, on trial, and hands
     the bar back to this one by itself if it cannot get on Wi-Fi. */
  if (!Update.end()) { const String why = Update.errorString(); spoilOtherSlot(); return updFail("Could not finish: " + why); }
  updMessage = String("Installed ") + updLatest + ". Restarting into it.";
  updPhase = UPD_DONE;
  barProgress = 100;
  vTaskDelay(pdMS_TO_TICKS(1500));
  ESP.restart();
  return true;
}

/* -------------------------------------------------- file add-ons -- */

/**
 * An add-on that is a file instead of a program: a few hundred bytes of JSON
 * the bar runs itself, uploaded from the page or picked from the store. A
 * store add-on is fetched from its address every time the bar starts and only
 * the address is kept, so the bar holds no library of them.
 *
 *   { "id": "aurora", "name": "Aurora", "description": "...", "author": "...",
 *     and ONE of:
 *     "look" | "meters" | "frame"   exactly as POST /api/addon takes them
 *     "frames": { "fps": 1-20, "list": ["150 hex digits", ...] }   up to 30, looped
 *     "source": { "url": "https://...", "path": "a.b.0.c", "min": 0, "max": 100,
 *                 "colour": "#RRGGBB", "every": 30-86400 }   a live meter
 *   }
 */
enum FileKind : uint8_t { FA_NONE, FA_STATIC, FA_FRAMES, FA_SOURCE, FA_FILAMENT, FA_COUNTDOWN, FA_PRINTER, FA_MAINT };
static const char *FA_NAMES[] = {"none", "static", "frames", "source", "filament", "countdown", "printer", "maintenance"};
/* What a "printer" add-on shows as its meter. */
enum PrinterReading : uint8_t { PRD_REMAIN, PRD_HUMIDITY, PRD_TIMELEFT, PRD_HEATING, PRD_CHAMBER, PRD_COUNT };
static const char *PRD_NAMES[PRD_COUNT] = {"remain", "humidity", "timeleft", "heating", "chamber"};
static uint8_t faReading = PRD_REMAIN;
static bool faColourSet = false;      // the file gave a colour; otherwise the reading picks one
static float faTotal = 0;             // time left: the most seen in this print, which the meter drains from
static const char *faUnit = "";
static uint32_t faMaintHours = 200;
static String faTask;
/* A countdown: a meter that drains from "from" to "to" (local times, in the
   bar's own time zone), then the done look for doneHours, then nothing. */
static time_t faCdFrom = 0, faCdTo = 0;
static uint8_t faCdDone = FX_RAINBOW;
static uint16_t faCdDoneHours = 12;
static bool parseLocalTime(const char *text, time_t &out) {
  if (!text) return false;
  struct tm t = {};
  if (!strptime(text, "%Y-%m-%dT%H:%M", &t)) return false;
  t.tm_isdst = -1;  // the zone rule decides, so a countdown across a daylight-saving change still ends on the hour asked
  out = mktime(&t);
  return out > 0;
}
static uint8_t faFilEffect = FX_SOLID, faFilSpeed = 40;
static const int FA_MAX_FRAMES = 30;
static const size_t FA_MAX_UPLOAD = 4000;         // what fits comfortably in the settings store
static const size_t FA_MAX_FETCH = 12000;
static volatile bool faReload = true;
static bool faRotate = false;                    // loading the next add-on in turn: shown at once, without a save to the settings
/* A live meter's last reading, kept when it makes way for the next one in turn, so taking turns does not fetch from the internet each time. */
struct FaReading { char id[16]; float value; uint32_t at; };
static FaReading faReadings[6];
static bool faPick = false;                      // show it as soon as it loads (it was just installed)
static uint8_t faKind = FA_NONE;
static char faId[16] = "", faName[28] = "", faAuthor[40] = "";
static String faUrl, faDesc, faError, faShow, faSrcUrl, faPath;
static String faInline;  // a store file handed over by the page along with its address, used once instead of fetching it
static String faBase;  // a second path: when set, the meter shows the percentage change from it to path (a share price against yesterday's close)
static uint8_t faFrames[FA_MAX_FRAMES][LED_COUNT][3];
static uint8_t faFrameCount = 0, faFps = 4, faFrameAt = 0;
static float faMin = 0, faMax = 100, faValue = NAN;
static uint32_t faColour = 0xFFFFFF, faEveryMs = 300000, faFetchedAt = 0, faPushedAt = 0, faTriedAt = 0;
static uint32_t faRetryAt = 0;                   // a failed fetch of a store add-on waits until then
static uint8_t faFails = 0;                      // failed fetches in a row; the first is retried quietly

/* A countdown's two times are local ones, turned into moments when the file loads. A new time zone makes them different moments, so it loads again. */
static void faZoneChanged() {
  if (faKind != FA_COUNTDOWN) return;
  faReload = true;
  faRetryAt = millis();
}

static bool hexPixels(const char *hex, uint8_t out[LED_COUNT][3]) {
  if (!hex || strlen(hex) != LED_COUNT * 6) return false;
  for (int i = 0; i < LED_COUNT; i++) {
    uint32_t c;
    if (!parseColour(hex + i * 6, c)) return false;
    out[i][0] = (c >> 16) & 255; out[i][1] = (c >> 8) & 255; out[i][2] = c & 255;
  }
  return true;
}

/* Reads a definition and gets it ready to run. Returns why not, or nullptr. */
static const char *faLoad(const String &text) {
  JsonDocument doc;
  if (deserializeJson(doc, text)) return "The add-on file is not valid JSON";
  const char *id = doc["id"].as<const char *>();
  if (const char *bad = addonIdError(id)) return bad;
  strlcpy(faId, id, sizeof faId);
  strlcpy(faName, doc["name"] | id, sizeof faName);
  strlcpy(faAuthor, doc["author"] | "", sizeof faAuthor);
  faDesc = doc["description"] | "";
  faKind = FA_NONE;
  faValue = NAN;
  faFetchedAt = faPushedAt = 0;
  faTriedAt = 0;  // a new add-on gets its first reading straight away, not after the 30 s spacing left over from the one before it

  if (!doc["frames"].isNull()) {
    JsonArrayConst list = doc["frames"]["list"].as<JsonArrayConst>();
    if (list.size() < 1 || list.size() > FA_MAX_FRAMES) return "frames.list holds 1-30 frames";
    faFrameCount = 0;
    for (JsonVariantConst one : list)
      if (!hexPixels(one.as<const char *>(), faFrames[faFrameCount++])) return "Each frame is 150 hex digits (25 colours)";
    faFps = constrain(doc["frames"]["fps"] | 4, 1, 20);
    faFrameAt = 0;
    faKind = FA_FRAMES;
  } else if (!doc["filament"].isNull()) {
    /* The filament the printer is using, as a colour: {"filament":{"effect":"solid","speed":40}}. */
    const int fx = findName(FX_NAMES, FX_COUNT, doc["filament"]["effect"] | "solid");
    if (fx < 0) return "filament.effect is not one of the effects";
    faFilEffect = fx;
    faFilSpeed = constrain(doc["filament"]["speed"] | 40, 1, 100);
    faKind = FA_FILAMENT;
  } else if (!doc["countdown"].isNull()) {
    /* {"countdown":{"from":"2026-11-14T09:00","to":"2026-12-25T07:00","colour":"#22C55E","done":"rainbow","doneHours":12}} */
    JsonVariantConst cd = doc["countdown"];
    if (!parseLocalTime(cd["to"] | "", faCdTo)) return "countdown.to is a local time, YYYY-MM-DDTHH:MM";
    if (!parseLocalTime(cd["from"] | "", faCdFrom)) return "countdown.from is a local time, YYYY-MM-DDTHH:MM";
    if (faCdTo <= faCdFrom) return "countdown.to must be after countdown.from";
    faColour = 0x22C55E;
    if (!cd["colour"].isNull() && !parseColour(cd["colour"].as<const char *>(), faColour)) return "countdown.colour must be #RRGGBB";
    const int fx = findName(FX_NAMES, FX_COUNT, cd["done"] | "rainbow");
    if (fx < 0) return "countdown.done is not one of the effects";
    faCdDone = fx;
    faCdDoneHours = constrain(cd["doneHours"] | 12, 0, 168);
    faKind = FA_COUNTDOWN;
  } else if (!doc["source"].isNull()) {
    JsonVariantConst src = doc["source"];
    faSrcUrl = src["url"] | "";
    if (!faSrcUrl.startsWith("http://") && !faSrcUrl.startsWith("https://")) return "source.url must be an http:// or https:// address";
    faPath = src["path"] | "";
    faBase = src["base"] | "";
    if (faBase.length() && !faPath.length()) return "source.base needs a source.path to compare with it";
    faMin = src["min"] | 0.0f;
    faMax = src["max"] | 100.0f;
    if (faMax == faMin) return "source.min and source.max must differ";
    faColour = 0xFFFFFF;
    if (!src["colour"].isNull() && !parseColour(src["colour"].as<const char *>(), faColour)) return "source.colour must be #RRGGBB";
    faEveryMs = (uint32_t)constrain(src["every"] | 300, 30, 86400) * 1000;
    faKind = FA_SOURCE;
  } else if (!doc["printer"].isNull()) {
    /* {"printer":{"show":"remain|humidity|timeleft|heating|chamber","colour":"#RRGGBB","min":..,"max":..}}: something the printer reports, as a meter. */
    JsonVariantConst pr = doc["printer"];
    const int r = findName(PRD_NAMES, PRD_COUNT, pr["show"] | "");
    if (r < 0) return "printer.show is remain, humidity, timeleft, heating or chamber";
    faReading = r;
    faColourSet = !pr["colour"].isNull();
    faColour = 0xFFFFFF;
    if (faColourSet && !parseColour(pr["colour"].as<const char *>(), faColour)) return "printer.colour must be #RRGGBB";
    faMin = pr["min"] | (r == PRD_HUMIDITY ? 10.0f : r == PRD_CHAMBER ? 20.0f : 0.0f);
    faMax = pr["max"] | (r == PRD_HUMIDITY ? 50.0f : r == PRD_CHAMBER ? 45.0f : 100.0f);
    if (faMax == faMin) return "printer.min and printer.max must differ";
    faTotal = 0;
    faUnit = r == PRD_REMAIN ? "% left" : r == PRD_HUMIDITY ? "" : r == PRD_TIMELEFT ? "min left" : r == PRD_HEATING ? "% heated" : "°C";
    faKind = FA_PRINTER;
  } else if (!doc["maintenance"].isNull()) {
    /* {"maintenance":{"hours":200,"task":"Grease the rods","colour":"#F59E0B"}}: a reminder after so many hours of printing. */
    JsonVariantConst m = doc["maintenance"];
    int hours;
    hours = 200;
    if (!m["hours"].isNull() && !intIn(m["hours"], 1, 10000, hours)) return "maintenance.hours is 1-10000";
    faMaintHours = hours;
    faTask = m["task"] | "";
    faColour = 0xF59E0B;
    if (!m["colour"].isNull() && !parseColour(m["colour"].as<const char *>(), faColour)) return "maintenance.colour must be #RRGGBB";
    faUnit = "print hours";
    faKind = FA_MAINT;
  } else {
    /* Same shape as a post: check it the same way, through the same code. */
    JsonDocument show;
    show["id"] = faId;
    show["name"] = faName;
    show["ttl"] = 120;
    for (const char *key : {"look", "meters", "frame"}) if (!doc[key].isNull()) show[key] = doc[key];
    if (show.size() <= 3) return "Give one of look, meters, frame, frames or source";
    if (const char *bad = addonApply(show.as<JsonVariantConst>(), nullptr)) return bad;
    faShow = "";
    serializeJson(show, faShow);
    faPushedAt = millis();
    faKind = FA_STATIC;
  }
  return nullptr;
}

/* Whether a file would load, without loading it: faLoad's checks on nothing but locals. A file went into the store on its id and the name of its kind alone, replaced the one that worked, and only then failed to load (0.7.13). */
static const char *faCheck(const String &text) {
  JsonDocument doc;
  if (deserializeJson(doc, text)) return "The add-on file is not valid JSON";
  if (const char *bad = addonIdError(doc["id"].as<const char *>())) return bad;
  uint32_t colour;
  if (!doc["frames"].isNull()) {
    JsonArrayConst list = doc["frames"]["list"].as<JsonArrayConst>();
    if (list.size() < 1 || list.size() > FA_MAX_FRAMES) return "frames.list holds 1-30 frames";
    uint8_t scratch[LED_COUNT][3];
    for (JsonVariantConst one : list)
      if (!hexPixels(one.as<const char *>(), scratch)) return "Each frame is 150 hex digits (25 colours)";
  } else if (!doc["filament"].isNull()) {
    if (findName(FX_NAMES, FX_COUNT, doc["filament"]["effect"] | "solid") < 0) return "filament.effect is not one of the effects";
  } else if (!doc["countdown"].isNull()) {
    JsonVariantConst cd = doc["countdown"];
    time_t from, to;
    if (!parseLocalTime(cd["to"] | "", to)) return "countdown.to is a local time, YYYY-MM-DDTHH:MM";
    if (!parseLocalTime(cd["from"] | "", from)) return "countdown.from is a local time, YYYY-MM-DDTHH:MM";
    if (to <= from) return "countdown.to must be after countdown.from";
    if (!cd["colour"].isNull() && !parseColour(cd["colour"].as<const char *>(), colour)) return "countdown.colour must be #RRGGBB";
    if (findName(FX_NAMES, FX_COUNT, cd["done"] | "rainbow") < 0) return "countdown.done is not one of the effects";
  } else if (!doc["source"].isNull()) {
    JsonVariantConst src = doc["source"];
    const String url = src["url"] | "", path = src["path"] | "", base = src["base"] | "";
    if (!url.startsWith("http://") && !url.startsWith("https://")) return "source.url must be an http:// or https:// address";
    if (base.length() && !path.length()) return "source.base needs a source.path to compare with it";
    if ((src["max"] | 100.0f) == (src["min"] | 0.0f)) return "source.min and source.max must differ";
    if (!src["colour"].isNull() && !parseColour(src["colour"].as<const char *>(), colour)) return "source.colour must be #RRGGBB";
  } else if (!doc["printer"].isNull()) {
    JsonVariantConst pr = doc["printer"];
    const int r = findName(PRD_NAMES, PRD_COUNT, pr["show"] | "");
    if (r < 0) return "printer.show is remain, humidity, timeleft, heating or chamber";
    if (!pr["colour"].isNull() && !parseColour(pr["colour"].as<const char *>(), colour)) return "printer.colour must be #RRGGBB";
    if ((pr["min"] | (r == PRD_HUMIDITY ? 10.0f : r == PRD_CHAMBER ? 20.0f : 0.0f)) == (pr["max"] | (r == PRD_HUMIDITY ? 50.0f : r == PRD_CHAMBER ? 45.0f : 100.0f))) return "printer.min and printer.max must differ";
  } else if (!doc["maintenance"].isNull()) {
    JsonVariantConst m = doc["maintenance"];
    int hours;
    hours = 200;
    if (!m["hours"].isNull() && !intIn(m["hours"], 1, 10000, hours)) return "maintenance.hours is 1-10000";
    if (!m["colour"].isNull() && !parseColour(m["colour"].as<const char *>(), colour)) return "maintenance.colour must be #RRGGBB";
  } else {
    JsonDocument show;
    show["id"] = doc["id"];
    show["name"] = doc["name"] | doc["id"].as<const char *>();
    show["ttl"] = 120;
    for (const char *key : {"look", "meters", "frame"}) if (!doc[key].isNull()) show[key] = doc[key];
    if (show.size() <= 3) return "Give one of look, meters, frame, frames, source, filament, countdown, printer or maintenance";
    return addonApply(show.as<JsonVariantConst>(), nullptr, true);
  }
  return nullptr;
}

/**
 * The add-on library: up to LIB_SLOTS add-on files kept on the bar, so
 * switching between them needs no download (0.7.18). One of them runs at a
 * time, as before; the others wait.
 *
 * The settings store is 12 KB shared with stock, far too small for several
 * files. 0.7.18 to 0.7.22 looked for room in the "coredump" partition, which
 * on the P2 turned out to be 4 KB. Since 0.7.24 they are kept in the last
 * 24 KB of the app slot the bar is NOT running from: each slot is 1.94 MB and
 * a Panda State image about 1.4 MB, and an update erases and writes only as
 * far as its image goes. Never in the running slot: the flash driver stops
 * the chip dead on any write there (0.7.23 did, on the P2, at its first save).
 * After an update the bar runs from the slot that held the library; at start
 * whatever is newer there (each sector has a sequence number) is copied over
 * to the slot now free, and only that copy is written. The end of a slot is
 * used only if it is blank or already holds the library, so stock firmware
 * left in a slot is never written over; each sector carries a checksum, so
 * one that is damaged reads as empty rather than broken. A removed add-on
 * leaves a marker with its own number, so an older copy cannot bring it back.
 *
 * Each slot is one 4 KB flash sector: a header, the address it came from (if
 * any), then the file.
 */
static const int LIB_SLOTS = 6;
static const uint32_t LIB_SECTOR = 4096;
static const uint32_t LIB_MAGIC = 0x32415350;      // "PSA2": 0.7.24's layout
static const uint32_t LIB_MAGIC_OLD = 0x4C415350;  // "PSAL": 0.7.18-0.7.23's, only ever a blank to write over
struct LibHead { uint32_t magic, crc, seq; uint16_t len, urlLen; char id[16]; char name[28]; };   // len 0: removed
struct LibEntry { bool used; char id[16]; char name[28]; String url; uint16_t len; };
static LibEntry lib[LIB_SLOTS];
static const esp_partition_t *libPart = nullptr;   // the slot written to: never the running one
static SemaphoreHandle_t libLock;
static uint32_t libSeq = 0;                        // the highest sequence number seen
static char libActive[16] = "";   // the slot that runs, by id (kept in the settings as "falib"); empty when none does

static uint32_t libOffsetIn(const esp_partition_t *part, int slot) { return part->size - (uint32_t)(LIB_SLOTS - slot) * LIB_SECTOR; }
static uint32_t libOffset(int slot) { return libOffsetIn(libPart, slot); }

static uint32_t libCrc(const LibHead &h, const char *url, const char *text) {
  uint32_t crc = esp_rom_crc32_le(0, (const uint8_t *)&h.seq, sizeof h.seq);
  crc = esp_rom_crc32_le(crc, (const uint8_t *)&h.len, sizeof h.len + sizeof h.urlLen + sizeof h.id + sizeof h.name);
  crc = esp_rom_crc32_le(crc, (const uint8_t *)url, h.urlLen);
  return esp_rom_crc32_le(crc, (const uint8_t *)text, h.len);
}

/* Reads one sector into buf (LIB_SECTOR bytes) and says whether it holds a good library sector. */
static bool libSectorGood(const esp_partition_t *part, int slot, char *buf, LibHead &h) {
  if (esp_partition_read(part, libOffsetIn(part, slot), buf, LIB_SECTOR) != ESP_OK) return false;
  memcpy(&h, buf, sizeof h);
  if (h.magic != LIB_MAGIC || sizeof h + h.urlLen + h.len > LIB_SECTOR) return false;
  const char *url = buf + sizeof h;
  return libCrc(h, url, url + h.urlLen) == h.crc;
}

/* Whether the end of this app slot can hold the library: every sector blank or already the library's. */
static bool libRoomIn(const esp_partition_t *part, uint32_t *buf) {
  if (!part || part->size < 2 * LIB_BLOCK) return false;
  for (int i = 0; i < LIB_SLOTS; i++) {
    if (esp_partition_read(part, libOffsetIn(part, i), buf, LIB_SECTOR) != ESP_OK) return false;
    if (buf[0] == LIB_MAGIC || buf[0] == LIB_MAGIC_OLD) continue;
    for (uint32_t w = 0; w < LIB_SECTOR / 4; w++) if (buf[w] != 0xFFFFFFFF) return false;
  }
  return true;
}

/* Reads what each slot holds, once at start, after bringing over anything newer from the running slot. */
static void libBegin() {
  libLock = xSemaphoreCreateMutex();
  std::unique_ptr<char[]> buf(new (std::nothrow) char[LIB_SECTOR]);
  if (!buf) { logLine("Add-on library: not enough memory to read it at start"); return; }
  const esp_partition_t *running = esp_ota_get_running_partition();
  const esp_partition_t *spare = esp_ota_get_next_update_partition(nullptr);
  if (!spare || spare == running || !libRoomIn(spare, (uint32_t *)buf.get())) {
    logLine("Add-on library: no blank room at the end of the spare app slot, so add-ons are not kept");
    return;
  }
  libPart = spare;
  /* The running slot held the library before the last update (or before going back a version): what is newer there comes across. */
  const bool runningRoom = running && running->size >= 2 * LIB_BLOCK;
  int copied = 0, count = 0;
  for (int i = 0; i < LIB_SLOTS; i++) {
    LibHead here, there;
    const bool hereGood = libSectorGood(libPart, i, buf.get(), here);
    if (hereGood) libSeq = max(libSeq, here.seq);
    if (runningRoom && libSectorGood(running, i, buf.get(), there) && (!hereGood || there.seq > here.seq)) {
      const uint32_t at = libOffset(i);
      if (esp_partition_erase_range(libPart, at, LIB_SECTOR) == ESP_OK && esp_partition_write(libPart, at, buf.get(), LIB_SECTOR) == ESP_OK) copied++;
      libSeq = max(libSeq, there.seq);
    }
    lib[i].used = false;
    LibHead h;
    if (!libSectorGood(libPart, i, buf.get(), h) || !h.len) continue;
    lib[i].used = true;
    memcpy(lib[i].id, h.id, sizeof h.id); lib[i].id[sizeof lib[i].id - 1] = 0;
    memcpy(lib[i].name, h.name, sizeof h.name); lib[i].name[sizeof lib[i].name - 1] = 0;
    const char *url = buf.get() + sizeof h;
    lib[i].url = "";
    lib[i].url.reserve(h.urlLen);
    for (int c = 0; c < h.urlLen; c++) lib[i].url += url[c];
    lib[i].len = h.len;
    count++;
  }
  logLine("Add-on library: %d of %d slots in use, at the end of %s%s", count, LIB_SLOTS, libPart->label, copied ? " (brought over after an update)" : "");
}

static int libFind(const char *id) {
  for (int i = 0; i < LIB_SLOTS; i++) if (lib[i].used && !strcmp(lib[i].id, id)) return i;
  return -1;
}

/* A slot's file, or an empty string. noMemory: it is there, but there was no memory to read it into just now. */
static String libText(int slot, bool *noMemory = nullptr) {
  String text;
  if (noMemory) *noMemory = false;
  if (!libPart || slot < 0 || slot >= LIB_SLOTS) return text;
  xSemaphoreTake(libLock, portMAX_DELAY);
  if (lib[slot].used) {
    const uint16_t urlLen = lib[slot].url.length(), len = lib[slot].len;
    /* Never a plain new: on a bar short of memory (a download, the printer's link and Home Assistant at once) it stops the bar dead. */
    std::unique_ptr<char[]> buf(new (std::nothrow) char[len + 1]);
    if (!buf) { if (noMemory) *noMemory = true; }
    else if (esp_partition_read(libPart, libOffset(slot) + sizeof(LibHead) + urlLen, buf.get(), len) == ESP_OK) { buf[len] = 0; text = buf.get(); }
  }
  xSemaphoreGive(libLock);
  return text;
}

/* Writes a sector from its header and two strings, in pieces, and reads it back in small ones: no 4 KB copies, which a bar short of memory may not have. Call with libLock held. */
static bool libWrite(int slot, const LibHead &h, const char *url, const char *text) {
  const uint32_t at = libOffset(slot);
  const struct { const void *data; size_t len; } parts[3] = {{&h, sizeof h}, {url, h.urlLen}, {text, h.len}};
  bool ok = esp_partition_erase_range(libPart, at, LIB_SECTOR) == ESP_OK;
  uint32_t pos = at;
  for (const auto &part : parts) {
    if (ok && part.len) ok = esp_partition_write(libPart, pos, part.data, part.len) == ESP_OK;
    pos += part.len;
  }
  pos = at;
  uint8_t chunk[128];
  for (const auto &part : parts) {
    for (size_t done = 0; ok && done < part.len; done += sizeof chunk) {
      const size_t n = min(sizeof chunk, part.len - done);
      ok = esp_partition_read(libPart, pos + done, chunk, n) == ESP_OK && !memcmp(chunk, (const uint8_t *)part.data + done, n);
    }
    pos += part.len;
  }
  return ok;
}

/* Keeps a checked file: in the slot of the same id if there is one (an add-on added again replaces its old copy), else in an empty one.
   Returns why not, or nullptr. */
static const char *libSave(const String &text, const String &url, char *idOut = nullptr) {
  if (!libPart) return "This bar has nowhere to keep add-ons";
  if (sizeof(LibHead) + url.length() + text.length() > LIB_SECTOR) return "The add-on file is too big to keep on the bar (about 3,900 characters at most)";
  JsonDocument filter;
  filter["id"] = true;
  filter["name"] = true;
  JsonDocument doc;
  const DeserializationError bad = deserializeJson(doc, text, DeserializationOption::Filter(filter));
  if (bad == DeserializationError::NoMemory) return "The bar is short of memory just now";
  if (bad) return "The add-on file is not valid JSON";
  LibHead h = {};
  h.magic = LIB_MAGIC;
  strlcpy(h.id, doc["id"] | "", sizeof h.id);
  strlcpy(h.name, doc["name"] | h.id, sizeof h.name);
  h.len = text.length();
  h.urlLen = url.length();
  xSemaphoreTake(libLock, portMAX_DELAY);
  int slot = libFind(h.id);
  for (int i = 0; i < LIB_SLOTS && slot < 0; i++) if (!lib[i].used) slot = i;
  if (slot < 0) { xSemaphoreGive(libLock); return "All 6 add-on slots on the bar are full: remove one under Add-ons first"; }
  h.seq = ++libSeq;
  h.crc = libCrc(h, url.c_str(), text.c_str());
  const bool ok = libWrite(slot, h, url.c_str(), text.c_str());
  if (ok) {
    lib[slot].used = true;
    strlcpy(lib[slot].id, h.id, sizeof lib[slot].id);
    strlcpy(lib[slot].name, h.name, sizeof lib[slot].name);
    lib[slot].url = url;
    lib[slot].len = h.len;
  } else lib[slot].used = false;
  xSemaphoreGive(libLock);
  if (!ok) return "The bar could not write the add-on to its flash";
  logLine("Add-on library: %s kept in slot %d", h.id, slot + 1);
  if (idOut) strlcpy(idOut, h.id, sizeof h.id);
  return nullptr;
}

/* A removed add-on leaves a marker with a newer number than any copy of it, so a copy in the other slot is not brought back after an update. */
static void libRemove(int slot) {
  if (!libPart || slot < 0 || slot >= LIB_SLOTS) return;
  xSemaphoreTake(libLock, portMAX_DELAY);
  LibHead h = {};
  h.magic = LIB_MAGIC;
  strlcpy(h.id, lib[slot].id, sizeof h.id);
  h.seq = ++libSeq;
  h.crc = libCrc(h, "", "");
  libWrite(slot, h, "", "");
  logLine("Add-on library: %s removed from slot %d", lib[slot].id, slot + 1);
  lib[slot].used = false;
  lib[slot].url = "";
  xSemaphoreGive(libLock);
}

/* Paths like "data.0.price": numbers index arrays, anything else names a key. */
static void pathFilter(JsonDocument &filter, const String &path) {
  JsonVariant cursor = filter.as<JsonVariant>();
  int from = 0;
  while (from <= (int)path.length()) {
    int dot = path.indexOf('.', from);
    if (dot < 0) dot = path.length();
    const String part = path.substring(from, dot);
    const bool index = part.length() && strspn(part.c_str(), "0123456789") == part.length();
    // Merged into what is already there, so two paths through the same object both survive the filter.
    if (index) {
      JsonArray list = cursor.is<JsonArray>() ? cursor.as<JsonArray>() : cursor.to<JsonArray>();
      cursor = list.size() ? list[0].as<JsonVariant>() : list.add<JsonVariant>();
    } else {
      JsonObject obj = cursor.is<JsonObject>() ? cursor.as<JsonObject>() : cursor.to<JsonObject>();
      JsonVariant next = obj[part];
      cursor = next.isNull() ? obj[part].to<JsonVariant>() : next;
    }
    from = dot + 1;
  }
  cursor.set(true);
}

static bool pathNumber(JsonDocument &doc, const String &path, float &out) {
  JsonVariantConst v = doc.as<JsonVariantConst>();
  int from = 0;
  while (from <= (int)path.length() && !v.isNull()) {
    int dot = path.indexOf('.', from);
    if (dot < 0) dot = path.length();
    const String part = path.substring(from, dot);
    const bool index = part.length() && strspn(part.c_str(), "0123456789") == part.length();
    v = index ? v[part.toInt()] : v[part];
    from = dot + 1;
  }
  if (v.is<float>()) { out = v.as<float>(); return true; }
  if (v.is<const char *>()) {
    char *end = nullptr;
    const char *text = v.as<const char *>();
    out = strtof(text, &end);
    return end != text;
  }
  return false;
}

/* A number out of a JSON answer, by a path like "data.0.price"; an empty path means the answer is the number. */
static bool faFetchValue(float &out) {
  Fetch f;
  f.holdFirst = !faFetchedAt;  // the first reading is the one someone is waiting for on the page
  const int code = f.begin(faSrcUrl);
  if (code != 200) { faError = f.error(code); return false; }
  String body;
  const int got = f.body(body, 32768);
  if (got == HTTPC_ERROR_STREAM_WRITE) { faError = "The answer is too big for the bar (over 32 KB)"; return false; }
  if (got < 0) { faError = f.error(got); return false; }
  if (!faPath.length()) {
    char *end = nullptr;
    out = strtof(body.c_str(), &end);
    if (end == body.c_str()) { faError = "The answer is not a number"; return false; }
    return true;
  }
  /* Only the paths are kept from the answer, so a large reply costs little memory. */
  JsonDocument filter;
  pathFilter(filter, faPath);
  if (faBase.length()) pathFilter(filter, faBase);
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) { faError = "The answer is not JSON"; return false; }
  float value;
  if (!pathNumber(doc, faPath, value)) { faError = "Nothing numeric at \"" + faPath + "\""; return false; }
  if (!faBase.length()) { out = value; return true; }
  float base;
  if (!pathNumber(doc, faBase, base) || base == 0) { faError = "Nothing to compare with at \"" + faBase + "\""; return false; }
  out = (value - base) / base * 100.0f;
  return true;
}

static void faRemove() {
  if (faKind == FA_SOURCE && faId[0] && !isnan(faValue)) {
    int at = 0;
    for (int i = 0; i < 6; i++) { if (!strcmp(faReadings[i].id, faId)) { at = i; break; } if (faReadings[i].at < faReadings[at].at) at = i; }
    strlcpy(faReadings[at].id, faId, sizeof faReadings[at].id);
    faReadings[at].value = faValue;
    faReadings[at].at = faFetchedAt;
  }
  if (faId[0]) {
    JsonDocument gone;
    gone["id"] = faId;
    gone["remove"] = true;
    addonApply(gone.as<JsonVariantConst>(), nullptr);
  }
  faKind = FA_NONE;
  faId[0] = faName[0] = faAuthor[0] = 0;
  faDesc = faError = faShow = "";
}

/* One step of the file add-on: load it if needed, then keep it on the bar. */
static void faTick() {
  if (faReload) {
    faReload = false;   // before the address is read, so one stored meanwhile sets it again; put back below while this one still has to wait
    /* The library first: a kept file loads straight from flash, with nothing to fetch. */
    xSemaphoreTake(libLock, portMAX_DELAY);
    const int slot = libActive[0] ? libFind(libActive) : -1;
    const String url = slot >= 0 ? lib[slot].url : prefs.getString("faurl", "");
    xSemaphoreGive(libLock);
    const bool fetch = slot < 0 && url.length() && !faInline.length();
    /* Nothing is taken down until the new one can actually be fetched. */
    if (fetch && WiFi.status() != WL_CONNECTED) { faReload = true; faError = "Waiting for Wi-Fi to fetch it"; return; }
    /* A certificate is checked against today's date, which the bar only has once it has asked the internet: before that every HTTPS fetch fails with a certificate error (seen right after each restart, 0.6.3). */
    if (fetch && !timeKnown()) { faReload = true; faError = ""; return; }
    faRemove();
    faUrl = url;
    String text;
    if (slot >= 0) {
      bool noMemory;
      text = libText(slot, &noMemory);
      if (noMemory) { faReload = true; faError = "Short of memory just now: trying again"; faRetryAt = millis() + 5000; return; }
      if (!text.length()) { faError = "The bar could not read this add-on back from its flash: add it again"; faPick = false; return; }
    } else if (!faUrl.length()) {
      const size_t size = prefs.getBytesLength("fajson");
      if (size && size <= FA_MAX_UPLOAD) {
        std::unique_ptr<char[]> buf(new (std::nothrow) char[size + 1]);
        if (!buf) { faReload = true; faError = "Short of memory just now: trying again"; faRetryAt = millis() + 5000; return; }
        prefs.getBytes("fajson", buf.get(), size);
        buf[size] = 0;
        text = buf.get();
      }
    }
    /* The page already downloaded the file to show it in the store, and hands it over with its address: used as it is, it loads at once instead of
       the bar fetching it again from GitHub (11-12 s on the P2, most of it the secure connection juggling memory with the printer's). The address is
       still kept, and the bar fetches from it at its next start. */
    if (slot < 0 && faUrl.length() && faInline.length()) { text = faInline; faInline = ""; }
    else if (slot < 0 && faUrl.length()) {
      Fetch f;
      /* The printer's link is let go first: two secure connections starting at once, with Home Assistant connecting too, left 164 bytes free on a P2 and stopped it (0.7.22). */
      f.holdFirst = true;
      const int code = f.begin(faUrl);
      if (code != 200) {
        /* A first failure is retried quietly after a few seconds: a one-off
           "certificate verification failed" from GitHub cleared on the very
           next attempt (seen on the P2, 0.7.1), and was shown to the owner as
           a broken add-on for a minute. Only a second failure in a row is
           reported, with the largest free block at that moment, so the next
           one says whether memory was short. */
        faReload = true;
        if (++faFails < 2) { faRetryAt = millis() + 5000; return; }
        faError = "Fetching it: " + f.error(code) + " (largest free block " + String(ESP.getMaxAllocHeap() / 1024) + " KB). Trying again in a minute.";
        faRetryAt = millis() + 60000;
        return;
      }
      const int got = f.body(text, FA_MAX_FETCH);
      if (got == HTTPC_ERROR_STREAM_WRITE) { faError = "The add-on file is too big"; faPick = false; return; }
      if (got < 0) { faReload = true; faError = "Fetching it: " + f.error(got) + ". Trying again in a minute."; faRetryAt = millis() + 60000; return; }
      faFails = 0;
    }
    if (!text.length()) {
      /* Down as running, but its slot is gone (a crash report reached it): said, rather than the add-on just vanishing. */
      if (libActive[0]) faError = "This add-on is no longer kept on the bar: add it again from the store";
      faPick = false;
      return;
    }
    if (const char *bad = faLoad(text)) { faError = bad; faKind = FA_NONE; faPick = false; return; }
    faError = "";
    if (faKind == FA_SOURCE)
      for (const FaReading &one : faReadings)
        if (one.id[0] && !strcmp(one.id, faId) && millis() - one.at < faEveryMs) { faValue = one.value; faFetchedAt = faTriedAt = one.at; }
    /* One fetched from its address, or kept the old way from before the library (0.7.17 and earlier): into the library now, so it is never fetched again and frees its room in the settings. One too big for a slot, or with every slot taken, carries on the old way. */
    /* Only with memory to spare: the download that just finished, the printer's link and Home Assistant can leave little (320 bytes free, seen on a P2). Tried again at the next load if not. */
    if (slot < 0 && ESP.getMaxAllocHeap() > 8192) {
      char id[16];
      if (!libSave(text, faUrl, id)) {
        strlcpy(libActive, id, sizeof libActive);
        prefs.putString("falib", libActive);
        prefs.remove("faurl");
        prefs.remove("fajson");
      }
    }
    if (faPick) {
      faPick = false;
      strlcpy(addonShow, faId, sizeof addonShow);
      saveConfig();
    } else if (faRotate) strlcpy(addonShow, faId, sizeof addonShow);   // not saved: taking turns would wear the flash out
    faRotate = false;
  }
  const uint32_t now = millis();
  if (faKind == FA_STATIC && now - faPushedAt > 30000) {
    JsonDocument show;
    if (!deserializeJson(show, faShow)) addonApply(show.as<JsonVariantConst>(), nullptr);
    faPushedAt = now;
  } else if (faKind == FA_FRAMES && now - faPushedAt >= 1000u / faFps) {
    xSemaphoreTake(addonLock, portMAX_DELAY);
    if (Addon *slot = addonSlotFor(faId)) {
      Addon next = {};
      next.used = true;
      strlcpy(next.id, faId, sizeof next.id);
      strlcpy(next.name, faName, sizeof next.name);
      next.at = now;
      next.ttlMs = 10000;
      next.kind = ADDON_FRAME;
      memcpy(next.pixels, faFrames[faFrameAt], sizeof next.pixels);
      *slot = next;
    }
    xSemaphoreGive(addonLock);
    faFrameAt = (faFrameAt + 1) % faFrameCount;
    faPushedAt = now;
  } else if (faKind == FA_FILAMENT && now - faPushedAt >= 1000) {
    faPushedAt = now;
    const int tray = printerFresh() ? filLoadedTray() : -1;
    const FilamentTray *loaded = tray >= 0 ? filFind(tray) : nullptr;
    const FilamentTray *show = loaded ? loaded : filLast.tray != -1 ? &filLast : nullptr;
    if (!show) { faError = "Waiting for the printer to say which filament it has (from its AMS or CFS, or Spoolman)"; return; }
    faError = "";
    /* An LED cannot shine black: a black or near-black filament is shown as a dim grey rather than as nothing. */
    uint32_t colour = show->colour;
    const uint8_t r = colour >> 16, g = colour >> 8, b = colour;
    if (max(r, max(g, b)) < 40) colour = 0x303030;
    xSemaphoreTake(addonLock, portMAX_DELAY);
    if (Addon *slot = addonSlotFor(faId)) {
      Addon next = {};
      next.used = true;
      strlcpy(next.id, faId, sizeof next.id);
      strlcpy(next.name, faName, sizeof next.name);
      next.at = now;
      next.ttlMs = 10000;
      next.kind = ADDON_LOOK;
      /* What is loaded now in the add-on's own effect; between prints, the last one used, breathing slowly. */
      next.look = loaded ? Look(colour, faFilEffect, faFilSpeed) : Look(colour, FX_BREATHE, 15);
      next.fill = 100;
      *slot = next;
    }
    xSemaphoreGive(addonLock);
  } else if (faKind == FA_PRINTER && now - faPushedAt >= 2000) {
    faPushedAt = now;
    const bool fresh = printerFresh();
    const bool printing = fresh && (!strcmp(prGcode, "RUNNING") || !strcmp(prGcode, "PAUSE") || !strcmp(prGcode, "PREPARE"));
    float fill = NAN;
    uint32_t colour = faColour;
    bool duringPrint = false;
    const char *why = "";
    if (!fresh) why = "Waiting for the bar's own link to the printer (Printer section)";
    else if (faReading == PRD_REMAIN) {
      const int tray = filLoadedTray();
      const FilamentTray *t = tray >= 0 ? filFind(tray) : nullptr;
      if (!t) why = "Waiting for the printer to say which spool is loaded";
      else if (t->remain < 0) why = "Nothing says how much is left on the loaded spool: it takes a Bambu spool with its tag, a Creality CFS, or Spoolman";
      else {
        fill = t->remain;
        faValue = t->remain;
        if (!faColourSet) { colour = t->colour; if (max(colour >> 16 & 255, max(colour >> 8 & 255, colour & 255)) < 40) colour = 0x303030; }
      }
    } else if (faReading == PRD_HUMIDITY) {
      /* The AMS that feeds the loaded spool, or the first one heard. */
      const int tray = filLoadedTray();
      const int unit = tray < 0 || tray >= 254 ? -1 : tray >= 128 ? tray : tray / 4;
      const AmsUnit *u = nullptr;
      for (int i = 0; i < amsCount; i++) if (amsUnits[i].id == unit) u = &amsUnits[i];
      if (!u && amsCount) u = &amsUnits[0];
      if (!u || (u->raw < 0 && u->level < 1)) why = "Waiting for a humidity reading (from an AMS or CFS, or a filament dryer's sensor in Klipper)";
      else {
        /* The meter is dampness: full is wet. The percentage where the AMS sends one, else its level (1 wet to 5 dry). */
        if (u->raw >= 0) { fill = constrain((u->raw - faMin) / (faMax - faMin) * 100, 0.0f, 100.0f); faValue = u->raw; faUnit = "% humidity"; }
        else { fill = (5 - u->level) * 25.0f; faValue = u->level; faUnit = "level (5 is driest)"; }
        if (!faColourSet) colour = fill < 40 ? 0x22C55E : fill < 70 ? 0xF59E0B : 0xEF4444;
      }
    } else if (faReading == PRD_TIMELEFT) {
      duringPrint = true;
      const int left = prTimeLeft;
      if (!printing || left < 0) { faTotal = 0; why = printing ? "Waiting for the printer's time estimate" : ""; }
      else {
        if (left > faTotal) faTotal = left;
        fill = faTotal > 0 ? left / faTotal * 100 : 100;
        faValue = left;
      }
    } else if (faReading == PRD_HEATING) {
      duringPrint = true;
      /* How far the nozzle and bed are from room temperature to their targets; the slower one decides. Shown only while something heats. */
      float part = 2, n = prNozzle, nt = prNozzleTarget, b = prBed, bt = prBedTarget;
      if (!isnan(n) && !isnan(nt) && nt > 40 && n < nt - 2) part = min(part, (n - 25) / (nt - 25));
      if (!isnan(b) && !isnan(bt) && bt > 30 && b < bt - 2) part = min(part, (b - 25) / (bt - 25));
      if (part < 2) { fill = constrain(part * 100, 0.0f, 100.0f); faValue = fill; }
    } else {
      duringPrint = true;
      const float c = prChamber;
      if (isnan(c) || c <= 0) why = "This printer does not report a chamber temperature: it needs a sensor there";
      else if (printing) {
        faValue = c;
        const float goal = chamberGoal();
        /* A chamber heater that is off means nothing is warming up (PLA, PETG): the bar stays with the print. A printer
           that has no such heater, or does not say, warms its chamber with the bed alone, and shows it all through the print. One with a heater fills up to what the heater is set to, and is done once there. */
        const float top = goal > faMin ? goal : faMax;
        if (!chamberHeaterOff() && !chamberWarm(goal)) fill = constrain((c - faMin) / (top - faMin) * 100, 0.0f, 100.0f);
      }
    }
    faError = why;
    if (isnan(fill)) return;
    xSemaphoreTake(addonLock, portMAX_DELAY);
    if (Addon *slot = addonSlotFor(faId)) {
      Addon next = {};
      next.used = true;
      strlcpy(next.id, faId, sizeof next.id);
      strlcpy(next.name, faName, sizeof next.name);
      next.at = now;
      next.ttlMs = 10000;   // goes as soon as the reading does: heating done, print over
      next.kind = ADDON_METERS;
      next.meterCount = 1;
      next.meterValue[0] = fill;
      next.meterColour[0] = colour;
      next.duringPrint = duringPrint;
      *slot = next;
    }
    xSemaphoreGive(addonLock);
  } else if (faKind == FA_MAINT && now - faPushedAt >= 2000) {
    faPushedAt = now;
    const float done = (printSeconds - maintFrom) / 3600.0f;
    faValue = done;
    faError = "";
    if (done < faMaintHours) return;   // nothing to say until it is due
    xSemaphoreTake(addonLock, portMAX_DELAY);
    if (Addon *slot = addonSlotFor(faId)) {
      Addon next = {};
      next.used = true;
      strlcpy(next.id, faId, sizeof next.id);
      strlcpy(next.name, faName, sizeof next.name);
      next.at = now;
      next.ttlMs = 10000;
      next.kind = ADDON_LOOK;
      next.look = Look(faColour, FX_BREATHE, 20);
      next.fill = 100;
      *slot = next;
    }
    xSemaphoreGive(addonLock);
  } else if (faKind == FA_COUNTDOWN && now - faPushedAt >= 1000) {
    faPushedAt = now;
    /* Its dates are local times, so nothing is shown until the clock and zone are known: a guess would be off by hours. */
    if (!timeKnown()) { faError = "Waiting for the clock"; return; }
    const time_t t = time(nullptr);
    const bool done = t >= faCdTo;
    if (done && t >= faCdTo + (time_t)faCdDoneHours * 3600) { faError = ""; return; }  // finished and celebrated: the bar goes back to the printer
    faError = "";
    xSemaphoreTake(addonLock, portMAX_DELAY);
    if (Addon *slot = addonSlotFor(faId)) {
      Addon next = {};
      next.used = true;
      strlcpy(next.id, faId, sizeof next.id);
      strlcpy(next.name, faName, sizeof next.name);
      next.at = now;
      next.ttlMs = 10000;
      if (done) {
        next.kind = ADDON_LOOK;
        next.look = Look(faColour, faCdDone, 50);
        next.fill = 100;
      } else {
        // What is left, as a meter that empties: full when it was set, empty at the moment it ends.
        next.kind = ADDON_METERS;
        next.meterCount = 1;
        next.meterValue[0] = constrain((float)(faCdTo - t) / (float)(faCdTo - faCdFrom) * 100.0f, 0.0f, 100.0f);
        next.meterColour[0] = faColour;
      }
      *slot = next;
    }
    xSemaphoreGive(addonLock);
  } else if (faKind == FA_SOURCE) {
    if ((!faFetchedAt || now - faFetchedAt >= faEveryMs) && (!faTriedAt || now - faTriedAt > 30000) && WiFi.status() == WL_CONNECTED && timeKnown()) {
      faTriedAt = now;
      float value;
      if (faFetchValue(value)) { faValue = value; faFetchedAt = now; faError = ""; }
    }
    /* Shown for as long as the reading is at most three fetches old (two minutes at least), by pushing it again every 15 s for that long. The slot's own lifetime cannot say this: it stops at an hour, and a meter read every half hour asked for an hour and a half and was refused every time (Air quality never appeared, 0.7.11). */
    if (!isnan(faValue) && now - faPushedAt > 15000 && now - faFetchedAt < max<uint32_t>(120000, faEveryMs * 3)) {
      JsonDocument show;
      show["id"] = faId;
      show["name"] = faName;
      show["ttl"] = 120;
      JsonObject meter = show["meters"].to<JsonArray>().add<JsonObject>();
      meter["value"] = constrain((faValue - faMin) / (faMax - faMin) * 100.0f, 0.0f, 100.0f);
      char colour[8];
      snprintf(colour, sizeof colour, "#%06lX", (unsigned long)faColour);
      meter["colour"] = colour;
      addonApply(show.as<JsonVariantConst>(), nullptr);
      faPushedAt = now;
    }
  }
}

/* Installing a new release by itself, for an owner who turned that on: only between the times the owner set (2 to 5
   at night unless changed; the window may run past midnight, and the same time twice means any time) by the bar's
   clock, only while nothing is printing (an install restarts the bar), never while a new version is still on trial,
   and never while the stock firmware is in the other slot: an update writes over it, so the first one is always the
   owner's own, after the page has offered to save a copy. A release that will not start is undone by the trial. */
static bool updOtherIsStock() {
  const esp_partition_t *other;
  esp_app_desc_t desc;
  if (!otherSlot(other, desc)) return false;
  return !slotIsPanda(other, desc);
}
static bool updMayInstallNow() {
  if (!updSelf || updPhase != UPD_AVAILABLE || onTrial || !timeKnown() || fleetRunning()) return false;
  const int m = minutesNow();
  if (updFrom != updTo && !(updFrom < updTo ? (m >= updFrom && m < updTo) : (m >= updFrom || m < updTo))) return false;
  const uint8_t st = stateNow;
  if (!(st == ST_IDLE || st == ST_READY || st == ST_FINISHED || st == ST_OFFLINE || st == ST_OFF)) return false;
  return !updOtherIsStock();
}

/* ------------------------------------------- updating every bar at once -- */

/*
 * One bar's page updates the others too (1.7.19). This bar looks for the bars on its network, asks each what it runs and
 * whether it can be updated, and the page shows that as a list to tick. Then, one bar at a time: it asks the bar to
 * install the release as that bar's own Install button does, and waits until the bar is back on the new version and past
 * its trial before starting the next. The first failure ends the run, so a bad release stops at one bar. This bar goes last, as
 * its own restart ends the run.
 *
 * Each bar still downloads the release from GitHub and checks it itself. What is asked of it is what its page already
 * asks (GET /api/status, POST /api/update), so bars on earlier versions take part, and nothing new is open on the
 * network: a bar with another page password turns this one away, as it does any stranger.
 *
 * A bar that still has other firmware than Panda State in its other slot is left out, as in updMayInstallNow: the update
 * would write over it, and only that bar's own page offers to save a copy.
 *
 * All of it runs in groupTask, a step at a time, so linked bars are kept in step meanwhile.
 */
enum FleetPhase : uint8_t { FL_IDLE, FL_LOOKING, FL_READY, FL_RUNNING, FL_DONE, FL_STOPPED };
static const char *FLEET_NAMES[] = {"idle", "looking", "ready", "running", "done", "stopped"};
enum FleetBarState : uint8_t { FB_ASKING, FB_CURRENT, FB_CAN, FB_STOCK, FB_TRIAL, FB_AWAY, FB_LOCKED, FB_QUEUED, FB_INSTALLING, FB_RESTARTING, FB_DONE, FB_FAILED, FB_NOTSTARTED };
static const char *FLEET_BAR_NAMES[] = {"asking", "current", "can", "stock", "trial", "away", "locked", "queued", "installing", "restarting", "done", "failed", "notstarted"};
struct FleetBar { char id[14]; char version[24]; char why[90]; uint8_t state; uint8_t percent; bool printing; };
static const int FLEET_MAX = KNOWN_MAX + GROUP_MAX;
static FleetBar *fleet = nullptr;              // made when first used: most owners have one bar
static volatile int fleetCount = 0;
static volatile uint8_t fleetPhase = FL_IDLE;
static volatile bool fleetLookWanted = false, fleetStopWanted = false;
static volatile bool fleetSelf = false;        // this bar too, once the others are done
static int fleetAt = -1;                       // the bar being updated
static uint32_t fleetAskedAt = 0, fleetHeardAt = 0, fleetPollAt = 0, fleetFoundAt = 0;
static bool fleetBusySeen = false;             // that bar has been seen at work since it was asked, so a "failed" it shows is about this try
static char fleetMsg[160] = "";
static char fleetTo[24] = "";                  // the version this run is about: a release that comes out meanwhile changes nothing
static const uint32_t FLEET_BAR_MS = 900000, FLEET_BACK_MS = 420000;   // longest for one bar altogether, and for it to come back from its restart (two minutes of trial, and the way back)

static bool fleetRunning() { return fleetPhase == FL_RUNNING; }
/* What another bar says of itself, and no more of it kept than is needed: its whole status is several KB. */
struct FleetAnswer { char id[14]; char version[24]; char phase[14]; char why[90]; uint8_t percent; bool trial, stock, printing, leading; };
static int fleetAsk(const char *ip, FleetAnswer &a) {
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(6000);
  http.useHTTP10(true);   // read as it arrives, which a chunked answer would garble
  if (!http.begin(net, String("http://") + ip + "/api/status")) return -1;
  if (pagePwHash[0]) http.addHeader("X-Bar-Key", pagePwHash);
  int code = http.GET();
  if (code == 200) {
    JsonDocument filter, doc;
    for (const char *k : {"id", "version", "onTrial", "state"}) filter[k] = true;
    for (const char *k : {"phase", "percent", "message"}) filter["update"][k] = true;
    filter["otherSlot"]["ours"] = true;
    filter["fleet"]["phase"] = true;
    if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) code = -2;
    else {
      memset(&a, 0, sizeof a);
      strlcpy(a.id, doc["id"] | "", sizeof a.id);
      strlcpy(a.version, doc["version"] | "", sizeof a.version);
      strlcpy(a.phase, doc["update"]["phase"] | "", sizeof a.phase);
      strlcpy(a.why, doc["update"]["message"] | "", sizeof a.why);
      a.percent = doc["update"]["percent"] | 0;
      a.trial = doc["onTrial"] | false;
      a.stock = doc["otherSlot"]["ours"].is<bool>() && !doc["otherSlot"]["ours"].as<bool>();
      a.leading = !strcmp(doc["fleet"]["phase"] | "", "running");
      const char *st = doc["state"] | "";
      a.printing = !strcmp(st, "printing") || !strcmp(st, "paused") || !strcmp(st, "preparing");
    }
  }
  http.end();
  return code;
}
/* The name and last address of a bar, from the linked bars or the ones found. */
static bool fleetWhere(const char *id, char *ip, size_t ipSize, char *name, size_t nameSize) {
  groupLockTake();
  const int k = knownAt(id), p = peerAt(id);
  const char *foundIp = k >= 0 && (knownBars[k].here || p < 0) ? knownBars[k].ip : p >= 0 ? peers[p].ip : "";
  if (ip) strlcpy(ip, foundIp, ipSize);
  if (name) strlcpy(name, k >= 0 && knownBars[k].name[0] ? knownBars[k].name : p >= 0 ? peers[p].name : id, nameSize);
  const bool have = foundIp[0];
  groupLockGive();
  return have;
}
static void fleetAdd(const char *id) {
  if (!id[0] || !strcmp(id, barId()) || fleetCount >= FLEET_MAX) return;
  for (int i = 0; i < fleetCount; i++) if (!strcmp(fleet[i].id, id)) return;
  FleetBar &b = fleet[fleetCount];
  memset(&b, 0, sizeof b);
  strlcpy(b.id, id, sizeof b.id);
  fleetCount = fleetCount + 1;
}
/* One bar looked at: what it runs, and whether it can be updated from here. */
static void fleetJudge(FleetBar &b) {
  char ip[16];
  FleetAnswer a;
  b.why[0] = 0;
  const int code = fleetWhere(b.id, ip, sizeof ip, nullptr, 0) ? fleetAsk(ip, a) : -1;
  if (code == 401) { b.state = FB_LOCKED; return; }
  if (code != 200 || strcmp(a.id, b.id)) { b.state = FB_AWAY; return; }   // no answer, or another device has its address now
  strlcpy(b.version, a.version, sizeof b.version);
  b.printing = a.printing;
  b.state = !versionNewer(fleetTo, a.version) ? FB_CURRENT : a.stock ? FB_STOCK : a.trial ? FB_TRIAL : FB_CAN;
}
static void fleetLook() {
  fleetPhase = FL_LOOKING;
  fleetMsg[0] = 0;
  if (!fleet) fleet = (FleetBar *)calloc(FLEET_MAX, sizeof(FleetBar));
  if (!fleet) { strlcpy(fleetMsg, "Not enough memory just now. Try again in a minute.", sizeof fleetMsg); fleetPhase = FL_STOPPED; return; }
  fleetCount = 0;
  /* GitHub first, through the updater's own task: without the newest version there is nothing to compare with. */
  for (int i = 0; i < 100 && updPhase == UPD_CHECKING; i++) vTaskDelay(pdMS_TO_TICKS(500));
  if (updPhase == UPD_DOWNLOADING || updPhase == UPD_DONE) { strlcpy(fleetMsg, "This bar is installing an update.", sizeof fleetMsg); fleetPhase = FL_STOPPED; return; }
  updPhase = UPD_CHECKING;
  updWant = 1;
  barScanning = true; barsLook(); barScanning = false; barScanDone = true;
  for (int i = 0; i < 200 && updPhase == UPD_CHECKING; i++) vTaskDelay(pdMS_TO_TICKS(500));
  if (updPhase != UPD_CURRENT && updPhase != UPD_AVAILABLE) {
    snprintf(fleetMsg, sizeof fleetMsg, "GitHub could not be asked for the newest version. %s", updPhase == UPD_FAILED ? updMessage.c_str() : "");
    fleetPhase = FL_STOPPED;
    return;
  }
  strlcpy(fleetTo, updLatest, sizeof fleetTo);
  groupLockTake();
  for (int i = 0; i < knownCount; i++) fleetAdd(knownBars[i].id);
  for (int i = 0; i < peerCount; i++) fleetAdd(peers[i].id);
  groupLockGive();
  for (int i = 0; i < fleetCount; i++) fleetJudge(fleet[i]);
  fleetPhase = FL_READY;
}
/* The end of a run: what was not reached says so, and the reason is kept in words. */
static void fleetEnd(uint8_t phase, const char *why) {
  for (int i = 0; i < fleetCount; i++) if (fleet[i].state == FB_QUEUED) fleet[i].state = FB_NOTSTARTED;
  strlcpy(fleetMsg, why, sizeof fleetMsg);
  fleetAt = -1;
  fleetPhase = phase;
  logLine("Update all: %s", why);
}
static void fleetFail(FleetBar &b, const char *why) {
  char name[BAR_NAME_MAX], text[sizeof fleetMsg];
  fleetWhere(b.id, nullptr, 0, name, sizeof name);
  b.state = FB_FAILED;
  strlcpy(b.why, why, sizeof b.why);
  logLine("Update all: %s failed: %s", name, why);
  snprintf(text, sizeof text, "Stopped there. Nothing was changed on the bars after it.");
  fleetEnd(FL_STOPPED, text);
}
/* The next one in line, or the end: then this bar itself, if it was asked for. */
static void fleetNext() {
  fleetAt = -1;
  if (fleetStopWanted) { fleetStopWanted = false; return fleetEnd(FL_STOPPED, "Stopped, as you asked."); }
  for (int i = 0; i < fleetCount && fleetAt < 0; i++) if (fleet[i].state == FB_QUEUED) fleetAt = i;
  if (fleetAt < 0) {
    int done = 0;
    for (int i = 0; i < fleetCount; i++) done += fleet[i].state == FB_DONE;
    char text[sizeof fleetMsg];
    const bool self = fleetSelf && updPhase == UPD_AVAILABLE && !onTrial && !updOtherIsStock();
    if (done) snprintf(text, sizeof text, "%d other bar%s updated to %s.", done, done == 1 ? "" : "s", fleetTo + (fleetTo[0] == 'v'));
    else strlcpy(text, self ? "The other bars had nothing to install." : "Nothing to install.", sizeof text);
    fleetEnd(FL_DONE, text);
    if (self) { prefs.putString("fleetsaid", text); updWant = 2; }   // said again after this bar's own restart
    return;
  }
  FleetBar &b = fleet[fleetAt];
  char ip[16], name[BAR_NAME_MAX];
  FleetAnswer a;
  /* Asked afresh: it may have been updated, or have started a run of its own, since the list was made. */
  fleetWhere(b.id, ip, sizeof ip, name, sizeof name);
  const int code = fleetAsk(ip, a);
  if (code != 200 || strcmp(a.id, b.id)) return fleetFail(b, code == 401 ? "Its page password differs" : "It stopped answering");
  if (!versionNewer(fleetTo, a.version)) { strlcpy(b.version, a.version, sizeof b.version); b.state = FB_CURRENT; fleetAt = -1; return; }
  if (a.stock) { b.state = FB_STOCK; fleetAt = -1; return; }
  if (a.leading) return fleetFail(b, "It is updating bars itself");
  String reply;
  const String body = "{\"install\":true}";
  if (strcmp(a.phase, "downloading") && groupHttp(ip, "/api/update", &body, reply) != 200) return fleetFail(b, "It would not start the update");
  logLine("Update all: %s, %s to %s", name, a.version, fleetTo);
  b.state = FB_INSTALLING;
  b.percent = 0;
  fleetAskedAt = fleetHeardAt = fleetFoundAt = millis();
  fleetPollAt = millis() + 2000;
  fleetBusySeen = !strcmp(a.phase, "downloading");
}
/* Following the bar that was asked, every two seconds, through its download, its restart and its trial. */
static void fleetFollow() {
  if ((int32_t)(millis() - fleetPollAt) < 0) return;
  FleetBar &b = fleet[fleetAt];
  char ip[16];
  FleetAnswer a;
  fleetWhere(b.id, ip, sizeof ip, nullptr, 0);
  const int code = fleetAsk(ip, a);
  fleetPollAt = millis() + 2000;
  if (code == 200 && !strcmp(a.id, b.id)) {
    fleetHeardAt = millis();
    strlcpy(b.version, a.version, sizeof b.version);
    if (!versionNewer(fleetTo, a.version)) {
      if (a.trial) b.state = FB_RESTARTING;
      else { b.state = FB_DONE; b.percent = 100; fleetAt = -1; return; }
    } else if (b.state == FB_RESTARTING) {
      if (!strcmp(a.phase, "downloading")) b.state = FB_INSTALLING;   // it only missed a question near the end
      else if (strcmp(a.phase, "installed")) return fleetFail(b, "The new version did not start properly there, so it went back to the one before");
    } else if (!strcmp(a.phase, "downloading") || !strcmp(a.phase, "checking")) { fleetBusySeen = true; if (a.phase[0] == 'd') b.percent = a.percent; }
    else if (!strcmp(a.phase, "installed")) { b.state = FB_RESTARTING; b.percent = 100; }
    else if (!strcmp(a.phase, "failed") && (fleetBusySeen || millis() - fleetAskedAt > 45000)) return fleetFail(b, a.why[0] ? a.why : "The update failed");
    /* Back on the old version without "installed" having been seen: the restart fell between two looks. */
    else if (!strcmp(a.phase, "idle") && fleetBusySeen) return fleetFail(b, "It restarted without the new version");
    else if (!fleetBusySeen && millis() - fleetAskedAt > 90000) return fleetFail(b, "It did not start the update");
    else if (!strcmp(a.phase, "current")) return fleetFail(b, "It says it is on the newest version already");
  } else if (code == 401) return fleetFail(b, "Its page password differs");
  else {
    if (b.percent >= 95) b.state = FB_RESTARTING;
    /* A bar can come back at another address. */
    if (millis() - fleetHeardAt > 45000 && millis() - fleetFoundAt > 60000) { fleetFoundAt = millis(); groupFind(); }
    if (millis() - fleetHeardAt > FLEET_BACK_MS) return fleetFail(b, "It has not come back. Check that bar before trying again");
  }
  if (millis() - fleetAskedAt > FLEET_BAR_MS) fleetFail(b, "It took too long");
}
static void fleetTick() {
  if (fleetLookWanted) { if (!fleetRunning()) fleetLook(); fleetLookWanted = false; }
  if (fleetRunning()) { if (fleetAt < 0) fleetNext(); else fleetFollow(); }
}
static void fleetToJson(JsonDocument &doc) {
  JsonObject f = doc["fleet"].to<JsonObject>();
  f["phase"] = fleetLookWanted ? FLEET_NAMES[FL_LOOKING] : FLEET_NAMES[fleetPhase];
  if (fleetPhase == FL_IDLE && !fleetMsg[0]) return;
  f["message"] = fleetMsg;
  f["latest"] = fleetTo;
  f["self"] = (bool)fleetSelf;
  f["stopping"] = (bool)fleetStopWanted;
  if (fleetPhase == FL_IDLE || fleetPhase == FL_LOOKING) return;
  JsonArray list = f["bars"].to<JsonArray>();
  for (int i = 0; i < fleetCount; i++) {
    const FleetBar &b = fleet[i];
    char ip[16], name[BAR_NAME_MAX];
    fleetWhere(b.id, ip, sizeof ip, name, sizeof name);
    JsonObject one = list.add<JsonObject>();
    one["id"] = b.id; one["name"] = name; one["ip"] = ip; one["version"] = b.version;
    one["state"] = FLEET_BAR_NAMES[b.state];
    if (b.printing) one["printing"] = true;
    if (b.state == FB_INSTALLING) one["percent"] = b.percent;
    if (b.why[0]) one["why"] = b.why;
  }
}
/* POST /api/update/all: {look:true}, then {install:true, bars:[ids], self:true} (no bars: every one that can), {stop:true} after the bar at hand. */
static void handleFleet() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (doc["stop"].as<bool>()) {
    if (!fleetRunning()) return sendResult(false, "Nothing is being updated");
    fleetStopWanted = true;
    return sendResult(true, "Stopping after this bar");
  }
  if (fleetRunning()) return sendResult(false, "Already updating the bars");
  if (fleetLookWanted || fleetPhase == FL_LOOKING) return doc["look"].as<bool>() ? sendResult(true) : sendResult(false, "Still looking for bars");
  if (updPhase == UPD_DOWNLOADING || updPhase == UPD_DONE) return sendResult(false, "This bar is installing an update");
  if (onTrial) return sendResult(false, TRIAL_NO_UPDATE);
  if (doc["look"].as<bool>()) {
    fleetMsg[0] = 0;
    fleetLookWanted = true;
    return sendResult(true);
  }
  if (!doc["install"].as<bool>()) return sendResult(false, "Send look, install or stop");
  if (fleetPhase != FL_READY) return sendResult(false, "Look for the bars first");
  JsonArrayConst picked = doc["bars"].as<JsonArrayConst>();
  const bool all = doc["bars"].isNull();
  int queued = 0;
  for (int i = 0; i < fleetCount; i++) {
    bool want = all;
    for (JsonVariantConst id : picked) if (!strcmp(id | "", fleet[i].id)) want = true;
    if (want && fleet[i].state == FB_CAN) queued++; else want = false;
    if (want) fleet[i].state = FB_QUEUED;
  }
  const bool self = (doc["self"] | all) && updPhase == UPD_AVAILABLE;
  if (self && updOtherIsStock()) {
    for (int i = 0; i < fleetCount; i++) if (fleet[i].state == FB_QUEUED) fleet[i].state = FB_CAN;
    return sendResult(false, "This bar still keeps the firmware it had before. Do its first update with Install, after saving a copy.");
  }
  if (!queued && !self) return sendResult(false, "There is nothing to install on those");
  fleetSelf = self;
  fleetStopWanted = false;
  fleetAt = -1;
  fleetMsg[0] = 0;
  fleetPhase = FL_RUNNING;
  sendResult(true);
}

static void onlineTask(void *) {
  uint32_t onlineSince = 0;
  uint32_t wantSince = 0;      // when the page's request for a check or an install was first seen
  uint32_t dailyTriedAt = 0;   // when the daily look was last tried, answered or not
  for (;;) {
    const bool online = WiFi.status() == WL_CONNECTED;
    if (!online) onlineSince = 0;
    else if (!onlineSince) onlineSince = millis();

    /* A request made before the clock is set waits for it (a few seconds after Wi-Fi), rather than failing on the certificate. Not without end: where the time cannot be had at all it says so after half a minute, and the add-ons below are kept going meanwhile. */
    if (!updWant) wantSince = 0;
    else if (!wantSince) wantSince = millis() | 1;
    const bool waitingForClock = updWant && online && !timeKnown();
    if (waitingForClock && millis() - wantSince > 30000) {
      updWant = 0;
      updMessage = "The bar has not been able to get the time, which it needs before it can trust GitHub's answer";
      updPhase = UPD_FAILED;
    }
    if (!waitingForClock) {
      if (updWant == 1) { updWant = 0; if (online) updCheck(); else { updMessage = "Not on Wi-Fi"; updPhase = UPD_FAILED; } }
      if (updWant == 2) { updWant = 0; if (online) updInstall(); else { updMessage = "Not on Wi-Fi"; updPhase = UPD_FAILED; } }
    }
    /* Once a day, a couple of minutes after joining Wi-Fi: only to say on the page that there is one. */
    if (updAuto && online && timeKnown() && onlineSince && millis() - onlineSince > 120000 && updPhase != UPD_DOWNLOADING
        && (!updCheckedAt || millis() - updCheckedAt > 86400000UL) && (!dailyTriedAt || millis() - dailyTriedAt > 3600000UL)) {
      /* When it was tried, kept apart from when GitHub last answered: a look that fails is tried again in an hour. With only the answer's time to go by, one failed look after a good one was repeated on every pass, each of them dropping the printer link to make room (0.7.11). */
      dailyTriedAt = millis() | 1;
      updCheck();
    }
    /* The usage count, if the owner said yes: once a day, a few minutes after joining Wi-Fi; a failed send is tried
       again in an hour. A "no" is passed on once, then the random ID is let go. */
    {
      static uint32_t countSentAt = 0, countTriedAt = 0;
      static const uint32_t countDelay = 180000 + esp_random() % 3420000;   // 3 to 60 minutes after joining, different each start, so the time it arrives says nothing about the owner's day
      const bool forget = prefs.getBool("cforget", false);
      const bool on = prefs.getUChar("count", 0) == 1;
      if ((on || forget) && online && timeKnown() && onlineSince && millis() - onlineSince > countDelay && updPhase != UPD_DOWNLOADING
          && (forget || !countSentAt || millis() - countSentAt > 86400000UL) && (!countTriedAt || millis() - countTriedAt > 3600000UL)) {
        countTriedAt = millis() | 1;
        JsonDocument doc;
        if (forget) { doc["id"] = prefs.getString("cid", ""); doc["forget"] = true; }
        else countFields(doc.to<JsonObject>());
        String body;
        serializeJson(doc, body);
        int code;
        { Fetch f; code = f.post(COUNT_URL, body); }
        if (code == 200) {
          if (forget) { prefs.remove("cforget"); prefs.remove("cid"); countSentAt = 0; logLine("Usage count: this bar's record was deleted"); }
          else { countSentAt = millis() | 1; prefs.remove("cpend"); prefs.remove("ccount"); }
        } else logLine("Usage count: not sent this time (%d)", code);
      }
    }
    /* At most one try an hour, so a download that keeps failing is not repeated on every pass. */
    {
      static uint32_t selfTriedAt = 0;
      if (online && updPhase != UPD_DOWNLOADING && (!selfTriedAt || millis() - selfTriedAt > 3600000UL) && updMayInstallNow()) {
        selfTriedAt = millis() | 1;
        logLine("Update: installing %s by itself (turned on by the owner)", updLatest);
        updInstall();
      }
    }
    /* Taking turns: the next kept add-on in the list, from flash. Not while a print has the bar, unless add-ons show then too. */
    {
      static uint32_t turnAt = 0;
      const uint8_t st = stateNow;
      const bool mayShow = addonWhen == WHEN_ALWAYS || st == ST_IDLE || st == ST_READY || st == ST_FINISHED || st == ST_OFFLINE || st == ST_OFF;
      if (rotateCount >= 2 && libPart && mayShow && !faReload && millis() - turnAt >= addonEvery * 1000UL) {
        turnAt = millis();
        int at = -1;
        for (int i = 0; i < rotateCount; i++) if (!strcmp(addonRotate[i], libActive)) at = i;
        for (int n = 1; n <= rotateCount; n++) {
          const char *id = addonRotate[(at + n + rotateCount) % rotateCount];
          if (strcmp(id, libActive) && libFind(id) >= 0) {
            strlcpy(libActive, id, sizeof libActive);
            faRotate = true;
            faReload = true;
            faRetryAt = millis();
            break;
          }
        }
      }
    }
    if (!faReload || (int32_t)(millis() - faRetryAt) >= 0) faTick();
    vTaskDelay(pdMS_TO_TICKS(faKind == FA_FRAMES ? 20 : 250));
  }
}

/* What the page shows about the file add-on and about updates. */
static void onlineToJson(JsonDocument &doc) {
  /* The file add-on, if there is one: where it came from and how it is doing. */
  JsonObject file = doc["addonFile"].to<JsonObject>();
  file["from"] = faUrl.length() ? "store" : libActive[0] || prefs.isKey("fajson") ? "upload" : "";
  file["url"] = faUrl;
  file["id"] = faId;
  file["name"] = faName;
  file["author"] = faAuthor;
  file["description"] = faDesc;
  file["kind"] = FA_NAMES[faKind];
  file["loading"] = (bool)faReload;
  file["error"] = faError;
  if ((faKind == FA_SOURCE || faKind == FA_PRINTER || faKind == FA_MAINT) && !isnan(faValue)) file["value"] = faValue;
  if (faKind == FA_PRINTER || faKind == FA_MAINT) file["unit"] = faUnit;
  if (faKind == FA_MAINT) { file["every"] = faMaintHours; file["task"] = faTask; file["due"] = !isnan(faValue) && faValue >= faMaintHours; }
  if (faKind == FA_COUNTDOWN && timeKnown()) file["endsIn"] = (long)(faCdTo - time(nullptr));
  /* Every add-on kept on the bar, the running one among them. */
  JsonArray kept = doc["library"].to<JsonArray>();
  if (libPart) {
    xSemaphoreTake(libLock, portMAX_DELAY);
    for (int i = 0; i < LIB_SLOTS; i++) {
      if (!lib[i].used) continue;
      JsonObject one = kept.add<JsonObject>();
      one["id"] = lib[i].id;
      one["name"] = lib[i].name;
      one["url"] = lib[i].url;
      one["active"] = !strcmp(lib[i].id, libActive);
    }
    xSemaphoreGive(libLock);
  }
  doc["librarySlots"] = libPart ? LIB_SLOTS : 0;

  /* Updates from GitHub. */
  JsonObject upd = doc["update"].to<JsonObject>();
  upd["phase"] = UPD_NAMES[updPhase];
  upd["latest"] = updLatest;
  upd["percent"] = updPercent;
  upd["message"] = updMessage;
  upd["page"] = updPageUrl;
  upd["auto"] = updAuto;
  upd["self"] = updSelf;
  upd["from"] = clockText(updFrom);
  upd["to"] = clockText(updTo);
  upd["repo"] = UPDATE_REPO;
  if (updCheckedAt) upd["checkedAgo"] = (millis() - updCheckedAt) / 1000;
  else upd["checkedAgo"] = nullptr;
  fleetToJson(doc);
}

static void handleUpdateApi() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (!doc["auto"].isNull()) { updAuto = doc["auto"].as<bool>(); prefs.putBool("updauto", updAuto); }
  if (!doc["self"].isNull()) { updSelf = doc["self"].as<bool>(); prefs.putBool("updself", updSelf); }
  if (!doc["from"].isNull() || !doc["to"].isNull()) {
    uint16_t f = updFrom, t = updTo;
    if ((!doc["from"].isNull() && !parseClock(doc["from"].as<const char *>(), f)) || (!doc["to"].isNull() && !parseClock(doc["to"].as<const char *>(), t)))
      return sendResult(false, "Times are HH:MM, 24-hour");
    updFrom = f; updTo = t;
    prefs.putUShort("updfrom", updFrom); prefs.putUShort("updto", updTo);
  }
  if (doc["check"].as<bool>() && updPhase != UPD_CHECKING) updWant = 1;   // one already under way answers it
  if (doc["install"].as<bool>()) {
    if (updPhase == UPD_DOWNLOADING) return sendResult(false, "Already installing");
    if (onTrial) return sendResult(false, TRIAL_NO_UPDATE);
    if (fleetRunning()) return sendResult(false, "This bar is updating the others just now");
    updWant = 2;
  }
  sendResult(true);
}

static void handleAddonFile() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  {
    /* The server only: an owner's own address can carry a key in its path or query. */
    String where = doc["url"] | "";
    const int hostAt = where.indexOf("://");
    if (hostAt >= 0) { where = where.substring(hostAt + 3); const int end = where.indexOf('/'); if (end >= 0) where = where.substring(0, end); }
    logLine("Add-on file: %s%s", doc["remove"].as<bool>() ? "removed" : !doc["url"].isNull() ? "from " : "uploaded", doc["remove"].as<bool>() || doc["url"].isNull() ? "" : where.c_str());
  }
  if (doc["maintenanceDone"].as<bool>()) {
    maintFrom = printSeconds;
    prefs.putUInt("printsec", printSeconds);
    printSecondsSaved = printSeconds;
    if (prefs.putUInt("maintfrom", maintFrom) != sizeof(uint32_t)) return sendResult(false, "Marked done, but the bar could not save it: it will be lost on a restart");
    logLine("Maintenance marked done");
    return sendResult(true, "Done: the count starts again");
  }
  if (doc["remove"].as<bool>()) {
    /* With an id, that kept add-on; without one, the one running (as before the library). */
    const char *id = doc["id"] | "";
    const bool running = !*id || !strcmp(id, libActive) || !strcmp(id, faId);
    if (*id) {
      const int slot = libFind(id);
      if (slot < 0 && !running) return sendResult(false, "The bar does not have that add-on");
      libRemove(slot);
    } else libRemove(libActive[0] ? libFind(libActive) : -1);
    if (!running) return sendResult(true, "Removed");
    libActive[0] = 0;
    prefs.remove("falib");
    prefs.remove("faurl");
    prefs.remove("fajson");
    if (faId[0] && strcmp(addonShow, faId) == 0) { addonShow[0] = 0; saveConfig(); }
    faReload = true;
    faRetryAt = millis();
    return sendResult(true, "Removed");
  }
  /* Switching to an add-on the bar already keeps: nothing is downloaded. */
  if (!doc["use"].isNull()) {
    const char *id = doc["use"] | "";
    if (libFind(id) < 0) return sendResult(false, "The bar does not have that add-on: add it from the store");
    strlcpy(libActive, id, sizeof libActive);
    prefs.putString("falib", libActive);
    prefs.remove("faurl");
    prefs.remove("fajson");
    faInline = "";
    faPick = true;
    faFails = 0;
    faReload = true;
    faRetryAt = millis();
    return sendResult(true, "Loading");
  }
  if (!doc["url"].isNull()) {
    const String url = doc["url"] | "";
    if (!url.startsWith("https://") || url.length() > 300) return sendResult(false, "The add-on's address must start with https://");
    /* The copy the page hands over is checked like an upload, before the add-on there now is let go. (One fetched by the bar itself is checked when it arrives.) */
    if (!doc["file"].isNull()) {
      String text;
      serializeJson(doc["file"], text);
      if (const char *bad = faCheck(text)) return sendResult(false, bad);
    }
    faInline = "";
    String text;
    if (!doc["file"].isNull()) serializeJson(doc["file"], text);
    char id[16];
    /* The copy the page handed over goes straight into the library. One too big for a slot, or sent without a copy, is fetched by the bar from its address, and kept once it has it. */
    if (text.length() && sizeof(LibHead) + url.length() + text.length() <= LIB_SECTOR && libPart) {
      if (const char *bad = libSave(text, url, id)) return sendResult(false, bad);
      strlcpy(libActive, id, sizeof libActive);
      prefs.putString("falib", libActive);
      prefs.remove("faurl");
    } else {
      libActive[0] = 0;
      prefs.remove("falib");
      prefs.putString("faurl", url);
      if (text.length() <= FA_MAX_FETCH) faInline = text;  // too big: the bar fetches it itself, as before
    }
    prefs.remove("fajson");
  } else if (!doc["file"].isNull()) {
    String text;
    serializeJson(doc["file"], text);
    if (text.length() > FA_MAX_UPLOAD) return sendResult(false, "The file is over 4,000 characters; host it and use its address instead");
    /* Checked in full before it is kept, so a broken file never replaces a working one. */
    if (const char *bad = faCheck(text)) return sendResult(false, bad);
    /* Into the library; a write that fails leaves the add-on that was running carrying on. A bar with no library keeps it the old way, in the settings store, as before 0.7.18. */
    char id[16];
    if (const char *bad = libSave(text, "", id)) {
      if (libPart) return sendResult(false, bad);
      if (prefs.putBytes("fajson", text.c_str(), text.length()) != text.length()) return sendResult(false, "The bar has no room left to keep this file; host it and use its address instead");
      libActive[0] = 0;
      prefs.remove("falib");
      prefs.remove("faurl");
    } else {
      strlcpy(libActive, id, sizeof libActive);
      prefs.putString("falib", libActive);
      prefs.remove("faurl");
      prefs.remove("fajson");
    }
  } else {
    return sendResult(false, "Send url, file, use or remove");
  }
  faPick = true;
  faFails = 0;
  faReload = true;
  faRetryAt = millis();
  sendResult(true, "Loading");
}

/* -------------------------------------------------- Home Assistant -- */

/**
 * Home Assistant over MQTT, with discovery: point the bar at the broker
 * Home Assistant already uses (the Mosquitto add-on, usually) and a device
 * appears with no YAML. It carries:
 *  - a light: on/off, brightness, colour and effect. A colour or effect chosen
 *    there holds the bar until "Follow the printer" is picked again; off
 *    darkens it whatever else is going on.
 *  - sensors: what the bar is showing, the print's progress, Wi-Fi signal.
 *  - a Mode select (P2 only: Music needs its microphone).
 * And it listens on <base>/state/set for the same JSON as POST /api/state, so
 * an automation can drive the bar like any other controller.
 *
 * Plain MQTT on the LAN (port 1883 by default), user and password optional:
 * the same trust as the rest of this page. The password is never sent back.
 */
static bool haOn = false;
static String haHost, haUser, haPass, haPrefix = "homeassistant";
static uint16_t haPort = 1883;
static SemaphoreHandle_t haLock;               // the settings above, written by the page, read by the task
static volatile bool haRestart = false;
static volatile bool haConnected = false;
static volatile bool haResend = false;         // Home Assistant restarted: send discovery again
static char haError[48] = "";
static String haId, haBase;
static String haLivePrefix = "homeassistant";   // the prefix of the connection that is up; only the task touches it
static const char *HA_FOLLOW = "Follow the printer";

static void haLoad() {
  haOn = prefs.getBool("haon", false);
  haHost = prefs.getString("hahost", "");
  haPort = prefs.getUShort("haport", 1883);
  haUser = prefs.getString("hauser", "");
  haPass = prefs.getString("hapass", "");
  haPrefix = prefs.getString("haprefix", "homeassistant");
  while (haPrefix.endsWith("/")) haPrefix.remove(haPrefix.length() - 1);   // one saved before the page took them off
  if (!haPrefix.length()) haPrefix = "homeassistant";
  char id[20];
  snprintf(id, sizeof id, "panda_%06x", (uint32_t)(ESP.getEfuseMac() >> 24) & 0xFFFFFF);
  haId = id;
  haBase = String("panda/") + id;
}

static void haMessage(char *topicText, byte *payload, unsigned int length) {
  const String topic(topicText);
  if (topic == haLivePrefix + "/status") {
    if (length == 6 && !memcmp(payload, "online", 6)) haResend = true;
    return;
  }
  if (topic == haBase + "/mode/set") {
    String value; value.reserve(length);
    for (unsigned i = 0; i < length; i++) value += (char)payload[i];
    JsonDocument doc;
    doc["mode"] = value;
    if (!applyConfig(doc.as<JsonVariantConst>())) saveConfig();
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;
  if (topic == haBase + "/state/set") { applyPushedState(doc.as<JsonVariantConst>()); return; }
  if (topic != haBase + "/light/set") return;
  if (!doc["state"].isNull()) haOff = strcmp(doc["state"] | "ON", "OFF") == 0;
  if (!doc["brightness"].isNull()) { brightness = constrain(doc["brightness"].as<int>(), 0, 100); saveConfig(); }
  if (!doc["color"].isNull()) {
    haLook.colour = ((uint32_t)constrain(doc["color"]["r"] | 0, 0, 255) << 16) | ((uint32_t)constrain(doc["color"]["g"] | 0, 0, 255) << 8) | constrain(doc["color"]["b"] | 0, 0, 255);
    haManual = true;
  }
  if (!doc["effect"].isNull()) {
    const char *effect = doc["effect"] | "";
    if (!strcmp(effect, HA_FOLLOW)) haManual = false;
    else {
      const int fx = findName(FX_NAMES, FX_COUNT, effect);
      if (fx >= 0) { haLook.effect = fx; haManual = true; }
    }
  }
}

/* One entity's discovery record. */
static void haAnnounce(PubSubClient &mq, const char *component, const char *object, JsonDocument &config) {
  config["uniq_id"] = haId + "_" + object;
  config["obj_id"] = haId + "_" + object;
  config["avty_t"] = haBase + "/status";
  JsonObject dev = config["dev"].to<JsonObject>();
  dev["ids"].to<JsonArray>().add(haId);
  dev["name"] = barName[0] ? barName : boardName();   // the owner's name for it, else the board, as before
  dev["mf"] = "BIQU hardware, custom firmware";
  dev["mdl"] = boardName();
  dev["sw"] = FW_VERSION;
  dev["cu"] = "http://" + WiFi.localIP().toString() + "/";
  String text;
  serializeJson(config, text);
  mq.publish((haLivePrefix + "/" + component + "/" + haId + "/" + object + "/config").c_str(), text.c_str(), true);
}

static void haDiscovery(PubSubClient &mq) {
  {
    JsonDocument c;
    c["name"] = nullptr;   // the light is the device itself
    c["schema"] = "json";
    c["cmd_t"] = haBase + "/light/set";
    c["stat_t"] = haBase + "/light/state";
    c["brightness"] = true;
    c["brightness_scale"] = 100;
    c["supported_color_modes"].to<JsonArray>().add("rgb");
    c["effect"] = true;
    JsonArray list = c["effect_list"].to<JsonArray>();
    list.add(HA_FOLLOW);
    for (int i = 0; i < FX_COUNT; i++) list.add(FX_NAMES[i]);
    haAnnounce(mq, "light", "light", c);
  }
  {
    JsonDocument c;
    c["name"] = "Showing";
    c["stat_t"] = haBase + "/info";
    c["val_tpl"] = "{{ value_json.state }}";
    c["ic"] = "mdi:printer-3d";
    haAnnounce(mq, "sensor", "showing", c);
  }
  {
    JsonDocument c;
    c["name"] = "Progress";
    c["stat_t"] = haBase + "/info";
    c["val_tpl"] = "{{ value_json.progress }}";
    c["unit_of_meas"] = "%";
    c["stat_cla"] = "measurement";
    c["ic"] = "mdi:progress-clock";
    haAnnounce(mq, "sensor", "progress", c);
  }
  {
    JsonDocument c;
    c["name"] = "Wi-Fi signal";
    c["stat_t"] = haBase + "/info";
    c["val_tpl"] = "{{ value_json.rssi }}";
    c["unit_of_meas"] = "dBm";
    c["dev_cla"] = "signal_strength";
    c["ent_cat"] = "diagnostic";
    haAnnounce(mq, "sensor", "rssi", c);
  }
  {   // on every board: one without a microphone dances to a linked bar's (1.5.0)
    JsonDocument c;
    c["name"] = "Mode";
    c["cmd_t"] = haBase + "/mode/set";
    c["stat_t"] = haBase + "/info";
    c["val_tpl"] = "{{ value_json.mode }}";
    JsonArray options = c["options"].to<JsonArray>();
    for (int i = 0; i < MODE_COUNT; i++) options.add(MODE_NAMES[i]);
    haAnnounce(mq, "select", "mode", c);
  }
}

static String haLightState() {
  float fill;
  Source source;
  const State state = shown(fill, source);
  const uint32_t colour = haManual ? haLook.colour : stateLook(state, source).colour;
  JsonDocument d;
  d["state"] = haOff ? "OFF" : "ON";
  d["brightness"] = brightness;
  d["color_mode"] = "rgb";
  d["color"]["r"] = (colour >> 16) & 255;
  d["color"]["g"] = (colour >> 8) & 255;
  d["color"]["b"] = colour & 255;
  d["effect"] = haManual ? FX_NAMES[haLook.effect] : HA_FOLLOW;
  String text;
  serializeJson(d, text);
  return text;
}

static String haInfo() {
  float fill;
  Source source;
  const State state = shown(fill, source);
  JsonDocument d;
  d["state"] = haOff ? "light off" : haManual && source != SRC_PREVIEW ? "set by Home Assistant" : musicShowing(state, source) ? "music" : ST_NAMES[state];
  d["progress"] = (int)lroundf(fill);
  /* Rounded to 5 dB, so a signal that wobbles by one does not send a message every second. */
  d["rssi"] = (int)(lroundf(WiFi.RSSI() / 5.0f) * 5);
  d["mode"] = MODE_NAMES[mode];
  String text;
  serializeJson(d, text);
  return text;
}

static void haWait(uint32_t ms) {
  const uint32_t from = millis();
  while (!haRestart && millis() - from < ms) vTaskDelay(pdMS_TO_TICKS(200));
}

static void haTask(void *) {
  WiFiClient net;
  PubSubClient mq(net);
  /* Discovery records with the effect list run past a kilobyte; the library's default buffer is 256 bytes and drops anything larger without a word. */
  mq.setBufferSize(1600);
  mq.setCallback(haMessage);
  mq.setKeepAlive(30);
  mq.setSocketTimeout(5);
  static String address;   // the library keeps the pointer, not a copy
  String lastLight, lastInfo;
  uint32_t sentAt = 0;
  for (;;) {
    if (haRestart) {
      haRestart = false;
      if (mq.connected()) { mq.publish((haBase + "/status").c_str(), "offline", true); mq.disconnect(); }
      haConnected = false;
    }
    xSemaphoreTake(haLock, portMAX_DELAY);
    const bool on = haOn;
    const String host = haHost, user = haUser, pass = haPass;
    const uint16_t port = haPort;
    if (!mq.connected()) haLivePrefix = haPrefix;
    xSemaphoreGive(haLock);
    if (!on || !host.length()) { haConnected = false; haError[0] = 0; haWait(1000); continue; }
    if (prPaused) { if (mq.connected()) { mq.publish((haBase + "/status").c_str(), "offline", true); mq.disconnect(); } haConnected = false; strlcpy(haError, "Paused while a firmware update downloads", sizeof haError); haWait(1000); continue; }
    if (WiFi.status() != WL_CONNECTED) { haConnected = false; strlcpy(haError, "Waiting for Wi-Fi", sizeof haError); haWait(2000); continue; }

    if (!mq.connected()) {
      haConnected = false;
      address = host;
      if (endsWithLocal(host)) {
        IPAddress found = MDNS.queryHost(host.substring(0, host.length() - 6), 2000);
        if (found == IPAddress()) { strlcpy(haError, "Could not find that .local name", sizeof haError); haWait(15000); continue; }
        address = found.toString();
      }
      mq.setServer(address.c_str(), port);
      const String will = haBase + "/status";
      const bool ok = mq.connect(haId.c_str(), user.length() ? user.c_str() : nullptr, user.length() ? pass.c_str() : nullptr, will.c_str(), 0, true, "offline");
      if (!ok) {
        const int why = mq.state();
        strlcpy(haError, why == 4 ? "Wrong user name or password" : why == 5 ? "The broker refused the sign-in" : why == -2 ? "Broker not reachable" : "The broker did not answer", sizeof haError);
        haWait(15000);
        continue;
      }
      mq.publish(will.c_str(), "online", true);
      haDiscovery(mq);
      mq.subscribe((haBase + "/light/set").c_str());
      mq.subscribe((haBase + "/state/set").c_str());
      mq.subscribe((haBase + "/mode/set").c_str());
      mq.subscribe((haLivePrefix + "/status").c_str());
      lastLight = ""; lastInfo = "";
      haError[0] = 0;
      haConnected = true;
    }
    mq.loop();
    if (haResend) { haResend = false; haDiscovery(mq); lastLight = ""; lastInfo = ""; }
    if (millis() - sentAt >= 1000) {
      sentAt = millis();
      const String light = haLightState(), info = haInfo();
      if (light != lastLight) { mq.publish((haBase + "/light/state").c_str(), light.c_str(), true); lastLight = light; }
      if (info != lastInfo) { mq.publish((haBase + "/info").c_str(), info.c_str(), true); lastInfo = info; }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

/* Started only once Home Assistant is turned on: its stack and the MQTT buffer
   are memory a second TLS session (the add-ons' HTTPS beside the printer link)
   needs, and with them reserved anyway an add-on fetch failed "SSL - Memory
   allocation failed" (measured on the P2, 0.7.0 test build). */
static bool haStarted = false;
static void haStart() {
  if (haStarted) return;
  haStarted = startTask(haTask, "ha", 6144, &taskHa);
  if (!haStarted) strlcpy(haError, "No memory to start it; save again or restart", sizeof haError);
}

static void haToJson(JsonDocument &doc) {
  JsonObject ha = doc["homeAssistant"].to<JsonObject>();
  xSemaphoreTake(haLock, portMAX_DELAY);
  ha["on"] = haOn;
  ha["host"] = haHost;
  ha["port"] = haPort;
  ha["user"] = haUser;
  ha["hasPassword"] = haPass.length() > 0;
  ha["prefix"] = haPrefix;
  xSemaphoreGive(haLock);
  ha["connected"] = (bool)haConnected;
  ha["error"] = haError;
  ha["topic"] = haBase;
  ha["manual"] = (bool)haManual;
}

/* {"on":true,"host":"192.168.1.10","port":1883,"user":"panda","password":"…","prefix":"homeassistant"}; anything left out is kept. */
static void handleHa() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  logLine("Home Assistant settings changed");
  xSemaphoreTake(haLock, portMAX_DELAY);
  bool on = haOn; String host = haHost, user = haUser, pass = haPass, prefix = haPrefix; uint16_t port = haPort;
  xSemaphoreGive(haLock);
  if (!doc["on"].isNull()) on = doc["on"].as<bool>();
  if (!doc["host"].isNull()) { host = doc["host"] | ""; host.trim(); }
  if (!doc["user"].isNull()) { user = doc["user"] | ""; user.trim(); }
  if (!doc["password"].isNull()) pass = doc["password"] | "";
  if (!doc["prefix"].isNull()) {
    prefix = doc["prefix"] | "";
    prefix.trim();
    while (prefix.endsWith("/")) prefix.remove(prefix.length() - 1);   // "homeassistant/" would put an empty level in every topic, which Home Assistant ignores
  }
  if (!doc["port"].isNull()) {
    const int p = doc["port"].as<int>();
    if (p < 1 || p > 65535) return sendResult(false, "The port is 1-65535");
    port = p;
  }
  if (host.length() > 63 || host.indexOf(' ') >= 0 || host.indexOf('/') >= 0 || host.indexOf(':') >= 0)
    return sendResult(false, "Give the broker's address, e.g. 192.168.1.10 or homeassistant.local, without mqtt:// or a port");
  if (on && !host.length()) return sendResult(false, "Give the broker's address first");
  if (user.length() > 64 || pass.length() > 64) return sendResult(false, "User name and password are up to 64 characters");
  if (!prefix.length() || prefix.length() > 40 || prefix.indexOf('#') >= 0 || prefix.indexOf('+') >= 0 || prefix.startsWith("/") || prefix.indexOf("//") >= 0) return sendResult(false, "The discovery prefix is usually homeassistant");
  /* Each write checked, as the main settings are: a full store took them without a word, and they were gone at the next restart. putString answers the length it wrote, which is 0 for an empty one whether it worked or not. */
  bool saved = prefs.putBool("haon", on) && prefs.putUShort("haport", port);
  saved = prefs.putString("hahost", host) == host.length() && saved;
  saved = prefs.putString("hauser", user) == user.length() && saved;
  saved = prefs.putString("hapass", pass) == pass.length() && saved;
  saved = prefs.putString("haprefix", prefix) == prefix.length() && saved;
  xSemaphoreTake(haLock, portMAX_DELAY);
  haOn = on; haHost = host; haUser = user; haPass = pass; haPrefix = prefix; haPort = port;
  xSemaphoreGive(haLock);
  haRestart = true;
  /* Home Assistant switched off can no longer turn the light back on or hand it back, so whatever it last set lets go: the bar follows the printer again. */
  if (!on) { haOff = false; haManual = false; }
  if (on) haStart();
  if (!saved) return sendResult(false, "Changed, but the bar could not save it: it will be lost on a restart");
  sendResult(true, on ? "Saved. Connecting to the broker." : "Saved. Home Assistant is off.");
}

/* ------------------------------------------------------------ main -- */

#ifdef SIM_LIGHTS
/* Only in a build made for the emulator (tools/sim), never in a release. With -DSIM_LIGHTS and the linker's --wrap
   for each call below, everything the firmware asks of the LED drivers is printed on the serial port, and a known
   picture is drawn through outShow under a few settings. tools/sim compares what comes out, board by board. */
extern "C" {
/* The strip: the bytes as they would go down the wire. Not sent on: the emulator has no such hardware. */
void __wrap_espShow(uint16_t pin, uint8_t *pixels, uint32_t numBytes, uint8_t is800KHz) {
  Serial.printf("SIM strip pin=%u 800kHz=%u bytes=%u ", pin, is800KHz, (unsigned)numBytes);
  for (uint32_t i = 0; i < numBytes; i++) Serial.printf("%02x", pixels[i]);
  Serial.println();
}
uint32_t __real_ledcSetup(uint8_t channel, uint32_t freq, uint8_t bits);
uint32_t __wrap_ledcSetup(uint8_t channel, uint32_t freq, uint8_t bits) {
  Serial.printf("SIM pwm setup channel=%u hz=%u bits=%u\n", channel, (unsigned)freq, bits);
  return __real_ledcSetup(channel, freq, bits);
}
void __real_ledcAttachPin(uint8_t pin, uint8_t channel);
void __wrap_ledcAttachPin(uint8_t pin, uint8_t channel) {
  Serial.printf("SIM pwm pin=%u channel=%u\n", pin, channel);
  __real_ledcAttachPin(pin, channel);
}
void __real_ledcWrite(uint8_t channel, uint32_t duty);
void __wrap_ledcWrite(uint8_t channel, uint32_t duty) {
  Serial.printf("SIM pwm write channel=%u duty=%u\n", channel, (unsigned)duty);
  __real_ledcWrite(channel, duty);
}
void __real_pinMode(uint8_t pin, uint8_t mode);
void __wrap_pinMode(uint8_t pin, uint8_t mode) {
  Serial.printf("SIM pin %u mode=%u\n", pin, mode);
  __real_pinMode(pin, mode);
}
void __real_digitalWrite(uint8_t pin, uint8_t value);
void __wrap_digitalWrite(uint8_t pin, uint8_t value) {
  Serial.printf("SIM pin %u write=%u\n", pin, value);
  __real_digitalWrite(pin, value);
}
}
static void simShow(const char *what) {
  Serial.printf("SIM case: %s\n", what);
  outShow();
}
/* An owner's own board: its pin, kind of strip and power pin (255 for none), where mkflash.py's SIM_OWN puts them, in the area
   for core dumps. Saved as handleBoard would, so what the start then finds has been through the settings store. */
static void simOwn() {
  const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
  uint8_t own[3];
  if (part && esp_partition_read(part, 0, own, sizeof own) == ESP_OK && own[0] != 255) { boardSave(BD_OWN, HOW_OWNER); ownSave(own[0], own[1], own[2]); }
}
static void simLights() {
  Serial.printf("SIM board: %s, %s\n", boardName(), boardHowText());
  /* Every LED and every colour its own value, so a swapped colour, a reversed strip or a LED out of place shows. */
  for (int i = 0; i < LED_COUNT; i++) { frame[i][0] = 10 + i; frame[i][1] = 100 + i; frame[i][2] = 200 + i; }
  char was[4];
  strcpy(was, order);
  simShow("as built");
  reversed = true; simShow("reversed"); reversed = false;
  strcpy(order, "BRG"); simShow("colour order BRG"); strcpy(order, was);
  if (stripSettable()) {
    const uint16_t length = stripLength;
    stripLength = 40; simShow("strip of 40");
    reversed = true; simShow("strip of 40, reversed"); reversed = false;
    stripLength = 8; simShow("strip of 8");
    stripLength = length; simShow("strip back to its own length");
  }
  if (ownLeds()) {
    ledOverride = 40; simShow("set to 40 LEDs");
    ledOverride = 12; simShow("set to 12 LEDs");
    ledOverride = 8; simShow("set to 8 LEDs");
    reversed = true; simShow("set to 8 LEDs, reversed"); reversed = false;
    ledOverride = 0; simShow("back to its own number");
    /* Segments: 16 LEDs is the shortest strip, so these fit all of them. */
    segState[0] = 7; segState[1] = 8; segState[2] = 9; segLevel = 0.5f;
    segments[0] = {5, SG_BAR, false, 0, 0, 0, 0, 0}; segments[1] = {5, SG_BAR, true, 0, 0, 0, 0, 0};
    segCount = 2; simShow("two bars, the second reversed");
    segments[1] = {3, SG_OFF, false, 0, 0, 0, 0, 0}; segments[2] = {0, SG_MORE, false, 0, 0, 0, 0, 0};
    segCount = 3; simShow("round a corner");
    reversed = true; simShow("round a corner, reversed"); reversed = false;
    for (int i = 0; i < LED_COUNT; i++) for (int c = 0; c < 3; c++) { segPicture[0][i][c] = 30 + i + 40 * c; segPicture[1][i][c] = 31 + i + 40 * c; }
    segments[0] = {4, SG_EFFECT, false, 0, 0, 0, 0, 0}; segments[1] = {6, SG_STATE, false, 0, 0, 0, 0, 0}; segments[2] = {2, SG_MORE, true, 0, 0, 0, 0, 0}; segments[3] = {0, SG_BAR, false, 0, 0, 0, 0, 0};
    segCount = 4; simShow("an effect, the state, two bars");
    segments[0] = {6, SG_BAR, false, 0, 0, 0, 0, 0}; segments[1] = {0, SG_MUSIC, true, 0, 0, 0, 0, 0};
    segCount = 2; simShow("a bar, then music reversed");
    segments[0] = {500, SG_BAR, false, 0, 0, 0, 0, 0}; segments[1] = {5, SG_EFFECT, false, 0, 0, 0, 0, 0};
    segCount = 2; simShow("a segment past the end");
    segCount = 0; simShow("one bar again");
  }
  if (isRgb()) {
    rgbSplit = true; simShow("split in two");
    reversed = true; simShow("split in two, reversed"); reversed = false;
    rgbSplit = false;
  }
  /* White, greys and a near-white among colours: the Lux shows the first two on its white LEDs. */
  for (int i = 0; i < LED_COUNT; i++) { const uint8_t v = 255 - i * 10; frame[i][0] = v; frame[i][1] = v; frame[i][2] = i % 3 == 2 ? v - 1 : v; }
  simShow("white and greys");
  reversed = true; simShow("white and greys, reversed"); reversed = false;
  strcpy(order, "BRG"); simShow("white and greys, colour order BRG"); strcpy(order, was);
  memset(frame, 0, sizeof frame);
  simShow("dark");
  Serial.println("SIM done");
  for (;;) delay(1000);
}
#endif

void setup() {
  Serial.begin(115200);
  heapWatch();
  loopWatchBegin();
  logBegin();
  {
    const esp_partition_t *running = esp_ota_get_running_partition();
    logLine("---- Start %lu: Panda State %s, %s, slot %s, free memory %u", (unsigned long)logStore.starts, BUILD_ID,
            resetText(esp_reset_reason()), running ? running->label : "?", (unsigned)ESP.getFreeHeap());
  }
  crashBegin();
  prefs.begin("panda", false);
  { const String h = prefs.getString("pagepw", ""); if (h.length() == 64) strlcpy(pagePwHash, h.c_str(), sizeof pagePwHash); }
  /* The first set-up guide: decided once, on the first start of a version that has it, before anything below saves a
     setting. A bar that has run Panda State before (its settings block, or a build it kept) is already set up and is
     not shown the guide; one fresh from the stock firmware is. */
  if (!prefs.isKey("setupdone"))
    prefs.putBool("setupdone", prefs.isKey("cfgb") || prefs.isKey("cfg") || prefs.isKey("okbuild") || prefs.isKey("pset"));
#ifdef SIM_LIGHTS
  simOwn();
#endif
  boardBegin();
  for (int i = 0; i < ST_COUNT; i++) lookDefaults[i] = looks[i];
  for (int i = 0; i < EK_COUNT; i++) kindDefaults[i] = kinds[i];
  loadConfig();
  saveConfig();   // rewritten in the shorter form the first time a build that writes it starts (0.7.23); after that it matches and nothing is written
  dipsBegin();
#ifdef SIM_LIGHTS
  Serial.println("SIM outBegin");
#endif
  outBegin();
#ifdef SIM_LIGHTS
  simLights();
#endif

  if (myBoard == BD_STATUS) {
    micChip = codecAnswers();
    logLine(micChip ? "Microphone: found" : "Microphone: none answers, so Music mode needs a linked bar");
  }

  printSeconds = printSecondsSaved = prefs.getUInt("printsec", 0);
  maintFrom = prefs.getUInt("maintfrom", 0);
  const bool markedGood = imageMarkedGood();
  onTrial = !markedGood && prefs.getString("okbuild", "") != BUILD_ID;
  /* A build that proved itself before but is not down as good in the boot record (it was switched back to) is put down again: a bootloader that rolls back would otherwise drop it at its next start. */
  if (!onTrial && !markedGood && runningIsBootSlot()) esp_ota_mark_app_valid_cancel_rollback();
  if (onTrial) {
    /* A build on trial that has just fallen over has failed it. Waiting out the two minutes again would be a loop wherever the fault comes sooner than that, with only the bootloader's rollback to break it, and whether stock's bootloader has one is not known. */
    const esp_reset_reason_t why = esp_reset_reason();
    if (why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT) {
      logLine("Crashed while on trial");
      /* Except once, where the microphone's start on this build was still unconfirmed: that is what its guard, further down, is for. It leaves the microphone off this time, and the build goes on with its trial. A second fall is the build's own. The excuse is written down before it is used, and only used if the note took, so it cannot be had twice. */
      const bool blameMic = hasMic() && prefs.getString("audiotry", "") == BUILD_ID && prefs.getString("micblame", "") != BUILD_ID;
      if (blameMic) prefs.putString("micblame", BUILD_ID);
      if (!blameMic || prefs.getString("micblame", "") != BUILD_ID) failTrial();
    }
  }
#ifdef SIM_NET
  simNetBegin();
#endif
  startWifi();
  if (onTrial && !wifiSsid.length()) trialAllow = TRIAL_SETUP_MS;
  if (onTrial) logLine("On trial: %s", wifiSsid.length() ? "has 2 minutes to join Wi-Fi" : "no Wi-Fi details, setup hotspot up for 10 minutes");
  if (!wifiSsid.length()) logLine("Wi-Fi: no details saved here or by stock");
  applyTimeZone();

  prLock = xSemaphoreCreateMutex();
  addonLock = xSemaphoreCreateMutex();
  libBegin();
  strlcpy(libActive, prefs.getString("falib", "").c_str(), sizeof libActive);
  cfgLock = xSemaphoreCreateMutex();
  updAuto = prefs.getBool("updauto", true);
  updSelf = prefs.getBool("updself", false);
  if (prefs.isKey("fleetsaid")) { strlcpy(fleetMsg, prefs.getString("fleetsaid", "").c_str(), sizeof fleetMsg); prefs.remove("fleetsaid"); }
  updFrom = prefs.getUShort("updfrom", 2 * 60) % 1440;
  updTo = prefs.getUShort("updto", 5 * 60) % 1440;
  if (prefs.isKey("filcol")) { filLast.tray = -2; filLast.colour = prefs.getUInt("filcol", 0); strlcpy(filLast.type, prefs.getString("filtype", "").c_str(), sizeof filLast.type); }
  if (prefs.getBool("pset", false)) {
    prIp = prefs.getString("pip", "");
    prSerial = prefs.getString("psn", "");
    prCode = prefs.getString("pcode", "");
    prKind = prefs.getUChar("ptype", PR_BAMBU);
    prPort = prefs.getUShort("pport", 7125);
    if (prKind == PR_KLIPPER) strlcpy(prProduct, prefs.getString("pmodel", "").c_str(), sizeof prProduct);
  } else if (isPop()) {
    if (readStockU1Pairing(prIp, prPort)) { prKind = PR_KLIPPER; logLine("Printer: kept the U1 the stock firmware was paired with"); }
  } else if (isCreator()) {
    if (readStockU1Pairing(prIp, prPort)) { prKind = PR_KLIPPER; logLine("Printer: kept the printer the stock firmware was paired with"); }
  } else if (myBoard == BD_NONE && readStockU1Pairing(prIp, prPort)) {
    /* A board not known yet, over stock firmware that pairs through Moonraker as the PopStatus's does: the printer it
       was following is kept, so the page shows it while the lights stay off. Read only, as every stock setting. */
    prKind = PR_KLIPPER;
    logLine("Printer: kept the Klipper printer the stock firmware was paired with");
  } else {
    readStockPairing(prIp, prSerial, prCode);
  }
  /* Its own task: a TLS handshake blocks for seconds, and the LEDs and the page must not freeze while it does. */
  startTask(printerTask, "printer", 10240, &taskPrinter);
  /* The microphone runs all the time, not only in Music mode: it is a few percent of the processor, and the page can then show the level for setting the sensitivity. */
  if (hasMic()) {
    /* An attempt that never got as far as running only counts against the microphone if the chip then fell over. The note alone could not tell that from a restart in the first 15 s, so a plug pulled and put back, or new Wi-Fi details saved straight away, left the microphone off until the next build (0.7.11). */
    const esp_reset_reason_t why = esp_reset_reason();
    const bool fellOver = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT || why == ESP_RST_BROWNOUT;
    const bool tried = prefs.getString("audiotry", "") == BUILD_ID;
    if (tried && fellOver) {
      audioBlocked = true;
    } else {
      if (!tried) prefs.putString("audiotry", BUILD_ID);
      startTask(audioTask, "audio", 4096, &taskAudio);
    }
  }
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  /* GitHub and file add-ons. Its own task for the same reason as the printer's: HTTPS blocks for seconds. */
  countNoteStart();
  startTask(onlineTask, "online", 11264, &taskOnline);
  groupLoad();
  startTask(groupTask, "group", 12288, nullptr);   // 12 KB: copies of the bar lists, with names of up to 128 bytes, sit on its stack (1.3)
  haLock = xSemaphoreCreateMutex();
  haLoad();
  if (haOn) haStart();

  { static const char *keep[] = {"X-Bar-Key", "Accept-Encoding"}; server.collectHeaders(keep, 2); }
  server.addHandler(&passwordGate);   // first in line, so it sees every request
  server.on("/", HTTP_GET, []() { if (portalSend()) return; server.sendHeader("Cache-Control", "no-store"); sendGz("text/html", PAGE_GZ, PAGE_GZ_LEN, PAGE_RAW_LEN); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/state", HTTP_POST, handleState);
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/api/preview", HTTP_POST, handlePreview);
  server.on("/api/addon", HTTP_POST, handleAddon);
  server.on("/api", HTTP_GET, []() { sendGz("application/json", API_DOC_GZ, API_DOC_GZ_LEN, API_DOC_RAW_LEN); });
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/address", HTTP_POST, handleAddress);
  server.on("/api/password", HTTP_POST, handlePassword);
  server.on("/api/printer", HTTP_POST, handlePrinter);
  server.on("/api/slot", HTTP_POST, handleSlot);
  server.on("/api/otherslot.bin", HTTP_GET, handleOtherSlotDownload);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/power", HTTP_POST, handlePower);
  server.on("/api/factory", HTTP_POST, handleFactory);
  server.on("/api/board", HTTP_POST, handleBoard);
  /* Just the 25 colours, what the strip shows, for the page's live picture: a few hundred bytes, so it can be asked five times a second where the full status is asked once. */
  server.on("/api/frame", HTTP_GET, []() {
    /* With ?segments, each segment's as well, at 25 places along it: what its LEDs show, whatever that is made from. */
    const int extra = server.hasArg("segments") && ownLeds() ? segCount : 0;
    static char hex[(1 + SEG_MAX) * LED_COUNT * 6 + 1];
    uint8_t now[LED_COUNT][3];
    stripPicture(now);
    SegPlan p;
    const int n = litLeds();
    segPlan(p, n);
    for (int k = 0, at = 0, from = 0; k <= extra; k++) {
      static const uint8_t DARK[3] = {0, 0, 0};
      const int size = k ? p.size[k - 1] : 0;
      for (int i = 0; i < LED_COUNT; i++, at += 6) {
        const int j = (2 * i + 1) * size / (2 * LED_COUNT);
        const uint8_t *c = !k ? now[i] : !size ? DARK : segsOn() ? segLed(p, k - 1, j) : frame[min(LED_COUNT - 1, (from + j) * LED_COUNT / n)];
        snprintf(hex + at, 7, "%02x%02x%02x", c[0], c[1], c[2]);
      }
      from += size;
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/plain", hex);
  });
  server.on("/api/log", HTTP_GET, handleLog);
#ifdef SIM_NET
  server.on("/api/simcrash", HTTP_POST, simCrash); server.on("/api/simtls", HTTP_GET, []() { server.send(200, "text/plain", simTls()); });
#endif
#ifdef BOARD_TEST
  /* Only in a build made with -DBOARD_TEST, never in a release: forgets which board this is, so the next start works it out afresh. */
  server.on("/api/boardtest", HTTP_POST, []() {
    prefs.remove("bd");
    prefs.remove("bdx");
    prefs.remove("board");      // as the first test builds kept it
    prefs.remove("boardhow");
    sendResult(true, "Forgotten. Restarting.");
    delay(500);
    ESP.restart();
  });
#endif
#ifdef CRASH_TEST
  /* Only in a build made with -DCRASH_TEST, never in a release: falls over on purpose, to check the crash record. */
  server.on("/api/crashtest", HTTP_POST, []() {
    const String kind = server.arg("kind");
    server.send(200, "text/plain", "falling over: " + kind);
    delay(300);
    if (kind == "forget") { crashRecord.have = 0; return; }   // so a crash made on purpose is not left in a bar's report
    if (kind == "abort") abort();
    if (kind == "memory") for (;;) { volatile char *p = new char[8000]; p[0] = 1; }   // until there is none left, which ends in abort()
    if (kind == "stuck") { noInterrupts(); for (;;) {} }                              // the interrupt watchdog
    volatile int *nowhere = nullptr;
    *nowhere = 1;
  });
#endif
  server.on("/api/addonfile", HTTP_POST, handleAddonFile);
  server.on("/api/ap", HTTP_POST, handleAp);
  server.on("/api/wifi/scan", HTTP_GET, handleWifiScan);
  server.on("/api/update", HTTP_POST, handleUpdateApi);
  server.on("/api/update/all", HTTP_POST, handleFleet);
  server.on("/api/ha", HTTP_POST, handleHa);
  server.on("/api/hostname", HTTP_POST, handleHostName);
  server.on("/api/name", HTTP_POST, handleBarName);
  server.on("/api/group", HTTP_GET, handleGroupGet);
  server.on("/api/group", HTTP_POST, handleGroup);
  server.on("/api/group/join", HTTP_POST, handleGroupJoin);
  server.on("/api/group/sync", HTTP_POST, handleGroupSync);
  server.on("/api/mirror", HTTP_POST, handleMirror);
  server.on("/api/setup", HTTP_POST, handleSetup);
  server.on("/api/count", HTTP_GET, handleCountGet);
  server.on("/api/count", HTTP_POST, handleCountPost);
  server.on("/api/bars", HTTP_GET, handleBars);
  server.on("/api/bars/known", HTTP_GET, handleKnown);
  server.on("/api/bars/known", HTTP_POST, handleKnown);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateChunk);
  server.onNotFound([]() { if (portalSend()) return; sendResult(false, "Not found"); });
  server.beginQueued(12);
  {
    const String saved = prefs.getString("host", "");
    if (saved.length() && hostNameValid(saved.c_str())) strlcpy(hostName, saved.c_str(), sizeof hostName);
    const String named = prefs.getString("bname", "");
    if (named.length() < sizeof barName) strlcpy(barName, named.c_str(), sizeof barName);
  }
  MDNS.begin(hostName);
  /* Read as they come. At the library's own priority, the page's and the lights', what other devices announce waited its turn
     and piled up, 50 KB of it on a busy network (1.7.24). */
  if (TaskHandle_t reads = xTaskGetHandle("mdns")) vTaskPrioritySet(reads, 3);
  mdns_instance_name_set(hostName);
  MDNS.addService("http", "tcp", 80);
  /* How bars find each other for a group: who this one is, under its own name, so a renamed or same-named bar is still told apart. */
  MDNS.addService("panda-state", "tcp", 80);
  /* Listed under its id, not its name: to the mDNS library a service of the same name as its own is its own, so a bar
     that shares this one's name could be left out of this one's list. */
  for (int i = 0; i < 50 && mdns_service_instance_name_set("_panda-state", "_tcp", barId()) == ESP_ERR_NO_MEM; i++) delay(10);
  announce("id", barId());
  announce("name", shownName());
  announce("ver", FW_VERSION);
  announce("host", hostName);   // the owner's name for it, whatever it answers to for now (clashCheck)
}

/* A computer that already knows more answers than fit in one mDNS question marks it "more to come" and sends the rest
   after it. The library holds its own answer back for that and strikes out what turns out to be known. Once all of it
   is struck out, the next known answer makes it read through a null pointer: a crash in the task mdns
   (_mdns_remove_scheduled_answer in IDF 4.4.7, which comes compiled). So the mark is taken off before the library sees
   the packet, and such a question is answered like any other; at worst the computer is told something it knew.
   Wrapped in platformio.ini; runs in the network task, for every packet that comes in. */
extern "C" uint8_t *_mdns_get_packet_data(void *packet);
extern "C" size_t _mdns_get_packet_len(void *packet);
extern "C" esp_err_t __real__mdns_send_rx_action(void *packet);
extern "C" esp_err_t __wrap__mdns_send_rx_action(void *packet) {
  uint8_t *data = _mdns_get_packet_data(packet);
  if (_mdns_get_packet_len(packet) >= 4 && !(data[2] & 0x80)) data[2] &= ~0x02;   // a question (not a response), and its TC bit
  /* Speakers, TVs and computers announce themselves several at once, up to 1.5 KB each, and sixteen of those can wait here for
     the library to read them. Short of memory, an answer that does not name a bar or come from this bar's own question is not
     worth its room: whoever needs it is asked again. */
  const size_t size = _mdns_get_packet_len(packet);
  if (size > 400 && (data[2] & 0x80) && ESP.getFreeHeap() < 45000 && !memmem(data, size, "panda", 5)) return ESP_ERR_NO_MEM;
  return __real__mdns_send_rx_action(packet);
}

/* The other names (stock's, and "pandastatus") are delegated hosts, which
   mDNS answers with a fixed address, so they are set again whenever the
   bar's address changes (DHCP, another network) or the owner renames it. */
static void keepOtherNames(bool force = false) {
  static uint32_t had = 0;
  static char added[BD_COUNT][33];
  const IPAddress ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP() : IPAddress();
  if ((uint32_t)ip == had && !force) return;
  for (auto &name : added) if (name[0]) { mdns_delegate_hostname_remove(name); name[0] = 0; }
  had = (uint32_t)ip;
  if (!had) return;
  announce("ip", ip.toString().c_str());
  mdns_ip_addr_t addr = {};
  addr.addr.type = ESP_IPADDR_TYPE_V4;
  addr.addr.u_addr.ip4.addr = had;
  addr.next = nullptr;
  /* A bar that does not know its board answers to every board's stock name: its owner knows it by one of them, and
     that is when they need its page, to say which it is. */
  const char *others[BD_COUNT];
  int count = 0;
  if (myBoard == BD_NONE) for (int i = BD_NONE + 1; i < BD_COUNT; i++) { if (i != BD_OWN) others[count++] = BOARDS[i].host; }
  else if (!isOwn()) others[count++] = boardHost();   // an own board never had another name
  others[count++] = "pandastatus";
  for (int i = 0; i < count; i++) {
    // mDNS names ignore case, so the owner's own name standing in for one of these is not added twice.
    if (strcasecmp(others[i], hostName) == 0) continue;
    if (mdns_delegate_hostname_add(others[i], &addr) == ESP_OK) strlcpy(added[i], others[i], sizeof added[i]);
  }
}

/* The owner's own .local name. Empty puts back pandastate. Applied at
   once: mDNS takes a new host name while running, and the old names keep
   answering, so a page open on any of them is not stranded. */
static void handleHostName() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  String name = doc["name"] | "";
  name.trim();
  if (endsWithLocal(name)) name.remove(name.length() - 6);
  if (name.length() && !hostNameValid(name.c_str()))
    return sendResult(false, "A name is 1-32 letters, digits and hyphens, not starting or ending with a hyphen");
  /* Another bar's name: the page would open either. Looked at again, in case that bar has just been given another. */
  const char *wanted = name.length() ? name.c_str() : DEFAULT_HOST;
  if (strcasecmp(wanted, hostName)) {
    String whose;
    groupLockTake();
    for (int i = 0; i < knownCount; i++) if (knownBars[i].here && nameIs(knownBars[i], wanted)) { whose = knownBars[i].name; break; }
    groupLockGive();
    if (!whose.length() && barsLooked && WiFi.status() == WL_CONNECTED && nameAnswered(wanted)) whose = "Something else on your network";
    if (whose.length()) {
      if (!barScanning) barScanWanted = true;
      return sendResult(false, (whose + " is already at " + wanted + ".local. Pick another name; if that bar has just been renamed, try again in ten seconds").c_str());
    }
  }
  bool saved;
  if (name.length()) saved = prefs.putString("host", name) == name.length();
  else { prefs.remove("host"); saved = !prefs.isKey("host"); }
  strlcpy(hostName, name.length() ? name.c_str() : DEFAULT_HOST, sizeof hostName);
  mdns_hostname_set(hostName);
  mdns_instance_name_set(hostName);
  keepOtherNames(true);
  announce("name", shownName());   // without a bar name, other bars list it by this
  announce("host", hostName);
  const String now = String("Now at http://") + hostName + ".local";
  clashWith[0] = 0; clashFree[0] = 0; barScanWanted = true;   // looked at again with the new name
  if (!saved) return sendResult(false, (now + ", but the bar could not save the name: it goes back at a restart").c_str());
  sendResult(true, now.c_str());
}

/* Whether text is a bar name: well-formed UTF-8, 1-32 characters, no control characters. */
static bool barNameValid(const char *s) {
  int chars = 0;
  for (const uint8_t *p = (const uint8_t *)s; *p; chars++) {
    const uint8_t c = *p;
    const int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0 || (more == 0 && (c < 0x20 || c == 0x7F)) || (more == 1 && c < 0xC2)) return false;
    p++;
    for (int i = 0; i < more; i++, p++) if ((*p & 0xC0) != 0x80) return false;
  }
  return chars >= 1 && chars <= 32;
}

/* The owner's own name for the bar: {"name":"X2D - Office"}; empty takes it away, and the bar goes by its network name again. */
static void handleBarName() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  String name = doc["name"] | "";
  name.trim();
  if (name.length() && !barNameValid(name.c_str())) return sendResult(false, "A name is 1-32 characters");
  if (name.length() >= sizeof barName) return sendResult(false, "A name is 1-32 characters");
  bool saved;
  if (name.length()) saved = prefs.putString("bname", name) == name.length();
  else { prefs.remove("bname"); saved = !prefs.isKey("bname"); }
  strlcpy(barName, name.c_str(), sizeof barName);
  announce("name", shownName());   // other bars list it by this
  haResend = true;                                                   // Home Assistant gets the new device name
  logLine(name.length() ? "Bar name changed" : "Bar name removed: it goes by its network name");
  if (!saved) return sendResult(false, "Changed, but the bar could not save it: it goes back at a restart");
  sendResult(true, name.length() ? "Saved" : "Removed: the bar goes by its network name");
}

/* Why the Wi-Fi driver dropped the network, for the log and the report. The common ones in words; the rest by number. */
static const char *wifiReasonText(uint8_t reason) {
  static char other[24];
  switch (reason) {
    case 0: return "no reason given";
    case 2: case 3: return "the router ended the sign-in (2/3)";
    case 4: return "the router dropped it for being quiet (4)";
    case 8: return "left the network (8)";
    case 15: case 204: return "handshake timed out, often a wrong password (15/204)";
    case 200: return "router's signal lost (200)";
    case 201: return "network not found (201)";
    case 202: return "sign-in refused, often a wrong password (202)";
    case 203: return "router refused to join (203)";
    case 205: return "could not connect (205)";
    default: snprintf(other, sizeof other, "reason %u", (unsigned)reason); return other;
  }
}

/* The time of day as 2026-12-18 19:05:12, in the bar's time zone. */
static void clockNowText(char *out, size_t size) {
  const time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  strftime(out, size, "%Y-%m-%d %H:%M:%S", &local);
}

/* Changes in what the other tasks report, written to the log once a second from here, so that only this task writes it. The same fields the page shows; a line only when one changes. */
static void logWatch() {
  static bool timedOutWas = false;
  const uint8_t told = stateNow;
  const bool timedOut = told < ST_OFF && stateOverLimit((State)told);
  if (timedOut != timedOutWas) {
    if (timedOut) logLine("%s shown for %u min: %s until it changes", ST_NAMES[told], (unsigned)looks[told].limit, told == ST_IDLE || told == ST_OFFLINE ? (timeUpLevel ? "dimmed" : "dark") : "idle look");
    timedOutWas = timedOut;
  }
  static int wifiWas = -1;
  const int wifi = WiFi.status() == WL_CONNECTED;
  if (wifi != wifiWas) {
    if (wifi) logLine("Wi-Fi: joined, %s, %d dBm", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
    else if (wifiWas == 1) logLine("Wi-Fi: lost, %s", wifiReasonText(wifiLastReason));
    wifiWas = wifi;
  }
  /* Once, when the clock is first set: every line carries the time since the start, and this ties that to the time of day. */
  static bool clockLogged = false;
  if (!clockLogged && timeKnown()) {
    clockLogged = true;
    char when[24];
    clockNowText(when, sizeof when);
    logLine("Clock: set, %s %s", when, timeZone);
  }
  static int apWas = 0;
  if ((int)apUp != apWas) { logLine("Setup hotspot: %s", apUp ? "on" : "off"); apWas = apUp; }

  static char prErrorWas[sizeof prError] = "";
  static int prLinkedWas = 0;
  if ((int)prConnected != prLinkedWas) { logLine("Printer: %s", prConnected ? "linked" : "not linked"); prLinkedWas = prConnected; }
  char now[sizeof prError];
  strlcpy(now, prError, sizeof now);
  if (strcmp(now, prErrorWas)) { if (now[0]) logLine("Printer: %s", now); strlcpy(prErrorWas, now, sizeof prErrorWas); }
  static char gcodeWas[sizeof prGcode] = "";
  char gcode[sizeof prGcode];
  strlcpy(gcode, prGcode, sizeof gcode);
  if (gcode[0] && strcmp(gcode, gcodeWas)) { logLine("Printer says %s", gcode); strlcpy(gcodeWas, gcode, sizeof gcodeWas); }

  static int haWas = 0;
  if ((int)haConnected != haWas) { logLine("Home Assistant: %s", haConnected ? "connected" : "not connected"); haWas = haConnected; }
  static char haErrorWas[sizeof haError] = "";
  char haNow[sizeof haError];
  strlcpy(haNow, haError, sizeof haNow);
  if (strcmp(haNow, haErrorWas)) { if (haNow[0]) logLine("Home Assistant: %s", haNow); strlcpy(haErrorWas, haNow, sizeof haErrorWas); }

  static String faErrorWas;
  const String faNow = faError;
  if (faNow != faErrorWas) { if (faNow.length()) logLine("Add-on: %s", faNow.c_str()); faErrorWas = faNow; }

  static int updWas = -1;
  if (updPhase != updWas) {
    updWas = updPhase;
    if (updPhase == UPD_FAILED) logLine("Update: failed: %s", updMessage.c_str());
    else if (updPhase == UPD_AVAILABLE) logLine("Update: %s is available", updLatest);
    else if (updPhase == UPD_DOWNLOADING) logLine("Update: downloading %s", updLatest);
    else if (updPhase == UPD_DONE) logLine("Update: installed, restarting");
  }

  /* Memory running low is behind most of the failures the secure connections have shown. */
  static uint32_t lowestLogged = UINT32_MAX;
  const uint32_t lowest = lowestHeap();
  /* With the last page request and whether the printer is linked, so a low can be put down to what caused it. */
  if (lowest + 4096 < lowestLogged) {
    logLine("Memory: lowest free so far %u bytes (last request %s, printer %s)", (unsigned)lowest, lastRequest[0] ? lastRequest : "none yet", prConnected ? "linked" : "not linked");
    lowestLogged = lowest;
  }
}

/* The printer's model: what the printer calls itself when asked (get_version), and until it has said, or if it
   never does, from the first three characters of its serial: those name the model and nothing else, so the report
   can say which printer it is without holding the serial. A code not in the list is given as it is, to be added here. Codes from Bambu's own wiki, for the P1S, P1P and P2S from owners' lists, and for the X2D from
   one read off an X2D's own serial. */
static const struct { const char *code, *model; } BAMBU_MODELS[] = {
  {"00M", "X1 Carbon"}, {"03W", "X1E"}, {"01P", "P1S"}, {"01S", "P1P"}, {"22E", "P2S"},
  {"030", "A1 mini"}, {"039", "A1"}, {"094", "H2D"}, {"239", "H2D Pro"}, {"20P", "X2D"},
};
static String bambuModel() {
  char code[4] = "";
  xSemaphoreTake(prLock, portMAX_DELAY);
  if (prSerial.length() >= 3) {
    for (int i = 0; i < 3; i++) { const char c = prSerial[i]; code[i] = isalnum((unsigned char)c) ? toupper((unsigned char)c) : '?'; }
    code[3] = 0;
  }
  char own[32];
  strlcpy(own, prProduct, sizeof own);
  xSemaphoreGive(prLock);
  if (own[0]) {
    const char *name = strncmp(own, "Bambu Lab ", 10) ? own : own + 10;
    return code[0] ? String(name) + " (" + code + ")" : String(name);
  }
  if (!code[0]) return "no serial given";
  for (const auto &m : BAMBU_MODELS) if (!strcmp(code, m.code)) return String(m.model) + " (" + code + ")";
  return String("model code ") + code + ", not in the list";
}

/* How much of a task's stack has never been used, in bytes; "-" for one that is not running. */
static String stackLeft(TaskHandle_t task) { return task ? String((unsigned)uxTaskGetStackHighWaterMark(task)) : String("-"); }

/* A report to attach to a GitHub issue: what the bar is and what it is doing, its settings, and the log. Nothing
   secret, as above: the printer is named by its model, never its serial. "Report format" goes up whenever a line
   changes, so anything that reads reports knows which it has. */
static void handleLog() {
  String out;
  out.reserve(LOG_SIZE + 4608);
  out += "Panda State report\nReport format: 2\n";
  out += String("Firmware: ") + BUILD_ID + " on a " + boardName() + (myBoard == BD_NONE ? "" : " (") + boardId() + (myBoard == BD_NONE ? "" : ")") + "\n";
  out += String("Board: ") + boardHowText() + "\n";
  out += String("Chip: ") + ESP.getChipModel() + " revision " + ESP.getChipRevision() + ", flash " + (ESP.getFlashChipSize() / 1048576) + " MB, IDF " + ESP.getSdkVersion()
#ifdef ESP_ARDUINO_VERSION_MAJOR
       + ", Arduino " + ESP_ARDUINO_VERSION_MAJOR + "." + ESP_ARDUINO_VERSION_MINOR + "." + ESP_ARDUINO_VERSION_PATCH
#endif
       + "\n";
  const esp_partition_t *running = esp_ota_get_running_partition();
  out += String("Slot: ") + (running ? running->label : "?") + (onTrial ? ", on trial" : "") + "\n";
  /* What an owner would go back to: stock (which board's), an earlier Panda State, or nothing. */
  {
    const esp_partition_t *other;
    esp_app_desc_t desc;
    if (otherSlot(other, desc)) {
      char board[16], build[48];
      otherSlotTag(other, board, sizeof board, build, sizeof build);
      char project[sizeof desc.project_name + 1], version[sizeof desc.version + 1];
      strlcpy(project, desc.project_name, sizeof project);
      strlcpy(version, desc.version, sizeof version);
      for (char *c = project; *c; c++) if (*c < 32 || *c > 126) *c = '?';
      for (char *c = version; *c; c++) if (*c < 32 || *c > 126) *c = '?';
      out += String("Other slot: ") + other->label + ", " + project + " " + version + (board[0] ? String(", Panda State ") + build + " for " + board : String("")) + "\n";
    } else {
      out += String("Other slot: ") + (other ? other->label : "?") + ", nothing that starts\n";
    }
  }
  const uint32_t up = millis() / 1000;
  out += String("Up: ") + (up / 86400) + " d " + (up / 3600 % 24) + " h " + (up / 60 % 60) + " min; last start: " + resetText(esp_reset_reason()) + "; starts in this log: " + logStore.starts + "\n";
  if (timeKnown()) {
    char when[24];
    clockNowText(when, sizeof when);
    out += String("Clock: ") + when + " " + timeZone + "\n";
  } else {
    out += "Clock: not set yet\n";
  }
  out += String("Memory: free ") + ESP.getFreeHeap() + ", lowest " + lowestHeap() + ", largest block " + ESP.getMaxAllocHeap() + " (each block's own lowest, added up: " + ESP.getMinFreeHeap() + ")\n";
  out += String("Stack never used (bytes): loop ") + stackLeft(xTaskGetCurrentTaskHandle()) + ", printer " + stackLeft(taskPrinter) + ", online " + stackLeft(taskOnline)
       + ", Home Assistant " + stackLeft(haStarted ? taskHa : nullptr) + ", microphone " + stackLeft(audioRunning ? taskAudio : nullptr) + "\n";
  /* What the LEDs are showing and who decided it: most reports are about the lights doing the wrong thing. */
  {
    float fill;
    Source source;
    const State state = shown(fill, source);
    out += String("Showing: ") + ST_NAMES[state];
    if (fill > 0) out += String(" ") + (int)(fill + 0.5f) + "%";
    out += String(", decided by ") + (haManual && source != SRC_PREVIEW ? "Home Assistant" : SRC_NAMES[source]);
    if (state < ST_OFF && stateOverLimit(state)) out += ", past its time limit";
    out += String("; mode ") + MODE_NAMES[mode];
    if (haOff) out += "; switched off from Home Assistant";
    if (schedActive()) out += "; dark spell on";
    if (lightFollow) out += lightDarkNow() ? "; dark with the printer's light" : "; follows the printer's light";
    if (musicIdle) out += mode == MODE_STATUS && musicShowing(state, source) ? "; music between prints, dancing" : "; music between prints";
    const Addon *onBar = musicShowing(state, source) || source == SRC_PREVIEW ? nullptr : addonNow(state);
    if (onBar) out += String("; add-on ") + onBar->id + " showing";
    out += "\n";
  }
  out += String("Controller: ") + (everPushed ? String("last spoke ") + (millis() - lastPushAt) / 1000 + " s ago, said " + ST_NAMES[current] : String("none since the start")) + "\n";
  {
    String list;
    for (int i = 0; i < ADDON_SLOTS; i++) {
      if (!addons[i].used) continue;
      list += String(list.length() ? ", " : "") + addons[i].id + " (" + ADDON_KINDS[addons[i].kind] + ", " + (millis() - addons[i].at) / 1000 + " s ago" + (addonFresh(addons[i]) ? "" : ", expired") + ")";
    }
    out += String("Add-ons posting: ") + (list.length() ? list : String("none")) + "\n";
  }
  out += String("Power: ") + (dimStep ? String("dipped again and again, lights held to ") + DIM_TO[dimStep] + "%" : String("lights not held back")) + "; dips counted: " + dipCount + "\n";
  if (hasMic()) out += String("Microphone: ") + (audioBlocked ? "not started, it crashed the bar once" : audioRunning ? (codecFound ? "running" : "running, codec did not answer") : "not running") + ", " + (int)micDb + " dB\n";
  if (crashRecord.have == 2) {
    char first[288], second[CRASH_STACK * 9 + 4];
    crashText(first, sizeof first, second, sizeof second);
    out += String("Last crash: ") + first + "\n";
    out += String("Last crash, stack: ") + second + "\n";
  }
  {
    nvs_stats_t st;
    if (nvs_get_stats(NULL, &st) == ESP_OK) out += String("Settings store: ") + st.used_entries + " of " + st.total_entries + " entries used, " + st.free_entries + " free; last save " + (cfgSaveOk && segSaveOk ? "ok" : "failed") + "\n";
  }
  {
    /* What fills the store, by namespace: each key's name and size, never its value. A string or blob takes one entry
       for its header and one for every 32 bytes, so the sizes show where the room went. */
    String ns[12]; uint16_t nsEntries[12] = {0}; String nsKeys[12]; int nsCount = 0;
    nvs_iterator_t it = nvs_entry_find("nvs", NULL, NVS_TYPE_ANY);
    while (it) {
      nvs_entry_info_t info;
      nvs_entry_info(it, &info);
      it = nvs_entry_next(it);
      int at = 0;
      while (at < nsCount && ns[at] != info.namespace_name) at++;
      if (at == nsCount) { if (nsCount == 12) continue; ns[nsCount++] = info.namespace_name; }
      size_t len = 0;
      if (info.type == NVS_TYPE_STR || info.type == NVS_TYPE_BLOB) {
        nvs_handle_t h;
        if (nvs_open(info.namespace_name, NVS_READONLY, &h) == ESP_OK) {
          if (info.type == NVS_TYPE_STR) nvs_get_str(h, info.key, NULL, &len);
          else nvs_get_blob(h, info.key, NULL, &len);
          nvs_close(h);
        }
      }
      const uint16_t entries = len ? 1 + (len + 31) / 32 : 1;
      nsEntries[at] += entries;
      if (nsKeys[at].length() < 300) nsKeys[at] += String(nsKeys[at].length() ? " " : "") + info.key + (len ? String("(") + len + ")" : String(""));
    }
    nvs_release_iterator(it);
    for (int i = 0; i < nsCount; i++) out += String("  ") + ns[i] + ": about " + nsEntries[i] + " entries: " + nsKeys[i] + "\n";
  }
  out += String("Add-on library: ") + (libPart ? String(libPart->label) : String("none")) + "\n";
  out += String("Wi-Fi: ") + (WiFi.status() == WL_CONNECTED ? String("joined, ") + WiFi.RSSI() + " dBm, channel " + WiFi.channel() : String("not joined"))
       + (sameNames ? String("; ") + sameNames + (sameNames > 1 ? " access points of this name heard, the strongest at " : " access point of this name heard, at ") + sameBest + " dBm" : String(""))
       + "; dropped " + wifiDropCount + " times since the start" + (wifiDropCount ? String(", last: ") + wifiReasonText(wifiDropReason) : String("")) + (apUp ? "; setup hotspot on" : "") + "\n";
  {
    xSemaphoreTake(prLock, portMAX_DELAY);
    const bool paired = prIp.length() > 0 && (prKind == PR_KLIPPER || prSerial.length() > 0);
    const bool hasKey = prCode.length() > 0;
    xSemaphoreGive(prLock);
    out += "Printer: ";
    if (prKind == PR_KLIPPER) out += String("Klipper, port ") + prPort + (hasKey ? ", API key set" : ", no API key");
    else out += String("Bambu Lab ") + bambuModel();
    out += String(paired ? "" : ", not paired") + (prConnected ? ", linked" : ", not linked");
    if (prLastMsgAt) out += String(", last heard ") + (millis() - prLastMsgAt) / 1000 + " s ago";
    if (prError[0]) out += String(", ") + prError;
    out += "\n";
    if (printerFresh()) {
      out += String("Print: ") + (prGcode[0] ? prGcode : "?") + ", stage " + (int)prStage;
      if (prPercent >= 0) out += String(", ") + (int)prPercent + "%";
      if (prKind == PR_KLIPPER && klFilePercent >= 0) out += String(" (file ") + (int)klFilePercent + "%, slicer " + (int)klSlicerPercent + "%)";
      if (prLayer >= 0) out += String(", layer ") + (int)prLayer;
      if (prTimeLeft >= 0) out += String(", ") + (int)prTimeLeft + " min left";
      if (prFault) { char code[12]; snprintf(code, sizeof code, "%08X", (unsigned)prFault); out += String(", error code ") + code; }
      if (prDoor >= 0) out += prDoor ? ", door open" : ", door shut";
      if (!isnan(prNozzle)) out += String(", nozzle ") + (int)prNozzle + (isnan(prNozzleTarget) ? String("") : String("/") + (int)prNozzleTarget) + " C";
      if (!isnan(prBed)) out += String(", bed ") + (int)prBed + (isnan(prBedTarget) ? String("") : String("/") + (int)prBedTarget) + " C";
      if (!isnan(prChamber)) out += String(", chamber ") + (int)prChamber + (isnan(prChamberTarget) ? String("") : String("/") + (int)prChamberTarget) + " C";
      out += "\n";
    }
  }
  out += String("Home Assistant: ") + (haOn ? (haConnected ? "connected" : "not connected") : "off") + (haError[0] ? String(", ") + haError : String("")) + "\n";
  out += String("Add-on file: ") + FA_NAMES[faKind] + (faId[0] ? String(" ") + faId : String("")) + (faError.length() ? String(", ") + faError : String("")) + "\n";
  out += String("Update check: ") + UPD_NAMES[updPhase] + (updMessage.length() ? String(", ") + updMessage : String("")) + "\n";
  {
    JsonDocument doc;
    configToJson(doc.to<JsonObject>());
    /* Into a string of its own: writing JSON straight into one empties it first, and every line above was lost from the report that way (0.7.14 to 0.7.32). */
    String settings;
    serializeJson(doc, settings);
    out += "Settings: ";
    out += settings;
    out += "\n";
  }
  out += "\n---- What happened, oldest first (kept across restarts, not across a power cut)\n";
  logAppendTo(out);
  server.sendHeader("Content-Disposition", "attachment; filename=\"panda-state-report.txt\"");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", out);
}

/* Draws the lights when the next picture is due. Called from loop(), and while an answer waits to be sent. */
static void lightsTurn() {
  static uint32_t lastFrameAt = 0;
  /* Slower while an update is being written: the LED signal is bit-timed and shares the core with the flash writes, so a frame now and then may come out wrong. At this rate that is a flicker on a progress bar, nothing worse. */
  if (millis() - lastFrameAt >= max<uint32_t>(Update.isRunning() ? 150 : 25, frameGap())) {
    lastFrameAt = millis();
    const uint32_t began = micros();
    render();
    /* The quickest of late: another task that took a turn meanwhile is not the picture's doing. */
    const uint32_t took = micros() - began;
    drawTook = took < drawTook ? took : drawTook + (took - drawTook) / 32;
  }
}

void loop() {
  loopAlive();
  server.handleClient();
  portalLoop();
  lightsTurn();
  pollButton();
  listenForPrinters();
  printerFollow();
  mirrorLoop();
  static uint32_t lastWatchAt = 0;
  if (millis() - lastWatchAt >= 1000) {
    lastWatchAt = millis();
    crashNote.uptime = millis() / 1000; crashNote.freeHeap = ESP.getFreeHeap(); crashNote.lowestHeap = lowestHeap(); crashNote.largestBlock = ESP.getMaxAllocHeap();
    trackState();
    logWatch();
    watchTrial();
    watchSignal();
    dipsWatch();
    watchFixed();
    apKeepClear();
    if (hostAgain) {
      hostAgain = false;
      logLine("Name: back at %s.local", hostName);
      mdns_hostname_set(hostName);
      mdns_instance_name_set(hostName);
      keepOtherNames(true);
    }
    keepOtherNames();
    trackPrinter();
    groupLoop();
    /* The filament in use, remembered (and kept across restarts) so it can still be shown once the printer has unloaded it. */
    if (printerFresh()) {
      const int tray = filLoadedTray();
      const FilamentTray *found = tray >= 0 ? filFind(tray) : nullptr;
      if (found && (found->colour != filLast.colour || strcmp(found->type, filLast.type))) {
        filLast = *found;
        prefs.putUInt("filcol", filLast.colour);
        prefs.putString("filtype", filLast.type);
      } else if (found) filLast.tray = found->tray;
    }
    /* Ten seconds of the microphone running without taking the chip down is proof enough to stop guarding it. */
    if (audioRunning && !audioConfirmed && millis() > 15000) { prefs.remove("audiotry"); audioConfirmed = true; }
  }
}
