/*
 * PixelBreak —— 像素格墙弹球（竖屏）+ 掉落道具（多球分裂 / 加宽挡板 / 减速）
 * 硬件：M5StickC Plus + Hat Mini JoyC（I2C 地址 0x54，SDA=G0，SCL=G26）
 * 库：M5Unified、M5Hat-Mini-JoyC
 *
 * 玩法（参考"木块弹球"解压视频）：
 *   - 上半屏铺满橙色像素格墙，底部摇杆移动挡板弹球
 *   - 球撞到哪格就啃掉哪格；深色固定障碍格不可消除、只反弹
 *   - 碎格有概率掉道具，挡板接住：
 *       绿"2"/黄"3"/橙"4"：球分裂成 2/3/4 个；青"W"挡板加宽；紫"S"球减速
 *   - 球全部漏出底部扣一条命，三条命耗尽判负；清空整面墙即过关
 *   - 摇杆按下：暂停/继续；正面 BtnA：开始/发射/重开
 *
 * 说明：内置字体不含中文，界面用英文；全屏 sprite 双缓冲消闪。
 */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>

// ---------- 屏幕与场地 ----------
#define SCREEN_W      135
#define SCREEN_H      240
#define HUD_H         16
#define PADDLE_Y      (SCREEN_H - 18)
#define PADDLE_H      7
#define PADDLE_W      38
#define PADDLE_WIDE   54
#define BALL_R        3
#define LIVES         3

// ---------- 像素格墙 ----------
#define CELL          6
#define GRID_SIDE     4
#define GRID_TOP      20
#define GRID_BOTTOM   178
#define GRID_COLS     ((SCREEN_W - GRID_SIDE * 2) / CELL)
#define GRID_ROWS     ((GRID_BOTTOM - GRID_TOP) / CELL)
#define GRID_MAX      (GRID_COLS * GRID_ROWS)

// 格子状态
#define G_EMPTY  0
#define G_WALL   1
#define G_BLOCK  2

// ---------- 物理 ----------
#define BALL_SPEED    3.1f
#define BALL_SLOW     2.3f
#define PADDLE_SPEED  5.0f
#define DEAD_ZONE     10
#define WIDE_MS       12000
#define SLOW_MS       12000
#define DROP_CHANCE   26
#define SFX_GAP_MS    30              // 连续音效最小间隔，避免蜂鸣器阻塞掉帧

// ---------- 道具 ----------
enum ItemType { IT_NONE = 0, IT_SPLIT2, IT_SPLIT3, IT_SPLIT4, IT_WIDE, IT_SLOW };
#define ITEM_MAX      5
// 球数兜底上限：嵌入式内存/绘制有限，不能真正无限；32 颗已接近小屏同屏极限，再多会明显掉帧
#define BALL_MAX      32
#define MAX_LEVEL     10             // 共 10 关，第 10 关清完即通关

// ---------- 颜色 ----------
#define COL_BG        M5.Display.color888(0x12, 0x16, 0x1F)
#define COL_HUD       M5.Display.color888(0x20, 0x28, 0x36)
#define COL_PADDLE    M5.Display.color888(0x2E, 0xD8, 0xC6)
#define COL_PADDLE_HI M5.Display.color888(0xBF, 0xF5, 0xEF)
#define COL_WALL      M5.Display.color888(0x3A, 0x46, 0x58)
#define COL_BLOCK     M5.Display.color888(0x2A, 0x30, 0x3C)
#define COL_WALL_A    M5.Display.color888(0xE8, 0x8A, 0x3A)
#define COL_WALL_B    M5.Display.color888(0xD8, 0x76, 0x2E)

// ---------- 状态机 ----------
enum GameState { STATE_TITLE, STATE_PLAY, STATE_PAUSE, STATE_OVER, STATE_WIN };
GameState state = STATE_TITLE;

// ---------- 对象 ----------
M5HatMiniJoyC joyc;
M5Canvas canvas(&M5.Display);
M5Canvas gridSprite(&M5.Display);   // 墙层缓存：格子被啃时只局部擦除，不必每帧重画整面墙
bool joycReady = false;

