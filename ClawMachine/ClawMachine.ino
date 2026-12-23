/* =====================================================================
   CLAW MACHINE  —  M5StickC Plus + Hat Mini JoyC
   2.5D 抓娃娃机 / 摇杆精确 XY 定位 / 瞄准精度决定抓力 / 20 只毛绒
   ===================================================================== */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>
#include <Preferences.h>
#include <math.h>

// ---------------- 摇杆 ----------------
#define JOY_X_SIGN   1
#define JOY_Y_SIGN  -1
#define JOY_DEAD    42

// ---------------- 版面 ----------------
#define SW           135
#define SH           240

#define HUD_H        26
#define CAP_Y0       26      // 机箱顶盖
#define CAP_Y1       44
#define BOX_Y0       44      // 玻璃箱内腔顶
#define GY0          78      // 地面后边缘
#define GY1          200     // 地面前边缘
#define GY_D         (GY1 - GY0)
#define CX           67.5f
#define GW0          96.0f   // 地面后边缘宽
#define GW1          128.0f  // 地面前边缘宽

#define BOT_Y0       200     // 机箱下沿 / 取物口面板
#define CLAW_RISE    44.0f   // 爪子抬到最高时的屏幕高度差

#define RGB565(r,g,b) ((uint16_t)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

// ---------------- 配色 ----------------
static const uint16_t C_BG      = RGB565( 12,  13,  22);
static const uint16_t C_TEXT    = RGB565(228, 236, 250);
static const uint16_t C_DIM     = RGB565(110, 122, 146);
static const uint16_t C_GOLD    = RGB565(255, 206,  92);
static const uint16_t C_WHITE   = RGB565(252, 252, 255);

static const uint16_t C_RED     = RGB565(198,  46,  58);   // 机箱主色
static const uint16_t C_RED_HI  = RGB565(252, 124, 124);
static const uint16_t C_RED_LO  = RGB565(130,  22,  34);
static const uint16_t C_FRAME   = RGB565(206, 220, 242);   // 玻璃金属框
static const uint16_t C_FRAME_D = RGB565(108, 124, 154);
static const uint16_t C_WALL    = RGB565( 34,  44,  74);   // 箱内后壁
static const uint16_t C_WALL_HI = RGB565( 56,  72, 110);
static const uint16_t C_CARPET  = RGB565( 70,  62, 106);   // 地毯
static const uint16_t C_CARPET2 = RGB565( 58,  52,  90);
static const uint16_t C_CARPET3 = RGB565( 92,  80, 130);
static const uint16_t C_INWALL  = RGB565( 24,  24,  40);   // 梯形外侧内壁
static const uint16_t C_HOLE    = RGB565(  6,   6,  10);
static const uint16_t C_METAL   = RGB565(198, 208, 226);
static const uint16_t C_METAL_D = RGB565(110, 118, 138);
static const uint16_t C_CABLE   = RGB565(136, 144, 162);

// 娃娃配色：基色 / 亮 / 暗
struct DColor { uint16_t base, hi, lo; };
enum { D_BEAR = 0, D_RABBIT, D_CAT, D_PENGUIN, D_STAR, D_TYPE_N };
static const DColor DC[D_TYPE_N] = {
  { RGB565(186, 132,  88), RGB565(230, 184, 138), RGB565(110,  70,  40) }, // 熊
  { RGB565(246, 222, 230), RGB565(255, 250, 254), RGB565(184, 144, 160) }, // 兔
  { RGB565(250, 174,  90), RGB565(255, 220, 158), RGB565(166,  98,  36) }, // 猫
  { RGB565(104, 124, 164), RGB565(158, 182, 222), RGB565( 44,  58,  88) }, // 企鹅
  { RGB565(255, 216,  96), RGB565(255, 248, 186), RGB565(188, 140,  22) }, // 星星
};
static const uint16_t D_SCORE[D_TYPE_N] = { 10, 15, 20, 30, 50 };
static const float    D_GRIP [D_TYPE_N] = { 1.00f, 0.94f, 0.96f, 0.80f, 0.88f };

// ---------------- 对象 ----------------
struct JoyIn { float nx, ny; bool btn; };

M5Canvas canvas(&M5.Display);
M5Canvas bg(&M5.Display);
bool bgOk = false;
M5HatMiniJoyC joyc;
bool joycReady = false;
Preferences prefs;

// ---------------- 娃娃 ----------------
#define DOLL_MAX 22
struct Doll {
  uint8_t type;
  float   u, v;      // 0..1 平面坐标
  float   br;        // 基准半径
  bool    alive;
  bool    held;
  float   born;      // 0..1 出场动画
  float   popT;      // 落地弹跳
};
Doll dolls[DOLL_MAX];
int  dollAlive = 0;

// ---------------- 爪子 ----------------
struct {
  float u, v;
  float h;         // 0 = 顶部, 1 = 贴地
  float close;     // 0 张开, 1 合拢
  int   hold;      // 抓住的娃娃索引
  float grip;      // 抓力 0..1
} claw;

// ---------------- 游戏状态 ----------------
enum GState { ST_TITLE, ST_IDLE, ST_DOWN, ST_CLOSE, ST_LIFT, ST_CARRY, ST_RELEASE, ST_RESULT };
GState gstate = ST_TITLE;

