/* =====================================================================
   NEON TETRIS  —  M5StickC Plus + Hat Mini JoyC
   10x20 像素俄罗斯方块 / 7-bag / Hold / Ghost / 消行粒子 / 连击
   ===================================================================== */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>
#include <Preferences.h>

// ---------------- 版面 ----------------
#define SW        135
#define SH        240
#define COLS      10
#define ROWS      20
#define CELL      10
#define BX        17
#define BY        34
#define BW        (COLS * CELL)
#define BH        (ROWS * CELL)

#define RGB565(r,g,b) ((uint16_t)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

static const uint16_t C_BG      = RGB565(  6,   9,  18);
static const uint16_t C_PANEL   = RGB565( 11,  16,  30);
static const uint16_t C_WELL    = RGB565(  7,  11,  21);
static const uint16_t C_GRID    = RGB565( 15,  22,  36);
static const uint16_t C_FRAME   = RGB565( 34,  50,  82);
static const uint16_t C_FRAME_HI= RGB565( 74, 120, 180);
static const uint16_t C_TEXT    = RGB565(214, 230, 250);
static const uint16_t C_DIM     = RGB565( 84, 104, 134);
static const uint16_t C_ACC     = RGB565( 92, 202, 255);
static const uint16_t C_WARN    = RGB565(255, 118,  92);
static const uint16_t C_GOLD    = RGB565(255, 196,  74);
static const uint16_t C_WHITE   = RGB565(255, 255, 255);

// 七种方块基色
static const uint8_t PAL[7][3] = {
  { 34, 211, 238},   // I  青
  {250, 204,  21},   // O  黄
  {168,  85, 247},   // T  紫
  { 74, 222, 128},   // S  绿
  {248, 113, 113},   // Z  红
  { 59, 130, 246},   // J  蓝
  {251, 146,  60},   // L  橙
};

// 七种方块 × 4 旋转态，每态 4 行 4bit
static const uint8_t PIECE[7][4][4] = {
  { {0x0,0xF,0x0,0x0}, {0x2,0x2,0x2,0x2}, {0x0,0x0,0xF,0x0}, {0x4,0x4,0x4,0x4} }, // I
  { {0x6,0x6,0x0,0x0}, {0x6,0x6,0x0,0x0}, {0x6,0x6,0x0,0x0}, {0x6,0x6,0x0,0x0} }, // O
  { {0x4,0xE,0x0,0x0}, {0x4,0xC,0x4,0x0}, {0x0,0xE,0x4,0x0}, {0x4,0x6,0x4,0x0} }, // T
  { {0x6,0xC,0x0,0x0}, {0x4,0x6,0x2,0x0}, {0x0,0x6,0xC,0x0}, {0x8,0xC,0x4,0x0} }, // S
  { {0xC,0x6,0x0,0x0}, {0x2,0x6,0x4,0x0}, {0x0,0xC,0x6,0x0}, {0x4,0xC,0x8,0x0} }, // Z
  { {0x8,0xE,0x0,0x0}, {0x6,0x4,0x4,0x0}, {0x0,0xE,0x2,0x0}, {0x4,0x4,0xC,0x0} }, // J
  { {0x2,0xE,0x0,0x0}, {0x4,0x4,0x6,0x0}, {0xE,0x8,0x0,0x0}, {0xC,0x4,0x4,0x0} }, // L
};

// ---------------- 手感参数 ----------------
#define JOY_X_SIGN    1      // 左右反了改成 -1
#define JOY_DEAD_X    45
#define JOY_DEAD_Y    55
#define DAS_DELAY     150    // 长按后多久开始连发
#define DAS_REPEAT     42    // 连发间隔
#define SOFT_INTERVAL  38    // 软降间隔
#define LOCK_DELAY    400    // 落地后锁定延迟
#define LOCK_RESET_MAX  10