struct Ball {
  bool alive;
  float x, y, vx, vy;
  float px, py;
  uint8_t color;
};
Ball balls[BALL_MAX];

struct Item {
  bool alive;
  float x, y;
  ItemType type;
};
Item items[ITEM_MAX];

uint8_t grid[GRID_MAX];

// ---------- 运行数据 ----------
float paddleX = SCREEN_W / 2.0f;
float paddleVx = 0.0f;
int   paddleW = PADDLE_W;
int   score = 0;
int   best  = 0;
int   level = 1;
int   lives = LIVES;
int   wallLeft = 0;
bool  ballAttached = true;
uint32_t wideUntil = 0;
uint32_t slowUntil = 0;
uint32_t lastSfx = 0;
bool  prevJoyBtn = false;
uint32_t frameMs = 0;

// 球颜色（0 白，其余分裂彩色）
const uint16_t ballCol[6] = {
  WHITE,
  M5.Display.color888(0x4B, 0xC8, 0x5E),
  M5.Display.color888(0x3A, 0xB8, 0xE8),
  M5.Display.color888(0xE8, 0xC8, 0x3A),
  M5.Display.color888(0xE8, 0x7A, 0x3A),
  M5.Display.color888(0xE8, 0x6E, 0xA0),
};

// =====================================================================
// 工具
// =====================================================================
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

int gridIndex(int c, int r) { return r * GRID_COLS + c; }

int countBalls() {
  int n = 0;
  for (int i = 0; i < BALL_MAX; i++) if (balls[i].alive) n++;
  return n;
}

void gridCell(int c, int r, int &x, int &y) {
  x = GRID_SIDE + c * CELL;
  y = GRID_TOP + r * CELL;
}

void blk(int c, int r) { grid[gridIndex(c, r)] = G_BLOCK; }

void buildLevel() {
  for (int i = 0; i < GRID_MAX; i++) grid[i] = G_WALL;

  // 固定障碍只落在上半区（r0..15），下半区始终留可啃通道；每关独立布局、难度递增
  switch (level) {
    case 1:
      break;
    case 2:  // 中央 T 形
      for (int c = 6; c <= 14; c++) { blk(c, 5); blk(c, 6); }
      for (int r = 7; r <= 12; r++)  blk(10, r);
      break;
    case 3:  // T 形 + 左右竖挡
      for (int c = 6; c <= 14; c++) { blk(c, 5); blk(c, 6); }
      for (int r = 7; r <= 12; r++)  blk(10, r);
      for (int r = 8; r <= 13; r++) { blk(3, r); blk(17, r); }
      break;
    case 4:  // 顶横 + 左右竖
      for (int c = 4; c <= 16; c++) blk(c, 3);
      for (int r = 7; r <= 13; r++) { blk(3, r); blk(17, r); }
      break;
    case 5:  // 中央十字
      for (int c = 5; c <= 15; c++) blk(c, 8);
      for (int r = 4; r <= 13; r++) blk(10, r);
      break;
    case 6:  // 左右双竖 + 底部台阶
      for (int r = 5; r <= 14; r++) { blk(4, r); blk(16, r); }
      for (int r = 12; r <= 14; r++) { blk(2, r); blk(18, r); }
      break;
    case 7:  // 错位三段横挡
      for (int c = 2; c <= 8;  c++) blk(c, 4);
      for (int c = 12; c <= 18; c++) blk(c, 8);
      for (int c = 2; c <= 8;  c++) blk(c, 12);
      break;
    case 8:  // 散布点阵
      blk(3, 4);  blk(10, 4); blk(17, 4);
      blk(6, 7);  blk(14, 7);
      blk(3, 10); blk(10, 10); blk(17, 10);
      blk(6, 13); blk(14, 13);
      break;
    case 9:  // 迷宫双竖 + 两道横
      for (int r = 4; r <= 13; r++) { blk(5, r); blk(15, r); }
      for (int c = 5; c <= 15; c++) { blk(c, 6); blk(c, 11); }
      break;
    case 10: // 中心大十字 + 四角块
      for (int c = 3; c <= 17; c++) { blk(c, 7); blk(c, 8); }
      for (int r = 3; r <= 13; r++) blk(10, r);
      blk(2, 3);  blk(18, 3);
      blk(2, 12); blk(18, 12);
      break;
  }

  wallLeft = 0;
  for (int i = 0; i < GRID_MAX; i++) if (grid[i] == G_WALL) wallLeft++;
  renderGridLayer();
}