uint32_t score = 0, bestScore = 0;
int coins = 5;
int caught = 0;
uint32_t stT = 0;          // 状态计时起点
float    stP = 0;          // 状态进度 0..1
float    carryFromU, carryFromV, carryDur = 1.0f;
float    clawSway = 0;     // 提着时的摆动
uint32_t lastCatchT = 0;
int      shake = 0;
bool     soundOn = true;

// 粒子
#define PT_MAX 90
struct Part { float x, y, vx, vy, life, maxLife; uint16_t col; uint8_t sz; };
Part parts[PT_MAX];

// 飘字
struct Pop { float x, y, life; int16_t val; uint16_t col; bool on; };
#define POP_MAX 6
Pop pops[POP_MAX];

// ---------------- 投影 ----------------
static inline float pscale(float v) { return 0.66f + 0.46f * v; }
static inline int16_t pxf(float u, float v) {
  float w = GW0 + (GW1 - GW0) * v;
  return (int16_t)(CX + (u - 0.5f) * w);
}
static inline int16_t pyf(float v) { return (int16_t)(GY0 + v * GY_D); }

static inline float clampf(float a, float lo, float hi) {
  return a < lo ? lo : (a > hi ? hi : a);
}
static inline float rnd01() { return random(0, 10000) / 10000.0f; }

// ---------------- 音效 ----------------
static void sfx(int freq, int ms) {
  if (!soundOn) return;
  M5.Speaker.tone(freq, ms);
}

// ---------------- 粒子 ----------------
void spawnBurst(float x, float y, uint16_t col, int n, float spd) {
  for (int i = 0; i < PT_MAX && n > 0; i++) {
    if (parts[i].life > 0) continue;
    float a = rnd01() * 6.2832f;
    float s = spd * (0.35f + rnd01() * 0.9f);
    parts[i].x = x; parts[i].y = y;
    parts[i].vx = cosf(a) * s;
    parts[i].vy = sinf(a) * s - 22.0f;
    parts[i].maxLife = parts[i].life = 0.35f + rnd01() * 0.55f;
    parts[i].col = col;
    parts[i].sz = (rnd01() > 0.7f) ? 2 : 1;
    n--;
  }
}

void updateParts(float dt) {
  for (int i = 0; i < PT_MAX; i++) {
    if (parts[i].life <= 0) continue;
    parts[i].life -= dt;
    parts[i].vy += 190.0f * dt;
    parts[i].x += parts[i].vx * dt;
    parts[i].y += parts[i].vy * dt;
  }
}

void drawParts() {
  for (int i = 0; i < PT_MAX; i++) {
    if (parts[i].life <= 0) continue;
    float k = parts[i].life / parts[i].maxLife;
    uint16_t c = parts[i].col;
    if (k < 0.35f) c = (k < 0.18f) ? RGB565(120, 90, 40) : RGB565(220, 150, 60);
    if (parts[i].sz > 1) canvas.fillRect((int)parts[i].x, (int)parts[i].y, 2, 2, c);
    else                 canvas.drawPixel((int)parts[i].x, (int)parts[i].y, c);
  }
}

void addPop(float x, float y, int16_t val, uint16_t col) {
  for (int i = 0; i < POP_MAX; i++) {
    if (!pops[i].on) {
      pops[i].on = true; pops[i].x = x; pops[i].y = y;
      pops[i].val = val; pops[i].col = col; pops[i].life = 1.1f;
      return;
    }
  }
}

void updatePops(float dt) {
  for (int i = 0; i < POP_MAX; i++) {
    if (!pops[i].on) continue;
    pops[i].life -= dt;
    pops[i].y -= 26.0f * dt;
    if (pops[i].life <= 0) pops[i].on = false;
  }
}

// ---------------- 娃娃生成 ----------------
uint8_t pickType() {
  int r = random(0, 100);
  if (r < 8)  return D_STAR;
  if (r < 24) return D_PENGUIN;
  if (r < 48) return D_CAT;
  if (r < 70) return D_RABBIT;
  return D_BEAR;
}

bool placeDoll(int slot, bool animate) {
  for (int tries = 0; tries < 260; tries++) {
    float u = 0.08f + rnd01() * 0.84f;
    float v = 0.05f + rnd01() * 0.85f;
    float br = 7.0f + rnd01() * 3.3f;
    bool ok = true;
    for (int i = 0; i < DOLL_MAX; i++) {
      if (i == slot || !dolls[i].alive) continue;
      float du = (dolls[i].u - u) * (GW1 * 0.78f);
      float dv = (dolls[i].v - v) * (GY_D * 0.66f);
      float d = sqrtf(du * du + dv * dv);
      float need = (dolls[i].br + br) * 0.86f * pscale(v);
      if (d < need) { ok = false; break; }
    }
    if (!ok) continue;
    dolls[slot].type  = pickType();
    dolls[slot].u     = u;
    dolls[slot].v     = v;
    dolls[slot].br    = br;
    dolls[slot].alive = true;
    dolls[slot].held  = false;
    dolls[slot].born  = animate ? 0.0f : 1.0f;
    dolls[slot].popT  = 0.0f;
    return true;
  }
  return false;
}