// ---------------- 状态 ----------------
enum GState { ST_TITLE, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
GState gstate = ST_TITLE;

uint8_t  board[ROWS][COLS];
int      pType, pRot, pX, pY;
int      nextType = -1, holdType = -1;
bool     holdUsed = false;
uint32_t score = 0;
int      lines = 0, level = 1;
uint32_t bestScore = 0;

uint8_t  bag[7];
int      bagIdx = 7;

uint32_t lastGravity = 0, lockStart = 0;
bool     landed = false;
int      lockResets = 0;

// 消行动画
uint8_t  clearRows[4];
int      clearCount = 0;
int      clearPhase = 0;
uint32_t clearPhaseT = 0;

// 输入 DAS
int      dasDir = 0;
uint32_t dasStart = 0, dasNext = 0;

// 粒子
struct Particle { float x, y, vx, vy; uint16_t col; uint16_t life, maxLife; };
#define PT_MAX 90
Particle pt[PT_MAX];
int ptCount = 0;

// 飘字
char     msg[20] = "";
uint32_t msgT = 0;
uint16_t msgCol = C_ACC;

// 震动
int      shake = 0;
uint32_t overAt = 0;
uint32_t jbDownT = 0;
bool     jbPrev = false;

// 标题页装饰方块
struct Deco { float x, y, vy; uint8_t t; };
#define DECO_N 10
Deco deco[DECO_N];

M5Canvas    canvas(&M5.Display);
M5HatMiniJoyC joyc;
bool        joycReady = false;
Preferences prefs;

// ---------------- 工具 ----------------
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

uint16_t pieceColor(int t) {
  if (t < 0 || t > 6) return C_ACC;
  return RGB565(PAL[t][0], PAL[t][1], PAL[t][2]);
}

uint16_t shade(uint16_t c, float f) {
  int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
  r = imin(31, (int)(r * f + 0.5f));
  g = imin(63, (int)(g * f + 0.5f));
  b = imin(31, (int)(b * f + 0.5f));
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// 单格立体绘制
void drawCellPx(int x, int y, uint16_t base) {
  uint16_t hi = shade(base, 1.42f);
  uint16_t lo = shade(base, 0.48f);
  canvas.fillRect(x, y, CELL, CELL, base);
  canvas.drawFastHLine(x, y, CELL, hi);
  canvas.drawFastVLine(x, y, CELL, hi);
  canvas.drawFastHLine(x, y + CELL - 1, CELL, lo);
  canvas.drawFastVLine(x + CELL - 1, y, CELL, lo);
}

void drawCellGhost(int x, int y, uint16_t base) {
  uint16_t c = shade(base, 0.42f);
  canvas.drawRect(x, y, CELL, CELL, c);
  canvas.drawPixel(x + 1, y + 1, shade(base, 0.30f));
  canvas.drawPixel(x + CELL - 2, y + CELL - 2, shade(base, 0.30f));
}

// ---------------- 音效 ----------------
void sfxTone(int freq, int ms) {
  M5.Speaker.tone(freq, ms);
}
void sfxMove()   { sfxTone(760, 8);  }
void sfxRotate() { sfxTone(1180, 10); }
void sfxLock()   { sfxTone(190, 22); }
void sfxHold()   { sfxTone(980, 14); }
void sfxLevel()  { sfxTone(880, 40); }

void sfxClear(int n) {
  static const int f[4] = {620, 820, 1040, 1320};
  for (int i = 0; i < n && i < 4; i++) {
    M5.Speaker.tone(f[i], 55);
    delay(52);
  }
}
void sfxOver() {
  static const int f[4] = {520, 400, 300, 190};
  for (int i = 0; i < 4; i++) { M5.Speaker.tone(f[i], 130); delay(120); }
}

// ---------------- 方块逻辑 ----------------
bool collide(int x, int y, int rot, int type) {
  for (int r = 0; r < 4; r++) {
    uint8_t row = PIECE[type][rot][r];
    if (!row) continue;
    for (int c = 0; c < 4; c++) {
      if (!(row & (0x8 >> c))) continue;
      int bx = x + c, by = y + r;
      if (bx < 0 || bx >= COLS || by >= ROWS) return true;
      if (by < 0) continue;
      if (board[by][bx]) return true;
    }
  }
  return false;
}

void refillBag() {
  for (int i = 0; i < 7; i++) bag[i] = i;
  for (int i = 6; i > 0; i--) {
    int j = random(i + 1);
    uint8_t t = bag[i]; bag[i] = bag[j]; bag[j] = t;
  }
  bagIdx = 0;
}

int drawFromBag() {
  if (bagIdx >= 7) refillBag();
  return bag[bagIdx++];
}

void resetGame() {
  memset(board, 0, sizeof(board));
  score = 0; lines = 0; level = 1;
  holdType = -1; holdUsed = false;
  bagIdx = 7; nextType = -1;
  ptCount = 0; msg[0] = 0; shake = 0;
  pType = -1;
  dasDir = 0; landed = false; lockResets = 0;
  if (nextType < 0) nextType = drawFromBag();
  spawn();
}

void spawn() {
  pType = nextType;
  nextType = drawFromBag();
  pRot = 0;
  pX = 3;
  pY = 0;
  holdUsed = false;
  landed = false;
  lockStart = 0;
  lockResets = 0;
  if (collide(pX, pY, pRot, pType)) {
    gstate = ST_OVER;
    overAt = millis();
    if (score > bestScore) { bestScore = score; prefs.putUInt("best", bestScore); }
    sfxOver();
  }
}

bool tryMove(int dx) {
  if (!collide(pX + dx, pY, pRot, pType)) {
    pX += dx;
    if (landed && lockResets < LOCK_RESET_MAX) {
      lockStart = millis();
      lockResets++;
    }
    return true;
  }
  return false;
}

void rotatePiece() {
  int nr = (pRot + 1) & 3;
  int kicks[3] = {0, -1, 1};
  for (int i = 0; i < 3; i++) {
    if (!collide(pX + kicks[i], pY, nr, pType)) {
      pX += kicks[i];
      pRot = nr;
      sfxRotate();
      if (landed && lockResets < LOCK_RESET_MAX) { lockStart = millis(); lockResets++; }
      return;
    }
  }
}

void hardDrop() {
  int d = 0;
  while (!collide(pX, pY + 1, pRot, pType)) { pY++; d++; }
  score += d * 2;
  lockPiece();
}

void doHold() {
  if (holdUsed) return;
  int cur = pType;
  if (holdType < 0) {
    holdType = cur;
    pType = nextType;
    nextType = drawFromBag();
    pX = 3; pY = 0; pRot = 0;
  } else {
    int h = holdType;
    holdType = cur;
    pType = h;
    pX = 3; pY = 0; pRot = 0;
  }
  holdUsed = true;
  landed = false;
  lockStart = 0;
  lockResets = 0;
  sfxHold();
  if (collide(pX, pY, pRot, pType)) { gstate = ST_OVER; sfxOver(); }
}

// 生成消行碎片
void spawnClearParticles() {
  for (int k = 0; k < clearCount; k++) {
    int ry = clearRows[k];
    for (int c = 0; c < COLS; c++) {
      uint8_t t = board[ry][c];
      uint16_t col = t ? pieceColor(t - 1) : C_ACC;
      int n = (t ? 2 : 1);
      for (int m = 0; m < n && ptCount < PT_MAX; m++) {
        Particle &p = pt[ptCount++];
        p.x = BX + c * CELL + random(0, CELL);
        p.y = BY + ry * CELL + random(0, CELL);
        p.vx = random(-90, 91) / 100.0f * 1.6f;
        p.vy = random(-140, -20) / 100.0f * 1.4f;
        p.col = col;
        p.maxLife = 26 + random(0, 18);
        p.life = p.maxLife;
      }
    }
  }
}

void commitClear() {
  // 从上往下压缩
  for (int k = 0; k < clearCount; k++) {
    int ry = clearRows[k];
    for (int r = ry; r > 0; r--) {
      for (int c = 0; c < COLS; c++) board[r][c] = board[r - 1][c];
    }
    for (int c = 0; c < COLS; c++) board[0][c] = 0;
    for (int j = k + 1; j < clearCount; j++) if (clearRows[j] < ry) clearRows[j]++;
  }

  static const int base[5] = {0, 100, 300, 500, 800};
  static const char *names[5] = {"", "SINGLE", "DOUBLE", "TRIPLE", "TETRIS!"};
  int gain = base[clearCount] * level;
  // 连击（简易：连续消行额外加分）
  score += gain;
  lines += clearCount;

  snprintf(msg, sizeof(msg), "%s +%d", names[clearCount], gain);
  msgT = millis();
  msgCol = (clearCount >= 4) ? C_GOLD : C_ACC;

  int nl = lines / 10 + 1;
  if (nl > level && nl <= 15) {
    level = nl;
    sfxLevel();
  }
  if (score > bestScore) { bestScore = score; prefs.putUInt("best", bestScore); }
}

void lockPiece() {
  for (int r = 0; r < 4; r++) {
    uint8_t row = PIECE[pType][pRot][r];
    if (!row) continue;
    for (int c = 0; c < 4; c++) {
      if (!(row & (0x8 >> c))) continue;
      int bx = pX + c, by = pY + r;
      if (bx >= 0 && bx < COLS && by >= 0 && by < ROWS) board[by][bx] = pType + 1;
    }
  }
  shake = 3;
  sfxLock();

  // 找满行
  clearCount = 0;
  for (int r = 0; r < ROWS && clearCount < 4; r++) {
    bool full = true;
    for (int c = 0; c < COLS; c++) if (!board[r][c]) { full = false; break; }
    if (full) clearRows[clearCount++] = r;
  }

  if (clearCount > 0) {
    spawnClearParticles();
    sfxClear(clearCount);
    clearPhase = 0;
    clearPhaseT = millis();
    gstate = ST_CLEAR;
  } else {
    spawn();
  }
}

// ---------------- 输入 ----------------
void updateInput(uint32_t now) {
  int8_t rx = 0, ry = 0;
  bool jbtn = false;
  if (joycReady) {
    rx = (int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit);
    ry = (int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit);
    jbtn = joyc.getButtonStatus();
  }

  int jx = (int)rx * JOY_X_SIGN;
  int jy = (int)ry;
  if (abs(jx) < JOY_DEAD_X) jx = 0;
  if (abs(jy) < JOY_DEAD_Y) jy = 0;

  // 左右 + DAS
  if (jx != 0) {
    int dir = jx > 0 ? 1 : -1;
    if (dir != dasDir) {
      if (tryMove(dir)) sfxMove();
      dasDir = dir;
      dasStart = now;
      dasNext = now + DAS_DELAY;
    } else if (now >= dasNext) {
      if (tryMove(dir)) sfxMove();
      dasNext = now + DAS_REPEAT;
    }
  } else {
    dasDir = 0;
  }

  // 软降：任意上下推都加速（避免方向反）
  bool soft = (jy != 0);

  // 按键
  if (M5.BtnA.wasPressed()) rotatePiece();
  if (M5.BtnB.wasPressed()) hardDrop();

  // 摇杆按键：短按 Hold，长按（>700ms）暂停
  bool jb = jbtn;
  if (jb && !jbPrev) jbDownT = now;
  if (!jb && jbPrev) {
    if (now - jbDownT > 700) {
      gstate = ST_PAUSE;
    } else {
      doHold();
    }
  }
  jbPrev = jb;

  // 重力
  int interval = SOFT_INTERVAL;
  if (!soft) {
    static const int GRAV[15] = {820, 730, 640, 550, 460, 370, 290, 210, 140, 105, 85, 72, 64, 56, 48};
    interval = GRAV[level - 1];
  }
  if (now - lastGravity >= (uint32_t)interval) {
    lastGravity = now;
    if (!collide(pX, pY + 1, pRot, pType)) {
      pY++;
      landed = false;
      lockStart = 0;
    } else {
      if (!landed) { landed = true; lockStart = now; }
    }
  }

  if (landed && now - lockStart >= LOCK_DELAY) {
    lockPiece();
  }
}

// ---------------- 绘制 ----------------
void drawHud() {
  canvas.fillRect(0, 0, SW, BY, C_PANEL);
  canvas.drawFastHLine(0, BY - 1, SW, C_FRAME);

  canvas.setTextFont(0);
  canvas.setTextDatum(TL_DATUM);
  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.drawString("SCORE", 4, 2);
  canvas.drawString("LV", 58, 2);
  canvas.drawString("LINES", 78, 2);
  canvas.drawString("NEXT", 110, 2);

  canvas.setTextFont(2);
  canvas.setTextColor(C_TEXT, C_PANEL);
  char b[12];
  snprintf(b, sizeof(b), "%u", (unsigned)score);
  canvas.drawString(b, 3, 9);

  canvas.drawString(String(level).c_str(), 57, 9);
  canvas.drawString(String(lines).c_str(), 77, 9);

  // NEXT 预览
  int pv = 108, py = 11;
  canvas.drawRect(pv - 1, py - 1, 22, 22, C_FRAME);
  if (nextType >= 0) {
    // 计算包围盒
    int minC = 4, maxC = -1, minR = 4, maxR = -1;
    for (int r = 0; r < 4; r++) {
      for (int c = 0; c < 4; c++) {
        if (PIECE[nextType][0][r] & (0x8 >> c)) {
          if (c < minC) minC = c;
          if (c > maxC) maxC = c;
          if (r < minR) minR = r;
          if (r > maxR) maxR = r;
        }
      }
    }
    int w = (maxC - minC + 1) * 4;
    int h = (maxR - minR + 1) * 4;
    int ox = pv + (20 - w) / 2 - minC * 4;
    int oy = py + (20 - h) / 2 - minR * 4;
    uint16_t col = pieceColor(nextType);
    for (int r = 0; r < 4; r++) {
      for (int c = 0; c < 4; c++) {
        if (PIECE[nextType][0][r] & (0x8 >> c)) {
          canvas.fillRect(ox + c * 4, oy + r * 4, 4, 4, col);
        }
      }
    }
  }
}

void drawWell() {
  // 背板
  canvas.fillRect(BX - 2, BY - 2, BW + 4, BH + 4, C_WELL);
  // 网格
  for (int c = 1; c < COLS; c++) {
    canvas.drawFastVLine(BX + c * CELL, BY, BH, C_GRID);
  }
  for (int r = 1; r < ROWS; r++) {
    canvas.drawFastHLine(BX, BY + r * CELL, BW, C_GRID);
  }
  // 已锁定方块
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      uint8_t t = board[r][c];
      if (t) drawCellPx(BX + c * CELL, BY + r * CELL, pieceColor(t - 1));
    }
  }
  // 外框
  canvas.drawRect(BX - 3, BY - 3, BW + 6, BH + 6, C_FRAME);
  canvas.drawFastHLine(BX - 3, BY - 3, BW + 6, C_FRAME_HI);
}

