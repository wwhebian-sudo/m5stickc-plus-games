/* =====================================================================
   TANK RAID  —  M5StickC Plus + Hat Mini JoyC
   13x19 格俯视坦克战 / 砖墙可破 / 基地守卫 / 5 种道具 / 逐关递进
   ===================================================================== */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>
#include <Preferences.h>
#include <math.h>

// ---------------- 版面 ----------------
#define SW        135
#define SH        240
#define COLS      13
#define ROWS      19
#define TILE      10
#define FX        2
#define FY        36
#define BW        (COLS * TILE)   // 130
#define BH        (ROWS * TILE)   // 190
#define TANK_SZ   10

// 摇杆方向修正：坦克左右/上下反了就把对应值改成 -1
#define JOY_X_SIGN  1
#define JOY_Y_SIGN  -1

#define RGB565(r,g,b) ((uint16_t)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

static const uint16_t C_BG     = RGB565(  5,   7,  11);
static const uint16_t C_PANEL  = RGB565( 10,  14,  22);
static const uint16_t C_FRAME  = RGB565( 38,  52,  76);
static const uint16_t C_TEXT   = RGB565(214, 230, 250);
static const uint16_t C_DIM    = RGB565( 88, 104, 126);
static const uint16_t C_ACC    = RGB565(102, 214, 255);
static const uint16_t C_WARN   = RGB565(255,  92,  72);
static const uint16_t C_GOLD   = RGB565(255, 198,  74);
static const uint16_t C_GREEN  = RGB565(118, 224, 118);

// 地形色
static const uint16_t C_GROUND = RGB565( 14,  18,  16);
static const uint16_t C_BRICK  = RGB565(122,  56,  30);
static const uint16_t C_BRICK_HI = RGB565(196, 108,  58);
static const uint16_t C_BRICK_LO = RGB565( 62,  26,  14);
static const uint16_t C_STEEL  = RGB565( 92, 104, 120);
static const uint16_t C_STEEL_HI = RGB565(178, 196, 214);
static const uint16_t C_STEEL_LO = RGB565( 46,  54,  66);
static const uint16_t C_WATER  = RGB565( 22,  62, 118);
static const uint16_t C_WATER_HI = RGB565( 62, 132, 208);
static const uint16_t C_GRASS  = RGB565( 34,  82,  40);
static const uint16_t C_GRASS_HI = RGB565( 78, 152,  76);

// 坦克色（基色 / 亮 / 暗）
struct TColor { uint16_t base, hi, lo; };
static const TColor TC[5] = {
  { RGB565( 96, 196,  96), RGB565(178, 255, 170), RGB565( 34,  92,  40) }, // 玩家
  { RGB565(158, 162, 170), RGB565(226, 232, 240), RGB565( 74,  78,  88) }, // 普通
  { RGB565( 76, 196, 208), RGB565(166, 246, 255), RGB565( 26,  84,  96) }, // 快速
  { RGB565(196, 210,  74), RGB565(240, 252, 150), RGB565( 86,  96,  22) }, // 装甲
  { RGB565(216, 138,  58), RGB565(255, 202, 136), RGB565(104,  58,  18) }, // 重炮
};

// ---------------- 地形 ----------------
enum { T_EMPTY = 0, T_BRICK, T_STEEL, T_WATER, T_GRASS, T_BASE, T_RUBBLE };
uint8_t grid[ROWS][COLS];