void resetDolls(bool animate) {
  for (int i = 0; i < DOLL_MAX; i++) dolls[i].alive = false;
  dollAlive = 0;
  for (int i = 0; i < DOLL_MAX; i++) {
    if (placeDoll(i, animate)) dollAlive++;
  }
}

// ---------------- 娃娃绘制 ----------------
void drawDollShape(int cx, int cy, float r, uint8_t type, float alpha, float fallOff) {
  const DColor &c = DC[type];
  if (r < 2.0f) return;

  // 落地阴影
  if (fallOff < 1.0f) {
    int sy = (int)(cy + r * 0.82f);
    float k = 1.0f - fallOff;
    int rx = (int)(r * (0.85f + 0.25f * k));
    int ry = (int)(r * 0.34f);
    if (rx > 1 && ry > 1) canvas.fillEllipse(cx, sy, rx, ry, RGB565(12, 10, 22));
  }

  int R = (int)r;
  if (R < 3) R = 3;

  // 身体
  canvas.fillCircle(cx, cy, R, c.base);

  // 耳朵 / 特征
  switch (type) {
    case D_BEAR: {
      int er = (int)(R * 0.40f);
      int ex = (int)(R * 0.66f), ey = (int)(R * 0.68f);
      if (er >= 1) {
        canvas.fillCircle(cx - ex, cy - ey, er, c.lo);
        canvas.fillCircle(cx + ex, cy - ey, er, c.lo);
        canvas.fillCircle(cx - ex, cy - ey, er - 1, c.base);
        canvas.fillCircle(cx + ex, cy - ey, er - 1, c.base);
      }
      break;
    }
    case D_RABBIT: {
      int ew = (int)(R * 0.30f);
      int eh = (int)(R * 0.92f);
      if (ew >= 1) {
        canvas.fillEllipse(cx - (int)(R * 0.38f), cy - (int)(R * 1.02f), ew, eh, c.base);
        canvas.fillEllipse(cx + (int)(R * 0.38f), cy - (int)(R * 1.02f), ew, eh, c.base);
        if (ew >= 2) {
          canvas.fillEllipse(cx - (int)(R * 0.38f), cy - (int)(R * 1.00f), ew - 1, eh - 2, c.lo);
          canvas.fillEllipse(cx + (int)(R * 0.38f), cy - (int)(R * 1.00f), ew - 1, eh - 2, c.lo);
        }
      }
      break;
    }
    case D_CAT: {
      int w = (int)(R * 0.62f);
      canvas.fillTriangle(cx - w, cy - R * 0.55f, cx - R * 0.18f, cy - R * 0.95f,
                          cx - R * 0.08f, cy - R * 0.40f, c.base);
      canvas.fillTriangle(cx + w, cy - R * 0.55f, cx + R * 0.18f, cy - R * 0.95f,
                          cx + R * 0.08f, cy - R * 0.40f, c.base);
      break;
    }
    case D_PENGUIN: {
      if (R > 5) {
        canvas.fillEllipse(cx, cy + (int)(R * 0.18f), (int)(R * 0.62f), (int)(R * 0.72f), C_WHITE);
      }
      break;
    }
    case D_STAR: {
      // 六角星外廓
      canvas.fillTriangle(cx, cy - (int)(R * 1.12f), cx - (int)(R * 0.52f), cy + (int)(R * 0.62f),
                          cx + (int)(R * 0.52f), cy + (int)(R * 0.62f), c.base);
      canvas.fillTriangle(cx - (int)(R * 1.12f), cy - (int)(R * 0.12f), cx + (int)(R * 1.12f), cy - (int)(R * 0.12f),
                          cx, cy + (int)(R * 0.98f), c.base);
      break;
    }
  }

  // 顶部高光
  if (R >= 5) {
    canvas.fillCircle(cx - (int)(R * 0.30f), cy - (int)(R * 0.44f), (int)(R * 0.30f), c.hi);
  }

  // 眼睛
  if (R >= 4) {
    int ex = (int)(R * 0.36f), ey = (int)(R * 0.10f);
    int er = (R >= 7) ? 2 : 1;
    canvas.fillCircle(cx - ex, cy - ey, er, RGB565(26, 20, 24));
    canvas.fillCircle(cx + ex, cy - ey, er, RGB565(26, 20, 24));
    if (R >= 9) {
      canvas.drawPixel(cx - ex + 1, cy - ey - 1, C_WHITE);
      canvas.drawPixel(cx + ex + 1, cy - ey - 1, C_WHITE);
    }
  }

  // 腮红
  if (R >= 8) {
    canvas.drawPixel(cx - (int)(R * 0.60f), cy + (int)(R * 0.24f), RGB565(232, 128, 128));
    canvas.drawPixel(cx - (int)(R * 0.60f) + 1, cy + (int)(R * 0.24f), RGB565(232, 128, 128));
    canvas.drawPixel(cx + (int)(R * 0.60f), cy + (int)(R * 0.24f), RGB565(232, 128, 128));
    canvas.drawPixel(cx + (int)(R * 0.60f) - 1, cy + (int)(R * 0.24f), RGB565(232, 128, 128));
  }

  // 暗边，压出体积
  canvas.drawCircle(cx, cy, R, c.lo);
}