// 重绘整面墙到缓存层（仅开局/换关时调用）
void renderGridLayer() {
  gridSprite.fillScreen(COL_BG);
  for (int r = 0; r < GRID_ROWS; r++) {
    for (int c = 0; c < GRID_COLS; c++) {
      uint8_t st = grid[gridIndex(c, r)];
      if (st == G_EMPTY) continue;
      int x, y; gridCell(c, r, x, y);
      uint16_t col = (st == G_BLOCK) ? COL_BLOCK : ((r & 1) ? COL_WALL_A : COL_WALL_B);
      gridSprite.fillRect(x + 1, y + 1, CELL - 2, CELL - 2, col);
    }
  }
}

// 球啃掉一格后，在缓存层局部擦除
void eraseCell(int c, int r) {
  int x, y; gridCell(c, r, x, y);
  gridSprite.fillRect(x + 1, y + 1, CELL - 2, CELL - 2, COL_BG);
}

void clearItems() {
  for (int i = 0; i < ITEM_MAX; i++) items[i].alive = false;
}

void resetBalls() {
  for (int i = 0; i < BALL_MAX; i++) balls[i].alive = false;
  balls[0].alive = true;
  balls[0].x = paddleX;
  balls[0].y = PADDLE_Y - BALL_R - 2.0f;
  balls[0].vx = 0; balls[0].vy = 0;
  balls[0].color = 0;
  ballAttached = true;
}

void resetGame() {
  score = 0;
  level = 1;
  lives = LIVES;
  paddleX = SCREEN_W / 2.0f;
  paddleVx = 0.0f;
  paddleW = PADDLE_W;
  wideUntil = 0;
  slowUntil = 0;
  buildLevel();
  clearItems();
  resetBalls();
}

// 清完当前墙：最后一关进通关结算，否则进下一关，保留分数和剩余命，球重新待发
void nextLevel() {
  score += lives * 50;
  if (score > best) best = score;
  if (level >= MAX_LEVEL) { state = STATE_WIN; return; }
  level++;
  clearItems();
  buildLevel();
  resetBalls();
}

// ---------- 音效 ----------
void sfx(uint16_t freq, uint16_t ms) {
  uint32_t now = millis();
  if (now - lastSfx < SFX_GAP_MS) return;   // 节流，避免多球连撞时蜂鸣器阻塞掉帧
  lastSfx = now;
  M5.Speaker.tone(freq, ms);
}
void sfxPaddle() { sfx(620, 50); }
void sfxWall()   { sfx(300, 35); }
void sfxBrick()  { sfx(760, 35); }
void sfxBlock()  { sfx(420, 30); }
void sfxItem()  { sfx(980, 60); delay(40); sfx(1240, 60); }
void sfxLose()  { sfx(180, 300); }
void sfxClear()  { sfx(660, 80); delay(70); sfx(880, 80); delay(70); sfx(1320, 130); }

// ---------- RGB 状态灯 ----------
void setLed(GameState s) {
  if (!joycReady) return;
  switch (s) {
    case STATE_TITLE: joyc.setLEDColor(0xFFFFFF); break;
    case STATE_PLAY:  joyc.setLEDColor(0x22FF44); break;
    case STATE_PAUSE: joyc.setLEDColor(0xFFCC22); break;
    case STATE_OVER:  joyc.setLEDColor(0xFF3333); break;
    case STATE_WIN:   joyc.setLEDColor(0x33CCFF); break;
  }
}

// =====================================================================
// 输入
// =====================================================================
int readJoystickX() {
  if (!joycReady) return 0;
  // 注意：_8bit 返回的是有符号补码（-128~127），芯片内部已按校准中心输出；
  // 必须先强转 int8_t，不能按 0~255 无符号读，否则负半轴会被读成 128~255 大数，量程彻底错乱。
  int8_t pos = (int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit);
  int axis = (int)pos;
  if (abs(axis) < DEAD_ZONE) axis = 0;    // 死区回中
  // 若上机发现推左挡板右移（镜像），把下面这行改成 axis = -axis;
  return clampi(axis, -127, 127);
}