// ---------------- 状态 ----------------
enum GState { ST_TITLE, ST_STAGE_IN, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
GState gstate = ST_TITLE;

uint32_t score = 0, bestScore = 0;
int level = 1;
int lives = 3;
int enemyLeft = 0;      // 本关剩余待出场
int enemyAlive = 0;
uint32_t stageT = 0;
uint32_t overAt = 0;
int shake = 0;
bool baseAlive = true;
uint32_t baseShieldT = 0;   // 铲子效果

// 玩家
struct {
  float x, y;
  uint8_t dir;       // 0上 1右 2下 3左
  int power;         // 1..3
  bool alive;
  uint32_t fireCd;
  uint32_t shieldT;
  uint32_t respawnT;
  bool updated;
} ply;

// 敌人
#define EN_MAX 6
struct Tank {
  float x, y;
  uint8_t dir;
  uint8_t type;      // 1..4
  int hp;
  bool alive;
  uint32_t fireCd;
  uint32_t turnT;
  int stuck;
  uint32_t flashT;
};
Tank en[EN_MAX];

// 子弹
#define BL_MAX 12
struct Bullet {
  float x, y;
  uint8_t dir;
  uint8_t owner;     // 0 玩家 1 敌人
  bool alive;
  float spd;
  bool power;        // 满级子弹
};
Bullet bl[BL_MAX];

// 道具
#define IT_MAX 3
struct Item {
  int col, row;
  uint8_t kind;      // 0 手雷 1 头盔 2 星星 3 铲子 4 加命
  bool alive;
};
Item items[IT_MAX];

// 粒子
struct Particle { float x, y, vx, vy; uint16_t col; uint16_t life, maxLife; };
#define PT_MAX 110
Particle pt[PT_MAX];
int ptCount = 0;

// 飘字
char msg[24] = "";
uint32_t msgT = 0;
uint16_t msgCol = C_ACC;

M5Canvas canvas(&M5.Display);
M5Canvas field(&M5.Display);   // 地形缓存
bool baseOk = false;
M5HatMiniJoyC joyc;
bool joycReady = false;
Preferences prefs;

// ---------------- 工具 ----------------
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

uint16_t shade(uint16_t c, float f) {
  int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
  r = imin(31, (int)(r * f + 0.5f));
  g = imin(63, (int)(g * f + 0.5f));
  b = imin(31, (int)(b * f + 0.5f));
  return (uint16_t)((r << 11) | (g << 5) | b);
}

void sfx(int f, int ms) { M5.Speaker.tone(f, ms); }
void sfxFire()  { sfx(560, 16); }
void sfxHit()   { sfx(300, 18); }
void sfxBoom()  {
  for (int i = 0; i < 3; i++) { M5.Speaker.tone(160 - i * 30, 40); delay(28); }
}
void sfxItem()  { M5.Speaker.tone(880, 40); delay(45); M5.Speaker.tone(1320, 60); }
void sfxStart() { M5.Speaker.tone(660, 60); delay(70); M5.Speaker.tone(990, 90); }
void sfxOver()  {
  for (int i = 0; i < 4; i++) { M5.Speaker.tone(420 - i * 80, 120); delay(110); }
}

// ---------------- 地图生成（对称） ----------------
void setTile(int r, int c, uint8_t v) {
  if (r < 0 || r >= ROWS || c < 0 || c >= COLS) return;
  grid[r][c] = v;
}

bool inBaseZone(int r, int c) {
  return (r >= 15 && c >= 3 && c <= 8);
}

void genMap(int lvl) {
  memset(grid, T_EMPTY, sizeof(grid));
  randomSeed(20261 + lvl * 7919 + (uint32_t)level * 131);

  // 基地固定结构：row16 砖墙横梁，row17-18 左右护墙，中间 2x2 基地
  for (int c = 4; c <= 7; c++) setTile(16, c, T_BRICK);
  setTile(17, 4, T_BRICK); setTile(18, 4, T_BRICK);
  setTile(17, 7, T_BRICK); setTile(18, 7, T_BRICK);
  for (int r = 17; r <= 18; r++)
    for (int c = 5; c <= 6; c++) setTile(r, c, T_BASE);

  // 左半随机 2x2 砖群，右半镜像
  for (int r = 1; r <= 14; r += 1) {
    if (r % 2 == 0) continue;
    for (int c = 0; c <= 4; c += 1) {
      if (c % 2 != 0) continue;
      if (inBaseZone(r, c) || inBaseZone(r + 1, c)) continue;
      if (r <= 1 && (c == 0 || c == 6)) continue;   // 敌人出生点留空
      int chance = 40 + (lvl > 5 ? 6 : 0);
      if (random(100) < chance) {
        uint8_t t = T_BRICK;
        if (random(100) < 8) t = T_STEEL;
        for (int dr = 0; dr < 2; dr++)
          for (int dc = 0; dc < 2; dc++) {
            setTile(r + dr, c + dc, t);
            setTile(r + dr, COLS - 1 - (c + dc), t);
          }
      }
    }
  }

  // 钢墙关卡特征：高关卡多点
  int steelGroups = 1 + (lvl > 3 ? 1 : 0);
  for (int i = 0; i < steelGroups; i++) {
    int r = 3 + random(0, 9);
    int c = random(0, 5);
    for (int dr = 0; dr < 2; dr++)
      for (int dc = 0; dc < 2; dc++) {
        if (inBaseZone(r + dr, c + dc)) continue;
        setTile(r + dr, c + dc, T_STEEL);
        setTile(r + dr, COLS - 1 - (c + dc), T_STEEL);
      }
  }

  // 水塘
  int wCount = 1 + (lvl > 2 ? 1 : 0);
  for (int i = 0; i < wCount; i++) {
    int r = 8 + random(0, 4);
    int c = random(0, 3);
    for (int dr = 0; dr < 2; dr++)
      for (int dc = 0; dc < 3; dc++) {
        if (inBaseZone(r + dr, c + dc)) continue;
        setTile(r + dr, c + dc, T_WATER);
        setTile(r + dr, COLS - 1 - (c + dc), T_WATER);
      }
  }

  // 草丛
  for (int i = 0; i < 2; i++) {
    int r = 11 + random(0, 3);
    int c = 1 + random(0, 4);
    for (int dr = 0; dr < 2; dr++)
      for (int dc = 0; dc < 2; dc++) {
        if (inBaseZone(r + dr, c + dc)) continue;
        if (grid[r + dr][c + dc] == T_BASE) continue;
        setTile(r + dr, c + dc, T_GRASS);
        setTile(r + dr, COLS - 1 - (c + dc), T_GRASS);
      }
  }

  // 出生点清空
  for (int c : {0, 6, 12}) { setTile(0, c, T_EMPTY); setTile(1, c, T_EMPTY); }
  // 玩家出生点
  setTile(17, 3, T_EMPTY); setTile(16, 3, T_EMPTY); setTile(15, 3, T_EMPTY);
}

// ---------------- 底图绘制 ----------------
void drawBrickTile(M5Canvas &g, int x, int y) {
  g.fillRect(x, y, TILE, TILE, C_BRICK);
  // 两行砖
  for (int row = 0; row < 2; row++) {
    int yy = y + row * 5;
    g.fillRect(x, yy, TILE, 1, C_BRICK_HI);
    g.fillRect(x, yy + 4, TILE, 1, C_BRICK_LO);
    int off = (row == 0) ? 0 : 5;
    g.fillRect(x + 4 - (row ? 1 : 0), yy + 1, 1, 3, C_BRICK_LO);
  }
  g.drawFastVLine(x, y, TILE, C_BRICK_LO);
  g.drawFastHLine(x, y, TILE, C_BRICK_HI);
}

void drawSteelTile(M5Canvas &g, int x, int y) {
  g.fillRect(x, y, TILE, TILE, C_STEEL);
  g.drawFastHLine(x, y, TILE, C_STEEL_HI);
  g.drawFastVLine(x, y, TILE, C_STEEL_HI);
  g.drawFastHLine(x, y + TILE - 1, TILE, C_STEEL_LO);
  g.drawFastVLine(x + TILE - 1, y, TILE, C_STEEL_LO);
  // 斜高光
  for (int i = 2; i < 7; i++) g.drawPixel(x + i, y + i - 1, C_STEEL_HI);
  for (int i = 3; i < 9; i++) g.drawPixel(x + i, y + 10 - i, C_STEEL_LO);
}

void drawWaterTile(M5Canvas &g, int x, int y, int phase) {
  g.fillRect(x, y, TILE, TILE, C_WATER);
  int oy = phase ? 2 : 0;
  for (int k = 0; k < 3; k++) {
    int yy = y + 2 + k * 3 + oy;
    if (yy > y + TILE - 2) yy = y + TILE - 2;
    g.drawFastHLine(x + 1 + (k % 2) * 2, yy, 6, C_WATER_HI);
  }
}

void drawGrassTile(M5Canvas &g, int x, int y, uint32_t seed) {
  for (int i = 0; i < 9; i++) {
    uint32_t h = (seed * 1103515245u + i * 12345u) >> 16;
    int px = x + (h % 10);
    int py = y + ((h >> 5) % 10);
    g.drawPixel(px, py, ((h >> 9) & 1) ? C_GRASS_HI : C_GRASS);
  }
}

void drawBase(M5Canvas &g, int x, int y, bool alive) {
  // 2x2 格 = 20x20
  if (!alive) {
    g.fillRect(x, y, 20, 20, RGB565(40, 24, 20));
    g.drawRect(x, y, 20, 20, RGB565(90, 40, 30));
    for (int i = 0; i < 5; i++) {
      g.drawLine(x + 2 + i * 4, y + 16, x + 5 + i * 4, y + 4, RGB565(120, 48, 32));
    }
    return;
  }
  g.fillRect(x, y, 20, 20, RGB565(28, 30, 38));
  g.drawRect(x, y, 20, 20, RGB565(150, 130, 70));
  // 鹰身
  g.fillRect(x + 8, y + 9, 4, 8, RGB565(226, 220, 190));
  g.fillRect(x + 6, y + 11, 8, 4, RGB565(226, 220, 190));
  g.fillRect(x + 7, y + 13, 6, 3, RGB565(180, 170, 140));
  // 翅膀
  g.drawLine(x + 5, y + 11, x + 2, y + 6, RGB565(200, 190, 160));
  g.drawLine(x + 14, y + 11, x + 17, y + 6, RGB565(200, 190, 160));
  // 头
  g.fillRect(x + 9, y + 5, 3, 4, RGB565(255, 244, 210));
  g.drawPixel(x + 11, y + 6, C_GOLD);
  // 底座
  g.fillRect(x + 3, y + 17, 14, 2, RGB565(120, 96, 40));
}

void rebuildBase() {
  if (!baseOk) return;
  uint32_t sd = 1;
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      int x = c * TILE, y = r * TILE;
      uint8_t t = grid[r][c];
      field.fillRect(x, y, TILE, TILE, C_GROUND);
      if (t == T_BRICK) drawBrickTile(field, x, y);
      else if (t == T_STEEL) drawSteelTile(field, x, y);
      else if (t == T_WATER) drawWaterTile(field, x, y, 0);
      else if (t == T_GRASS) drawGrassTile(field, x, y, sd + r * 31 + c * 7);
      else if (t == T_RUBBLE) {
        field.fillRect(x, y, TILE, TILE, RGB565(30, 24, 20));
        field.drawPixel(x + 3, y + 4, RGB565(70, 50, 40));
        field.drawPixel(x + 6, y + 7, RGB565(70, 50, 40));
      }
    }
  }
  // 基地（跨 2x2）
  drawBase(field, 5 * TILE, 17 * TILE, baseAlive);
}