void drawPieceAndGhost() {
  if (pType < 0) return;
  uint16_t col = pieceColor(pType);

  // Ghost
  int gy = pY;
  while (!collide(pX, gy + 1, pRot, pType)) gy++;
  if (gy != pY) {
    for (int r = 0; r < 4; r++) {
      uint8_t row = PIECE[pType][pRot][r];
      if (!row) continue;
      for (int c = 0; c < 4; c++) {
        if (!(row & (0x8 >> c))) continue;
        int bx = pX + c, by = gy + r;
        if (by < 0 || by >= ROWS) continue;
        drawCellGhost(BX + bx * CELL, BY + by * CELL, col);
      }
    }
  }

  // 当前块
  for (int r = 0; r < 4; r++) {
    uint8_t row = PIECE[pType][pRot][r];
    if (!row) continue;
    for (int c = 0; c < 4; c++) {
      if (!(row & (0x8 >> c))) continue;
      int bx = pX + c, by = pY + r;
      if (by < 0 || by >= ROWS) continue;
      drawCellPx(BX + bx * CELL, BY + by * CELL, col);
    }
  }
}

void drawClearFx() {
  uint32_t dt = millis() - clearPhaseT;
  if (clearPhase < 2) {
    // 白闪
    for (int k = 0; k < clearCount; k++) {
      canvas.fillRect(BX, BY + clearRows[k] * CELL, BW, CELL, C_WHITE);
    }
  } else {
    // 阶段3：整行收缩
    int w = BW - (int)((dt - 120) * 2);
    if (w < 2) w = 2;
    for (int k = 0; k < clearCount; k++) {
      int yy = BY + clearRows[k] * CELL;
      canvas.fillRect(BX + (BW - w) / 2, yy + 3, w, CELL - 6, shade(C_GOLD, 0.9f));
    }
  }
}