// =====================================================================
// 球与道具
// =====================================================================
void normalizeBall(Ball &b) {
  float sp = hypotf(b.vx, b.vy);
  if (sp < 0.01f) { b.vy = -BALL_SPEED; b.vx = 0.8f; sp = hypotf(b.vx, b.vy); }
  float target = (millis() < slowUntil) ? BALL_SLOW : BALL_SPEED;
  b.vx *= target / sp;
  b.vy *= target / sp;
  if (fabsf(b.vy) < target * 0.35f) {
    b.vy = (b.vy < 0 ? -1 : 1) * target * 0.35f;
    sp = hypotf(b.vx, b.vy);
    b.vx *= target / sp; b.vy *= target / sp;
  }
}

void launchBall() {
  if (!ballAttached) return;
  Ball &b = balls[0];
  float ang = (random(0, 200) / 100.0f - 1.0f) * 0.5f;
  b.vx = sinf(ang) * BALL_SPEED;
  b.vy = -cosf(ang) * BALL_SPEED;
  ballAttached = false;
}

void splitBall(int idx, int total) {
  Ball &src = balls[idx];
  if (!src.alive) return;
  for (int k = 1; k < total; k++) {
    int slot = -1;
    for (int i = 0; i < BALL_MAX; i++) if (!balls[i].alive) { slot = i; break; }
    if (slot < 0) return;
    Ball &nb = balls[slot];
    float deg = 210.0f + 120.0f * ((float)k / (float)(total - 1));
    float rad = deg * PI / 180.0f;
    nb.vx = cosf(rad) * BALL_SPEED;
    nb.vy = sinf(rad) * BALL_SPEED;
    // 出生点沿飞行方向错开，避免几颗球叠在同一像素上看不出数量
    nb.x = clampf(src.x + cosf(rad) * 7.0f, BALL_R, SCREEN_W - BALL_R);
    nb.y = clampf(src.y + sinf(rad) * 7.0f, HUD_H + BALL_R, PADDLE_Y - BALL_R);
    nb.px = nb.x; nb.py = nb.y;
    nb.color = (src.color + k) % 5 + 1;
    nb.alive = true;
  }
}

void applyItem(ItemType t) {
  if (t == IT_WIDE)  { wideUntil = millis() + WIDE_MS; sfxItem(); return; }
  if (t == IT_SLOW)  { slowUntil = millis() + SLOW_MS; sfxItem(); return; }

  int total = (t == IT_SPLIT2) ? 2 : (t == IT_SPLIT3) ? 3 : 4;
  // 先把当前存活球拍成快照，分裂出的新球不在本轮再次分裂（否则会连锁涨到上限）
  int snap[BALL_MAX], n = 0;
  for (int i = 0; i < BALL_MAX; i++) if (balls[i].alive) snap[n++] = i;
  for (int k = 0; k < n; k++) splitBall(snap[k], total);
  sfxItem();
}

void dropItemAt(float x, float y) {
  if (random(100) >= DROP_CHANCE) return;
  int slot = -1;
  for (int i = 0; i < ITEM_MAX; i++) if (!items[i].alive) { slot = i; break; }
  if (slot < 0) return;
  int roll = random(100);
  ItemType t;
  if      (roll < 30) t = IT_SPLIT2;
  else if (roll < 50) t = IT_SPLIT3;
  else if (roll < 64) t = IT_SPLIT4;
  else if (roll < 84) t = IT_WIDE;
  else                t = IT_SLOW;
  items[slot].alive = true;
  items[slot].x = x;
  items[slot].y = y;
  items[slot].type = t;
}