// ---------------- 碰撞 ----------------
bool solidTile(uint8_t t) {
  return t == T_BRICK || t == T_STEEL || t == T_WATER || t == T_BASE;
}

bool rectHitsMap(float x, float y, int w, int h) {
  int c0 = (int)floorf(x / TILE);
  int c1 = (int)floorf((x + w - 1) / TILE);
  int r0 = (int)floorf(y / TILE);
  int r1 = (int)floorf((y + h - 1) / TILE);
  if (x < 0 || y < 0 || x + w > BW || y + h > BH) return true;
  for (int r = r0; r <= r1; r++)
    for (int c = c0; c <= c1; c++) {
      if (r < 0 || r >= ROWS || c < 0 || c >= COLS) return true;
      if (solidTile(grid[r][c])) return true;
    }
  return false;
}

bool tanksOverlap(float ax, float ay, float bx, float by) {
  return fabs(ax - bx) < TANK_SZ - 1 && fabs(ay - by) < TANK_SZ - 1;
}

bool tankBlockedAt(float x, float y, int selfIdx) {
  if (rectHitsMap(x, y, TANK_SZ, TANK_SZ)) return true;
  if (ply.alive && selfIdx != -2 && tanksOverlap(x, y, ply.x, ply.y)) return true;
  for (int i = 0; i < EN_MAX; i++) {
    if (i == selfIdx) continue;
    if (en[i].alive && tanksOverlap(x, y, en[i].x, en[i].y)) return true;
  }
  return false;
}

// ---------------- 粒子 ----------------
void addParticle(float x, float y, uint16_t col, float vx, float vy, int life) {
  if (ptCount >= PT_MAX) return;
  Particle &p = pt[ptCount++];
  p.x = x; p.y = y; p.vx = vx; p.vy = vy;
  p.col = col; p.maxLife = life; p.life = life;
}

void explosion(float cx, float cy, int n, int power) {
  for (int i = 0; i < n; i++) {
    float a = random(0, 628) / 100.0f;
    float s = (random(40, 160) / 100.0f) * (power ? 1.5f : 1.0f);
    uint16_t col;
    int k = random(0, 10);
    if (k < 3) col = RGB565(255, 255, 255);
    else if (k < 6) col = RGB565(255, 226, 120);
    else if (k < 9) col = RGB565(255, 140, 50);
    else col = RGB565(180, 50, 30);
    addParticle(cx, cy, col, cosf(a) * s, sinf(a) * s, random(14, 30));
  }
  shake = imax(shake, power ? 6 : 3);
}

// ---------------- 道具 ----------------
void spawnItem() {
  for (int i = 0; i < IT_MAX; i++) {
    if (items[i].alive) continue;
    for (int tries = 0; tries < 40; tries++) {
      int c = random(0, COLS), r = random(1, 15);
      if (grid[r][c] == T_EMPTY || grid[r][c] == T_GRASS) {
        items[i].col = c; items[i].row = r;
        items[i].kind = random(0, 5);
        items[i].alive = true;
        return;
      }
    }
    return;
  }
}

