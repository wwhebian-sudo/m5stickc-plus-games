/* =====================================================================
   PIPE RUNNER  —  M5StickC Plus + Hat Mini JoyC
   240x135 landscape / 20x11 tiles / 8 stages / boss fight
   ===================================================================== */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>
#include <Preferences.h>
#include <math.h>
#include "levels.h"

// forward declarations so the generated prototypes compile
struct Enemy;
struct Item;
struct Ball;
struct Part;
struct Pop;

// ---------------------------------------------------------------- layout
#define SW        240
#define SH        135
#define TILE      12
#define VW        20
#define VH        10
#define MAXW      200
#define HUD_H     15
#define FLOOR_ROW 8
#define WORLD_W   (MAXW * TILE)

#define JOY_DEAD  42
#define JOY_X_SIGN 1
#define JOY_Y_SIGN -1

#define RGB565(r,g,b) ((uint16_t)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

// ---------------------------------------------------------------- tiles
enum {
  T_EMPTY = 0, T_GROUND, T_DIRT, T_ROCK, T_BRICK, T_BRICKC, T_QCOIN, T_QPOW,
  T_USED, T_STONE, T_PLAT, T_PIPE_TL, T_PIPE_TR, T_PIPE_L, T_PIPE_R,
  T_COIN, T_SPIKE, T_WATER, T_FLAG
};

static inline bool isSolid(uint8_t t) {
  return t == T_GROUND || t == T_DIRT || t == T_ROCK || t == T_BRICK ||
         t == T_BRICKC || t == T_QCOIN || t == T_QPOW || t == T_USED ||
         t == T_STONE || t == T_PIPE_TL || t == T_PIPE_TR ||
         t == T_PIPE_L || t == T_PIPE_R;
}
static inline bool isBumpable(uint8_t t) {
  return t == T_BRICK || t == T_BRICKC || t == T_QCOIN || t == T_QPOW;
}

// ---------------------------------------------------------------- themes
struct Theme {
  uint16_t sky0, sky1;
  uint16_t hill, hill2;
  uint16_t grTop, grBody, grLine;
  uint16_t bk, bkHi, bkLo;
  uint16_t stone, stoneHi, stoneLo;
  uint8_t  style;      // 0 grass, 1 cave, 2 sky, 3 water, 4 night, 5 iron, 6 cloud, 7 castle
};

static const Theme TH[8] = {
  // 0 green hills
  { RGB565(104,150,255), RGB565(168,208,255), RGB565(52,132,72), RGB565(28,92,56),
    RGB565(88,196,72), RGB565(140,92,44), RGB565(96,60,28),
    RGB565(186,96,52), RGB565(238,150,96), RGB565(104,44,24),
    RGB565(146,148,160), RGB565(206,208,220), RGB565(74,76,88), 0 },
  // 1 cave
  { RGB565(10,10,26), RGB565(26,26,54), RGB565(38,36,72), RGB565(22,20,46),
    RGB565(72,112,168), RGB565(48,44,72), RGB565(24,22,40),
    RGB565(72,104,168), RGB565(120,158,232), RGB565(32,48,96),
    RGB565(84,88,116), RGB565(136,142,178), RGB565(44,46,66), 1 },
  // 2 sky
  { RGB565(96,176,255), RGB565(190,228,255), RGB565(255,255,255), RGB565(214,232,255),
    RGB565(246,250,255), RGB565(206,222,248), RGB565(158,180,220),
    RGB565(214,150,86), RGB565(255,206,150), RGB565(134,84,36),
    RGB565(220,226,244), RGB565(255,255,255), RGB565(160,168,200), 2 },
  // 3 water
  { RGB565(16,64,128), RGB565(42,132,206), RGB565(24,88,150), RGB565(16,64,120),
    RGB565(198,168,96), RGB565(150,116,60), RGB565(112,82,38),
    RGB565(74,132,180), RGB565(126,186,226), RGB565(36,78,120),
    RGB565(92,132,166), RGB565(150,190,220), RGB565(48,86,120), 3 },
  // 4 night
  { RGB565(12,14,48), RGB565(42,40,96), RGB565(26,48,62), RGB565(14,32,44),
    RGB565(56,124,72), RGB565(46,58,76), RGB565(28,34,48),
    RGB565(150,86,60), RGB565(206,140,96), RGB565(84,42,28),
    RGB565(74,78,104), RGB565(122,128,166), RGB565(38,40,60), 4 },
  // 5 iron works
  { RGB565(22,20,26), RGB565(52,44,44), RGB565(58,50,44), RGB565(36,30,28),
    RGB565(92,88,84), RGB565(62,56,52), RGB565(36,32,30),
    RGB565(146,90,52), RGB565(212,146,86), RGB565(80,44,22),
    RGB565(96,100,110), RGB565(154,160,176), RGB565(48,50,58), 5 },
  // 6 cloud fort
  { RGB565(64,48,132), RGB565(132,110,220), RGB565(96,74,170), RGB565(60,44,116),
    RGB565(226,232,255), RGB565(176,180,222), RGB565(132,134,186),
    RGB565(196,146,72), RGB565(255,214,142), RGB565(112,72,28),
    RGB565(168,164,210), RGB565(224,222,255), RGB565(112,110,156), 6 },
  // 7 castle
  { RGB565(24,8,12), RGB565(78,20,20), RGB565(64,26,26), RGB565(40,14,14),
    RGB565(84,34,34), RGB565(52,20,20), RGB565(28,10,10),
    RGB565(168,72,44), RGB565(218,120,76), RGB565(86,32,18),
    RGB565(58,44,50), RGB565(96,76,84), RGB565(26,16,20), 7 }
};

static float camDraw = 0;

// ---------------------------------------------------------------- state
M5Canvas canvas(&M5.Display);
M5HatMiniJoyC joyc;
Preferences prefs;

uint8_t  tmap[VH][MAXW];
uint16_t stageW = 0;
uint8_t  stage = 0;
uint8_t  theme = 0;

enum GameState { ST_TITLE, ST_INTRO, ST_PLAY, ST_PAUSE, ST_DIE, ST_CLEAR, ST_OVER };
GameState gs = ST_TITLE;
uint32_t  stateT = 0;

uint32_t  score = 0, best = 0, coins = 0;
int8_t    lives = 3;
int16_t   timeLeft = 300;
uint32_t  timeAcc = 0;
uint8_t   unlocked = 1;

float  camX = 0;
int    shake = 0;
int    flashT = 0;
uint32_t combo = 0;
uint32_t comboT = 0;

static inline int32_t since(uint32_t now, uint32_t t0) {
  return (int32_t)(now - t0);
}
static inline int16_t clampi(int v, int a, int b) {
  return v < a ? a : (v > b ? b : v);
}

// ---------------------------------------------------------------- player
struct Player {
  float x, y, vx, vy;
  uint8_t big;          // 0 small, 1 big, 2 fire
  uint8_t face;         // 0 right, 1 left
  uint8_t onGround;
  uint8_t coyote;       // frames since leaving ground
  uint8_t jumpBuf;
  uint8_t jumping;
  uint8_t invuln;       // frames of invulnerability
  uint8_t anim;
  uint8_t dead;
  uint8_t fireCd;
  uint8_t crouch;
};

Player p;

#define PH_SMALL 13
#define PH_BIG   22
#define PW       8

static inline int playerH() { return p.big ? PH_BIG : PH_SMALL; }

// ---------------------------------------------------------------- enemies
enum { E_NONE = 0, E_GOOMBA, E_KOOPA, E_SHELL, E_FLY, E_PLANT, E_CANNON, E_BULLET, E_FISH, E_BOSS };

struct Enemy {
  uint8_t  type, alive, dir, frame, state, hp;
  float    x, y, vx, vy;
  uint32_t t0;
  uint8_t  homeY;      // for plants / flyers
  float    baseX, baseY;
};

#define MAXE 20
Enemy en[MAXE];

// fireballs
struct Ball { float x, y, vx, vy; uint8_t alive, life; uint32_t t0; };
#define MAXB 3
Ball ball[MAXB];

// particles
struct Part { float x, y, vx, vy; uint8_t life, col; };
#define MAXP 48
Part part[MAXP];

// floating score texts
struct Pop { float x, y; uint8_t life; uint16_t val; };
#define MAXPOP 8
Pop pop[MAXPOP];

// ---------------------------------------------------------------- audio
// tiny square-wave sequencer on the buzzer
#define NOTE_N 0
struct Melody { const uint16_t *freq; const uint8_t *dur; uint8_t len; };

static uint32_t lastNoteT = 0;
static uint8_t  noteIdx = 0;
static uint8_t  melodyOn = 1;
static const uint16_t *curFreq = nullptr;
static const uint8_t  *curDur = nullptr;
static uint8_t  curLen = 0;

void sfx(int f, int ms) {
  if (f <= 0) return;
  M5.Speaker.tone((float)f, (uint32_t)ms);
}

static void musicStart(const uint16_t *f, const uint8_t *d, uint8_t n) {
  curFreq = f; curDur = d; curLen = n; noteIdx = 0;
  lastNoteT = millis() - 10000;
}

static void musicTick(uint32_t now) {
  if (!melodyOn || !curFreq || curLen == 0) return;
  if (since(now, lastNoteT) < (int32_t)curDur[noteIdx]) return;
  lastNoteT = now;
  noteIdx++;
  if (noteIdx >= curLen) noteIdx = 0;
  uint16_t f = curFreq[noteIdx];
  if (f) M5.Speaker.tone((float)f, (uint32_t)curDur[noteIdx] - 6);
}

// ---------------------------------------------------------------- tiles
static inline uint8_t tileAt(int tx, int ty) {
  if (tx < 0 || tx >= (int)stageW || ty < 0 || ty >= VH) return T_EMPTY;
  return tmap[ty][tx];
}
static inline void setTile(int tx, int ty, uint8_t t) {
  if (tx < 0 || tx >= (int)stageW || ty < 0 || ty >= VH) return;
  tmap[ty][tx] = t;
}

// ================================================================ drawing
static uint16_t T;   // active theme shortcut