// 球与网格碰撞；命中一格后反弹
void collideGrid(Ball &b) {
  // 球不在网格区域内（挡板附近/屏幕两侧）直接跳过，省掉格子遍历
  if (b.y + BALL_R < GRID_TOP || b.y - BALL_R > GRID_BOTTOM) return;
  if (b.x + BALL_R < GRID_SIDE || b.x - BALL_R > SCREEN_W - GRID_SIDE) return;

  int c0 = (int)floor((b.x - BALL_R - GRID_SIDE) / CELL);
  int c1 = (int)floor((b.x + BALL_R - GRID_SIDE) / CELL);
  int r0 = (int)floor((b.y - BALL_R - GRID_TOP) / CELL);
  int r1 = (int)floor((b.y + BALL_R - GRID_TOP) / CELL);
  c0 = clampi(c0, 0, GRID_COLS - 1); c1 = clampi(c1, 0, GRID_COLS - 1);
  r0 = clampi(r0, 0, GRID_ROWS - 1); r1 = clampi(r1, 0, GRID_ROWS - 1);

  for (int r = r0; r <= r1; r++) {
    for (int c = c0; c <= c1; c++) {
      int idx = gridIndex(c, r);
      uint8_t st = grid[idx];
      if (st == G_EMPTY) continue;
      int rx, ry; gridCell(c, r, rx, ry);
      float nx = clampf(b.x, rx, rx + CELL);
      float ny = clampf(b.y, ry, ry + CELL);
      float dx = b.x - nx, dy = b.y - ny;
      if (dx * dx + dy * dy > BALL_R * BALL_R) continue;

      if (st == G_WALL) {
        grid[idx] = G_EMPTY;
        wallLeft--;
        score += 1;
        eraseCell(c, r);
        dropItemAt(rx + CELL / 2.0f, ry + CELL / 2.0f);
        sfxBrick();
      } else {
        sfxBlock();
      }

      // 以上一帧位置判定撞入方向
      if (b.py + BALL_R <= ry)            { b.vy = -fabsf(b.vy); b.y = ry - BALL_R - 0.5f; }
      else if (b.py - BALL_R >= ry + CELL){ b.vy =  fabsf(b.vy); b.y = ry + CELL + BALL_R + 0.5f; }
      else if (b.px < b.x)                { b.vx =  fabsf(b.vx); b.x = rx - BALL_R - 0.5f; }
      else                                { b.vx = -fabsf(b.vx); b.x = rx + CELL + BALL_R + 0.5f; }
      normalizeBall(b);
      return;
    }
  }
}

void updateBalls() {
  bool anyAlive = false;
  for (int i = 0; i < BALL_MAX; i++) {
    Ball &b = balls[i];
    if (!b.alive) continue;

    if (ballAttached && i == 0) {
      b.x = paddleX;
      b.y = PADDLE_Y - BALL_R - 2.0f;
      b.px = b.x; b.py = b.y;
      anyAlive = true;
      continue;
    }

    b.px = b.x; b.py = b.y;
    b.x += b.vx;
    b.y += b.vy;

    if (b.x < BALL_R)            { b.x = BALL_R;            b.vx =  fabsf(b.vx); sfxWall(); }
    if (b.x > SCREEN_W - BALL_R) { b.x = SCREEN_W - BALL_R; b.vx = -fabsf(b.vx); sfxWall(); }
    if (b.y - BALL_R < HUD_H)    { b.y = HUD_H + BALL_R;   b.vy =  fabsf(b.vy); sfxWall(); }

    // 挡板
    if (b.vy > 0 &&
        b.y + BALL_R >= PADDLE_Y && b.y + BALL_R <= PADDLE_Y + PADDLE_H + 4) {
      if (b.x >= paddleX - paddleW / 2.0f - BALL_R &&
          b.x <= paddleX + paddleW / 2.0f + BALL_R) {
        float offset = (b.x - paddleX) / (paddleW / 2.0f);
        offset = clampf(offset, -1.0f, 1.0f);
        b.vy = -BALL_SPEED;
        b.vx = offset * BALL_SPEED * 1.15f;
        b.y  = PADDLE_Y - BALL_R - 0.5f;
        normalizeBall(b);
        sfxPaddle();
      }
    }

    collideGrid(b);

    if (b.y - BALL_R > SCREEN_H) { b.alive = false; continue; }
    anyAlive = true;
  }

  if (!anyAlive) {
    lives--;
    if (lives <= 0) { state = STATE_OVER; if (score > best) best = score; sfxLose(); }
    else { resetBalls(); sfxLose(); }
  }
}