void applyItem(uint8_t kind) {
  switch (kind) {
    case 0: {  // 手雷：清屏
      for (int i = 0; i < EN_MAX; i++) {
        if (en[i].alive) {
          explosion(en[i].x + 5, en[i].y + 5, 16, 1);
          en[i].alive = false;
          enemyAlive--;
          score += 100;
        }
      }
      snprintf(msg, sizeof(msg), "BOMB!");
      msgCol = C_WARN;
      msgT = millis();
      sfxBoom();
      break;
    }
    case 1:  // 头盔
      ply.shieldT = millis() + 10000;
      snprintf(msg, sizeof(msg), "SHIELD");
      msgCol = C_ACC;
      msgT = millis();
      sfxItem();
      break;
    case 2:  // 星星
      if (ply.power < 3) ply.power++;
      snprintf(msg, sizeof(msg), "POWER %d", ply.power);
      msgCol = C_GOLD;
      msgT = millis();
      sfxItem();
      break;
    case 3:  // 铲子
      baseShieldT = millis() + 15000;
      snprintf(msg, sizeof(msg), "BASE UP");
      msgCol = C_GREEN;
      msgT = millis();
      sfxItem();
      break;
    case 4:  // 加命
      lives++;
      snprintf(msg, sizeof(msg), "1UP");
      msgCol = C_GREEN;
      msgT = millis();
      sfxItem();
      break;
  }
}

// ---------------- 敌人 ----------------
void spawnEnemy() {
  if (enemyLeft <= 0) return;
  for (int i = 0; i < EN_MAX; i++) {
    if (en[i].alive) continue;
    int slots[3] = {0, 6, 12};
    int c = slots[random(0, 3)];
    if (rectHitsMap(c * TILE, 0, TANK_SZ, TANK_SZ)) c = slots[1];
    en[i].x = c * TILE;
    en[i].y = 0;
    en[i].dir = 2;
    int roll = random(0, 100);
    if (roll < 50) en[i].type = 1;
    else if (roll < 72) en[i].type = 2;
    else if (roll < 90) en[i].type = 3;
    else en[i].type = 4;
    en[i].hp = (en[i].type == 3) ? 3 : (en[i].type == 4 ? 2 : 1);
    en[i].alive = true;
    en[i].fireCd = millis() + random(600, 1800);
    en[i].turnT = millis() + random(300, 1200);
    en[i].stuck = 0;
    en[i].flashT = 0;
    enemyLeft--;
    enemyAlive++;
    return;
  }
}

// ---------------- 玩家 ----------------
void resetPlayer() {
  ply.x = 3 * TILE;
  ply.y = 17 * TILE;
  ply.dir = 0;
  ply.alive = true;
  ply.fireCd = 0;
  ply.shieldT = millis() + 3000;
  ply.power = 1;
}

void playerDie() {
  if (!ply.alive) return;
  ply.alive = false;
  explosion(ply.x + 5, ply.y + 5, 22, 1);
  sfxBoom();
  lives--;
  if (lives <= 0) {
    gstate = ST_OVER;
    overAt = millis();
    if (score > bestScore) { bestScore = score; prefs.putUInt("best", bestScore); }
    sfxOver();
  } else {
    ply.respawnT = millis() + 1200;
  }
}

// ---------------- 射击 ----------------
void fireBullet(float x, float y, uint8_t dir, uint8_t owner, float spd, bool power) {
  for (int i = 0; i < BL_MAX; i++) {
    if (bl[i].alive) continue;
    bl[i].x = x; bl[i].y = y;
    bl[i].dir = dir;
    bl[i].owner = owner;
    bl[i].alive = true;
    bl[i].spd = spd;
    bl[i].power = power;
    return;
  }
}

int countPlayerBullets() {
  int n = 0;
  for (int i = 0; i < BL_MAX; i++) if (bl[i].alive && bl[i].owner == 0) n++;
  return n;
}

void playerFire() {
  if (!ply.alive) return;
  uint32_t now = millis();
  if (now < ply.fireCd) return;
  int maxB = (ply.power >= 3) ? 3 : (ply.power == 2 ? 2 : 1);
  if (countPlayerBullets() >= maxB) return;
  // 子弹锁在所在格中心，保证只沿自己这一列/行走
  int tc = (int)floorf((ply.x + 5) / TILE);
  int tr = (int)floorf((ply.y + 5) / TILE);
  float ox = tc * TILE + 5, oy = tr * TILE + 5;
  if (ply.dir == 0) oy -= 6;
  else if (ply.dir == 1) ox += 6;
  else if (ply.dir == 2) oy += 6;
  else ox -= 6;
  fireBullet(ox - 1, oy - 1, ply.dir, 0, 2.6f, ply.power >= 3);
  ply.fireCd = now + (ply.power >= 3 ? 260 : 380);
  sfxFire();
}

// ---------------- 移动（带转向吸附） ----------------
bool tryMoveTank(float &x, float &y, uint8_t dir, float spd, int idx) {
  float nx = x, ny = y;
  if (dir == 0) ny -= spd;
  else if (dir == 1) nx += spd;
  else if (dir == 2) ny += spd;
  else nx -= spd;
  if (tankBlockedAt(nx, ny, idx)) return false;
  x = nx; y = ny;
  return true;
}

void snapAxis(float &x, float &y, uint8_t dir) {
  // 依次尝试：最近的格线 → 左侧 → 右侧，任一可用即吸附
  if (dir == 0 || dir == 2) {
    float base = roundf(x / TILE) * TILE;
    float cand[3] = {base, base - TILE, base + TILE};
    for (int i = 0; i < 3; i++) {
      if (!tankBlockedAt(cand[i], y, -2)) { x = cand[i]; return; }
    }
  } else {
    float base = roundf(y / TILE) * TILE;
    float cand[3] = {base, base - TILE, base + TILE};
    for (int i = 0; i < 3; i++) {
      if (!tankBlockedAt(x, cand[i], -2)) { y = cand[i]; return; }
    }
  }
}