void drawDollAt(int idx, int cx, int cy, float scl, float fallOff) {
  Doll &d = dolls[idx];
  float r = d.br * scl * (0.35f + 0.65f * d.born);
  drawDollShape(cx, cy, r, d.type, 1.0f, fallOff);
}

// ---------------- 地面 ----------------
void drawFloor() {
  // 梯形外侧内壁，避免露出纯黑三角
  canvas.fillRect(0, GY0, SW, GY1 - GY0, C_INWALL);

  // 逐行梯形填充 + 条纹地毯
  for (int y = GY0; y <= GY1; y++) {
    float v = (y - GY0) / (float)GY_D;
    int x0 = pxf(0.0f, v);
    int x1 = pxf(1.0f, v);
    uint16_t c = (((y - GY0) / 4) % 2 == 0) ? C_CARPET2 : C_CARPET;
    canvas.drawFastHLine(x0, y, x1 - x0 + 1, c);
    canvas.drawPixel(x0, y, RGB565(86, 74, 118));
    canvas.drawPixel(x1, y, RGB565(86, 74, 118));
  }
  // 点阵花纹
  for (int gv = 0; gv < 7; gv++) {
    for (int gu = 0; gu < 8; gu++) {
      float u = (gu + 0.5f) / 8.0f;
      float v = (gv + 0.5f) / 7.0f;
      canvas.fillRect(pxf(u, v), pyf(v), 2, 2, C_CARPET3);
    }
  }

  // 落料口：与底部取物口对齐的梯形缺口
  int hx0 = pxf(0.5f, 0.87f) - 22;
  int hx1 = pxf(0.5f, 0.87f) + 22;
  int hy0 = pyf(0.87f);
  int hx2 = pxf(0.5f, 1.0f) - 29;
  int hx3 = pxf(0.5f, 1.0f) + 29;

  canvas.fillTriangle(hx0, hy0, hx1, hy0, hx3, GY1, C_HOLE);
  canvas.fillTriangle(hx0, hy0, hx2, GY1, hx3, GY1, C_HOLE);

  // 洞口内壁逐层加深
  for (int i = 1; i <= 3; i++) {
    float t = i / 4.5f;
    int lx = hx0 + (int)((hx2 - hx0) * t);
    int rx = hx3 - (int)((hx3 - hx1) * t);
    int yy = hy0 + (int)((GY1 - hy0) * t);
    canvas.drawFastHLine(lx + 3, yy, rx - lx - 6, RGB565(3, 3, 6));
  }
  // 上沿金属挡板与两侧斜边
  canvas.drawFastHLine(hx0, hy0, hx1 - hx0, RGB565(126, 108, 150));
  canvas.drawLine(hx0, hy0 + 1, hx2, GY1, RGB565(96, 82, 118));
  canvas.drawLine(hx1, hy0 + 1, hx3, GY1, RGB565(78, 66, 98));
}

// ---------------- 爪子 ----------------
void drawClaw() {
  int cx = pxf(claw.u, claw.v);
  int gy = pyf(claw.v);
  int cy = (int)(gy - (1.0f - claw.h) * CLAW_RISE);

  // 地面阴影
  int srx = (int)(9 + (1.0f - claw.h) * 5);
  canvas.fillEllipse(cx, gy + 2, srx, 3, RGB565(16, 12, 28));

  // 缆绳
  int top = CAP_Y1 - 4;
  if (cy - 6 > top) {
    canvas.drawFastVLine(cx, top, cy - 6 - top, C_CABLE);
    canvas.drawPixel(cx - 1, top + 2, RGB565(70, 76, 92));
  }

  // 滑车
  canvas.fillRect(cx - 3, top - 1, 6, 4, C_METAL_D);
  canvas.drawFastHLine(cx - 3, top - 1, 6, C_METAL);

  // 爪盘
  canvas.fillCircle(cx, cy - 3, 5, C_METAL_D);
  canvas.fillCircle(cx, cy - 4, 4, C_METAL);
  canvas.fillRect(cx - 2, cy - 6, 2, 2, C_WHITE);

  // 三爪
  int sp = (int)((1.0f - claw.close) * 6.0f);
  int tipY = cy + 5;
  canvas.drawLine(cx - 1, cy - 1, cx - 2 - sp, tipY, C_METAL);
  canvas.drawLine(cx,     cy - 1, cx,         tipY, C_METAL);
  canvas.drawLine(cx + 1, cy - 1, cx + 2 + sp, tipY, C_METAL);
  // 爪尖
  canvas.fillRect(cx - 2 - sp, tipY, 2, 2, C_WHITE);
  canvas.fillRect(cx, tipY, 2, 1, C_WHITE);
  canvas.fillRect(cx + 2 + sp, tipY, 2, 2, C_WHITE);
}

// ---------------- HUD ----------------
void drawCoinIcon(int x, int y) {
  canvas.fillCircle(x, y, 4, RGB565(180, 130, 20));
  canvas.fillCircle(x, y, 3, C_GOLD);
  canvas.drawPixel(x, y - 1, RGB565(255, 240, 190));
}

void drawHUDStatic() {
  canvas.fillRect(0, 0, SW, HUD_H, RGB565(14, 15, 24));
  canvas.drawFastHLine(0, HUD_H - 1, SW, RGB565(38, 40, 58));

  // 顶部灯带
  canvas.fillRect(0, CAP_Y0, SW, CAP_Y1 - CAP_Y0, C_RED);
  canvas.fillRect(0, CAP_Y0, SW, 2, C_RED_HI);
  canvas.fillRect(0, CAP_Y1 - 2, SW, 2, C_RED_LO);
}