static void drawSky() {
  const Theme &th = TH[theme];
  int bands = 9;
  for (int i = 0; i < bands; i++) {
    int y0 = i * SH / bands;
    int y1 = (i + 1) * SH / bands;
    uint16_t c = canvas.color565(
      (int)(((th.sky0 >> 11) & 0x1F) * 8 + (((th.sky1 >> 11) & 0x1F) * 8 - ((th.sky0 >> 11) & 0x1F) * 8) * i / (bands - 1)),
      (int)(((th.sky0 >> 5) & 0x3F) * 4 + (((th.sky1 >> 5) & 0x3F) * 4 - ((th.sky0 >> 5) & 0x3F) * 4) * i / (bands - 1)),
      (int)((th.sky0 & 0x1F) * 8 + ((th.sky1 & 0x1F) * 8 - (th.sky0 & 0x1F) * 8) * i / (bands - 1)));
    canvas.fillRect(0, y0, SW, y1 - y0, c);
  }
}

// blocky pixel cloud
static void drawCloud(int x, int y, uint16_t c, uint16_t sh) {
  canvas.fillRect(x + 6, y, 16, 5, c);
  canvas.fillRect(x + 2, y + 3, 26, 6, c);
  canvas.fillRect(x, y + 6, 32, 4, c);
  canvas.fillRect(x + 2, y + 9, 28, 2, sh);
}

static void drawHills() {
  const Theme &th = TH[theme];
  if (th.style == 3) return;                      // water: no hills
  int off = (int)(camDraw * 0.25f);
  for (int i = -1; i < 6; i++) {
    int bx = i * 96 - (off % 96);
    // back hill
    for (int k = 0; k < 5; k++) {
      int w = 60 - k * 10;
      canvas.fillRect(bx + 18 + k * 5, SH - 24 - (k + 1) * 7, w, 7, th.hill2);
    }
    // front hill
    for (int k = 0; k < 5; k++) {
      int w = 40 - k * 8;
      canvas.fillRect(bx + 62 + k * 4, SH - 24 - (k + 1) * 6, w, 6, th.hill);
    }
  }
}

static void drawStars(uint32_t now) {
  for (int i = 0; i < 26; i++) {
    int sx = (i * 73 + 11) % SW;
    int sy = (i * 37 + 5) % 70;
    uint8_t a = (uint8_t)((i * 29 + (now >> 7)) % 7);
    if (a > 4) continue;
    canvas.drawPixel(sx, sy, RGB565(200, 210, 255));
    if (a == 0) { canvas.drawPixel(sx + 1, sy, RGB565(120, 130, 190)); }
  }
  // moon
  canvas.fillCircle(196, 26, 9, RGB565(246, 244, 216));
  canvas.fillCircle(200, 23, 7, TH[theme].sky0);
}

static void drawBlock(int px, int py, uint8_t t, uint32_t now, bool top) {
  const Theme &th = TH[theme];
  switch (t) {
    case T_GROUND: {
      canvas.fillRect(px, py, TILE, TILE, th.grBody);
      if (top) {
        canvas.fillRect(px, py, TILE, 4, th.grTop);
        canvas.fillRect(px, py + 4, TILE, 2, RGB565(56, 132, 52));
      }
      canvas.drawFastHLine(px, py + TILE - 1, TILE, th.grLine);
      canvas.drawPixel(px + 3, py + 7, th.grLine);
      canvas.drawPixel(px + 8, py + 10, th.grLine);
      break;
    }
    case T_DIRT: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(52, 38, 30));
      canvas.fillRect(px, py, TILE, 2, RGB565(72, 54, 42));
      canvas.drawFastHLine(px, py + TILE - 1, TILE, RGB565(34, 24, 18));
      canvas.drawPixel(px + 4, py + 5, RGB565(38, 28, 22));
      canvas.drawPixel(px + 9, py + 8, RGB565(70, 52, 40));
      break;
    }
    case T_ROCK:
    case T_STONE: {
      canvas.fillRect(px, py, TILE, TILE, th.stone);
      canvas.fillRect(px, py, TILE, 1, th.stoneHi);
      canvas.fillRect(px, py + TILE - 2, TILE, 2, th.stoneLo);
      canvas.drawFastVLine(px, py, TILE, th.stoneHi);
      canvas.drawFastVLine(px + TILE - 1, py, TILE, th.stoneLo);
      canvas.fillRect(px + 3, py + 3, 2, 2, th.stoneLo);
      break;
    }
    case T_BRICK:
    case T_BRICKC: {
      canvas.fillRect(px, py, TILE, TILE, th.bk);
      canvas.fillRect(px, py, TILE, 1, th.bkHi);
      canvas.drawFastHLine(px, py + 6, TILE, th.bkLo);
      canvas.drawFastHLine(px, py + 11, TILE, th.bkLo);
      canvas.drawFastVLine(px, py, TILE, th.bkLo);
      canvas.drawFastVLine(px + 6, py + 1, 5, th.bkLo);
      canvas.drawFastVLine(px + 3, py + 7, 4, th.bkLo);
      canvas.drawFastVLine(px + 9, py + 7, 4, th.bkLo);
      break;
    }
    case T_QCOIN:
    case T_QPOW: {
      bool blink = ((now >> 8) & 1) == 0;
      uint16_t base = blink ? RGB565(246, 172, 40) : RGB565(212, 138, 28);
      canvas.fillRect(px, py, TILE, TILE, base);
      canvas.fillRect(px, py, TILE, 1, RGB565(255, 234, 176));
      canvas.fillRect(px, py + TILE - 1, TILE, 1, RGB565(140, 82, 12));
      // rivets
      canvas.drawPixel(px + 1, py + 1, RGB565(120, 70, 10));
      canvas.drawPixel(px + 10, py + 1, RGB565(120, 70, 10));
      canvas.drawPixel(px + 1, py + 10, RGB565(120, 70, 10));
      canvas.drawPixel(px + 10, py + 10, RGB565(120, 70, 10));
      // question mark
      canvas.fillRect(px + 4, py + 3, 4, 2, RGB565(92, 52, 8));
      canvas.fillRect(px + 7, py + 4, 2, 2, RGB565(92, 52, 8));
      canvas.fillRect(px + 5, py + 6, 3, 2, RGB565(92, 52, 8));
      canvas.drawPixel(px + 5, py + 9, RGB565(92, 52, 8));
      break;
    }
    case T_USED: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(126, 86, 46));
      canvas.fillRect(px, py, TILE, 1, RGB565(158, 116, 68));
      canvas.drawRect(px + 1, py + 1, TILE - 2, TILE - 2, RGB565(96, 62, 30));
      break;
    }
    case T_PLAT: {
      canvas.fillRect(px, py, TILE, 4, th.grTop);
      canvas.fillRect(px, py + 3, TILE, 2, th.grLine);
      canvas.drawPixel(px + 2, py + 5, th.grLine);
      canvas.drawPixel(px + 8, py + 5, th.grLine);
      break;
    }
    case T_PIPE_TL: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(48, 176, 72));
      canvas.fillRect(px, py, TILE, 3, RGB565(96, 226, 112));
      canvas.fillRect(px, py + 8, TILE, 4, RGB565(28, 128, 52));
      canvas.drawFastVLine(px, py, TILE, RGB565(20, 104, 44));
      canvas.drawFastVLine(px + 3, py + 1, 2, RGB565(140, 246, 156));
      break;
    }
    case T_PIPE_TR: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(48, 176, 72));
      canvas.fillRect(px, py, TILE, 3, RGB565(96, 226, 112));
      canvas.fillRect(px, py + 8, TILE, 4, RGB565(28, 128, 52));
      canvas.drawFastVLine(px + TILE - 1, py, TILE, RGB565(20, 104, 44));
      break;
    }
    case T_PIPE_L: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(48, 176, 72));
      canvas.drawFastVLine(px + 1, py, TILE, RGB565(96, 226, 112));
      canvas.drawFastVLine(px, py, TILE, RGB565(20, 104, 44));
      break;
    }
    case T_PIPE_R: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(48, 176, 72));
      canvas.drawFastVLine(px + TILE - 1, py, TILE, RGB565(20, 104, 44));
      canvas.drawFastVLine(px + TILE - 2, py, TILE, RGB565(70, 200, 92));
      break;
    }
    case T_SPIKE: {
      canvas.fillRect(px, py + 8, TILE, 4, RGB565(120, 124, 140));
      for (int i = 0; i < 3; i++) {
        int sx = px + i * 4;
        canvas.drawFastVLine(sx + 1, py + 4, 4, RGB565(206, 212, 228));
        canvas.drawPixel(sx + 1, py + 3, RGB565(236, 240, 252));
        canvas.drawFastVLine(sx + 2, py + 5, 3, RGB565(150, 156, 176));
      }
      break;
    }
    case T_WATER: {
      canvas.fillRect(px, py, TILE, TILE, RGB565(28, 96, 168));
      canvas.fillRect(px, py, TILE, 1, RGB565(52, 128, 200));
      if (((px / TILE) + (py / TILE)) % 3 == 0)
        canvas.drawPixel(px + 5, py + 6, RGB565(70, 150, 216));
      break;
    }
    default: break;
  }
}

// coin with spin animation
static void drawCoin(float wx, float wy, uint32_t now) {
  int sx = (int)wx - (int)camDraw;
  int sy = (int)wy;
  if (sx < -12 || sx > SW) return;
  uint8_t ph = (uint8_t)((now >> 6) + (int)(wx * 0.11f)) & 7;
  int w = 3 + (ph < 4 ? ph : 7 - ph);
  int h = 9;
  int cx = sx + 6, cy = sy + 6;
  canvas.fillRect(cx - w / 2, cy - h / 2, w, h, RGB565(255, 200, 40));
  if (w > 3) canvas.fillRect(cx - w / 2 + 1, cy - h / 2 + 1, 1, h - 2, RGB565(255, 244, 170));
  canvas.drawFastHLine(cx - w / 2, cy + h / 2, w, RGB565(190, 120, 10));
}