void drawParticles() {
  for (int i = 0; i < ptCount; i++) {
    Particle &p = pt[i];
    if (p.life == 0) continue;
    float f = (float)p.life / p.maxLife;
    uint16_t c = shade(p.col, 0.35f + f * 0.75f);
    int s = (f > 0.55f) ? 2 : 1;
    canvas.fillRect((int)p.x, (int)p.y, s, s, c);
  }
}

void updateParticles(float dt) {
  for (int i = 0; i < ptCount; i++) {
    Particle &p = pt[i];
    if (p.life == 0) continue;
    p.x += p.vx * dt * 60.0f;
    p.y += p.vy * dt * 60.0f;
    p.vy += 0.42f * dt * 60.0f;
    if (p.life > 0) p.life--;
  }
  // 清理
  int w = 0;
  for (int i = 0; i < ptCount; i++) {
    if (pt[i].life > 0) pt[w++] = pt[i];
  }
  ptCount = w;
}

void drawMsg() {
  if (!msg[0]) return;
  uint32_t age = millis() - msgT;
  if (age > 900) { msg[0] = 0; return; }
  if (age > 700 && (age / 60) % 2 == 0) return;

  canvas.setTextFont(2);
  canvas.setTextDatum(TC_DATUM);
  uint16_t c = msgCol;
  canvas.setTextColor(shade(c, 0.35f));
  canvas.drawString(msg, SW / 2 + 1, 130 + 1);
  canvas.setTextColor(c);
  canvas.drawString(msg, SW / 2, 130);
  canvas.setTextDatum(TL_DATUM);
}