void drawLights() {
  uint32_t t = millis();
  int step = (t / 200) % 7;
  for (int i = 0; i < 7; i++) {
    bool on = (i == step);
    uint16_t c = on ? RGB565(255, 240, 180) : RGB565(148, 66, 58);
    canvas.fillCircle(16 + i * 17, (CAP_Y0 + CAP_Y1) / 2, on ? 2 : 1, c);
  }
}

void drawHUDText() {
  int cy = HUD_H / 2;
  drawCoinIcon(9, cy);

  char buf[20];
  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextDatum(middle_left);

  canvas.setTextColor(C_TEXT);
  snprintf(buf, sizeof(buf), "x%d", coins);
  canvas.drawString(buf, 16, cy);

  canvas.setTextColor(C_DIM);
  canvas.drawString("SCORE", 42, cy);

  canvas.setTextColor(C_GOLD);
  snprintf(buf, sizeof(buf), "%u", score);
  canvas.drawString(buf, 80, cy);

  canvas.setTextDatum(top_left);
}

// ---------------- 箱体 ----------------
void drawBox() {
  // 后壁
  for (int y = BOX_Y0; y < GY0; y++) {
    float k = (y - BOX_Y0) / (float)(GY0 - BOX_Y0);
    uint16_t c = (k < 0.55f) ? C_WALL : C_WALL_HI;
    canvas.drawFastHLine(0, y, SW, c);
  }
  // 后壁两根立柱，暗示箱体转角
  canvas.drawFastVLine(10, BOX_Y0 + 2, GY0 - BOX_Y0 - 4, RGB565(36, 46, 72));
  canvas.drawFastVLine(124, BOX_Y0 + 2, GY0 - BOX_Y0 - 4, RGB565(36, 46, 72));
  // 墙地交界
  canvas.drawFastHLine(0, GY0 - 1, SW, RGB565(64, 76, 112));

  drawFloor();

  // 左右内壁
  canvas.fillRect(0, BOX_Y0, 3, GY1 - BOX_Y0, RGB565(18, 22, 36));
  canvas.fillRect(SW - 3, BOX_Y0, 3, GY1 - BOX_Y0, RGB565(18, 22, 36));
}

void drawBoxGlass() {
  // 玻璃反光：只在两侧边缘，不压娃娃
  canvas.drawLine(6, BOX_Y0 + 2, 15, BOX_Y0 + 62, RGB565(48, 58, 88));
  canvas.drawLine(10, BOX_Y0 + 2, 19, BOX_Y0 + 62, RGB565(36, 44, 70));
  canvas.drawLine(122, BOX_Y0 + 14, 128, BOX_Y0 + 70, RGB565(42, 52, 78));

  // 玻璃边框
  canvas.drawRect(0, BOX_Y0, SW, GY1 - BOX_Y0 + 1, C_FRAME_D);
  canvas.drawFastHLine(1, BOX_Y0 + 1, SW - 2, RGB565(60, 72, 104));
}

// ---------------- 底部机箱 ----------------
void drawBottom() {
  // 面板竖向渐变
  for (int y = BOT_Y0; y < SH; y++) {
    float k = (y - BOT_Y0) / (float)(SH - BOT_Y0);
    uint16_t c = (k < 0.35f) ? C_RED : ((k < 0.70f) ? RGB565(190, 44, 56) : RGB565(164, 32, 44));
    canvas.drawFastHLine(0, y, SW, c);
  }
  canvas.drawFastHLine(0, BOT_Y0, SW, C_RED_HI);
  canvas.drawFastHLine(0, BOT_Y0 + 1, SW, RGB565(140, 26, 36));

  // 取物口
  int x = 36, y = BOT_Y0 + 8, w = 64, h = 26;
  canvas.fillRoundRect(x - 2, y - 2, w + 4, h + 4, 6, C_RED_LO);
  canvas.fillRoundRect(x, y, w, h, 5, C_HOLE);
  canvas.drawRoundRect(x, y, w, h, 5, RGB565(84, 30, 36));
  canvas.drawFastHLine(x + 6, y + 3, w - 12, RGB565(52, 40, 46));

  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(RGB565(255, 200, 200));
  canvas.drawString("取物口", x + w / 2, y + h / 2);
  canvas.setTextDatum(top_left);
}