// ---------------------------------------------------------------- hero
static void drawGuy(float fx, float fy, uint8_t big, uint8_t face, uint8_t fr,
                    uint8_t fire, uint8_t air) {
  int x = (int)fx, y = (int)fy;
  uint16_t cap  = fire ? RGB565(250, 250, 250) : RGB565(214, 48, 48);
  uint16_t capD = fire ? RGB565(190, 190, 200) : RGB565(150, 26, 30);
  uint16_t ovr  = fire ? RGB565(250, 250, 250) : RGB565(58, 96, 216);
  uint16_t ovrD = fire ? RGB565(180, 180, 190) : RGB565(32, 56, 150);
  uint16_t skin = RGB565(250, 196, 148);
  uint16_t skinD= RGB565(206, 146, 104);
  uint16_t hair = RGB565(58, 34, 22);
  uint16_t shoe = RGB565(120, 66, 32);
  uint16_t shoeD= RGB565(74, 38, 18);
  uint16_t btn  = RGB565(250, 208, 72);

  if (big) {
    // ---- head 10x12
    canvas.fillRect(x + 2, y, 6, 1, cap);
    canvas.fillRect(x + 1, y + 1, 8, 3, cap);
    canvas.fillRect(x, y + 4, 10, 1, cap);       // brim
    canvas.fillRect(x + 2, y + 4, 6, 6, skin);   // face
    canvas.fillRect(x + 1, y + 5, 1, 4, hair);
    canvas.fillRect(x + 8, y + 5, 1, 3, skinD);
    canvas.fillRect(x + 6, y + 5, 1, 2, hair);   // eye
    canvas.fillRect(x + 3, y + 8, 5, 1, hair);   // moustache
    canvas.fillRect(x + 2, y + 9, 5, 1, skinD);
    // ---- body
    canvas.fillRect(x + 1, y + 10, 8, 8, ovr);
    if (fire) canvas.fillRect(x + 1, y + 14, 8, 4, RGB565(214, 48, 48));
    canvas.fillRect(x + 1, y + 10, 8, 1, ovrD);
    canvas.fillRect(x + 1, y + 10, 2, 5, ovrD);  // strap shadow
    canvas.drawPixel(x + 3, y + 13, btn);
    canvas.drawPixel(x + 7, y + 13, btn);
    // arms
    if (air) {
      canvas.fillRect(x - 1, y + 8, 2, 4, skin);
      canvas.fillRect(x + 9, y + 8, 2, 4, skin);
    } else {
      canvas.fillRect(x - 1, y + 11, 2, 4, skin);
      canvas.fillRect(x + 9, y + 11, 2, 4, skin);
    }
    // legs
    int lo = 0;
    if (air) lo = 0;
    else if (fr == 1) lo = 1;
    else if (fr == 2) lo = -1;
    canvas.fillRect(x + 1, y + 18, 3, 3, ovr);
    canvas.fillRect(x + 6, y + 18, 3, 3, ovr);
    canvas.fillRect(x + 1 + lo, y + 19, 4, 3, shoe);
    canvas.fillRect(x + 5 - lo, y + 19, 4, 3, shoe);
    canvas.drawFastHLine(x + 1 + lo, y + 21, 4, shoeD);
    canvas.drawFastHLine(x + 5 - lo, y + 21, 4, shoeD);
    if (face) {
      // mirror-ish: hint of direction by moving the eye
      canvas.fillRect(x + 6, y + 5, 1, 2, hair);
    }
  } else {
    // ---- small 10x13
    canvas.fillRect(x + 2, y, 6, 1, cap);
    canvas.fillRect(x + 1, y + 1, 8, 2, cap);
    canvas.fillRect(x, y + 3, 10, 1, cap);
    canvas.fillRect(x + 2, y + 3, 6, 5, skin);
    canvas.fillRect(x + 1, y + 4, 1, 3, hair);
    canvas.fillRect(x + 6, y + 4, 1, 2, hair);
    canvas.fillRect(x + 3, y + 6, 4, 1, hair);
    canvas.fillRect(x + 2, y + 8, 6, 3, ovr);
    if (fire) canvas.fillRect(x + 2, y + 9, 6, 2, RGB565(214, 48, 48));
    canvas.fillRect(x + 2, y + 8, 6, 1, ovrD);
    canvas.drawPixel(x + 3, y + 9, btn);
    canvas.drawPixel(x + 6, y + 9, btn);
    canvas.fillRect(x, y + 8, 2, 3, skin);
    canvas.fillRect(x + 8, y + 8, 2, 3, skin);
    int lo = 0;
    if (!air && fr == 1) lo = 1;
    else if (!air && fr == 2) lo = -1;
    canvas.fillRect(x + 1 + lo, y + 11, 3, 2, shoe);
    canvas.fillRect(x + 5 - lo, y + 11, 3, 2, shoe);
    canvas.drawFastHLine(x + 1 + lo, y + 12, 3, shoeD);
    canvas.drawFastHLine(x + 5 - lo, y + 12, 3, shoeD);
  }
}