// ---------------- 更新 ----------------
void updatePlayer(uint32_t now) {
  if (!ply.alive) {
    if (now >= ply.respawnT && lives > 0) {
      resetPlayer();
    }
    return;
  }

  int8_t rx = 0, ry = 0;
  if (joycReady) {
    rx = (int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit);
    ry = (int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit);
  }
  int jx = (int)(rx) * JOY_X_SIGN;
  int jy = (int)(ry) * JOY_Y_SIGN;
  if (abs(jx) < 38) jx = 0;
  if (abs(jy) < 38) jy = 0;

  uint8_t want = ply.dir;
  bool hasInput = false;
  if (jx != 0 || jy != 0) {
    hasInput = true;
    if (abs(jx) >= abs(jy)) want = (jx > 0) ? 1 : 3;
    else want = (jy > 0) ? 2 : 0;
  }

  if (hasInput) {
    if (want != ply.dir) {
      ply.dir = want;
      snapAxis(ply.x, ply.y, ply.dir);
    }
    float spd = 0.72f;
    tryMoveTank(ply.x, ply.y, ply.dir, spd, -2);
  }

  if (M5.BtnA.isPressed() || M5.BtnB.isPressed()) playerFire();
}

void updateEnemies(uint32_t now) {
  for (int i = 0; i < EN_MAX; i++) {
    if (!en[i].alive) continue;
    float spd = (en[i].type == 2) ? 0.78f : (en[i].type == 4 ? 0.55f : 0.46f);

    // 定时换向
    if (now > en[i].turnT) {
      en[i].turnT = now + random(700, 1900);
      int roll = random(0, 100);
      uint8_t nd;
      if (roll < 45) {
        // 朝基地/玩家方向
        float tx = ply.alive ? ply.x : 5 * TILE;
        float ty = (float)(18 * TILE);
        if (fabs(tx - en[i].x) > fabs(ty - en[i].y))
          nd = (tx > en[i].x) ? 1 : 3;
        else
          nd = (ty > en[i].y) ? 2 : 0;
      } else {
        nd = random(0, 4);
      }
      en[i].dir = nd;
      snapAxis(en[i].x, en[i].y, en[i].dir);
    }

    bool moved = tryMoveTank(en[i].x, en[i].y, en[i].dir, spd, i);
    if (!moved) {
      en[i].stuck++;
      if (en[i].stuck > 6) {
        en[i].dir = random(0, 4);
        en[i].stuck = 0;
        en[i].turnT = now + random(500, 1200);
      }
    } else {
      en[i].stuck = 0;
    }

    // 开火
    if (now > en[i].fireCd) {
      int cnt = 0;
      for (int k = 0; k < BL_MAX; k++) if (bl[k].alive && bl[k].owner == 1) cnt++;
      if (cnt < 4) {
        bool aligned = false;
        if (ply.alive) {
          if (fabs(ply.x - en[i].x) < 8) aligned = true;
          if (fabs(ply.y - en[i].y) < 8) aligned = true;
        }
        if (random(0, 100) < (aligned ? 70 : 26)) {
          int tc = (int)floorf((en[i].x + 5) / TILE);
          int tr = (int)floorf((en[i].y + 5) / TILE);
          float ox = tc * TILE + 5, oy = tr * TILE + 5;
          if (en[i].dir == 0) oy -= 6;
          else if (en[i].dir == 1) ox += 6;
          else if (en[i].dir == 2) oy += 6;
          else ox -= 6;
          fireBullet(ox - 1, oy - 1, en[i].dir, 1,
                     (en[i].type == 4) ? 2.9f : 2.0f, false);
        }
      }
      en[i].fireCd = now + random(700, 1800);
    }
  }
}

void damageEnemy(int i, uint16_t bx, uint16_t by) {
  en[i].hp--;
  en[i].flashT = millis() + 90;
  if (en[i].hp <= 0) {
    en[i].alive = false;
    enemyAlive--;
    explosion(en[i].x + 5, en[i].y + 5, 18, 1);
    sfxBoom();
    score += (en[i].type == 3 ? 400 : (en[i].type == 4 ? 300 : 200));
    // 每 5 杀掉道具
    static int killCnt = 0;
    if (++killCnt % 5 == 0) spawnItem();
  } else {
    sfxHit();
  }
}