void updateItems() {
  for (int i = 0; i < ITEM_MAX; i++) {
    Item &it = items[i];
    if (!it.alive) continue;
    it.y += 1.5f;
    if (it.y > SCREEN_H + 8) { it.alive = false; continue; }
    if (it.y + 4 >= PADDLE_Y && it.y - 4 <= PADDLE_Y + PADDLE_H &&
        it.x >= paddleX - paddleW / 2.0f - 4 &&
        it.x <= paddleX + paddleW / 2.0f + 4) {
      applyItem(it.type);
      it.alive = false;
    }
  }
}

void updatePlaying() {
  int axis = readJoystickX();
  float norm = axis / 127.0f;
  // 0.75 次幂曲线：中段更灵敏、满程最快；再做一阶低通，滤掉摇杆抖动避免一顿一顿
  float curve = copysignf(powf(fabsf(norm), 0.75f), norm);
  float targetVx = curve * PADDLE_SPEED;
  paddleVx += (targetVx - paddleVx) * 0.5f;
  paddleX += paddleVx;
  paddleX = constrain(paddleX, paddleW / 2.0f, SCREEN_W - paddleW / 2.0f);
  paddleW = (millis() < wideUntil) ? PADDLE_WIDE : PADDLE_W;

  updateItems();
  updateBalls();

  if (state == STATE_PLAY && wallLeft == 0) {
    nextLevel();
    sfxClear();
  }
}

// =====================================================================
// 绘制
// =====================================================================
void drawBackground() {
  canvas.fillScreen(COL_BG);
  canvas.fillRect(0, 0, SCREEN_W, HUD_H, COL_HUD);
  canvas.drawLine(0, HUD_H, SCREEN_W, HUD_H, COL_WALL);
}

void drawHUD() {
  canvas.fillRect(0, 0, SCREEN_W, HUD_H, COL_HUD);
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(top_left);
  canvas.setTextColor(WHITE, COL_HUD);
  canvas.setCursor(4, 3);
  canvas.printf("%04d B%d", score, countBalls());
  canvas.setTextDatum(top_right);
  canvas.setCursor(SCREEN_W - 4, 3);
  canvas.printf("LV%d/%d", level, MAX_LEVEL);
  for (int i = 0; i < LIVES; i++) {
    uint16_t c = (i < lives) ? COL_PADDLE : COL_WALL;
    canvas.fillCircle(SCREEN_W / 2 - (LIVES - 1) * 5 + i * 10, 8, 2, c);
  }
}

void drawGrid() {
  gridSprite.pushSprite(&canvas, 0, 0);
}

void drawPaddle() {
  int x = (int)(paddleX - paddleW / 2.0f);
  canvas.fillRoundRect(x, PADDLE_Y, paddleW, PADDLE_H, 3, COL_PADDLE);
  canvas.fillRect(x, PADDLE_Y, paddleW, 2, COL_PADDLE_HI);
}

void drawBalls() {
  for (int i = 0; i < BALL_MAX; i++) {
    Ball &b = balls[i];
    if (!b.alive) continue;
    canvas.fillCircle((int)b.x, (int)b.y, BALL_R, ballCol[b.color % 6]);
  }
}

const char *itemLabel(ItemType t) {
  switch (t) {
    case IT_SPLIT2: return "2";
    case IT_SPLIT3: return "3";
    case IT_SPLIT4: return "4";
    case IT_WIDE:   return "W";
    case IT_SLOW:   return "S";
    default:         return "?";
  }
}

uint16_t itemColor(ItemType t) {
  switch (t) {
    case IT_SPLIT2: return M5.Display.color888(0x4B, 0xC8, 0x5E);
    case IT_SPLIT3: return M5.Display.color888(0xE8, 0xC8, 0x3A);
    case IT_SPLIT4: return M5.Display.color888(0xE8, 0x7A, 0x3A);
    case IT_WIDE:   return M5.Display.color888(0x2E, 0xD8, 0xC6);
    case IT_SLOW:   return M5.Display.color888(0x9B, 0x6E, 0xE8);
    default:         return WHITE;
  }
}