// ---------------------------------------------------------------- enemy art
static void drawEnemy(Enemy &e, uint32_t now) {
  int x = (int)(e.x - camDraw), y = (int)e.y;
  if (x < -24 || x > SW + 24) return;
  uint8_t fr = (uint8_t)((now >> 7) & 1);

  switch (e.type) {
    case E_GOOMBA: {
      canvas.fillRect(x + 1, y + 2, 10, 5, RGB565(150, 78, 34));
      canvas.fillRect(x + 2, y + 1, 8, 2, RGB565(180, 100, 44));
      canvas.fillRect(x + 3, y + 1, 2, 1, RGB565(208, 132, 66));
      // eyes
      canvas.fillRect(x + 3, y + 4, 2, 3, RGB565(252, 250, 240));
      canvas.fillRect(x + 7, y + 4, 2, 3, RGB565(252, 250, 240));
      canvas.drawPixel(x + 3 + (e.dir ? 0 : 1), y + 5, RGB565(30, 20, 16));
      canvas.drawPixel(x + 8, y + 5, RGB565(30, 20, 16));
      // angry brows
      canvas.fillRect(x + 3, y + 3, 2, 1, RGB565(70, 34, 16));
      canvas.fillRect(x + 7, y + 3, 2, 1, RGB565(70, 34, 16));
      canvas.fillRect(x + 1, y + 7, 10, 3, RGB565(120, 62, 28));
      // feet
      canvas.fillRect(x + (fr ? 0 : 2), y + 10, 4, 2, RGB565(60, 34, 18));
      canvas.fillRect(x + (fr ? 7 : 6), y + 10, 4, 2, RGB565(60, 34, 18));
      break;
    }
    case E_KOOPA: {
      // shell
      canvas.fillRect(x + 2, y + 4, 9, 7, RGB565(48, 168, 72));
      canvas.fillRect(x + 3, y + 5, 7, 5, RGB565(116, 226, 128));
      canvas.drawRect(x + 3, y + 5, 7, 5, RGB565(30, 116, 52));
      // head
      int hx = e.dir ? x + 1 : x + 7;
      canvas.fillRect(hx, y + 1, 4, 5, RGB565(250, 226, 120));
      canvas.drawPixel(hx + 1, y + 3, RGB565(30, 24, 16));
      canvas.drawPixel(hx + 2, y + 3, RGB565(30, 24, 16));
      // feet
      canvas.fillRect(x + (fr ? 2 : 3), y + 10, 3, 2, RGB565(230, 190, 90));
      canvas.fillRect(x + (fr ? 7 : 6), y + 10, 3, 2, RGB565(230, 190, 90));
      break;
    }
    case E_SHELL: {
      canvas.fillRect(x + 2, y + 4, 9, 7, RGB565(48, 168, 72));
      canvas.fillRect(x + 3, y + 5, 7, 5, RGB565(126, 236, 138));
      canvas.drawRect(x + 3, y + 5, 7, 5, RGB565(26, 104, 46));
      if (e.vx == 0) {
        // sleepy face
        canvas.drawPixel(x + 5, y + 7, RGB565(20, 60, 30));
        canvas.drawPixel(x + 8, y + 7, RGB565(20, 60, 30));
      }
      break;
    }
    case E_FLY: {
      uint16_t w = RGB565(250, 250, 250);
      canvas.fillRect(x - 3, y + 2 + (fr ? 0 : 2), 4, 4, w);
      canvas.fillRect(x + 9, y + 2 + (fr ? 2 : 0), 4, 4, w);
      canvas.fillRect(x + 2, y + 4, 9, 7, RGB565(48, 168, 72));
      canvas.fillRect(x + 3, y + 5, 7, 5, RGB565(116, 226, 128));
      canvas.drawRect(x + 3, y + 5, 7, 5, RGB565(30, 116, 52));
      int hx = e.dir ? x + 1 : x + 7;
      canvas.fillRect(hx, y + 1, 4, 5, RGB565(250, 226, 120));
      canvas.drawPixel(hx + 1, y + 3, RGB565(30, 24, 16));
      canvas.drawPixel(hx + 2, y + 3, RGB565(30, 24, 16));
      break;
    }
    case E_PLANT: {
      if (e.state == 0) break;      // hidden
      int rise = e.state == 1 ? 0 : 0;
      int yy = y - rise;
      canvas.fillRect(x + 4, yy + 6, 3, 7, RGB565(46, 150, 62));
      canvas.fillRect(x, yy, 11, 7, RGB565(226, 52, 52));
      canvas.fillRect(x + 1, yy + 1, 9, 2, RGB565(255, 120, 110));
      canvas.fillRect(x + 2, yy + 4, 7, 3, RGB565(250, 240, 232));
      canvas.drawPixel(x + 4, yy + 5, RGB565(40, 20, 20));
      canvas.drawPixel(x + 7, yy + 5, RGB565(40, 20, 20));
      break;
    }
    case E_CANNON: {
      canvas.fillRect(x + 1, y + 3, 10, 7, RGB565(56, 56, 66));
      canvas.fillRect(x + 1, y + 3, 10, 1, RGB565(96, 96, 110));
      canvas.fillRect(x + 8, y + 4, 3, 5, RGB565(30, 30, 36));
      canvas.fillRect(x + 5, y + 1, 4, 4, RGB565(76, 76, 88));
      break;
    }
    case E_BULLET: {
      canvas.fillCircle(x + 5, y + 5, 4, RGB565(40, 40, 48));
      canvas.fillCircle(x + 4, y + 4, 2, RGB565(84, 84, 96));
      canvas.drawPixel(x + 5, y + 4, RGB565(240, 200, 80));
      break;
    }
    case E_FISH: {
      int d = e.dir ? -1 : 1;
      canvas.fillRect(x + 2, y + 3, 7, 6, RGB565(250, 128, 64));
      canvas.fillRect(x + 3, y + 4, 4, 2, RGB565(255, 196, 140));
      int tx = d > 0 ? x : x + 9;
      canvas.fillRect(tx, y + 4, 2, 4, RGB565(230, 96, 44));
      canvas.drawPixel(x + (d > 0 ? 6 : 3), y + 4, RGB565(30, 20, 16));
      canvas.drawPixel(x + (d > 0 ? 6 : 3), y + 5, RGB565(250, 250, 250));
      break;
    }
    case E_BOSS: {
      // 24 x 24 big brute
      uint8_t hurt = (uint8_t)((now >> 5) & 1);
      uint16_t body = (e.state == 1 && hurt) ? RGB565(255, 240, 240) : RGB565(112, 40, 160);
      canvas.fillRect(x + 2, y + 4, 20, 14, body);
      canvas.fillRect(x + 4, y + 2, 16, 4, RGB565(150, 72, 208));
      canvas.fillRect(x + 1, y + 8, 22, 3, RGB565(70, 22, 110));
      // eyes
      canvas.fillRect(x + 6, y + 7, 4, 4, RGB565(255, 226, 90));
      canvas.fillRect(x + 14, y + 7, 4, 4, RGB565(255, 226, 90));
      canvas.fillRect(x + 7, y + 8, 2, 2, RGB565(40, 10, 40));
      canvas.fillRect(x + 15, y + 8, 2, 2, RGB565(40, 10, 40));
      // horns
      canvas.fillRect(x + 2, y, 3, 4, RGB565(230, 220, 200));
      canvas.fillRect(x + 19, y, 3, 4, RGB565(230, 220, 200));
      // legs
      canvas.fillRect(x + 4, y + 18, 5, 3, RGB565(70, 22, 110));
      canvas.fillRect(x + 15, y + 18, 5, 3, RGB565(70, 22, 110));
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------------------- HUD
static void drawHUD(uint32_t now) {
  canvas.fillRect(0, 0, SW, HUD_H, RGB565(14, 16, 24));
  canvas.drawFastHLine(0, HUD_H, SW, RGB565(60, 70, 96));
  canvas.setTextColor(RGB565(228, 236, 250));
  canvas.setTextSize(1);
  canvas.setTextDatum(TL_DATUM);

  char buf[20];
  snprintf(buf, sizeof(buf), "SCORE %06lu", (unsigned long)score);
  canvas.drawString(buf, 3, 2);
  snprintf(buf, sizeof(buf), "x%02lu", (unsigned long)coins);
  canvas.drawString(buf, 96, 2);
  // coin icon
  canvas.fillRect(90, 3, 3, 6, RGB565(255, 208, 60));
  char code[4];
  memcpy(code, STAGE_NAME[stage], 3); code[3] = 0;
  canvas.drawString(code, 128, 2);
  snprintf(buf, sizeof(buf), "%03d", timeLeft > 0 ? timeLeft : 0);
  canvas.setTextColor(timeLeft < 60 ? RGB565(255, 110, 96) : RGB565(228, 236, 250));
  canvas.drawString(buf, 166, 2);
  // lives
  canvas.setTextColor(RGB565(228, 236, 250));
  snprintf(buf, sizeof(buf), "%d", lives);
  canvas.drawString(buf, 203, 2);
  for (int i = 0; i < 3; i++) {
    int lx = 190 + i * 4;
    int ly = 3;
    if (i < lives) {
      canvas.drawPixel(lx + 1, ly, RGB565(214, 48, 48));
      canvas.drawPixel(lx, ly + 1, RGB565(214, 48, 48));
      canvas.drawPixel(lx + 1, ly + 1, RGB565(214, 48, 48));
      canvas.drawPixel(lx + 2, ly + 1, RGB565(214, 48, 48));
      canvas.drawPixel(lx + 1, ly + 2, RGB565(64, 96, 200));
      canvas.drawPixel(lx + 1, ly + 3, RGB565(64, 96, 200));
    }
  }
  // power level dots
  if (p.big) {
    for (int i = 0; i < p.big; i++) {
      canvas.fillRect(216 + i * 5, 4, 4, 4, i == 1 ? RGB565(255, 150, 60) : RGB565(120, 220, 150));
    }
  }
}

// ================================================================ physics
enum { I_MUSH = 0, I_FLOWER = 1 };
struct Item { float x, y, vx, vy; uint8_t rise, type, alive, onGround; };

static Item item[4];
static int  bumpTx = -1, bumpTy = -1;
static uint32_t bumpT = 0;

static inline bool solidAt(int tx, int ty) {
  return isSolid(tileAt(tx, ty));
}

static bool boxHitSolid(float x, float y, int w, int h) {
  int x0 = (int)floorf(x / TILE), x1 = (int)floorf((x + w - 0.01f) / TILE);
  int y0 = (int)floorf(y / TILE), y1 = (int)floorf((y + h - 0.01f) / TILE);
  if (x1 < 0 || x0 >= (int)stageW) return false;
  for (int ty = y0; ty <= y1; ty++)
    for (int tx = x0; tx <= x1; tx++)
      if (solidAt(tx, ty)) return true;
  return false;
}

// ---- particles
static void spawnPart(float x, float y, float vx, float vy, uint8_t life, uint8_t col) {
  for (int i = 0; i < MAXP; i++) {
    if (part[i].life) continue;
    part[i] = { x, y, vx, vy, life, col };
    return;
  }
}
static void burst(float x, float y, uint8_t col, uint8_t n) {
  for (int i = 0; i < n; i++) {
    float a = (float)random(0, 628) / 100.0f;
    float s = 0.6f + (float)random(0, 100) / 90.0f;
    spawnPart(x, y, cosf(a) * s, sinf(a) * s - 0.6f, 16 + random(0, 10), col);
  }
}
static void popup(float x, float y, uint16_t val) {
  for (int i = 0; i < MAXPOP; i++) {
    if (pop[i].life) continue;
    pop[i] = { x, y, 34, val };
    return;
  }
}

static void updateParts() {
  for (int i = 0; i < MAXP; i++) {
    if (!part[i].life) continue;
    part[i].vy += 0.16f;
    part[i].x += part[i].vx;
    part[i].y += part[i].vy;
    if (part[i].life) part[i].life--;
  }
  for (int i = 0; i < MAXPOP; i++) {
    if (!pop[i].life) continue;
    pop[i].y -= 0.55f;
    pop[i].life--;
  }
}

// ---- tiles
static void addCoin(int n) {
  coins += n;
  score += 200 * n;
  if (coins >= 100) { coins -= 100; lives++; sfx(880, 120); }
}

static void bumpBlock(int tx, int ty) {
  uint8_t t = tileAt(tx, ty);
  if (!isBumpable(t)) return;
  bumpTx = tx; bumpTy = ty; bumpT = millis();
  float wx = tx * TILE + TILE / 2.0f, wy = ty * TILE;

  if (t == T_BRICK) {
    setTile(tx, ty, T_EMPTY);
    score += 50;
    burst(wx, wy + 6, 0, 7);
    sfx(180, 60);
    shake = 2;
    return;
  }
  if (t == T_BRICKC) {
    setTile(tx, ty, T_USED);
    addCoin(1);
    spawnPart(wx, wy - 2, 0, -2.4f, 20, 1);
    sfx(1046, 70);
    return;
  }
  setTile(tx, ty, T_USED);
  if (t == T_QCOIN) {
    addCoin(1);
    spawnPart(wx, wy - 2, 0, -2.4f, 20, 1);
    sfx(1046, 70);
    popup(wx, wy - 10, 200);
    return;
  }
  // T_QPOW
  float px = tx * TILE + 1, py = ty * TILE;
  if (p.big == 2) {
    itemSpawn(px, py, I_FLOWER);
  } else {
    itemSpawn(px, py, I_MUSH);
  }
  sfx(660, 80);
}

// ---- items
static void itemSpawn(float x, float y, uint8_t type) {
  for (int i = 0; i < 4; i++) {
    if (item[i].alive) continue;
    item[i] = { x, y, 0, -0.9f, 0, type, 1, 0 };
    return;
  }
}

static void updateItems() {
  for (int i = 0; i < 4; i++) {
    Item &it = item[i];
    if (!it.alive) continue;
    if (it.rise < 16) {          // emerging from the block
      it.y -= 0.75f; it.rise++;
      if (it.rise == 16) { it.y = floorf(it.y / TILE) * TILE; }
      continue;
    }
    if (it.type == I_MUSH) {
      it.vy += 0.22f;
      if (it.vy > 5.0f) it.vy = 5.0f;
      it.x += it.vx;
      if (boxHitSolid(it.x, it.y, 10, 12)) { it.x -= it.vx; it.vx = -it.vx; }
      it.y += it.vy;
      if (boxHitSolid(it.x, it.y, 10, 12)) {
        it.y -= it.vy;
        if (it.vy > 0) { it.onGround = 1; it.vy = 0; it.vx = 0.9f * (it.vx >= 0 ? 1 : -1); }
        else it.vy = 0;
      }
    }
    // pickup
    if (fabsf(it.x - p.x) < 11 && fabsf(it.y - p.y) < 14) {
      it.alive = 0;
      score += 1000;
      popup(it.x, it.y, 1000);
      if (it.type == I_MUSH) { if (p.big == 0) { p.big = 1; p.y -= (PH_BIG - PH_SMALL); } }
      else p.big = 2;
      sfx(1320, 90); delay(30); sfx(1760, 120);
      burst(it.x + 5, it.y + 6, 3, 8);
    }
  }
}

// ---- player movement
static void bumpAbove() {
  int ty = (int)floorf((p.y - 2) / TILE);
  int cx = (int)floorf((p.x + PW * 0.5f) / TILE);
  uint8_t t = tileAt(cx, ty);
  if (isBumpable(t)) { bumpBlock(cx, ty); return; }
  // corner cases: try both edges
  int l = (int)floorf((p.x + 1) / TILE), r = (int)floorf((p.x + PW - 1) / TILE);
  if (isBumpable(tileAt(l, ty))) bumpBlock(l, ty);
  else if (isBumpable(tileAt(r, ty))) bumpBlock(r, ty);
}

static void moveX(float d) {
  if (d == 0) return;
  float step = d > 0 ? 1.0f : -1.0f;
  int n = (int)fabsf(d);
  for (int i = 0; i < n; i++) {
    p.x += step;
    if (boxHitSolid(p.x, p.y, PW, playerH())) { p.x -= step; p.vx = 0; break; }
  }
  float frac = fabsf(d) - n;
  if (frac > 0.01f) {
    p.x += step * frac;
    if (boxHitSolid(p.x, p.y, PW, playerH())) { p.x -= step * frac; p.vx = 0; }
  }
}

static void moveY(float d) {
  if (d == 0) return;
  float step = d > 0 ? 1.0f : -1.0f;
  int n = (int)fabsf(d);
  for (int i = 0; i < n; i++) {
    float oy = p.y;
    p.y += step;
    if (boxHitSolid(p.x, p.y, PW, playerH())) {
      p.y -= step;
      if (step > 0) { p.onGround = 1; }
      else { if (p.vy < -0.5f) bumpAbove(); }
      p.vy = 0;
      return;
    }
    // one-way platform
    if (step > 0) {
      int fy = (int)floorf((p.y + playerH()) / TILE);
      int x0 = (int)floorf(p.x / TILE), x1 = (int)floorf((p.x + PW - 0.01f) / TILE);
      for (int tx = x0; tx <= x1; tx++) {
        if (tileAt(tx, fy) == T_PLAT) {
          float top = fy * TILE;
          if (p.y + playerH() - 1 <= top) {
            p.y = top - playerH();
            p.vy = 0; p.onGround = 1;
            return;
          }
        }
      }
      (void)oy;
    }
  }
  float frac = fabsf(d) - n;
  if (frac > 0.01f && !p.onGround) {
    p.y += step * frac;
    if (boxHitSolid(p.x, p.y, PW, playerH())) {
      p.y -= step * frac;
      if (step > 0) p.onGround = 1;
      p.vy = 0;
    }
  }
}

// ---- player
static uint32_t jumpT = 0;
static bool jumpHeldPrev = false;

static void killPlayer() {
  if (p.dead || p.invuln) return;
  if (p.big > 0) {
    p.big = 0;
    p.y += (PH_BIG - PH_SMALL);
    p.invuln = 96;
    sfx(300, 140); shake = 4;
    burst(p.x + 5, p.y + 6, 2, 8);
    return;
  }
  p.dead = 1;
  p.vy = -3.6f;
  gs = ST_DIE;
  stateT = millis();
  sfx(200, 300);
  shake = 5;
}

static void playerHurt() { killPlayer(); }

static void updatePlayer(uint32_t now, int jx, bool jumpEdge, bool jumpHold, bool dash, bool fireEdge) {
  if (p.dead) {
    p.vy += 0.2f;
    p.y += p.vy;
    return;
  }
  if (p.invuln) p.invuln--;
  bool underwater = (theme == 3);

  // ---- horizontal
  float inp = (float)jx / 110.0f;
  if (inp > 1) inp = 1;
  if (inp < -1) inp = -1;
  if (fabsf(inp) < 0.12f) inp = 0;
  if (inp != 0) p.face = inp < 0 ? 1 : 0;

  float maxSpd = dash ? 2.50f : 1.45f;
  if (underwater) maxSpd = dash ? 1.40f : 1.05f;
  float target = inp * maxSpd;
  float acc = p.onGround ? (underwater ? 0.10f : 0.42f) : (underwater ? 0.08f : 0.30f);
  if (p.vx < target) { p.vx += acc; if (p.vx > target) p.vx = target; }
  else if (p.vx > target) { p.vx -= acc; if (p.vx < target) p.vx = target; }
  if (inp == 0 && p.onGround) {
    float fr = underwater ? 0.06f : 0.34f;
    if (p.vx > fr) p.vx -= fr; else if (p.vx < -fr) p.vx += fr; else p.vx = 0;
  }
  moveX(p.vx);

  // ---- vertical
  if (underwater) {
    p.vy += 0.055f;
    if (jumpHold || jumpEdge) p.vy -= 0.20f;
    if (p.vy > 1.5f) p.vy = 1.5f;
    if (p.vy < -1.9f) p.vy = -1.9f;
  } else {
    float g = (p.vy < 0 && jumpHold) ? 0.165f : 0.44f;
    p.vy += g;
    if (p.vy > 5.8f) p.vy = 5.8f;
    if (!jumpHold && p.vy < -2.5f) p.vy = -2.5f;   // short hop
    if (jumpEdge && p.coyote > 0) {
      p.vy = -4.00f;
      p.coyote = 0; p.jumping = 1;
      sfx(520, 70);
    }
  }
  if (p.onGround) p.coyote = 6; else if (p.coyote) p.coyote--;

  p.onGround = 0;
  moveY(p.vy);
  if (p.y > 120 + 40) {           // fell in a pit
    if (!p.dead) { p.dead = 1; gs = ST_DIE; stateT = now; sfx(200, 300); }
  }

  // ---- fireball
  if (p.fireCd) p.fireCd--;
  if (fireEdge && p.big == 2 && p.fireCd == 0) {
    int used = 0;
    for (int i = 0; i < MAXB; i++) if (ball[i].alive) used++;
    if (used < 2) {
      for (int i = 0; i < MAXB; i++) {
        if (ball[i].alive) continue;
        ball[i].alive = 1;
        ball[i].x = p.x + (p.face ? -2 : PW);
        ball[i].y = p.y + 8;
        ball[i].vx = p.face ? -3.4f : 3.4f;
        ball[i].vy = -1.2f;
        ball[i].life = 150;
        break;
      }
      p.fireCd = 14;
      sfx(900, 60);
    }
  }

  // ---- animation
  p.anim = (uint8_t)((fabsf(p.vx) > 0.2f) ? ((now >> 6) & 3) : 0);

  // ---- spike / water contact
  int cx = (int)floorf((p.x + PW * 0.5f) / TILE);
  int fy = (int)floorf((p.y + playerH() - 2) / TILE);
  if (tileAt(cx, fy) == T_SPIKE) playerHurt();
  // flag
  int ty0 = (int)floorf(p.y / TILE), ty1 = (int)floorf((p.y + playerH() - 1) / TILE);
  for (int tx = (int)floorf(p.x / TILE); tx <= (int)floorf((p.x + PW) / TILE); tx++)
    for (int ty = ty0; ty <= ty1; ty++)
      if (tileAt(tx, ty) == T_FLAG) { stageClear(); return; }

  // ---- camera
  float want = p.x - SW * 0.38f;
  if (want < 0) want = 0;
  float maxCam = (float)stageW * TILE - SW;
  if (maxCam < 0) maxCam = 0;
  if (want > maxCam) want = maxCam;
  camX += (want - camX) * 0.18f;
}

// ================================================================ enemies
static uint8_t aliveEnemies() {
  uint8_t n = 0;
  for (int i = 0; i < MAXE; i++) if (en[i].alive) n++;
  return n;
}

static int findEnemySlot() {
  for (int i = 0; i < MAXE; i++) if (!en[i].alive) return i;
  return -1;
}

static void spawnEnemy(uint8_t type, float x, float y, int dir) {
  int i = findEnemySlot();
  if (i < 0) return;
  Enemy &e = en[i];
  memset(&e, 0, sizeof(e));
  e.type = type; e.alive = 1; e.dir = dir ? 1 : 0;
  e.x = x; e.y = y; e.baseX = x; e.baseY = y;
  e.hp = 1;
  e.t0 = millis();
  if (type == E_GOOMBA) e.vx = e.dir ? -0.55f : 0.55f;
  else if (type == E_KOOPA) e.vx = e.dir ? -0.62f : 0.62f;
  else if (type == E_BOSS) e.hp = 3;
}

static void enemyDie(Enemy &e, uint8_t how) {
  e.alive = 0;
  int pts = 100;
  if (e.type == E_KOOPA) pts = 200;
  else if (e.type == E_FLY) pts = 200;
  else if (e.type == E_FISH) pts = 150;
  else if (e.type == E_PLANT) pts = 200;
  else if (e.type == E_BULLET) pts = 50;
  if (comboT && since(millis(), comboT) < 2500) combo++; else combo = 1;
  comboT = millis();
  if (combo > 8) combo = 8;
  score += pts * combo;
  popup(e.x, e.y, (uint16_t)(pts * combo));
  burst(e.x + 5, e.y + 5, how == 1 ? 3 : 0, 6);
  sfx(240, 80);
  shake = 2;
}

static void updateEnemies(uint32_t now) {
  bool underwater = (theme == 3);
  for (int i = 0; i < MAXE; i++) {
    Enemy &e = en[i];
    if (!e.alive) continue;
    // cull far away
    if (e.x - camX < -80 || e.x - camX > SW + 140) {
      if (e.type != E_BOSS) { e.alive = 0; continue; }
    }

    switch (e.type) {
      case E_GOOMBA: case E_KOOPA: case E_SHELL: {
        if (e.type == E_SHELL && e.vx == 0) break;
        float sp = (e.type == E_SHELL) ? 3.2f : fabsf(e.vx);
        e.x += e.dir ? -sp : sp;
        if (boxHitSolid(e.x, e.y, 11, 11)) {
          e.x += e.dir ? sp : -sp;
          e.dir ^= 1;
          if (e.type == E_SHELL) { e.vx = e.dir ? -3.2f : 3.2f; sfx(400, 50); }
        }
        // fall
        e.vy += 0.26f;
        if (e.vy > 5) e.vy = 5;
        e.y += e.vy;
        if (boxHitSolid(e.x, e.y, 11, 11)) {
          e.y -= e.vy; e.vy = 0;
        }
        if (e.y > 130) e.alive = 0;
        break;
      }
      case E_FLY: {
        e.x = e.baseX + sinf((float)since(now, e.t0) / 420.0f) * 22.0f;
        e.y = e.baseY + sinf((float)since(now, e.t0) / 300.0f) * 8.0f;
        e.dir = (sinf((float)since(now, e.t0) / 420.0f) > 0) ? 0 : 1;
        break;
      }
      case E_FISH: {
        e.x += e.dir ? -0.7f : 0.7f;
        if (boxHitSolid(e.x, e.y, 11, 9)) { e.x += e.dir ? 0.7f : -0.7f; e.dir ^= 1; }
        e.y += sinf((float)since(now, e.t0) / 700.0f) * 0.5f;
        break;
      }
      case E_PLANT: {
        int32_t t = since(now, e.t0) % 4200;
        if (t < 1600) e.state = 1;
        else if (t < 3600) e.state = 0;
        else e.state = 0;
        e.y = e.baseY + (e.state ? 0 : 12);
        break;
      }
      case E_CANNON: {
        int32_t t = since(now, e.t0) % 2600;
        if (t > 2500 && e.state == 0) {
          e.state = 1;
          int i2 = findEnemySlot();
          if (i2 >= 0) {
            Enemy &b = en[i2];
            memset(&b, 0, sizeof(b));
            b.type = E_BULLET; b.alive = 1;
            b.x = e.x + 4; b.y = e.y + 2;
            b.dir = (p.x + 4 > e.x) ? 0 : 1;
            b.vx = b.dir ? -1.9f : 1.9f;
            b.baseX = b.x; b.baseY = b.y;
            sfx(300, 50);
          }
        } else if (t < 2400) e.state = 0;
        break;
      }
      case E_BULLET: {
        e.x += e.vx;
        if (boxHitSolid(e.x, e.y, 9, 9) || e.x - camX < -30) e.alive = 0;
        break;
      }
      case E_BOSS: {
        int32_t t = since(now, e.t0);
        float phase = (float)(t % 4000) / 1000.0f;
        e.x = e.baseX + sinf((float)t / 900.0f) * 34.0f;
        // hop
        e.vy += 0.24f;
        if (e.vy > 5.5f) e.vy = 5.5f;
        e.y += e.vy;
        if (boxHitSolid(e.x, e.y, 24, 22)) {
          e.y -= e.vy;
          if (e.vy > 0) { e.vy = 0; if (phase > 1.6f) e.vy = -3.6f; }
          else e.vy = 0;
        }
        // fireball spit
        if (phase > 2.6f && phase < 2.7f && e.state == 0) {
          e.state = 1;
          int i2 = findEnemySlot();
          if (i2 >= 0) {
            Enemy &b = en[i2];
            memset(&b, 0, sizeof(b));
            b.type = E_BULLET; b.alive = 1;
            b.x = e.x + (p.x < e.x ? 0 : 20); b.y = e.y + 8;
            b.dir = (p.x + 4 < e.x) ? 1 : 0;
            b.vx = b.dir ? -2.2f : 2.2f;
            sfx(240, 90);
          }
        }
        if (phase < 2.0f) e.state = 0;
        if (e.hp <= 0) {
          score += 5000;
          popup(e.x, e.y, 5000);
          burst(e.x + 12, e.y + 10, 0, 18);
          shake = 8;
          e.alive = 0;
          stageClear();
        }
        break;
      }
      default: break;
    }
  }

  // shells kill other enemies
  for (int i = 0; i < MAXE; i++) {
    Enemy &a = en[i];
    if (!a.alive || a.type != E_SHELL || a.vx == 0) continue;
    for (int j = 0; j < MAXE; j++) {
      Enemy &b = en[j];
      if (!b.alive || i == j) continue;
      if (b.type == E_SHELL) continue;
      if (fabsf(a.x - b.x) < 11 && fabsf(a.y - b.y) < 11) {
        if (b.type == E_BOSS) { b.hp--; b.state = 1; }
        else enemyDie(b, 1);
        sfx(500, 40);
      }
    }
  }
}

// ---- fireballs
static void updateBalls() {
  for (int i = 0; i < MAXB; i++) {
    Ball &b = ball[i];
    if (!b.alive) continue;
    b.life--;
    if (b.life == 0) { b.alive = 0; continue; }
    b.vy += 0.28f;
    if (b.vy > 3.2f) b.vy = 3.2f;
    b.x += b.vx;
    if (boxHitSolid(b.x, b.y, 6, 6)) {
      b.x -= b.vx; b.alive = 0;
      burst(b.x + 3, b.y + 3, 3, 4);
      continue;
    }
    b.y += b.vy;
    if (boxHitSolid(b.x, b.y, 6, 6)) {
      b.y -= b.vy;
      if (b.vy > 0) b.vy = -2.6f; else b.vy = 0;
    }
    if (b.y > 140) b.alive = 0;
    // hit enemies
    for (int j = 0; j < MAXE; j++) {
      Enemy &e = en[j];
      if (!e.alive) continue;
      if (e.type == E_BULLET) continue;
      if (fabsf(b.x - e.x) < 9 && fabsf(b.y - e.y) < 10) {
        if (e.type == E_BOSS) { e.hp--; e.state = 1; sfx(300, 60); }
        else if (e.type == E_PLANT || e.type == E_CANNON) enemyDie(e, 1);
        else enemyDie(e, 1);
        b.alive = 0;
        burst(b.x, b.y, 3, 5);
        break;
      }
    }
  }
}

// ---- player vs enemy
static void playerVsEnemy() {
  if (p.dead) return;
  int ph = playerH();
  for (int i = 0; i < MAXE; i++) {
    Enemy &e = en[i];
    if (!e.alive) continue;
    if (e.type == E_BULLET) {
      if (fabsf((e.x + 4) - (p.x + PW / 2)) < 9 && fabsf((e.y + 4) - (p.y + ph / 2)) < ph / 2 + 4) {
        e.alive = 0;
        playerHurt();
      }
      continue;
    }
    if (e.type == E_PLANT && e.state == 0) continue;
    if (e.type == E_CANNON) {
      if (fabsf((e.x + 6) - (p.x + PW / 2)) < 11 && fabsf((e.y + 6) - (p.y + ph / 2)) < ph / 2 + 5) playerHurt();
      continue;
    }
    float ew = (e.type == E_BOSS) ? 24 : 11;
    float eh = (e.type == E_BOSS) ? 21 : 11;
    if (fabsf((e.x + ew / 2) - (p.x + PW / 2)) < (ew + PW) / 2 - 1 &&
        fabsf((e.y + eh / 2) - (p.y + ph / 2)) < (eh + ph) / 2 - 1) {
      bool stomp = (p.vy > 0.5f) && ((p.y + ph) - e.y < 10 + p.vy);
      if (stomp) {
        // bounce
        p.vy = -3.6f;
        p.y = e.y - ph;
        if (e.type == E_BOSS) {
          e.hp--; e.state = 1;
          score += 500; popup(e.x, e.y, 500);
          sfx(320, 90); shake = 5;
          if (e.hp <= 0) {
            score += 5000;
            burst(e.x + 12, e.y + 10, 0, 20);
            shake = 9;
            e.alive = 0;
            stageClear();
          }
        } else if (e.type == E_KOOPA) {
          e.type = E_SHELL; e.vx = 0; e.dir = 0;
          score += 100; popup(e.x, e.y, 100);
          sfx(420, 60);
        } else if (e.type == E_SHELL) {
          if (e.vx == 0) { e.dir = (p.x + PW / 2 < e.x + 5) ? 0 : 1; e.vx = e.dir ? -3.2f : 3.2f; }
          else { e.vx = 0; e.dir = 0; }
          sfx(380, 50);
        } else if (e.type == E_PLANT) {
          playerHurt();
        } else {
          enemyDie(e, 0);
        }
      } else if (e.type == E_SHELL && e.vx == 0) {
        e.dir = (p.x + PW / 2 < e.x + 5) ? 0 : 1;
        e.vx = e.dir ? -3.2f : 3.2f;
        sfx(380, 50);
        p.x += (e.dir ? 3 : -3);
      } else {
        playerHurt();
      }
    }
  }
  // item pickup handled in updateItems
}

// ---- coins in the map
static void pickupCoins() {
  int x0 = (int)floorf(p.x / TILE), x1 = (int)floorf((p.x + PW) / TILE);
  int y0 = (int)floorf(p.y / TILE), y1 = (int)floorf((p.y + playerH()) / TILE);
  for (int ty = y0; ty <= y1; ty++)
    for (int tx = x0; tx <= x1; tx++) {
      if (tileAt(tx, ty) == T_COIN) {
        setTile(tx, ty, T_EMPTY);
        addCoin(1);
        spawnPart(tx * TILE + 6, ty * TILE + 6, 0, -1.2f, 14, 1);
        sfx(1180, 50);
      }
    }
}

// ================================================================ stage

static void loadStage(uint8_t idx) {
  stage = idx;
  theme = STAGE_THEME[idx];
  stageW = STAGE_W[idx];
  memset(tmap, 0, sizeof(tmap));
  for (int i = 0; i < MAXE; i++) en[i].alive = 0;
  for (int i = 0; i < MAXB; i++) ball[i].alive = 0;
  for (int i = 0; i < 4; i++) item[i].alive = 0;
  for (int i = 0; i < MAXP; i++) part[i].life = 0;
  for (int i = 0; i < MAXPOP; i++) pop[i].life = 0;

  for (int y = 0; y < VH; y++) {
    const char *row = STAGE_MAP[idx][y];
    int n = (int)strlen(row);
    for (int x = 0; x < n && x < MAXW; x++) {
      char c = row[x];
      uint8_t t = T_EMPTY;
      switch (c) {
        case '#': t = T_GROUND; break;
        case '.': t = T_DIRT; break;
        case 'B': t = T_BRICK; break;
        case 'b': t = T_BRICKC; break;
        case '?': t = T_QCOIN; break;
        case 'M': t = T_QPOW; break;
        case 'S': t = T_STONE; break;
        case '=': t = T_PLAT; break;
        case 'P': t = T_PIPE_L; break;   // fixed up below
        case 'o': t = T_COIN; break;
        case '^': t = T_SPIKE; break;
        case '~': t = T_WATER; break;
        case '|': t = T_FLAG; break;
        default: t = T_EMPTY; break;
      }
      if (c == 'g' || c == 't' || c == 'k' || c == 'f' || c == 'c' || c == 'T') {
        t = T_EMPTY;
      }
      tmap[y][x] = t;
    }
  }
  // pipes: top lip vs body
  for (int y = 0; y < VH; y++)
    for (int x = 0; x < (int)stageW; x++) {
      if (tmap[y][x] != T_PIPE_L) continue;
      bool left = (x > 0 && tmap[y][x - 1] == T_PIPE_L);
      bool above = (y > 0 && (tmap[y - 1][x] == T_PIPE_L));
      if (!above) tmap[y][x] = left ? T_PIPE_TR : T_PIPE_TL;
      else tmap[y][x] = left ? T_PIPE_R : T_PIPE_L;
    }
  // entities
  for (int y = 0; y < VH; y++) {
    const char *row = STAGE_MAP[idx][y];
    int n = (int)strlen(row);
    for (int x = 0; x < n && x < MAXW; x++) {
      char c = row[x];
      float wx = x * TILE, wy = y * TILE;
      if (c == 'g') spawnEnemy(E_GOOMBA, wx + 0.5f, wy + 1, 1);
      else if (c == 't') spawnEnemy(E_KOOPA, wx + 0.5f, wy + 1, 1);
      else if (c == 'k') spawnEnemy(E_FLY, wx + 0.5f, wy, 1);
      else if (c == 'f') spawnEnemy(E_PLANT, wx + 0.5f, wy, 0);
      else if (c == 'c') spawnEnemy(E_CANNON, wx + 1, wy + 2, 0);
      else if (c == 'T') spawnEnemy(E_BOSS, wx + 2, wy, 0);
    }
  }
  p.x = 2 * TILE;
  p.y = (FLOOR_ROW - 1) * TILE - PH_SMALL - 1;
  if (p.big == 0) p.y = (FLOOR_ROW - 1) * TILE - PH_SMALL - 1;
  else p.y = (FLOOR_ROW - 1) * TILE - PH_BIG - 1;
  p.vx = 0; p.vy = 0; p.onGround = 1; p.dead = 0; p.invuln = 40; p.fireCd = 0;
  camX = 0;
  timeLeft = 300;
  timeAcc = 0;
  gs = ST_INTRO;
  stateT = millis();
}

// ================================================================ render
static void drawFlag(int px, int py) {
  canvas.fillRect(px + 5, py - 108, 2, 120, RGB565(200, 208, 224));
  canvas.fillRect(px + 5, py - 110, 3, 3, RGB565(250, 220, 90));
  canvas.fillRect(px + 7, py - 106, 10, 6, RGB565(230, 60, 60));
  canvas.fillRect(px + 7, py - 105, 8, 4, RGB565(250, 110, 110));
}

static void drawScenery(uint32_t now) {
  const Theme &th = TH[theme];
  if (theme == 1 || theme == 5 || theme == 7) {
    uint16_t bc = (theme == 1) ? RGB565(32, 32, 62) : (theme == 5) ? RGB565(46, 40, 38) : RGB565(58, 22, 22);
    int off = (int)(camDraw * 0.6f) % 32;
    for (int y = HUD_H + 6; y < SH; y += 18) {
      int rowOff = ((y / 18) & 1) ? 16 : 0;
      for (int x = -32; x < SW + 32; x += 32) {
        canvas.drawRect(x - off + rowOff, y, 30, 16, bc);
      }
    }
  }
  if (theme == 4) drawStars(now);
  if (theme == 2 || theme == 6) {
    int off = (int)(camDraw * 0.35f);
    for (int i = -1; i < 5; i++) {
      int cx = i * 130 - (off % 130);
      drawCloud(cx, 26, RGB565(255, 255, 255), RGB565(206, 216, 240));
      drawCloud(cx + 60, 54, RGB565(236, 240, 255), RGB565(196, 206, 236));
    }
  } else if (theme == 0) {
    int off = (int)(camDraw * 0.3f);
    for (int i = -1; i < 4; i++) {
      int cx = i * 120 - (off % 120);
      drawCloud(cx, 24, RGB565(250, 252, 255), RGB565(214, 224, 244));
    }
  }
  if (theme == 3) {
    // water surface + caustics
    for (int x = 0; x < SW; x += 4) {
      int yy = HUD_H + 2 + (int)(2.2f * sinf((x + camDraw) * 0.05f + now * 0.0012f));
      canvas.fillRect(x, HUD_H, 4, yy - HUD_H + 14, RGB565(24, 86, 150));
      canvas.drawFastHLine(x, yy, 4, RGB565(70, 150, 216));
    }
  }
}

static void drawTiles(uint32_t now) {
  int c0 = (int)floorf(camDraw / TILE);
  for (int tx = c0 - 1; tx <= c0 + VW + 1; tx++) {
    int px = tx * TILE - (int)camDraw;
    if (px < -TILE || px > SW) continue;
    for (int ty = 0; ty < VH; ty++) {
      uint8_t t = tileAt(tx, ty);
      if (!t) continue;
      int py = ty * TILE + HUD_H;
      if (t == T_COIN) { drawCoin(tx * TILE, py, now); continue; }
      if (t == T_FLAG) { drawFlag(px, py); continue; }
      if (tx == bumpTx && ty == bumpTy) {
        int32_t a = since(now, bumpT);
        if (a >= 0 && a < 120) py -= (int)(6.0f * sinf((float)a / 120.0f * 3.14159f));
      }
      bool top = (ty == 0) || (tileAt(tx, ty - 1) == T_EMPTY);
      drawBlock(px, py, t, now, top);
    }
  }
}

static void drawItems(uint32_t now) {
  for (int i = 0; i < 4; i++) {
    Item &it = item[i];
    if (!it.alive) continue;
    int x = (int)(it.x - camDraw), y = (int)(it.y + HUD_H);
    if (it.type == I_MUSH) {
      canvas.fillRect(x, y + 5, 10, 7, RGB565(250, 226, 186));
      canvas.fillRect(x, y + 9, 10, 3, RGB565(206, 168, 132));
      canvas.fillRect(x + 1, y, 8, 6, RGB565(226, 56, 48));
      canvas.fillRect(x + 2, y + 1, 3, 3, RGB565(252, 252, 244));
      canvas.fillRect(x + 6, y + 2, 2, 2, RGB565(252, 252, 244));
      canvas.drawPixel(x + 3, y + 6, RGB565(30, 20, 20));
      canvas.drawPixel(x + 6, y + 6, RGB565(30, 20, 20));
    } else {
      uint8_t ph = (uint8_t)((now >> 7) & 1);
      canvas.fillRect(x + 4, y + 7, 3, 6, RGB565(60, 176, 72));
      canvas.fillRect(x + 1, y + 7, 3, 3, RGB565(60, 176, 72));
      canvas.fillRect(x + 7, y + 7, 3, 3, RGB565(60, 176, 72));
      canvas.fillRect(x + 1, y + 1, 8, 7, ph ? RGB565(255, 132, 40) : RGB565(250, 200, 50));
      canvas.fillRect(x + 2, y + 2, 2, 2, RGB565(255, 240, 200));
      canvas.drawPixel(x + 4, y + 5, RGB565(120, 20, 10));
      canvas.drawPixel(x + 6, y + 5, RGB565(120, 20, 10));
    }
  }
}

static void drawBalls() {
  for (int i = 0; i < MAXB; i++) {
    Ball &b = ball[i];
    if (!b.alive) continue;
    int x = (int)(b.x - camDraw), y = (int)(b.y + HUD_H);
    canvas.fillCircle(x + 3, y + 3, 4, RGB565(240, 96, 24));
    canvas.fillCircle(x + 3, y + 3, 3, RGB565(255, 176, 40));
    canvas.fillCircle(x + 3, y + 3, 1, RGB565(255, 244, 200));
  }
}

static void drawParts() {
  for (int i = 0; i < MAXP; i++) {
    if (!part[i].life) continue;
    int x = (int)(part[i].x - camDraw), y = (int)(part[i].y + HUD_H);
    if (x < -4 || x > SW) continue;
    uint16_t c = part[i].col == 0 ? RGB565(190, 100, 56)
               : part[i].col == 1 ? RGB565(255, 208, 72)
               : part[i].col == 2 ? RGB565(250, 250, 250)
               : RGB565(255, 150, 60);
    canvas.fillRect(x, y, 2, 2, c);
  }
  for (int i = 0; i < MAXPOP; i++) {
    if (!pop[i].life) continue;
    char buf[8];
    snprintf(buf, sizeof(buf), "+%u", pop[i].val);
    canvas.setTextColor(RGB565(255, 236, 140));
    canvas.setTextDatum(TL_DATUM);
    canvas.drawString(buf, (int)(pop[i].x - camDraw), (int)(pop[i].y + HUD_H));
  }
}

static void drawPlayerSprite(uint32_t now) {
  if (p.dead) {
    int x = (int)(p.x - camDraw) - 1, y = (int)(p.y + HUD_H);
    drawGuy(x, y, 0, p.face, 0, 0, 1);
    return;
  }
  if (p.invuln && ((now >> 2) & 1)) return;
  int x = (int)(p.x - camDraw) - 1;
  int y = (int)(p.y + HUD_H);
  bool air = !p.onGround;
  uint8_t fr = air ? 0 : (uint8_t)(p.anim & 3);
  if (fr == 3) fr = 1;
  drawGuy(x, y, p.big, p.face, fr, p.big == 2, air);
}

static void render(uint32_t now) {
  drawSky();
  if (theme == 0 || theme == 4) drawHills();
  if (theme == 5) drawHills();
  drawScenery(now);
  drawTiles(now);
  drawItems(now);
  for (int i = 0; i < MAXE; i++) if (en[i].alive) drawEnemy(en[i], now);
  drawBalls();
  drawPlayerSprite(now);
  drawParts();
  drawHUD(now);

  // vignette-ish edge tint on water
  if (theme == 3) {
    for (int y = HUD_H; y < SH; y += 3)
      canvas.drawFastHLine(0, y, SW, RGB565(20, 70, 128));
  }
}

// ================================================================ flow
static void stageClear() {
  if (gs != ST_PLAY) return;
  gs = ST_CLEAR;
  stateT = millis();
  score += 500 + stage * 100;
  if (stage + 1 < STAGE_COUNT && stage + 1 >= unlocked) {
    unlocked = stage + 1;
    prefs.putUChar("unlock", unlocked);
  }
  if (score > best) { best = score; prefs.putUInt("best", best); }
  sfx(784, 90);
}

static void respawn() {
  if (lives > 0) {
    lives--;
    timeLeft = 300;
    loadStage(stage);
  } else {
    gs = ST_OVER;
    stateT = millis();
    if (score > best) { best = score; prefs.putUInt("best", best); }
  }
}

// ---- melodies (original, 8-bit flavoured)
static const uint16_t MEL_A[] = { 587, 659, 784, 659, 587, 523, 440, 523,
                                  587, 659, 784, 880, 784, 659, 587, 0 };
static const uint8_t  DUR_A[] = { 120, 120, 120, 120, 120, 120, 160, 120,
                                  120, 120, 120, 120, 120, 120, 190, 130 };
static const uint16_t MEL_B[] = { 262, 0, 311, 0, 349, 0, 311, 0,
                                  294, 0, 262, 0, 233, 0, 196, 0 };
static const uint8_t  DUR_B[] = { 150, 60, 150, 60, 150, 60, 150, 60,
                                  150, 60, 150, 60, 150, 60, 200, 90 };
static const uint16_t MEL_C[] = { 440, 466, 440, 392, 349, 392, 440, 523,
                                  494, 466, 440, 392, 349, 0, 0, 0 };
static const uint8_t  DUR_C[] = { 130, 130, 130, 130, 130, 130, 130, 130,
                                  130, 130, 130, 130, 180, 60, 60, 60 };

static void setMusic(uint8_t which) {
  static uint8_t cur = 255;
  if (cur == which) return;
  cur = which;
  if (which == 0) musicStart(MEL_A, DUR_A, 16);
  else if (which == 1) musicStart(MEL_B, DUR_B, 16);
  else if (which == 2) musicStart(MEL_C, DUR_C, 16);
  else { curFreq = nullptr; }
}

// ================================================================ input
static int  gJX = 0;
static bool jbPrev = false;

static void pollInput() {
  if (joyc.getButtonStatus()) { /* handled by caller */ }
  // landscape (rotation 1): screen-horizontal maps to the stick's Y axis
  gJX = (int)(int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit) * JOY_Y_SIGN;
  if (abs(gJX) < JOY_DEAD) gJX = 0;
}

// ================================================================ setup
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  M5.Display.fillScreen(TFT_BLACK);
  Serial.begin(115200);

  canvas.setColorDepth(16);
  canvas.createSprite(SW, SH);
  canvas.setTextWrap(false);

  bool ok = false;
  for (int i = 0; i < 20 && !ok; i++) {
    ok = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!ok) delay(100);
  }
  if (ok) joyc.setLEDColor(0x00FF66);

  prefs.begin("pipe", false);
  best = prefs.getUInt("best", 0);
  unlocked = prefs.getUChar("unlock", 0);
  if (unlocked >= STAGE_COUNT) unlocked = STAGE_COUNT - 1;

  randomSeed(esp_random());
  gs = ST_TITLE;
  stateT = millis();
}

// ================================================================ loop
static uint32_t lastMs = 0;
static float accMs = 0;
static bool started = false;

void loop() {
  M5.update();
  uint32_t now = millis();
  if (!lastMs) lastMs = now;
  uint32_t dt = now - lastMs;
  lastMs = now;
  accMs += (float)dt;
  if (accMs > 120) accMs = 120;

  pollInput();
  bool jb = joyc.getButtonStatus() > 0;
  bool jbEdge = jb && !jbPrev;
  jbPrev = jb;
  bool aEdge = M5.BtnA.wasPressed();
  bool aHold = M5.BtnA.isPressed();
  bool bEdge = M5.BtnB.wasPressed();
  bool bHold = M5.BtnB.isPressed();

  bool first = true;
  while (accMs >= 16.0f) {
    accMs -= 16.0f;
    bool ae = aEdge && first, be = bEdge && first, je = jbEdge && first;
    first = false;

    switch (gs) {
      case ST_TITLE: {
        if (ae || be || je) {
          lives = 3; score = 0; coins = 0;
          p.big = 0;
          loadStage(unlocked);
          started = true;
        }
        break;
      }
      case ST_INTRO: {
        if (since(now, stateT) > 1300) { gs = ST_PLAY; p.invuln = 20; }
        break;
      }
      case ST_PLAY: {
        if (bEdge && p.big == 2) { /* fire handled below */ }
        updatePlayer(now, gJX, ae, aHold, bHold, be);
        if (gs != ST_PLAY) break;
        updateEnemies(now);
        updateBalls();
        playerVsEnemy();
        pickupCoins();
        updateItems();
        updateParts();
        if (je) { gs = ST_PAUSE; stateT = now; }
        // timer
        timeAcc += 16;
        if (timeAcc >= 1000) { timeAcc -= 1000; if (timeLeft > 0) timeLeft--; }
        if (timeLeft == 0 && !p.dead) { p.dead = 1; gs = ST_DIE; stateT = now; }
        break;
      }
      case ST_PAUSE: {
        if (ae || be || je) { gs = ST_PLAY; stateT = now; }
        break;
      }
      case ST_DIE: {
        updatePlayer(now, 0, false, false, false, false);
        updateParts();
        if (since(now, stateT) > 1500) respawn();
        break;
      }
      case ST_CLEAR: {
        updateParts();
        if (since(now, stateT) > 2200) {
          if (stage + 1 < STAGE_COUNT) loadStage(stage + 1);
          else { gs = ST_OVER; stateT = now; }
        }
        break;
      }
      case ST_OVER: {
        if (ae || be || je) { gs = ST_TITLE; stateT = now; }
        break;
      }
    }
  }

  // music per state
  if (gs == ST_PLAY) {
    if (theme == 1 || theme == 5) setMusic(1);
    else if (theme == 7) setMusic(2);
    else setMusic(0);
  } else if (gs == ST_TITLE || gs == ST_OVER) setMusic(0);
  musicTick(now);

  // ---- draw
  shake = shake > 0 ? shake - 1 : 0;
  camDraw = camX;
  if (shake > 1) camDraw += (float)((shake & 1) ? shake : -shake) * 0.6f;

  if (gs == ST_TITLE) {
    // title screen
    drawSky();
    for (int i = 0; i < 3; i++) drawCloud((int)(now / 40 + i * 90) % (SW + 60) - 40, 18 + i * 26,
                                         RGB565(250, 252, 255), RGB565(210, 222, 244));
    canvas.fillRect(0, 118, SW, 17, RGB565(88, 196, 72));
    canvas.fillRect(0, 124, SW, 11, RGB565(140, 92, 44));
    canvas.setTextDatum(TL_DATUM);
    canvas.setTextColor(RGB565(30, 40, 60));
    canvas.setTextSize(3);
    canvas.drawString("PIPE", 12, 26);
    canvas.setTextColor(RGB565(200, 44, 44));
    canvas.drawString("RUNNER", 60, 52);
    canvas.setTextSize(1);
    canvas.setTextColor(RGB565(24, 30, 44));
    canvas.drawString("M5StickC Plus + JoyC", 66, 80);
    canvas.drawString("A: jump   B: dash/fire   stick: move", 12, 96);
    char b[32];
    snprintf(b, sizeof(b), "BEST %lu   START>", (unsigned long)best);
    canvas.drawString(b, 12, 107);
    // hero
    drawGuy(190, 88, 0, 0, (uint8_t)((now >> 6) & 1), 0, 0);
  } else {
    render(now);

    if (gs == ST_INTRO) {
      int32_t t = since(now, stateT);
      if (t < 1300) {
        canvas.fillRect(0, 52, SW, 30, RGB565(0, 0, 0));
        canvas.setTextDatum(TL_DATUM);
        canvas.setTextColor(RGB565(255, 236, 150));
        canvas.setTextSize(1);
        canvas.drawString(STAGE_NAME[stage], 8, 56);
        canvas.drawString("GET READY", 8, 68);
      }
    } else if (gs == ST_CLEAR) {
      canvas.fillRect(0, 52, SW, 30, RGB565(0, 0, 0));
      canvas.setTextColor(RGB565(255, 236, 150));
      canvas.drawString("STAGE CLEAR!", 8, 56);
      char b[32];
      snprintf(b, sizeof(b), "SCORE %lu", (unsigned long)score);
      canvas.drawString(b, 8, 68);
    } else if (gs == ST_PAUSE) {
      canvas.fillRect(0, 50, SW, 28, RGB565(10, 12, 20));
      canvas.setTextColor(RGB565(240, 246, 255));
      canvas.drawString("PAUSED  -  press any button", 14, 60);
    } else if (gs == ST_OVER) {
      canvas.fillRect(0, 44, SW, 46, RGB565(10, 12, 20));
      canvas.setTextDatum(TL_DATUM);
      canvas.setTextColor(score > best ? RGB565(120, 230, 140) : RGB565(255, 120, 100));
      canvas.setTextSize(2);
      canvas.drawString(stage + 1 >= STAGE_COUNT ? "ALL CLEAR" : "GAME OVER", 40, 50);
      canvas.setTextSize(1);
      char b[32];
      snprintf(b, sizeof(b), "SCORE %lu   BEST %lu", (unsigned long)score, (unsigned long)best);
      canvas.setTextColor(RGB565(230, 238, 250));
      canvas.drawString(b, 24, 74);
      canvas.drawString("press A to return", 54, 84);
    }
  }

  canvas.pushSprite(0, 0);
}

// END-OF-FILE