void drawTitle() {
  canvas.fillScreen(C_BG);

  // 装饰下落方块
  for (int i = 0; i < DECO_N; i++) {
    Deco &d = deco[i];
    uint16_t col = pieceColor(d.t);
    int x = (int)d.x, y = (int)d.y;
    for (int k = 0; k < 2; k++) {
      canvas.fillRect(x + k * 9, y, 8, 8, shade(col, 0.55f));
    }
  }

  // 标题
  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(shade(C_ACC, 0.22f));
  canvas.drawString("TETRIS", SW / 2 + 1, 48);
  canvas.setTextColor(C_ACC);
  canvas.drawString("TETRIS", SW / 2, 47);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("N E O N   B L O C K S", SW / 2, 74);

  canvas.setTextFont(0);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("JOY  < >   MOVE", SW / 2, 118);
  canvas.drawString("JOY  ^ v   SOFT DROP", SW / 2, 132);
  canvas.drawString("BTN A      ROTATE", SW / 2, 146);
  canvas.drawString("BTN B      HARD DROP", SW / 2, 160);
  canvas.drawString("JOY BTN    HOLD", SW / 2, 174);

  uint32_t t = millis();
  if ((t / 480) % 2 == 0) {
    canvas.setTextColor(C_GOLD);
    canvas.drawString("PRESS  A", SW / 2, 205);
  }

  canvas.setTextColor(C_DIM);
  canvas.drawString("BEST", 22, 226);
  canvas.setTextColor(C_TEXT);
  canvas.setTextFont(2);
  canvas.drawString(String(bestScore).c_str(), 55, 220);

  canvas.setTextFont(0);
  canvas.setTextDatum(TL_DATUM);
}