void drawItems() {
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  for (int i = 0; i < ITEM_MAX; i++) {
    Item &it = items[i];
    if (!it.alive) continue;
    int x = (int)it.x, y = (int)it.y;
    canvas.fillRoundRect(x - 6, y - 5, 12, 10, 2, itemColor(it.type));
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(BLACK, itemColor(it.type));
    canvas.drawString(itemLabel(it.type), x, y);
  }
}

void centerText(const char *line1, const char *line2, const char *line3) {
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextColor(WHITE, COL_BG);
  if (line1) canvas.drawString(line1, SCREEN_W / 2, SCREEN_H / 2 - 36);
  if (line2) canvas.drawString(line2, SCREEN_W / 2, SCREEN_H / 2 - 8);
  if (line3) canvas.drawString(line3, SCREEN_W / 2, SCREEN_H / 2 + 24);
}

void drawTitle() {
  drawBackground();
  centerText("PIXEL BREAK", "BREAK THE WALL", "PRESS A");
}

void drawPause() {
  drawBackground();
  drawGrid();
  drawItems();
  drawPaddle();
  drawBalls();
  centerText("PAUSED", "PUSH STICK", "TO RESUME");
}

void drawOver() {
  drawBackground();
  char buf[24];
  snprintf(buf, sizeof(buf), "SCORE %04d", score);
  centerText("GAME OVER", buf, "PRESS A RETRY");
}

void drawWin() {
  drawBackground();
  char buf[24];
  snprintf(buf, sizeof(buf), "SCORE %04d", score);
  centerText("CONGRATS", "10 LEVELS!", buf);
}

void drawPlaying() {
  drawBackground();
  drawGrid();
  drawItems();
  drawPaddle();
  drawBalls();
  drawHUD();
  if (ballAttached) {
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::FreeMonoBold9pt7b);
    canvas.setTextColor(COL_PADDLE_HI, COL_BG);
    canvas.drawString("PRESS A", SCREEN_W / 2, SCREEN_H / 2 + 44);
  }
}

// =====================================================================
// Setup / Loop
// =====================================================================
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(BLACK);

  canvas.createSprite(SCREEN_W, SCREEN_H);
  canvas.fillScreen(BLACK);
  gridSprite.createSprite(SCREEN_W, SCREEN_H);
  gridSprite.fillScreen(COL_BG);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }

  randomSeed(esp_random());
  resetGame();
  setLed(state);
}

void loop() {
  M5.update();
  uint32_t now = millis();
  // 球越多越自动降帧，避免单位时间内物理+绘制积压导致卡顿
  int nb = countBalls();
  uint32_t gap = (nb >= 24) ? 30u : (nb >= 12) ? 22u : 16u;
  if (now - frameMs < gap) return;
  frameMs = now;

  bool joyBtn = joycReady ? joyc.getButtonStatus() : false;
  if (joyBtn && !prevJoyBtn) {
    if (state == STATE_PLAY)        state = STATE_PAUSE;
    else if (state == STATE_PAUSE)  state = STATE_PLAY;
    setLed(state);
  }
  prevJoyBtn = joyBtn;

  if (M5.BtnA.wasPressed()) {
    if (state == STATE_TITLE || state == STATE_OVER || state == STATE_WIN) {
      resetGame();
      state = STATE_PLAY;
      setLed(state);
    } else if (state == STATE_PAUSE) {
      state = STATE_PLAY;
      setLed(state);
    } else if (state == STATE_PLAY && ballAttached) {
      launchBall();
    }
  }

  switch (state) {
    case STATE_TITLE: drawTitle(); break;
    case STATE_PLAY:
      updatePlaying();
      drawPlaying();
      if (state == STATE_OVER) { drawOver(); setLed(state); }
      else if (state == STATE_WIN) { drawWin(); setLed(state); }
      break;
    case STATE_PAUSE: drawPause(); break;
    case STATE_OVER:  drawOver();  break;
    case STATE_WIN:   drawWin();   break;
  }

  canvas.pushSprite(0, 0);
}