// ---------------- 画面主体 ----------------
void render() {
  if (bgOk) {
    bg.pushSprite(&canvas, 0, 0);
  } else {
    canvas.fillScreen(C_BG);
    drawHUDStatic();
    drawBox();
    drawBottom();
  }
  drawLights();
  drawHUDText();

  // 收集绘制顺序：远（v 小）→ 近
  int order[DOLL_MAX + 1];
  float key[DOLL_MAX + 1];
  int n = 0;
  for (int i = 0; i < DOLL_MAX; i++) {
    if (!dolls[i].alive) continue;
    if (dolls[i].held) continue;      // 抓着的单独画
    order[n] = i;
    key[n] = dolls[i].v;
    n++;
  }
  // 爪子也参与排序
  bool clawDrawn = false;
  int clawIdx = n;
  order[n] = -1;
  key[n] = claw.v;
  n++;

  // 插入排序
  for (int i = 1; i < n; i++) {
    int o = order[i]; float k = key[i];
    int j = i - 1;
    while (j >= 0 && key[j] > k) { key[j + 1] = key[j]; order[j + 1] = order[j]; j--; }
    key[j + 1] = k; order[j + 1] = o;
  }

  for (int i = 0; i < n; i++) {
    int idx = order[i];
    if (idx < 0) {
      drawClaw();
      clawDrawn = true;
      // 抓着的娃娃挂在爪子下方
      if (claw.hold >= 0 && dolls[claw.hold].alive) {
        int cx = pxf(claw.u, claw.v) + (int)(sinf(clawSway) * 3.0f);
        int gy = pyf(claw.v);
        int cy = (int)(gy - (1.0f - claw.h) * CLAW_RISE) + (int)(dolls[claw.hold].br * 1.4f) + 4;
        drawDollAt(claw.hold, cx, cy, pscale(claw.v), 1.0f);
      }
    } else {
      Doll &d = dolls[idx];
      int cx = pxf(d.u, d.v);
      int cy = pyf(d.v);
      if (d.popT > 0.01f) cy -= (int)(d.popT * 10.0f);
      drawDollAt(idx, cx, cy, pscale(d.v), 0.0f);
    }
  }
  if (!clawDrawn) drawClaw();

  drawBoxGlass();
  drawParts();

  // 飘字
  canvas.setFont(&fonts::efontCN_12);
  for (int i = 0; i < POP_MAX; i++) {
    if (!pops[i].on) continue;
    canvas.setTextColor(pops[i].col);
    char buf[16];
    snprintf(buf, sizeof(buf), "+%d", pops[i].val);
    canvas.drawString(buf, (int)pops[i].x, (int)pops[i].y);
  }
}

// ---------------- 标题 / 结算 ----------------
void renderTitle() {
  canvas.fillScreen(C_BG);

  // 背景地毯块
  for (int y = 0; y < SH; y += 8) {
    for (int x = 0; x < SW; x += 8) {
      if (((x / 8) + (y / 8)) % 2 == 0) canvas.fillRect(x, y, 8, 8, RGB565(19, 19, 32));
    }
  }

  // 招牌
  canvas.fillRoundRect(8, 24, SW - 16, 56, 8, C_RED);
  canvas.fillRoundRect(11, 27, SW - 22, 50, 6, RGB565(150, 26, 40));
  canvas.drawRoundRect(8, 24, SW - 16, 56, 8, RGB565(255, 160, 120));

  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::efontCN_16);
  canvas.setTextColor(RGB565(255, 232, 170));
  canvas.drawString("抓娃娃机", SW / 2 + 4, 42);
  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextColor(RGB565(255, 180, 150));
  canvas.drawString("CLAW MACHINE", SW / 2 + 4, 64);

  // 展示几只娃娃
  int show[5] = { D_BEAR, D_RABBIT, D_CAT, D_PENGUIN, D_STAR };
  for (int i = 0; i < 5; i++) {
    drawDollShape(20 + i * 24, 112 + ((i % 2) ? 6 : 0), 9.5f, show[i], 1.0f, 0.0f);
  }

  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextColor(C_DIM);
  canvas.drawString("摇杆定位  按键落爪", SW / 2, 146);

  uint32_t t = millis();
  if ((t / 450) % 2 == 0) {
    canvas.setTextColor(C_GOLD);
    canvas.drawString("按摇杆键开始", SW / 2, 178);
  }

  canvas.setTextColor(RGB565(78, 84, 102));
  char bb[24];
  snprintf(bb, sizeof(bb), "BEST %u", bestScore);
  canvas.drawString(bb, SW / 2, 212);
  canvas.setTextDatum(top_left);
}

void renderResult() {
  render();
  // 半透明遮罩（用暗色块近似）
  for (int y = 40; y < 200; y += 1) {
    canvas.drawFastHLine(0, y, SW, RGB565(10, 10, 18));
  }
  canvas.fillRoundRect(10, 62, SW - 20, 116, 8, RGB565(20, 22, 34));
  canvas.drawRoundRect(10, 62, SW - 20, 116, 8, C_GOLD);

  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::efontCN_16);
  canvas.setTextColor(C_GOLD);
  canvas.drawString("本轮结束", SW / 2 + 4, 80);

  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextDatum(middle_left);
  canvas.setTextColor(C_TEXT);
  char b1[32], b2[32], b3[32];
  snprintf(b1, sizeof(b1), "抓到  %d 只", caught);
  snprintf(b2, sizeof(b2), "得分  %u", score);
  snprintf(b3, sizeof(b3), "最高  %u", bestScore);
  canvas.drawString(b1, 24, 104);
  canvas.drawString(b2, 24, 122);
  canvas.drawString(b3, 24, 140);

  uint32_t t = millis();
  if ((t / 450) % 2 == 0) {
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(C_GOLD);
    canvas.drawString("按键再来一局", SW / 2, 160);
  }
  canvas.setTextDatum(top_left);
}