void drawPause() {
  canvas.fillRect(0, 96, SW, 56, C_PANEL);
  canvas.drawFastHLine(0, 96, SW, C_ACC);
  canvas.drawFastHLine(0, 151, SW, C_ACC);
  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(C_ACC);
  canvas.drawString("PAUSE", SW / 2, 108);
  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("PRESS  A  TO  RESUME", SW / 2, 138);
  canvas.setTextDatum(TL_DATUM);
}

void drawOver() {
  canvas.fillRect(0, 84, SW, 80, C_PANEL);
  canvas.drawFastHLine(0, 84, SW, C_WARN);
  canvas.drawFastHLine(0, 163, SW, C_WARN);

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(C_WARN);
  canvas.drawString("GAME", SW / 2, 90);
  canvas.drawString("OVER", SW / 2, 110);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_TEXT);
  char b[32];
  snprintf(b, sizeof(b), "SCORE %u", (unsigned)score);
  canvas.drawString(b, SW / 2, 138);
  snprintf(b, sizeof(b), "LINES %d   LV %d", lines, level);
  canvas.drawString(b, SW / 2, 150);

  if ((millis() / 480) % 2 == 0) {
    canvas.setTextColor(C_GOLD);
    canvas.drawString("PRESS  A  TO  RETRY", SW / 2, 172);
  }
  canvas.setTextDatum(TL_DATUM);
}