void bulletsUpdate(uint32_t now) {
  for (int i = 0; i < BL_MAX; i++) {
    if (!bl[i].alive) continue;
    float step = bl[i].spd;
    bl[i].x += (bl[i].dir == 1 ? step : (bl[i].dir == 3 ? -step : 0));
    bl[i].y += (bl[i].dir == 2 ? step : (bl[i].dir == 0 ? -step : 0));

    if (bl[i].x < 0 || bl[i].y < 0 || bl[i].x > BW - 2 || bl[i].y > BH - 2) {
      bl[i].alive = false;
      continue;
    }

    // 与地图：只看子弹中心所在格，避免擦到相邻列/行
    int c0 = (int)floorf((bl[i].x + 1) / TILE);
    int r0 = (int)floorf((bl[i].y + 1) / TILE);
    bool hitMap = false;
    {
      int r = r0, c = c0;
      if (r >= 0 && r < ROWS && c >= 0 && c < COLS) {
        uint8_t t = grid[r][c];
        if (t == T_BRICK) {
          grid[r][c] = T_EMPTY;
          rebuildBase();
          explosion(c * TILE + 5, r * TILE + 5, 5, 0);
          hitMap = true;
        } else if (t == T_STEEL) {
          if (bl[i].power && bl[i].owner == 0) {
            grid[r][c] = T_EMPTY;
            rebuildBase();
          }
          explosion(c * TILE + 5, r * TILE + 5, 4, 0);
          hitMap = true;
        } else if (t == T_BASE) {
          hitMap = true;
          if (baseAlive && now > baseShieldT) {
            baseAlive = false;
            grid[17][5] = T_RUBBLE; grid[17][6] = T_RUBBLE;
            grid[18][5] = T_RUBBLE; grid[18][6] = T_RUBBLE;
            rebuildBase();
            explosion(6 * TILE, 18 * TILE, 30, 1);
            sfxBoom();
            gstate = ST_OVER;
            overAt = millis();
            if (score > bestScore) { bestScore = score; prefs.putUInt("best", bestScore); }
          }
        }
      }
    }
    if (hitMap) { bl[i].alive = false; continue; }

    // 与坦克
    if (bl[i].owner == 0) {
      for (int k = 0; k < EN_MAX; k++) {
        if (!en[k].alive) continue;
        if (bl[i].x >= en[k].x - 1 && bl[i].x <= en[k].x + 10 &&
            bl[i].y >= en[k].y - 1 && bl[i].y <= en[k].y + 10) {
          damageEnemy(k, bl[i].x, bl[i].y);
          bl[i].alive = false;
          break;
        }
      }
    } else {
      if (ply.alive &&
          bl[i].x >= ply.x - 1 && bl[i].x <= ply.x + 10 &&
          bl[i].y >= ply.y - 1 && bl[i].y <= ply.y + 10) {
        if (now < ply.shieldT) {
          explosion(bl[i].x, bl[i].y, 6, 0);
        } else {
          playerDie();
        }
        bl[i].alive = false;
      }
    }

    // 子弹对撞
    for (int j = i + 1; j < BL_MAX; j++) {
      if (!bl[j].alive || !bl[i].alive) continue;
      if (bl[j].owner == bl[i].owner) continue;
      if (fabs(bl[i].x - bl[j].x) < 3 && fabs(bl[i].y - bl[j].y) < 3) {
        explosion(bl[i].x, bl[i].y, 4, 0);
        bl[i].alive = false;
        bl[j].alive = false;
      }
    }
  }
}

void itemsUpdate() {
  for (int i = 0; i < IT_MAX; i++) {
    if (!items[i].alive) continue;
    if (!ply.alive) continue;
    float ix = items[i].col * TILE, iy = items[i].row * TILE;
    if (fabs(ix - ply.x) < 10 && fabs(iy - ply.y) < 10) {
      applyItem(items[i].kind);
      items[i].alive = false;
    }
  }
}

void updateParticles(float dt) {
  for (int i = 0; i < ptCount; i++) {
    Particle &p = pt[i];
    if (!p.life) continue;
    p.x += p.vx * dt * 60.0f;
    p.y += p.vy * dt * 60.0f;
    p.vy += 0.25f * dt * 60.0f;
    p.life--;
  }
  int w = 0;
  for (int i = 0; i < ptCount; i++) if (pt[i].life) pt[w++] = pt[i];
  ptCount = w;
}

// ---------------- 绘制 ----------------
void drawTankPx(M5Canvas &g, float tx, float ty, uint8_t dir, int type, bool flash, bool shield) {
  int x = (int)tx, y = (int)ty;
  TColor tc = TC[type];
  uint16_t baseC = tc.base, hiC = tc.hi, loC = tc.lo;
  if (flash) { baseC = RGB565(255, 255, 255); hiC = RGB565(255, 255, 255); loC = RGB565(160, 160, 160); }

  // 履带（沿移动方向）
  if (dir == 0 || dir == 2) {
    g.fillRect(x, y, 2, 10, loC);
    g.fillRect(x + 8, y, 2, 10, loC);
    for (int k = 1; k < 10; k += 3) {
      g.drawFastHLine(x, y + k, 2, hiC);
      g.drawFastHLine(x + 8, y + k, 2, hiC);
    }
  } else {
    g.fillRect(x, y, 10, 2, loC);
    g.fillRect(x, y + 8, 10, 2, loC);
    for (int k = 1; k < 10; k += 3) {
      g.drawFastVLine(x + k, y, 2, hiC);
      g.drawFastVLine(x + k, y + 8, 2, hiC);
    }
  }

  // 车体
  g.fillRect(x + 2, y + 2, 6, 6, baseC);
  g.drawFastHLine(x + 2, y + 2, 6, hiC);
  g.drawFastVLine(x + 2, y + 2, 6, hiC);
  g.drawFastHLine(x + 2, y + 7, 6, loC);
  g.drawFastVLine(x + 7, y + 2, 6, loC);

  // 炮塔
  g.fillRect(x + 4, y + 4, 3, 3, hiC);
  g.drawPixel(x + 5, y + 5, baseC);

  // 炮管
  if (dir == 0) { g.fillRect(x + 4, y, 2, 4, hiC); g.drawPixel(x + 4, y, RGB565(255, 255, 255)); }
  else if (dir == 2) { g.fillRect(x + 4, y + 6, 2, 4, hiC); g.drawPixel(x + 5, y + 9, RGB565(255, 255, 255)); }
  else if (dir == 1) { g.fillRect(x + 6, y + 4, 4, 2, hiC); g.drawPixel(x + 9, y + 4, RGB565(255, 255, 255)); }
  else { g.fillRect(x, y + 4, 4, 2, hiC); g.drawPixel(x, y + 5, RGB565(255, 255, 255)); }

  // 护盾
  if (shield) {
    uint32_t t = millis() / 60;
    for (int a = 0; a < 8; a++) {
      float ang = (a * 45 + t * 12) * 0.01745f;
      int px = x + 5 + (int)(cosf(ang) * 7);
      int py = y + 5 + (int)(sinf(ang) * 7);
      g.drawPixel(px, py, (a & 1) ? C_ACC : RGB565(255, 255, 255));
    }
  }
}