// ---------------- 游戏流程 ----------------
void startGame() {
  score = 0;
  coins = 5;
  caught = 0;
  claw.u = 0.5f; claw.v = 0.45f;
  claw.h = 0; claw.close = 0; claw.hold = -1; claw.grip = 0;
  clawSway = 0;
  resetDolls(true);
  gstate = ST_IDLE;
  stT = millis();
  sfx(1800, 60);
}

void finishGame() {
  if (score > bestScore) {
    bestScore = score;
    prefs.putUInt("best", bestScore);
  }
  gstate = ST_RESULT;
  stT = millis();
}

// 落爪后判定抓力
void judgeGrab() {
  int best = -1;
  float bestN = 1e9f;
  int cxs = pxf(claw.u, claw.v);
  int cys = pyf(claw.v);

  for (int i = 0; i < DOLL_MAX; i++) {
    if (!dolls[i].alive || dolls[i].held) continue;
    float dx = pxf(dolls[i].u, dolls[i].v) - cxs;
    float dy = (pyf(dolls[i].v) - cys) * 1.18f;
    float dist = sqrtf(dx * dx + dy * dy);
    float rr = dolls[i].br * pscale(dolls[i].v);
    if (rr < 1.0f) rr = 1.0f;
    float norm = dist / rr;
    if (norm < bestN) { bestN = norm; best = i; }
  }

  claw.hold = -1;
  claw.grip = 0;

  if (best >= 0 && bestN < 1.55f) {
    float g;
    if      (bestN < 0.42f) g = 0.97f;
    else if (bestN < 0.80f) g = 0.74f;
    else if (bestN < 1.15f) g = 0.44f;
    else                    g = 0.20f;
    g *= D_GRIP[dolls[best].type];
    claw.grip = g;
    claw.hold = best;
    dolls[best].held = true;
  }
}

void dropHeld() {
  if (claw.hold < 0) return;
  int i = claw.hold;
  dolls[i].held = false;
  dolls[i].u = clampf(claw.u, 0.06f, 0.94f);
  dolls[i].v = clampf(claw.v, 0.06f, 0.92f);
  dolls[i].popT = 1.0f;
  int cx = pxf(dolls[i].u, dolls[i].v);
  int cy = pyf(dolls[i].v);
  spawnBurst(cx, cy, DC[dolls[i].type].hi, 8, 40.0f);
  claw.hold = -1;
  sfx(600, 50);
  shake = 2;
}

void collectHeld() {
  if (claw.hold < 0) return;
  Doll &d = dolls[claw.hold];
  int sc = D_SCORE[d.type];
  int cx = pxf(0.5f, 0.93f), cy = pyf(0.93f) - 6;
  spawnBurst(cx, cy, C_GOLD, 26, 70.0f);
  addPop(cx - 10, cy - 14, sc, C_GOLD);
  score += sc;
  caught++;
  d.alive = false;
  d.held = false;
  claw.hold = -1;
  dollAlive--;
  shake = 3;
  sfx(2400, 90);
  lastCatchT = millis();

  // 补货
  if (dollAlive < 14) {
    int slot = -1;
    for (int i = 0; i < DOLL_MAX; i++) if (!dolls[i].alive) { slot = i; break; }
    if (slot >= 0) { if (placeDoll(slot, true)) dollAlive++; }
  }
}

// ---------------- 输入 ----------------
JoyIn readJoy(bool btnEdge) {
  JoyIn r; r.nx = 0; r.ny = 0; r.btn = btnEdge;
  if (!joycReady) return r;

  int8_t rx = (int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit);
  int8_t ry = (int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit);
  int jx = (int)rx * JOY_X_SIGN;
  int jy = (int)ry * JOY_Y_SIGN;

  if (abs(jx) > JOY_DEAD) {
    float a = (abs(jx) - JOY_DEAD) / (127.0f - JOY_DEAD);
    a = clampf(a, 0.0f, 1.0f);
    a = powf(a, 1.55f);
    r.nx = (jx > 0) ? a : -a;
  }
  if (abs(jy) > JOY_DEAD) {
    float a = (abs(jy) - JOY_DEAD) / (127.0f - JOY_DEAD);
    a = clampf(a, 0.0f, 1.0f);
    a = powf(a, 1.55f);
    r.ny = (jy > 0) ? a : -a;
  }
  return r;
}

