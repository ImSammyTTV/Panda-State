"""host.py [main.cpp]: the drawing part alone, without the emulator. Needs only a C++ compiler (g++, or CXX).

Takes the board checks, the LED numbers, outBegin, outShow and simLights out of main.cpp as they are written, compiles
them against a stand-in for the LED drivers that prints each call the way the capture build does, and leaves
one-<board>.lights for every board in the folder it is run from. Then run compare.py. It does not cover which board the
firmware takes itself for: that needs the emulator (lights.py)."""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
main = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "src", "main.cpp")
code = open(main, encoding="utf-8").read().replace("\r\n", "\n")

def part(first, last, include_last=True):
    """The text from the start of `first` to the end of the line `last` starts on (or up to it)."""
    a = code.index(first)
    b = code.index(last, a)
    return code[a:code.index("\n", b) + 1 if include_last else b] + "\n"

STAND_IN = r"""
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::min; using std::max;
#define OUTPUT 3
#define CONFIG_IDF_TARGET_ESP32C3 1
#define HIGH 1
#define LOW 0
#define NEO_RGB 0x06
#define NEO_RGBW 0xC6
#define NEO_KHZ800 0
typedef uint16_t neoPixelType;
static struct { template <class... A> void printf(const char *f, A... a) { ::printf(f, a...); } void println(const char *s) { puts(s); } } Serial;
static void pinMode(int pin, int mode) { printf("SIM pin %d mode=%d\n", pin, mode); }
static void digitalWrite(int pin, int value) { printf("SIM pin %d write=%d\n", pin, value); }
static void ledcSetup(int channel, int hz, int bits) { printf("SIM pwm setup channel=%d hz=%d bits=%d\n", channel, hz, bits); }
static void ledcAttachPin(int pin, int channel) { printf("SIM pwm pin=%d channel=%d\n", pin, channel); }
static void ledcWrite(int channel, int duty) { printf("SIM pwm write channel=%d duty=%d\n", channel, duty); }
/* As the library does it: red, green, blue (and white) at the places NEO_RGB and NEO_RGBW give them. A new length is dark, and memory it did not get is no LEDs. */
struct Adafruit_NeoPixel {
  uint16_t count = 0; int pin; int bytes = 3, at[4] = {0, 0, 1, 2}; uint8_t *pixels = nullptr;   // at: where white, red, green and blue go
  Adafruit_NeoPixel(uint16_t n, int p, int) : pin(p) { updateLength(n); }
  void updateLength(uint16_t n) { free(pixels); pixels = (uint8_t *)calloc(n, bytes); count = pixels ? n : 0; }
  void updateType(int t) { for (int i = 0; i < 4; i++) at[i] = t >> (6 - i * 2) & 3; const int b = at[0] == at[1] ? 3 : 4; if (b != bytes) { bytes = b; updateLength(count); } }
  void setPin(int p) { pin = p; }
  uint16_t numPixels() const { return count; }
  void begin() { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
  void clear() { memset(pixels, 0, count * bytes); }
  void setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b) { if (n < count) { uint8_t *p = pixels + n * bytes; if (bytes == 4) p[at[0]] = 0; p[at[1]] = r; p[at[2]] = g; p[at[3]] = b; } }
  void setPixelColor(uint16_t n, uint32_t c) { if (n < count) { uint8_t *p = pixels + n * bytes; if (bytes == 4) p[at[0]] = c >> 24; p[at[1]] = c >> 16; p[at[2]] = c >> 8; p[at[3]] = c; } }
  void show() { printf("SIM strip pin=%d 800kHz=1 bytes=%d ", pin, count * bytes); for (int i = 0; i < count * bytes; i++) printf("%02x", pixels[i]); puts(""); }
};
"""
STATE = r"""
static char order[4] = "GRB";
static bool reversed = false;
static uint8_t frame[LED_COUNT][3];
static const char *boardName() { return ""; }
static const char *boardHowText() { return "host.py"; }
"""
START = r"""
int main(int argc, char **argv) {
  myBoard = atoi(argv[1]);
  if (isRgb()) strcpy(order, "RGB");   // as boardBegin
  if (isLux()) stripLength = 16;
  if (isOwn()) { ownPin = 3; ownKind = stripFind(argv[2]); strcpy(order, STRIPS[ownKind].order); if (argc > 3) ownPower = atoi(argv[3]); }   // as ownLoad and handleBoard
  puts("SIM outBegin");
  outBegin();
  simLights();
}
"""
source = (STAND_IN
          + part("enum { BD_NONE, BD_P2,", "enum { BD_NONE, BD_P2,") + "static uint8_t myBoard = BD_NONE;\n"
          + part("static inline bool isRgb()", "static inline bool stripSettable()")
          + part("static const uint8_t LED_PIN = 5;", "static Adafruit_NeoPixel strip2(")
          + STATE
          + part("static void wireOrder(", "static void renderProgress()", False)
          + part("static void simShow(", "/* An owner's own board: its pin", False) + part("static void simLights() {", "#endif", False).replace("for (;;) delay(1000);", "")
          + START)
open("host.cpp", "w", encoding="utf-8").write(source)
subprocess.check_call([os.environ.get("CXX", "g++"), "-std=gnu++17", "-Wall", "-Wextra", "-Wno-unused-function", "-fsanitize=address,undefined", "-g", "-o", "host", "host.cpp"])
kinds = re.findall(r'^  \{"(\w+)", "[^"]+", "[RGB]{3}", WHITE_\w+\},$', part("static const StripKind STRIPS[", "};"), re.M)
assert kinds and len(kinds) == part("static const StripKind STRIPS[", "};").count('\n  {"'), "the kinds of strip are not written as they were"
for at, board in list(enumerate(("p2", "status", "lux", "rgb", "popstatus", "aura", "auramini", "creator"), 1)) + [(9, "own-" + k) for k in kinds + ["power"]]:
    out = subprocess.run([os.path.join(".", "host"), str(at), *(["ws2812", "10"] if board == "own-power" else [board[4:] or "-"])], check=True, capture_output=True, text=True, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0")).stdout
    open("one-" + board + ".lights", "w").write(out)
    print(board, len(out.splitlines()), "lines")