void initDeco() {
  for (int i = 0; i < DECO_N; i++) {
    deco[i].x = random(0, SW - 10);
    deco[i].y = random(-40, SH);
    deco[i].vy = random(18, 52) / 100.0f;
    deco[i].t = random(0, 7);
  }
}

void updateDeco(float dt) {
  for (int i = 0; i < DECO_N; i++) {
    deco[i].y += deco[i].vy * dt * 60.0f;
    if (deco[i].y > SH + 10) {
      deco[i].y = -12;
      deco[i].x = random(0, SW - 10);
      deco[i].t = random(0, 7);
    }
  }
}

// ---------------- setup / loop ----------------
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(C_BG);
  M5.Display.setTextColor(C_TEXT, C_BG);
  Serial.begin(115200);

  canvas.createSprite(SW, SH);
  canvas.fillScreen(C_BG);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }
  if (joycReady) joyc.setLEDColor(0x2255FF);

  prefs.begin("tetris", false);
  bestScore = prefs.getUInt("best", 0);

  randomSeed(esp_random());
  initDeco();
  gstate = ST_TITLE;

  Serial.printf("\nNEON TETRIS boot, joyc=%d, best=%u\n", (int)joycReady, (unsigned)bestScore);
}

void loop() {
  M5.update();
  uint32_t now = millis();
  static uint32_t prev = 0;
  float dt = (now - prev) / 1000.0f;
  if (dt > 0.06f) dt = 0.06f;
  prev = now;

  updateParticles(dt);

  switch (gstate) {
    case ST_TITLE:
      updateDeco(dt);
      if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed()) {
        resetGame();
        gstate = ST_PLAY;
        lastGravity = millis();
        sfxTone(1000, 30);
      }
      break;

    case ST_PLAY:
      updateInput(now);
      break;

    case ST_CLEAR: {
      uint32_t el = millis() - clearPhaseT;
      if (clearPhase == 0 && el > 70)  { clearPhase = 1; clearPhaseT = millis(); }
      else if (clearPhase == 1 && el > 70) { clearPhase = 2; clearPhaseT = millis(); }
      else if (clearPhase == 2 && el > 190) {
        commitClear();
        spawn();
        if (gstate == ST_CLEAR) gstate = ST_PLAY;
        lastGravity = millis();
      }
      break;
    }

    case ST_PAUSE:
      if (M5.BtnA.wasPressed()) { gstate = ST_PLAY; lastGravity = millis(); }
      break;

    case ST_OVER: {
      if (millis() - overAt > 700 && (M5.BtnA.wasPressed() || M5.BtnB.wasPressed())) {
        resetGame();
        gstate = ST_PLAY;
        lastGravity = millis();
        sfxTone(1000, 30);
      }
      break;
    }
  }

  // ---------------- 渲染 ----------------
  canvas.fillScreen(C_BG);

  if (gstate == ST_TITLE) {
    drawTitle();
  } else {
    drawHud();
    drawWell();
    drawParticles();
    if (gstate != ST_OVER) drawPieceAndGhost();
    if (gstate == ST_CLEAR) drawClearFx();
    drawMsg();
    if (gstate == ST_PAUSE) drawPause();
    if (gstate == ST_OVER) drawOver();
  }

  int dx = 0;
  if (shake > 0) { dx = (shake & 1) ? 2 : -2; shake--; }

  canvas.pushSprite(dx, 0);

  delay(16);
}