// ---------------- 更新 ----------------
void update(float dt, bool btnEdge) {
  JoyIn in = readJoy(btnEdge);
  uint32_t now = millis();

  switch (gstate) {
    case ST_TITLE:
      if (btnEdge) startGame();
      break;

    case ST_IDLE: {
      float spU = 0.62f, spV = 0.56f;
      claw.u = clampf(claw.u + in.nx * spU * dt, 0.05f, 0.95f);
      claw.v = clampf(claw.v + in.ny * spV * dt, 0.04f, 0.96f);
      claw.h += (0.0f - claw.h) * 6.0f * dt;
      claw.close += (0.0f - claw.close) * 8.0f * dt;
      if (btnEdge) {
        if (coins > 0) {
          coins--;
          stT = now;
          gstate = ST_DOWN;
          sfx(1200, 40);
        } else {
          finishGame();
        }
      }
      break;
    }

    case ST_DOWN: {
      stP = (now - stT) / 900.0f;
      if (stP >= 1.0f) {
        claw.h = 1.0f; stP = 1.0f;
        stT = now;
        gstate = ST_CLOSE;
        sfx(900, 60);
      } else {
        claw.h = stP * stP;
      }
      break;
    }

    case ST_CLOSE: {
      stP = (now - stT) / 340.0f;
      if (stP >= 1.0f) {
        claw.close = 1.0f;
        judgeGrab();
        stT = now;
        gstate = ST_LIFT;
        if (claw.hold >= 0) sfx(1600, 60);
        else sfx(420, 90);
      } else {
        claw.close = stP;
      }
      break;
    }

    case ST_LIFT: {
      stP = (now - stT) / 820.0f;
      claw.h = 1.0f - stP;
      clawSway += dt * 7.0f;
      if (claw.h < 0) claw.h = 0;

      // 滑脱判定
      if (claw.hold >= 0) {
        float p = (1.0f - claw.grip) * 0.52f * dt;
        if (rnd01() < p) {
          dropHeld();
          gstate = ST_IDLE;
          stT = now;
          break;
        }
      }
      if (stP >= 1.0f) {
        claw.h = 0; stT = now;
        if (claw.hold >= 0) {
          carryFromU = claw.u; carryFromV = claw.v;
          float d = fabsf(claw.u - 0.5f) * 2.0f + fabsf(claw.v - 0.94f) * 1.2f;
          carryDur = clampf(0.45f + d * 0.42f, 0.45f, 1.45f);
          gstate = ST_CARRY;
        } else {
          gstate = ST_IDLE;
        }
      }
      break;
    }

    case ST_CARRY: {
      stP = (now - stT) / (carryDur * 1000.0f);
      if (stP > 1.0f) stP = 1.0f;
      float e = stP * stP * (3.0f - 2.0f * stP);
      claw.u = carryFromU + (0.5f - carryFromU) * e;
      claw.v = carryFromV + (0.94f - carryFromV) * e;
      clawSway += dt * 9.0f;
      if (stP >= 1.0f) {
        stT = now;
        gstate = ST_RELEASE;
        claw.close = 1.0f;
        sfx(1000, 50);
      }
      break;
    }

    case ST_RELEASE: {
      stP = (now - stT) / 420.0f;
      claw.close = 1.0f - stP;
      if (stP > 0.45f && claw.hold >= 0) {
        collectHeld();
      }
      if (stP >= 1.0f) {
        claw.close = 0;
        if (coins > 0) gstate = ST_IDLE;
        else finishGame();
      }
      break;
    }

    case ST_RESULT:
      if (btnEdge && now - stT > 500) startGame();
      break;
  }

  // 通用动画
  for (int i = 0; i < DOLL_MAX; i++) {
    if (!dolls[i].alive) continue;
    if (dolls[i].born < 1.0f) dolls[i].born += dt * 2.2f;
    if (dolls[i].born > 1.0f) dolls[i].born = 1.0f;
    if (dolls[i].popT > 0) {
      dolls[i].popT -= dt * 3.0f;
      if (dolls[i].popT < 0) dolls[i].popT = 0;
    }
  }
  updateParts(dt);
  updatePops(dt);
  if (shake > 0 && (millis() / 33) % 2 == 0) shake--;
}

// ---------------- 主程序 ----------------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(C_BG);
  Serial.begin(115200);

  canvas.setColorDepth(16);
  canvas.createSprite(SW, SH);
  canvas.fillScreen(C_BG);

  // 静态层缓存：机箱、后壁、地面、底板只画一次
  bg.setColorDepth(16);
  bgOk = (bg.createSprite(SW, SH) != nullptr);
  if (bgOk) {
    canvas.fillScreen(C_BG);
    drawHUDStatic();
    drawBox();
    drawBottom();
    canvas.pushSprite(&bg, 0, 0);
  }

  M5.Speaker.begin();
  M5.Speaker.setVolume(90);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }
  if (joycReady) joyc.setLEDColor(0x2266FF);

  prefs.begin("claw", false);
  bestScore = prefs.getUInt("best", 0);

  randomSeed(esp_random());
  for (int i = 0; i < PT_MAX; i++) parts[i].life = 0;
  for (int i = 0; i < POP_MAX; i++) pops[i].on = false;
  gstate = ST_TITLE;

  Serial.printf("\nCLAW MACHINE boot, joyc=%d bg=%d\n", (int)joycReady, (int)bgOk);
}

void loop() {
  M5.update();
  uint32_t now = millis();
  static uint32_t prev = 0;
  float dt = (now - prev) / 1000.0f;
  if (dt > 0.05f) dt = 0.05f;
  if (dt <= 0) dt = 0.016f;
  prev = now;

  static bool jbPrev = false;
  bool jbNow = joycReady ? joyc.getButtonStatus() : false;
  bool btnEdge = (jbNow && !jbPrev) || M5.BtnA.wasPressed();
  jbPrev = jbNow;

  update(dt, btnEdge);

  if (gstate == ST_TITLE)      renderTitle();
  else if (gstate == ST_RESULT) renderResult();
  else                          render();

  int sx = 0, sy = 0;
  if (shake > 0) {
    sx = (random(0, 3) - 1) * shake;
    sy = (random(0, 3) - 1) * shake;
  }
  canvas.pushSprite(sx, sy);
}