void drawHud() {
  canvas.fillRect(0, 0, SW, FY, C_PANEL);
  canvas.drawFastHLine(0, FY - 1, SW, C_FRAME);

  canvas.setTextFont(0);
  canvas.setTextDatum(TL_DATUM);
  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.drawString("SCORE", 3, 2);
  canvas.drawString("STAGE", 50, 2);
  canvas.drawString("EN", 88, 2);
  canvas.drawString("LIFE", 108, 2);

  canvas.setTextFont(2);
  char b[16];
  canvas.setTextColor(C_TEXT, C_PANEL);
  snprintf(b, sizeof(b), "%u", (unsigned)score);
  canvas.drawString(b, 2, 10);

  canvas.setTextColor(C_ACC, C_PANEL);
  snprintf(b, sizeof(b), "%d", level);
  canvas.drawString(b, 50, 10);

  canvas.setTextColor(C_WARN, C_PANEL);
  snprintf(b, sizeof(b), "%d", enemyLeft + enemyAlive);
  canvas.drawString(b, 88, 10);

  canvas.setTextColor(C_GREEN, C_PANEL);
  snprintf(b, sizeof(b), "%d", lives > 0 ? lives : 0);
  canvas.drawString(b, 108, 10);
}

void drawField(uint32_t now) {
  canvas.fillRect(FX, FY, BW, BH, C_GROUND);
  if (baseOk) field.pushSprite(&canvas, FX, FY);

  // 水面动态波纹
  int phase = (now / 420) & 1;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < COLS; c++) {
      if (grid[r][c] != T_WATER) continue;
      int x = FX + c * TILE, y = FY + r * TILE;
      for (int k = 0; k < 3; k++) {
        int yy = y + 2 + k * 3 + (phase ? 1 : 0);
        if (yy > y + TILE - 2) yy = y + TILE - 2;
        canvas.drawFastHLine(x + 1 + ((k + phase) % 2) * 2, yy, 6, C_WATER_HI);
      }
    }

  // 道具
  for (int i = 0; i < IT_MAX; i++) {
    if (!items[i].alive) continue;
    if ((now / 160) % 2) continue;
    int x = FX + items[i].col * TILE + 1;
    int y = FY + items[i].row * TILE + 1;
    uint16_t col;
    switch (items[i].kind) {
      case 0: col = C_WARN; break;
      case 1: col = C_ACC; break;
      case 2: col = C_GOLD; break;
      case 3: col = C_GREEN; break;
      default: col = RGB565(255, 120, 220); break;
    }
    canvas.fillRect(x, y, 8, 8, shade(col, 0.35f));
    canvas.drawRect(x, y, 8, 8, col);
    canvas.drawRect(x + 2, y + 2, 4, 4, col);
  }

  // 子弹
  for (int i = 0; i < BL_MAX; i++) {
    if (!bl[i].alive) continue;
    uint16_t c = bl[i].owner ? RGB565(255, 150, 80) : RGB565(220, 255, 220);
    canvas.fillRect(FX + (int)bl[i].x, FY + (int)bl[i].y, 2, 2, RGB565(255, 255, 255));
    canvas.drawPixel(FX + (int)bl[i].x - (bl[i].dir == 1 ? 2 : (bl[i].dir == 3 ? -2 : 0)),
                     FY + (int)bl[i].y - (bl[i].dir == 2 ? 2 : (bl[i].dir == 0 ? -2 : 0)), c);
  }

  // 敌人
  for (int i = 0; i < EN_MAX; i++) {
    if (!en[i].alive) continue;
    drawTankPx(canvas, FX + en[i].x, FY + en[i].y, en[i].dir, en[i].type,
               millis() < en[i].flashT, false);
  }

  // 玩家
  if (ply.alive) {
    drawTankPx(canvas, FX + ply.x, FY + ply.y, ply.dir, 0, false, millis() < ply.shieldT);
  }

  // 草（覆盖层）
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < COLS; c++) {
      if (grid[r][c] != T_GRASS) continue;
      drawGrassTile(canvas, FX + c * TILE, FY + r * TILE, 7 + r * 31 + c * 7);
    }

  // 粒子
  for (int i = 0; i < ptCount; i++) {
    Particle &p = pt[i];
    if (!p.life) continue;
    float f = (float)p.life / p.maxLife;
    uint16_t c = shade(p.col, 0.4f + f * 0.7f);
    canvas.fillRect(FX + (int)p.x, FY + (int)p.y, f > 0.6f ? 2 : 1, f > 0.6f ? 2 : 1, c);
  }

  // 外框
  canvas.drawRect(FX - 2, FY - 2, BW + 4, BH + 4, C_FRAME);

  // 飘字
  if (msg[0]) {
    uint32_t age = now - msgT;
    if (age > 1100) msg[0] = 0;
    else if (age < 900 || (age / 60) % 2 == 0) {
      canvas.setTextFont(2);
      canvas.setTextDatum(TC_DATUM);
      canvas.setTextColor(shade(msgCol, 0.3f));
      canvas.drawString(msg, SW / 2 + 1, 118);
      canvas.setTextColor(msgCol);
      canvas.drawString(msg, SW / 2, 117);
      canvas.setTextDatum(TL_DATUM);
    }
  }
}

void drawTitle() {
  canvas.fillScreen(C_BG);

  // 背景缓慢移动的坦克剪影
  uint32_t t = millis() / 30;
  for (int i = 0; i < 3; i++) {
    int y = (t / 3 + i * 80) % 300 - 40;
    drawTankPx(canvas, 18 + i * 40, y, 2, 1, false, false);
  }

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(shade(C_GOLD, 0.3f));
  canvas.drawString("TANK", SW / 2 + 1, 51);
  canvas.setTextColor(C_GOLD);
  canvas.drawString("TANK", SW / 2, 50);
  canvas.setTextColor(shade(C_GOLD, 0.85f));
  canvas.drawString("RAID", SW / 2, 74);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("B A T T L E   C I T Y", SW / 2, 102);

  canvas.setTextColor(C_TEXT);
  canvas.drawString("JOY      MOVE", SW / 2, 130);
  canvas.drawString("A / B    FIRE", SW / 2, 144);
  canvas.drawString("JOY BTN  PAUSE", SW / 2, 158);

  if ((millis() / 460) % 2 == 0) {
    canvas.setTextColor(C_GREEN);
    canvas.drawString("PRESS  A", SW / 2, 190);
  }

  canvas.setTextColor(C_DIM);
  canvas.drawString("BEST", 40, 216);
  canvas.setTextFont(2);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(String(bestScore).c_str(), 72, 210);
  canvas.setTextFont(0);
  canvas.setTextDatum(TL_DATUM);
}

void drawStageIn() {
  canvas.fillScreen(C_BG);
  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  uint32_t el = millis() - stageT;
  if (el < 240) {
    // 卷帘
    int h = (int)(el * 240 / 240);
    canvas.fillRect(0, 0, SW, h, C_PANEL);
    canvas.fillRect(0, SH - h, SW, h, C_PANEL);
  }
  canvas.setTextColor(C_TEXT);
  canvas.drawString("STAGE", SW / 2, 96);
  char b[8];
  snprintf(b, sizeof(b), "%d", level);
  canvas.setTextColor(C_GOLD);
  canvas.drawString(b, SW / 2, 124);
  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("DEFEND THE BASE", SW / 2, 168);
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
  canvas.fillRect(0, 82, SW, 92, C_PANEL);
  canvas.drawFastHLine(0, 82, SW, C_WARN);
  canvas.drawFastHLine(0, 173, SW, C_WARN);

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
  snprintf(b, sizeof(b), "STAGE %d   SCORE %u", level, (unsigned)score);
  canvas.drawString(b, SW / 2, 140);
  if (!baseAlive) {
    canvas.setTextColor(C_WARN);
    canvas.drawString("BASE DESTROYED", SW / 2, 154);
  }

  if (millis() - overAt > 700 && (millis() / 460) % 2 == 0) {
    canvas.setTextColor(C_GOLD);
    canvas.drawString("PRESS  A  TO  RETRY", SW / 2, 182);
  }
  canvas.setTextDatum(TL_DATUM);
}

// ---------------- 关卡流程 ----------------
void startStage(int lvl) {
  level = lvl;
  baseAlive = true;
  baseShieldT = 0;
  genMap(lvl);
  rebuildBase();
  memset(en, 0, sizeof(en));
  memset(bl, 0, sizeof(bl));
  memset(items, 0, sizeof(items));
  ptCount = 0;
  enemyLeft = 10 + lvl * 2;
  if (enemyLeft > 20) enemyLeft = 20;
  enemyAlive = 0;
  resetPlayer();
  ply.x = 3 * TILE;
  ply.y = 17 * TILE;
  ply.power = 1;
  ply.shieldT = millis() + 3000;
  stageT = millis();
  gstate = ST_STAGE_IN;
  sfxStart();
}

// ---------------- setup / loop ----------------
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(C_BG);
  Serial.begin(115200);

  canvas.createSprite(SW, SH);
  canvas.fillScreen(C_BG);

  field.setColorDepth(16);
  baseOk = (field.createSprite(BW, BH) != nullptr);
  Serial.printf("base sprite ok=%d\n", baseOk);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }
  if (joycReady) joyc.setLEDColor(0x4488FF);

  prefs.begin("tank", false);
  bestScore = prefs.getUInt("best", 0);

  randomSeed(esp_random());
  Serial.printf("\nTANK RAID boot, joyc=%d\n", (int)joycReady);
}

void loop() {
  M5.update();
  uint32_t now = millis();
  static uint32_t prev = 0;
  float dt = (now - prev) / 1000.0f;
  if (dt > 0.06f) dt = 0.06f;
  prev = now;

  updateParticles(dt);

  static bool jbPrev = false;
  bool jbNow = joycReady ? joyc.getButtonStatus() : false;
  bool jbEdge = jbNow && !jbPrev;
  jbPrev = jbNow;

  switch (gstate) {
    case ST_TITLE:
      if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed()) {
        score = 0; lives = 3;
        startStage(1);
      }
      break;

    case ST_STAGE_IN:
      if (now - stageT > 1200) gstate = ST_PLAY;
      break;

    case ST_PLAY: {
      updatePlayer(now);
      updateEnemies(now);
      bulletsUpdate(now);
      itemsUpdate();

      // 敌人出场节奏
      static uint32_t spawnT = 0;
      if (enemyAlive < 4 && enemyLeft > 0 && now - spawnT > 1400) {
        spawnEnemy();
        spawnT = now;
      }

      // 过关
      if (enemyLeft == 0 && enemyAlive == 0) {
        gstate = ST_CLEAR;
        stageT = now;
        sfx(880, 80); delay(90); sfx(1320, 140);
      }

      // 暂停（边沿触发，见 loop 顶部的 jbEdge）
      if (jbEdge) gstate = ST_PAUSE;
      break;
    }

    case ST_PAUSE:
      if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || jbEdge) gstate = ST_PLAY;
      break;

    case ST_CLEAR:
      if (now - stageT > 1800) {
        score += 500;
        startStage(level + 1);
      }
      break;

    case ST_OVER:
      if (now - overAt > 800 && (M5.BtnA.wasPressed() || M5.BtnB.wasPressed())) {
        score = 0; lives = 3;
        startStage(1);
      }
      break;
  }

  // ---------------- 渲染 ----------------
  canvas.fillScreen(C_BG);

  if (gstate == ST_TITLE) {
    drawTitle();
  } else if (gstate == ST_STAGE_IN) {
    drawStageIn();
  } else {
    drawHud();
    drawField(now);
    if (gstate == ST_PAUSE) drawPause();
    if (gstate == ST_OVER) drawOver();
    if (gstate == ST_CLEAR) {
      canvas.setTextDatum(TC_DATUM);
      canvas.setTextFont(2);
      canvas.setTextSize(2);
      canvas.setTextColor(C_GOLD);
      canvas.drawString("STAGE", SW / 2, 100);
      canvas.drawString("CLEAR", SW / 2, 124);
      canvas.setTextSize(1);
      canvas.setTextFont(0);
      canvas.setTextDatum(TL_DATUM);
    }
  }

  int dx = 0, dy = 0;
  if (shake > 0) {
    dx = (shake & 1) ? 2 : -2;
    dy = (shake & 2) ? 1 : -1;
    shake--;
  }
  canvas.pushSprite(dx, dy);
  delay(16);
}
