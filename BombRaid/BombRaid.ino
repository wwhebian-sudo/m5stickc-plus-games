/* =====================================================================
   BOMB RAID  —  M5StickC Plus + Hat Mini JoyC
   11 x 13 grid  /  chain explosion  /  4 power-ups  /  10 stages
   ===================================================================== */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>
#include <Preferences.h>
#include <math.h>

// ---------------- layout ----------------
#define SW        135
#define SH        240

#define COLS      11
#define ROWS      13
#define TILE      12
#define FX        1
#define FY        32
#define BW        (COLS * TILE)   // 132
#define BH        (ROWS * TILE)   // 156

#define HUD_H     31
#define BOT_Y     190

// Flame lifecycle. 850ms felt sluggish and smeared the board; a short white-hot
// flash then a shrinking fireball reads sharper and keeps the field readable.
#define FLAME_MS  480
#define FLASH_MS  60

// joystick polarity
#define JOY_X_SIGN  1
#define JOY_Y_SIGN  -1
#define JOY_DEAD    40

#define RGB565(r,g,b) ((uint16_t)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

// ---------------- palette ----------------
static const uint16_t C_BG      = RGB565(  4,   6,  10);
static const uint16_t C_PANEL   = RGB565( 11,  15,  23);
static const uint16_t C_LINE    = RGB565( 30,  44,  62);
static const uint16_t C_TEXT    = RGB565(222, 234, 248);
static const uint16_t C_DIM     = RGB565( 92, 108, 132);
static const uint16_t C_ACC     = RGB565( 96, 214, 255);
static const uint16_t C_GOLD    = RGB565(255, 200,  80);
static const uint16_t C_RED     = RGB565(255,  84,  72);
static const uint16_t C_GREEN   = RGB565(120, 226, 120);

static const uint16_t C_FLOOR   = RGB565( 23,  32,  48);
static const uint16_t C_FLOOR_L = RGB565( 33,  46,  66);
static const uint16_t C_FLOOR_D = RGB565( 15,  21,  33);

static const uint16_t C_STEEL   = RGB565( 94, 108, 130);
static const uint16_t C_STEEL_HI= RGB565(174, 192, 216);
static const uint16_t C_STEEL_LO= RGB565( 44,  52,  66);

static const uint16_t C_BRICK   = RGB565(176,  86,  52);
static const uint16_t C_BRICK_HI= RGB565(228, 136,  92);
static const uint16_t C_BRICK_LO= RGB565( 92,  38,  22);

static const uint16_t C_P_WHITE = RGB565(238, 246, 252);
static const uint16_t C_P_BLUE  = RGB565( 58, 112, 214);
static const uint16_t C_P_DK    = RGB565( 22,  46, 108);
static const uint16_t C_P_RED   = RGB565(255,  96, 110);

static const uint16_t C_BOMB    = RGB565( 52,  58,  72);
static const uint16_t C_BOMB_HI = RGB565(148, 160, 182);
static const uint16_t C_BOMB_DK = RGB565( 10,  12,  18);
static const uint16_t C_BOMB_HOT= RGB565(118,  28,  28);
static const uint16_t C_FUSE    = RGB565(198, 162,  96);
static const uint16_t C_SPARK   = RGB565(255, 232, 130);

static const uint16_t C_FLAME_W = RGB565(255, 255, 234);
static const uint16_t C_FLAME_Y = RGB565(255, 226,  98);
static const uint16_t C_FLAME_O = RGB565(255, 138,  40);
static const uint16_t C_FLAME_R = RGB565(204,  44,  24);

static const uint16_t C_SHADOW  = RGB565(  9,  12,  18);

static const uint16_t C_EN0     = RGB565(198,  98, 188);
static const uint16_t C_EN0_HI  = RGB565(255, 178, 232);
static const uint16_t C_EN1     = RGB565(110, 200, 120);
static const uint16_t C_EN1_HI  = RGB565(184, 250, 172);
static const uint16_t C_EN2     = RGB565(158, 170, 202);
static const uint16_t C_EN2_HI  = RGB565(228, 238, 255);

static const uint16_t C_IT_FIRE = RGB565(255, 140,  40);
static const uint16_t C_IT_BOMB = RGB565(118, 190, 255);
static const uint16_t C_IT_SPD  = RGB565(110, 238, 186);
static const uint16_t C_IT_LIFE = RGB565(255, 110, 150);

// ---------------- tiles ----------------
enum { T_EMPTY = 0, T_STEEL, T_BRICK };

// ---------------- state ----------------
enum GameState { ST_TITLE, ST_STAGE_IN, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
GameState gstate = ST_TITLE;

uint8_t grid[ROWS][COLS];

uint32_t score = 0, best = 0;
int level = 1;
int lives = 3;
uint32_t stateT = 0;
uint32_t clearT = 0;
int shake = 0;
int firePop = 0;          // screen flash on explosion
uint16_t edgeCol = 0;     // pickup edge flash colour (0 = idle)
uint32_t edgeT = 0;
int combo = 0;            // quick multi-kill multiplier
uint32_t comboT = 0;
bool won = false;

struct Player {
  int cx, cy;
  uint8_t dir;
  float t;
  uint8_t power;       // flame length 1..8
  uint8_t maxBombs;    // 1..8
  uint8_t speed;       // 0..2
  uint8_t live;        // bombs currently armed
  bool alive;
  uint32_t invulnT;
  float walkT;
};
Player ply;

float visX = 0, visY = 0;
bool visInit = false;

#define BM_MAX 10
struct Bomb { int cx, cy; uint8_t power; uint32_t t0; bool alive; };
Bomb bombs[BM_MAX];

#define FL_MAX 128
struct Flame { int cx, cy; uint32_t t0; bool alive; };
Flame flames[FL_MAX];

#define EN_MAX 8
struct Enemy { int cx, cy; uint8_t dir; float t; uint8_t type; bool alive; uint32_t thinkT; float animT; };
Enemy enemies[EN_MAX];
int enemyAlive = 0;

#define IT_MAX 8
struct Item { int cx, cy; uint8_t kind; bool alive; uint32_t t0; };
Item items[IT_MAX];

#define PT_MAX 150
struct Particle { float x, y, vx, vy; uint16_t col; int16_t life, maxLife; uint8_t sz; };
Particle parts[PT_MAX];

#define PP_MAX 10
struct Popup { float x, y; uint32_t t0; bool alive; char txt[10]; uint16_t col; };
Popup pops[PP_MAX];

static const int8_t DX[4] = { 0, 1, 0, -1 };
static const int8_t DY[4] = { -1, 0, 1, 0 };

static const float PLAYER_SPD[3] = { 3.30f, 4.10f, 4.95f };
static const float ENEMY_SPD[3]  = { 1.55f, 2.05f, 1.45f };

M5Canvas canvas(&M5.Display);
M5Canvas field(&M5.Display);
bool fieldOk = false;

bool joycReady = false;
M5HatMiniJoyC joyc;
Preferences prefs;

bool blink = true;

// ---------------- forward decls ----------------
void rebuildField();
void drawFloorTile(M5Canvas &g, int x, int y, int c, int r);
void drawSteel(M5Canvas &g, int x, int y);
void drawBrick(M5Canvas &g, int x, int y);
void genStage(int lv);
void startGame();
void playerStep(float dt);
void enemyStep(Enemy &e, float dt);
void chooseEnemyDir(Enemy &e);
void updateBombs(uint32_t now);
void updateFlames(uint32_t now);
void updateItems(uint32_t now);
void updateParticles(float dt);
void detonateBomb(int idx);
void addFlame(int c, int r);
bool flameAt(int c, int r);
void destroyBrick(int c, int r);
void spawnItem(int c, int r);
void spawnBurst(float x, float y, int n);
void spawnDebris(float x, float y);
void spawnPopup(float x, float y, int val);
void spawnPopupText(float x, float y, const char *t, uint16_t col);
void updatePopups(uint32_t now);
void placeBomb();
bool solid(int c, int r);
bool inBounds(int c, int r);
int readJoyDir();
void drawPlayer(M5Canvas &g, float px, float py, int dir, bool moving, bool invuln);
void drawBombIcon(M5Canvas &g, float px, float py, uint32_t age, bool small);
void drawEnemyIcon(M5Canvas &g, float px, float py, int type, float animT, uint8_t dir);
void drawItemIcon(M5Canvas &g, float px, float py, int kind, uint32_t t0, bool inWorld);
void drawHUD();
void drawBottomBar();
void drawTitle();
void drawStageIntro();
void drawClearScreen();
void drawOverScreen();
void drawPauseScreen();
void sfxTone(int f, int ms);
void sfxBoom();

// ---------------- helpers ----------------
bool inBounds(int c, int r) {
  return c >= 0 && c < COLS && r >= 0 && r < ROWS;
}

// Time deltas must be signed: stamps taken with millis() later in the loop are
// "ahead" of the now captured at the top, and unsigned subtraction underflows
// to ~4.29e9, which made every fresh flame expire on the very frame it spawned.
static inline int32_t since(uint32_t now, uint32_t t0) { return (int32_t)(now - t0); }

bool bombAt(int c, int r) {
  for (int i = 0; i < BM_MAX; i++)
    if (bombs[i].alive && bombs[i].cx == c && bombs[i].cy == r) return true;
  return false;
}

bool solid(int c, int r) {
  if (!inBounds(c, r)) return true;
  return grid[r][c] != T_EMPTY;
}

void sfxTone(int f, int ms) {
  M5.Speaker.tone((float)f, (uint32_t)ms);
}

void sfxBoom() {
  M5.Speaker.tone(72.0f, 130);
}

// ---------------- drawing: tiles ----------------
void drawFloorTile(M5Canvas &g, int x, int y, int c, int r) {
  g.fillRect(x, y, TILE, TILE, C_FLOOR);
  g.fillRect(x, y + TILE - 1, TILE, 1, C_FLOOR_D);
  g.fillRect(x + TILE - 1, y, 1, TILE, C_FLOOR_D);
  // deterministic speckles
  uint32_t h = (uint32_t)(c * 73856093u) ^ (uint32_t)(r * 19349663u);
  if ((h & 7) == 0) g.drawPixel(x + 3, y + 4, C_FLOOR_L);
  if ((h & 15) == 3) g.drawPixel(x + 8, y + 9, C_FLOOR_L);
  if ((h & 31) == 9) g.drawPixel(x + 5, y + 2, C_FLOOR_D);
}

void drawSteel(M5Canvas &g, int x, int y) {
  g.fillRect(x, y, TILE, TILE, C_STEEL);
  g.fillRect(x, y, TILE, 2, C_STEEL_HI);
  g.fillRect(x, y, 2, TILE, C_STEEL_HI);
  g.fillRect(x, y + TILE - 2, TILE, 2, C_STEEL_LO);
  g.fillRect(x + TILE - 2, y, 2, TILE, C_STEEL_LO);
  // recessed square
  g.fillRect(x + 4, y + 4, 4, 4, C_STEEL_LO);
  g.fillRect(x + 4, y + 4, 3, 1, C_STEEL_HI);
  g.fillRect(x + 4, y + 4, 1, 3, C_STEEL_HI);
}

void drawBrick(M5Canvas &g, int x, int y) {
  g.fillRect(x, y, TILE, TILE, C_BRICK_LO);
  g.fillRect(x, y, TILE, TILE - 1, C_BRICK);
  g.fillRect(x, y, TILE, 1, C_BRICK_HI);
  g.fillRect(x, y + 1, 1, TILE - 2, C_BRICK_HI);
  // mortar joints, offset courses
  g.fillRect(x, y + 5, TILE, 1, C_BRICK_LO);
  g.fillRect(x + 3, y + 1, 1, 4, C_BRICK_LO);
  g.fillRect(x + 9, y + 1, 1, 4, C_BRICK_LO);
  g.fillRect(x + 6, y + 6, 1, 5, C_BRICK_LO);
  g.fillRect(x, y + TILE - 1, TILE, 1, C_BRICK_LO);
}

void rebuildField() {
  if (!fieldOk) return;
  field.fillScreen(C_FLOOR);
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      int x = c * TILE, y = r * TILE;
      drawFloorTile(field, x, y, c, r);
      if (grid[r][c] == T_STEEL) drawSteel(field, x, y);
      else if (grid[r][c] == T_BRICK) drawBrick(field, x, y);
    }
  }
}

// ---------------- stage ----------------
void genStage(int lv) {
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      if (c == 0 || c == COLS - 1 || r == 0 || r == ROWS - 1) grid[r][c] = T_STEEL;
      else grid[r][c] = T_EMPTY;
    }
  }
  // inner pillars
  for (int r = 2; r <= ROWS - 3; r += 2)
    for (int c = 2; c <= COLS - 3; c += 2)
      grid[r][c] = T_STEEL;

  // clear spawn area
  for (int r = 1; r <= 2; r++)
    for (int c = 1; c <= 3; c++)
      if (inBounds(c, r)) grid[r][c] = T_EMPTY;

  // soft bricks
  int pct = 44 + lv * 3;
  if (pct > 72) pct = 72;
  for (int r = 1; r < ROWS - 1; r++) {
    for (int c = 1; c < COLS - 1; c++) {
      if (grid[r][c] != T_EMPTY) continue;
      if (r <= 2 && c <= 3) continue;
      if (random(100) < pct) grid[r][c] = T_BRICK;
    }
  }

  rebuildField();

  // reset player
  ply.cx = 1; ply.cy = 1; ply.dir = 2; ply.t = 0;
  ply.power = 1; ply.maxBombs = 1; ply.speed = 0; ply.live = 0;
  ply.alive = true; ply.invulnT = millis() + 1200; ply.walkT = 0;
  visInit = false;

  // clear entities
  for (int i = 0; i < BM_MAX; i++) bombs[i].alive = false;
  for (int i = 0; i < FL_MAX; i++) flames[i].alive = false;
  for (int i = 0; i < IT_MAX; i++) items[i].alive = false;
  for (int i = 0; i < PT_MAX; i++) parts[i].life = 0;
  for (int i = 0; i < EN_MAX; i++) enemies[i].alive = false;
  enemyAlive = 0;

  // spawn enemies
  int want = 3 + lv / 2;
  if (want > EN_MAX) want = EN_MAX;
  const int sc[6] = { COLS - 2, 1, COLS - 2, 2, 1, COLS - 3 };
  const int sr[6] = { 1, ROWS - 2, ROWS - 2, ROWS - 4, 2, 1 };
  for (int i = 0; i < want; i++) {
    int c = sc[i % 6], r = sr[i % 6];
    if (!inBounds(c, r)) continue;
    if (grid[r][c] == T_STEEL) continue;
    grid[r][c] = T_EMPTY;
    enemies[i].cx = c;
    enemies[i].cy = r;
    enemies[i].dir = random(0, 4);
    enemies[i].t = 0;
    enemies[i].alive = true;
    enemies[i].thinkT = 0;
    enemies[i].animT = random(0, 100) * 0.01f;
    // type mix by level
    int roll = random(0, 100);
    if (lv >= 5 && roll < 22) enemies[i].type = 2;        // ghost
    else if (lv >= 3 && roll < 52) enemies[i].type = 1;   // chaser
    else enemies[i].type = 0;                             // wanderer
    enemyAlive++;
  }
  rebuildField();
}

void startGame() {
  score = 0;
  lives = 3;
  level = 1;
  won = false;
  genStage(level);
  gstate = ST_STAGE_IN;
  stateT = millis();
  sfxTone(660, 90);
}

// ---------------- input ----------------
int gJoyX = 0, gJoyY = 0;

void pollJoy() {
  if (!joycReady) { gJoyX = 0; gJoyY = 0; return; }
  gJoyX = (int)(int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit) * JOY_X_SIGN;
  gJoyY = (int)(int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit) * JOY_Y_SIGN;
}

int readJoyDir() {
  int jx = gJoyX, jy = gJoyY;
  if (abs(jx) < JOY_DEAD) jx = 0;
  if (abs(jy) < JOY_DEAD) jy = 0;
  if (jx == 0 && jy == 0) return -1;
  if (abs(jx) > abs(jy)) return jx > 0 ? 1 : 3;
  return jy > 0 ? 2 : 0;
}

// ---------------- player ----------------
void killPlayer() {
  if (millis() < ply.invulnT) return;
  lives--;
  shake = 6;
  spawnBurst(FX + ply.cx * TILE + 6, FY + ply.cy * TILE + 6, 20);
  sfxTone(170, 280);
  if (lives <= 0) {
    ply.alive = false;
    gstate = ST_OVER;
    stateT = millis();
    return;
  }
  // respawn at the start corner
  ply.cx = 1; ply.cy = 1; ply.dir = 2; ply.t = 0;
  ply.invulnT = millis() + 1600;
  ply.live = 0;
  visInit = false;
}

void playerStep(float dt) {
  if (!ply.alive) return;

  int want = readJoyDir();
  float spd = PLAYER_SPD[ply.speed];
  float adv = spd * dt;
  bool moved = false;

  // turning is allowed near the cell centre, or when pressed against a wall
  if (want >= 0 && want != ply.dir) {
    bool frontBlocked = solid(ply.cx + DX[ply.dir], ply.cy + DY[ply.dir]);
    if ((ply.t < 0.30f || frontBlocked) && !solid(ply.cx + DX[want], ply.cy + DY[want])) {
      ply.dir = want;
      ply.t = 0;
    }
  }

  int guard = 0;
  while (adv > 0 && guard++ < 8) {
    int nx = ply.cx + DX[ply.dir], ny = ply.cy + DY[ply.dir];
    if (solid(nx, ny)) {
      // wall ahead: never creep into it, hold at the cell centre
      ply.t = 0;
      break;
    }
    float room = 1.0f - ply.t;
    if (adv < room) { ply.t += adv; adv = 0; moved = true; break; }
    adv -= room;
    ply.cx = nx; ply.cy = ny; ply.t = 0;
    moved = true;
    want = readJoyDir();
    if (want >= 0 && !solid(ply.cx + DX[want], ply.cy + DY[want])) ply.dir = want;
    else if (solid(ply.cx + DX[ply.dir], ply.cy + DY[ply.dir])) break;
  }

  if (moved) ply.walkT += dt;

  // pickup
  if (ply.t < 0.45f) {
    for (int i = 0; i < IT_MAX; i++) {
      if (!items[i].alive) continue;
      if (items[i].cx == ply.cx && items[i].cy == ply.cy) {
        int k = items[i].kind;
        items[i].alive = false;
        score += 50;
        if (k == 0) { if (ply.power < 8) ply.power++; }
        else if (k == 1) { if (ply.maxBombs < 8) ply.maxBombs++; }
        else if (k == 2) { if (ply.speed < 2) ply.speed++; }
        else { lives++; }
        static const char *ITEM_NAME[4] = { "FIRE", "BOMB", "SPEED", "LIFE" };
        static const uint16_t ITEM_COL[4] = { C_IT_FIRE, C_IT_BOMB, C_IT_SPD, C_IT_LIFE };
        spawnPopupText(FX + ply.cx * TILE + 6, FY + ply.cy * TILE - 2, ITEM_NAME[k], ITEM_COL[k]);
        spawnBurst(FX + ply.cx * TILE + 6, FY + ply.cy * TILE + 6, 8);
        edgeCol = ITEM_COL[k];
        edgeT = millis();
        sfxTone(1180, 70);
      }
    }
  }

  // player centre in screen space
  float px = FX + (ply.cx + 0.5f + DX[ply.dir] * ply.t) * TILE;
  float py = FY + (ply.cy + 0.5f + DY[ply.dir] * ply.t) * TILE;

  if (millis() > ply.invulnT) {
    // flame hit
    for (int i = 0; i < FL_MAX; i++) {
      if (!flames[i].alive) continue;
      int fx = FX + flames[i].cx * TILE;
      int fy = FY + flames[i].cy * TILE;
      if (px > fx - 3 && px < fx + TILE + 3 && py > fy - 3 && py < fy + TILE + 3) {
        killPlayer();
        return;
      }
    }
    // enemy contact
    for (int i = 0; i < EN_MAX; i++) {
      if (!enemies[i].alive) continue;
      float ex = FX + (enemies[i].cx + 0.5f + DX[enemies[i].dir] * enemies[i].t) * TILE;
      float ey = FY + (enemies[i].cy + 0.5f + DY[enemies[i].dir] * enemies[i].t) * TILE;
      if (fabs(px - ex) < 9.0f && fabs(py - ey) < 9.0f) {
        killPlayer();
        return;
      }
    }
  }
}

void placeBomb() {
  if (!ply.alive) return;
  if (ply.live >= ply.maxBombs) return;
  for (int i = 0; i < BM_MAX; i++) if (bombs[i].alive && bombs[i].cx == ply.cx && bombs[i].cy == ply.cy) return;
  for (int i = 0; i < BM_MAX; i++) {
    if (!bombs[i].alive) {
      bombs[i].alive = true;
      bombs[i].cx = ply.cx;
      bombs[i].cy = ply.cy;
      bombs[i].power = ply.power;
      bombs[i].t0 = millis();
      ply.live++;
      sfxTone(520, 40);
      return;
    }
  }
}

// ---------------- enemies ----------------
void chooseEnemyDir(Enemy &e) {
  uint8_t opts[4];
  int n = 0;
  for (int d = 0; d < 4; d++) {
    int nx = e.cx + DX[d], ny = e.cy + DY[d];
    bool ok;
    bool blocked = bombAt(nx, ny);
    if (e.type == 2) ok = inBounds(nx, ny) && grid[ny][nx] != T_STEEL && !blocked;
    else ok = !solid(nx, ny) && !blocked;
    if (ok) opts[n++] = (uint8_t)d;
  }
  if (n == 0) return;

  uint8_t filt[4];
  int m = 0;
  int back = (e.dir + 2) & 3;
  for (int i = 0; i < n; i++) if (opts[i] != back) filt[m++] = opts[i];
  if (m == 0) { for (int i = 0; i < n; i++) filt[m++] = opts[i]; }

  if (e.type == 1 && ply.alive && random(100) < 58) {
    int bestD = filt[0], bestDist = 9999;
    for (int i = 0; i < m; i++) {
      int d = filt[i];
      int dist = abs(e.cx + DX[d] - ply.cx) + abs(e.cy + DY[d] - ply.cy);
      if (dist < bestDist) { bestDist = dist; bestD = d; }
    }
    e.dir = bestD;
  } else {
    e.dir = filt[random(0, m)];
  }
}

void enemyStep(Enemy &e, float dt) {
  if (!e.alive) return;
  float spd = ENEMY_SPD[e.type];
  float adv = spd * dt;
  int guard = 0;
  while (adv > 0 && guard++ < 6) {
    float room = 1.0f - e.t;
    if (adv < room) { e.t += adv; adv = 0; break; }
    adv -= room;
    int nx = e.cx + DX[e.dir], ny = e.cy + DY[e.dir];
    bool blocked = bombAt(nx, ny);
    bool canGo = (e.type == 2) ? (inBounds(nx, ny) && grid[ny][nx] != T_STEEL && !blocked)
                               : (!solid(nx, ny) && !blocked);
    if (!canGo) { e.t = 0; chooseEnemyDir(e); break; }
    e.cx = nx; e.cy = ny; e.t = 0;
    chooseEnemyDir(e);
  }
  e.animT += dt;
}

// ---------------- bombs & flames ----------------
bool flameAt(int c, int r) {
  for (int i = 0; i < FL_MAX; i++)
    if (flames[i].alive && flames[i].cx == c && flames[i].cy == r) return true;
  return false;
}

void addFlame(int c, int r) {
  if (!inBounds(c, r)) return;
  for (int i = 0; i < FL_MAX; i++)
    if (flames[i].alive && flames[i].cx == c && flames[i].cy == r) { flames[i].t0 = millis(); return; }
  for (int i = 0; i < FL_MAX; i++) {
    if (!flames[i].alive) {
      flames[i].alive = true;
      flames[i].cx = c;
      flames[i].cy = r;
      flames[i].t0 = millis();
      return;
    }
  }
}

void destroyBrick(int c, int r) {
  if (grid[r][c] != T_BRICK) return;
  grid[r][c] = T_EMPTY;
  if (fieldOk) drawFloorTile(field, c * TILE, r * TILE, c, r);
  spawnDebris(FX + c * TILE + 6, FY + r * TILE + 6);
  score += 10;
  if (random(100) < 45) spawnItem(c, r);
}

void detonateBomb(int idx) {
  if (idx < 0 || idx >= BM_MAX) return;
  if (!bombs[idx].alive) return;
  bombs[idx].alive = false;
  if (ply.live > 0) ply.live--;
  int c = bombs[idx].cx, r = bombs[idx].cy;
  int p = bombs[idx].power;

  addFlame(c, r);
  shake = 7;
  firePop = 90;
  spawnBurst(FX + c * TILE + 6, FY + r * TILE + 6, 14);
  sfxBoom();

  for (int d = 0; d < 4; d++) {
    for (int k = 1; k <= p; k++) {
      int nc = c + DX[d] * k, nr = r + DY[d] * k;
      if (!inBounds(nc, nr)) break;
      if (grid[nr][nc] == T_STEEL) break;
      if (grid[nr][nc] == T_BRICK) {
        destroyBrick(nc, nr);
        addFlame(nc, nr);
        break;
      }
      addFlame(nc, nr);
      for (int j = 0; j < BM_MAX; j++) {
        if (bombs[j].alive && bombs[j].cx == nc && bombs[j].cy == nr) {
          detonateBomb(j);
          break;
        }
      }
    }
  }
}

void updateBombs(uint32_t now) {
  for (int i = 0; i < BM_MAX; i++) {
    if (!bombs[i].alive) continue;
    if (since(now, bombs[i].t0) >= 2800) {
      detonateBomb(i);
    }
  }
}

void updateFlames(uint32_t now) {
  for (int i = 0; i < FL_MAX; i++) {
    if (!flames[i].alive) continue;
    if (since(now, flames[i].t0) > FLAME_MS) flames[i].alive = false;
  }
}

// ---------------- items ----------------
void spawnItem(int c, int r) {
  for (int i = 0; i < IT_MAX; i++) {
    if (!items[i].alive) {
      items[i].alive = true;
      items[i].cx = c;
      items[i].cy = r;
      items[i].t0 = millis();
      int roll = random(0, 100);
      if (roll < 38) items[i].kind = 0;        // fire
      else if (roll < 68) items[i].kind = 1;   // bomb
      else if (roll < 90) items[i].kind = 2;   // speed
      else items[i].kind = 3;                  // life
      return;
    }
  }
}

void updateItems(uint32_t now) {
  // Items are deliberately fire-proof: burning them made pickups vanish right
  // when you cleared a brick, which read as "the drop never showed up".
  (void)now;
  (void)items;
}

// ---------------- particles ----------------
void spawnParticle(float x, float y, float vx, float vy, uint16_t col, int life, uint8_t sz) {
  for (int i = 0; i < PT_MAX; i++) {
    if (parts[i].life <= 0) {
      parts[i].x = x; parts[i].y = y;
      parts[i].vx = vx; parts[i].vy = vy;
      parts[i].col = col;
      parts[i].life = life; parts[i].maxLife = life;
      parts[i].sz = sz;
      return;
    }
  }
}

void spawnBurst(float x, float y, int n) {
  for (int i = 0; i < n; i++) {
    float a = random(0, 628) * 0.01f;
    float s = random(30, 110) * 0.01f;
    uint16_t col = (i & 1) ? C_FLAME_Y : C_FLAME_O;
    spawnParticle(x, y, cosf(a) * s * 60, sinf(a) * s * 60, col, random(22, 40), 2);
  }
}

void spawnDebris(float x, float y) {
  for (int i = 0; i < 6; i++) {
    spawnParticle(x + random(-4, 5), y + random(-4, 5),
                  random(-70, 70), random(-110, -20),
                  (i & 1) ? C_BRICK : C_BRICK_HI, random(26, 46), 2);
  }
}

void updateParticles(float dt) {
  for (int i = 0; i < PT_MAX; i++) {
    if (parts[i].life <= 0) continue;
    parts[i].x += parts[i].vx * dt;
    parts[i].y += parts[i].vy * dt;
    parts[i].vy += 260.0f * dt;
    parts[i].vx *= 0.97f;
    parts[i].life--;
  }
}

void spawnPopupText(float x, float y, const char *t, uint16_t col) {
  for (int i = 0; i < PP_MAX; i++) {
    if (pops[i].alive) continue;
    pops[i].alive = true;
    pops[i].x = x;
    pops[i].y = y;
    pops[i].t0 = millis();
    pops[i].col = col;
    snprintf(pops[i].txt, sizeof(pops[i].txt), "%s", t);
    return;
  }
}

void spawnPopup(float x, float y, int val) {
  char b[10];
  snprintf(b, sizeof(b), "+%d", val);
  spawnPopupText(x, y, b, C_GOLD);
}

void updatePopups(uint32_t now) {
  for (int i = 0; i < PP_MAX; i++) {
    if (!pops[i].alive) continue;
    if (since(now, pops[i].t0) > 700) pops[i].alive = false;
  }
}

// ---------------- sprites ----------------
void drawPlayer(M5Canvas &g, float px, float py, int dir, bool moving, bool invuln) {
  int x = (int)px, y = (int)py;
  if (invuln && ((millis() / 90) & 1)) return;

  // shadow
  g.fillRect(x - 4, y + 5, 9, 2, C_SHADOW);

  int bob = moving ? ((int)(ply.walkT * 13.0f) & 1) : 0;

  // legs
  int lx = x - 4, rx2 = x + 1;
  g.fillRect(lx + (bob ? 0 : 1), y + 3, 3, 3, C_P_DK);
  g.fillRect(rx2 + (bob ? 1 : 0), y + 3, 3, 3, C_P_DK);

  // body
  g.fillRect(x - 5, y - 1, 10, 6, C_P_BLUE);
  g.fillRect(x - 5, y - 1, 10, 1, RGB565(120, 168, 240));

  // helmet
  g.fillCircle(x, y - 3, 5, C_P_DK);
  g.fillCircle(x, y - 4, 5, C_P_WHITE);
  g.fillRect(x - 5, y - 3, 10, 2, C_P_WHITE);

  // face direction
  if (dir == 2) {
    g.drawPixel(x - 2, y - 4, C_P_DK);
    g.drawPixel(x + 2, y - 4, C_P_DK);
  } else if (dir == 0) {
    g.drawPixel(x - 2, y - 6, C_P_DK);
    g.drawPixel(x + 2, y - 6, C_P_DK);
  } else if (dir == 1) {
    g.drawPixel(x + 1, y - 5, C_P_DK);
    g.drawPixel(x + 3, y - 4, C_P_DK);
  } else {
    g.drawPixel(x - 1, y - 5, C_P_DK);
    g.drawPixel(x - 3, y - 4, C_P_DK);
  }
}

void drawBombIcon(M5Canvas &g, float px, float py, uint32_t age, bool small) {
  int x = (int)px, y = (int)py;
  bool hot = age > 1500;
  float ph = (float)(age % 500) / 500.0f;
  int r = small ? 4 : (5 + ((ph > 0.5f) ? 1 : 0));

  // danger ring right before detonation
  if (!small && age > 1750 && ((millis() / 80) & 1)) {
    g.drawRect(x - 6, y - 6, 13, 13, C_BOMB_HOT);
  }

  g.fillRect(x - r, y + r - 1, r * 2, 2, C_SHADOW);
  g.fillCircle(x, y + 1, r, C_BOMB_DK);
  g.fillCircle(x, y, r, hot ? C_BOMB_HOT : C_BOMB);
  if (!small) {
    g.fillCircle(x - 2, y - 2, 2, C_BOMB_HI);
    g.drawPixel(x - 3, y - 2, RGB565(220, 230, 245));
  }
  // fuse
  g.drawFastVLine(x + 2, y - r - 2, 2, C_FUSE);
  if (!small) {
    // spark
    int sx = x + 2 + ((millis() / 70) & 1);
    g.drawPixel(sx, y - r - 3, C_SPARK);
    g.drawPixel(sx + 1, y - r - 3, C_FLAME_Y);
    g.drawPixel(sx, y - r - 4, C_FLAME_O);
  }
}

void drawEnemyIcon(M5Canvas &g, float px, float py, int type, float animT, uint8_t dir) {
  int x = (int)px, y = (int)py;
  int bob = (int)(sinf(animT * 6.0f) * 1.2f);

  g.fillRect(x - 4, y + 5, 9, 2, C_SHADOW);

  if (type == 0) {
    // balloon: round body + dangling tentacles
    uint16_t base = C_EN0, hi = C_EN0_HI;
    g.fillCircle(x, y + bob, 5, base);
    g.fillCircle(x - 1, y - 1 + bob, 3, hi);
    // tentacles
    for (int i = -3; i <= 3; i += 2) {
      int w = (int)(sinf(animT * 8.0f + i) * 1.5f);
      g.drawFastVLine(x + i + w, y + 5 + bob, 3, base);
    }
    g.drawPixel(x - 2, y + bob, C_BG);
    g.drawPixel(x + 2, y + bob, C_BG);
  } else if (type == 1) {
    // slime: dome + eyes
    uint16_t base = C_EN1, hi = C_EN1_HI;
    g.fillCircle(x, y + 2 + bob, 5, base);
    g.fillRect(x - 5, y + 2 + bob, 10, 4, base);
    g.fillCircle(x - 1, y - 1 + bob, 3, hi);
    g.fillRect(x - 4, y + 5 + bob, 8, 1, RGB565(50, 120, 60));
    g.fillRect(x - 3, y + 1 + bob, 2, 2, C_BG);
    g.fillRect(x + 1, y + 1 + bob, 2, 2, C_BG);
  } else {
    // ghost: dome + wavy skirt, semi translucent look
    uint16_t base = C_EN2, hi = C_EN2_HI;
    g.fillCircle(x, y - 1 + bob, 5, base);
    g.fillRect(x - 5, y - 1 + bob, 10, 5, base);
    for (int i = -5; i < 5; i += 2) {
      int w = (int)(sinf(animT * 7.0f + i) * 1.0f);
      g.fillRect(x + i, y + 4 + bob + w, 2, 2, base);
    }
    g.fillCircle(x - 1, y - 2 + bob, 2, hi);
    g.fillRect(x - 3, y - 2 + bob, 2, 2, RGB565(40, 60, 110));
    g.fillRect(x + 1, y - 2 + bob, 2, 2, RGB565(40, 60, 110));
  }
}

void drawItemIcon(M5Canvas &g, float px, float py, int kind, uint32_t t0, bool inWorld) {
  int x = (int)px, y = (int)py;
  uint16_t col = (kind == 0) ? C_IT_FIRE : (kind == 1) ? C_IT_BOMB : (kind == 2) ? C_IT_SPD : C_IT_LIFE;
  bool on = ((millis() / 160) & 1) == 0;

  if (inWorld) {
    g.fillRect(x - 5, y + 4, 10, 2, C_SHADOW);
    g.fillRect(x - 5, y - 5, 10, 10, RGB565(20, 24, 32));
    g.fillRect(x - 4, y - 4, 8, 8, col);
    if (on) g.drawRect(x - 5, y - 5, 10, 10, C_TEXT);
  } else {
    g.fillRect(x - 4, y - 4, 8, 8, col);
  }

  // glyph
  if (kind == 0) {
    g.fillRect(x - 1, y - 3, 2, 5, C_FLAME_W);
    g.fillRect(x, y - 4, 1, 2, C_FLAME_W);
    g.drawPixel(x - 2, y + 2, C_FLAME_W);
  } else if (kind == 1) {
    g.fillCircle(x, y, 2, RGB565(24, 28, 36));
    g.drawPixel(x + 1, y - 3, C_FUSE);
  } else if (kind == 2) {
    g.fillRect(x, y - 4, 2, 4, RGB565(20, 40, 34));
    g.fillRect(x - 2, y, 2, 4, RGB565(20, 40, 34));
    g.fillRect(x - 1, y - 1, 2, 2, RGB565(20, 40, 34));
  } else {
    g.fillRect(x - 2, y - 2, 2, 2, C_TEXT);
    g.fillRect(x + 1, y - 2, 2, 2, C_TEXT);
    g.fillRect(x - 2, y, 5, 1, C_TEXT);
    g.drawPixel(x, y + 2, C_TEXT);
    g.drawPixel(x - 1, y + 3, C_TEXT);
    g.drawPixel(x + 1, y + 3, C_TEXT);
  }
}

// ---------------- HUD ----------------
void drawHUD() {
  canvas.fillRect(0, 0, SW, HUD_H, C_PANEL);
  canvas.drawFastHLine(0, HUD_H - 1, SW, C_LINE);

  canvas.setTextFont(0);
  canvas.setTextSize(1);
  canvas.setTextDatum(TL_DATUM);

  static char lvBuf[4] = "01";
  static int lvCache = -1;
  if (level != lvCache) { snprintf(lvBuf, sizeof(lvBuf), "%02d", level); lvCache = level; }

  static char scBuf[12] = "0";
  static uint32_t scCache = 0xFFFFFFFFu;
  if (score != scCache) { snprintf(scBuf, sizeof(scBuf), "%lu", (unsigned long)score); scCache = score; }

  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.drawString("STAGE", 4, 3);
  canvas.setTextColor(C_ACC, C_PANEL);
  canvas.drawString(lvBuf, 34, 3);

  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.drawString("SCORE", 56, 3);
  canvas.setTextColor(C_TEXT, C_PANEL);
  canvas.drawString(scBuf, 86, 3);

  // lives
  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.drawString("LIFE", 4, 15);
  for (int i = 0; i < lives && i < 6; i++) {
    int hx = 30 + i * 8;
    canvas.fillRect(hx, 16, 5, 4, C_P_RED);
    canvas.fillRect(hx + 1, 20, 3, 1, C_P_RED);
    canvas.drawPixel(hx + 2, 21, C_P_RED);
  }
  if (lives > 6) {
    char lb[8];
    snprintf(lb, sizeof(lb), "x%d", lives);
    canvas.setTextColor(C_P_RED, C_PANEL);
    canvas.drawString(lb, 30 + 6 * 8, 15);
  }

  // burst gauge: how many bombs available
  int avail = ply.maxBombs - ply.live;
  for (int i = 0; i < ply.maxBombs && i < 8; i++) {
    int bx = 80 + i * 6;
    if (i < avail) {
      canvas.fillRect(bx, 16, 4, 4, C_GOLD);
      canvas.drawPixel(bx + 1, 15, C_FUSE);
    } else {
      canvas.drawRect(bx, 16, 4, 4, C_LINE);
    }
  }
}

void drawBottomBar() {
  int y0 = BOT_Y;
  canvas.fillRect(0, y0, SW, SH - y0, C_PANEL);
  canvas.drawFastHLine(0, y0, SW, C_LINE);

  const char *names[3] = { "FIRE", "BOMB", "SPEED" };
  uint16_t cols[3] = { C_IT_FIRE, C_IT_BOMB, C_IT_SPD };
  int vals[3] = { ply.power, ply.maxBombs, ply.speed + 1 };
  int maxv[3] = { 8, 8, 3 };

  for (int i = 0; i < 3; i++) {
    int cx = 6 + i * 43;
    canvas.setTextFont(0);
    canvas.setTextSize(1);
    canvas.setTextDatum(TL_DATUM);
    canvas.setTextColor(cols[i], C_PANEL);
    canvas.drawString(names[i], cx, y0 + 6);
    char nb[4];
    snprintf(nb, sizeof(nb), "%d", vals[i]);
    canvas.setTextDatum(TR_DATUM);
    canvas.drawString(nb, cx + 37, y0 + 6);
    canvas.setTextDatum(TL_DATUM);

    // bar
    int bx = cx, by = y0 + 16, bw = 38, bh = 5;
    canvas.drawRect(bx, by, bw, bh, C_LINE);
    int fill = (vals[i] * (bw - 2)) / maxv[i];
    if (fill > 0) canvas.fillRect(bx + 1, by + 1, fill, bh - 2, cols[i]);
  }

  // hint line
  canvas.setTextColor(C_DIM, C_PANEL);
  canvas.setTextDatum(TC_DATUM);
  canvas.drawString("A / B  BOMB     JOY  MOVE", SW / 2, y0 + 32);
  canvas.setTextDatum(TL_DATUM);
}

// ---------------- screens ----------------
void drawTitle() {
  canvas.fillScreen(C_BG);

  // decorative bricks
  for (int i = 0; i < 5; i++) {
    int x = 8 + i * 25;
    drawBrick(canvas, x, 26);
    drawBrick(canvas, x, 210);
  }

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(RGB565(90, 20, 10));
  canvas.drawString("BOMB", SW / 2 + 2, 56);
  canvas.drawString("RAID", SW / 2 + 2, 88);
  canvas.setTextColor(C_FLAME_O);
  canvas.drawString("BOMB", SW / 2, 54);
  canvas.drawString("RAID", SW / 2, 86);
  canvas.setTextColor(C_FLAME_Y);
  canvas.drawString("BOMB", SW / 2 - 1, 53);

  // animated bomb
  uint32_t t = millis();
  int bx = SW / 2, by = 138;
  int r = 11 + (int)(sinf(t * 0.006f) * 1.5f);
  canvas.fillRect(bx - r, by + r - 2, r * 2, 3, C_SHADOW);
  canvas.fillCircle(bx, by, r, C_BOMB_DK);
  canvas.fillCircle(bx, by - 1, r - 1, C_BOMB);
  canvas.fillCircle(bx - 4, by - 5, 4, RGB565(70, 78, 92));
  canvas.fillCircle(bx - 5, by - 6, 2, C_BOMB_HI);
  canvas.drawFastVLine(bx + 5, by - r - 5, 5, C_FUSE);
  int sp = (t / 80) & 1;
  canvas.fillRect(bx + 5 + sp, by - r - 8, 2, 2, C_SPARK);
  canvas.drawPixel(bx + 4 + sp, by - r - 9, C_FLAME_Y);

  canvas.setTextFont(0);
  canvas.setTextSize(1);
  canvas.setTextColor(C_DIM);
  canvas.drawString("CHAIN BLAST  PUZZLE", SW / 2, 168);

  if ((millis() / 500) & 1) {
    canvas.setTextColor(C_GOLD);
    canvas.setTextFont(2);
    canvas.drawString("PRESS  A", SW / 2, 184);
  }

  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("BEST", SW / 2 - 14, 226);
  canvas.setTextColor(C_TEXT);
  static char bestBuf[12] = "0";
  static uint32_t bestCache = 0xFFFFFFFFu;
  if (best != bestCache) { snprintf(bestBuf, sizeof(bestBuf), "%lu", (unsigned long)best); bestCache = best; }
  canvas.drawString(bestBuf, SW / 2 + 12, 226);

  canvas.setTextDatum(TL_DATUM);
}

void drawStageIntro() {
  canvas.fillScreen(C_BG);
  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(C_ACC);
  canvas.drawString("STAGE", SW / 2, 86);
  canvas.setTextColor(C_GOLD);
  canvas.drawString(String(level < 10 ? "0" : "") + String(level), SW / 2, 118);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("GET READY", SW / 2, 158);
  canvas.setTextDatum(TL_DATUM);
}

void drawClearScreen() {
  canvas.fillRect(0, 82, SW, 96, C_PANEL);
  canvas.drawFastHLine(0, 82, SW, C_GOLD);
  canvas.drawFastHLine(0, 177, SW, C_GOLD);

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(C_GOLD);
  canvas.drawString("STAGE", SW / 2, 92);
  canvas.drawString("CLEAR", SW / 2, 118);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_TEXT);
  char cb[16];
  snprintf(cb, sizeof(cb), "+%d", 500 + level * 100);
  canvas.drawString(cb, SW / 2, 152);
  canvas.setTextDatum(TL_DATUM);
}

void drawOverScreen() {
  uint16_t accent = won ? C_GOLD : C_RED;
  canvas.fillRect(0, 74, SW, 112, C_PANEL);
  canvas.drawFastHLine(0, 74, SW, accent);
  canvas.drawFastHLine(0, 185, SW, accent);

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(accent);
  if (won) {
    canvas.drawString("ALL", SW / 2, 84);
    canvas.drawString("CLEAR", SW / 2, 108);
  } else {
    canvas.drawString("GAME", SW / 2, 84);
    canvas.drawString("OVER", SW / 2, 108);
  }

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_TEXT);
  char ob[24];
  snprintf(ob, sizeof(ob), "SCORE  %lu", (unsigned long)score);
  canvas.drawString(ob, SW / 2, 142);
  canvas.setTextColor(C_GOLD);
  snprintf(ob, sizeof(ob), "BEST  %lu", (unsigned long)best);
  canvas.drawString(ob, SW / 2, 156);

  if ((millis() / 500) & 1) {
    canvas.setTextColor(C_TEXT);
    canvas.drawString("PRESS  A", SW / 2, 174);
  }
  canvas.setTextDatum(TL_DATUM);
}

void drawPauseScreen() {
  canvas.fillRect(0, 88, SW, 80, C_PANEL);
  canvas.drawFastHLine(0, 88, SW, C_ACC);
  canvas.drawFastHLine(0, 167, SW, C_ACC);

  canvas.setTextDatum(TC_DATUM);
  canvas.setTextFont(2);
  canvas.setTextSize(2);
  canvas.setTextColor(C_ACC);
  canvas.drawString("PAUSE", SW / 2, 98);

  canvas.setTextSize(1);
  canvas.setTextFont(0);
  canvas.setTextColor(C_DIM);
  canvas.drawString("PRESS  A  TO  RESUME", SW / 2, 132);
  canvas.setTextDatum(TL_DATUM);
}

// ---------------- main loop helpers ----------------
void updateEnv(uint32_t now) {
  // blink phase
  blink = ((now / 350) & 1) == 0;

  // clear check
  if (enemyAlive == 0 && gstate == ST_PLAY) {
    gstate = ST_CLEAR;
    stateT = now;
    score += 500 + level * 100;
    sfxTone(880, 80);
  }
}

// ---------------- setup / loop ----------------
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(C_BG);
  Serial.begin(115200);

  canvas.setColorDepth(16);
  canvas.createSprite(SW, SH);
  canvas.fillScreen(C_BG);

  field.setColorDepth(16);
  fieldOk = (field.createSprite(BW, BH) != nullptr);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }
  if (joycReady) joyc.setLEDColor(0xFF4422);

  prefs.begin("bomb", false);
  best = prefs.getUInt("best", 0);

  randomSeed(esp_random());

  Serial.printf("\nBOMB RAID boot, joyc=%d field=%d\n", (int)joycReady, (int)fieldOk);
}

void loop() {
  M5.update();
  pollJoy();
  uint32_t now = millis();
  static uint32_t prev = 0;
  float dt = (now - prev) / 1000.0f;
  if (dt > 0.05f) dt = 0.05f;
  prev = now;

  static bool jbPrev = false;
  bool jbNow = joycReady ? joyc.getButtonStatus() : false;
  bool jbEdge = jbNow && !jbPrev;
  jbPrev = jbNow;

  bool press = M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || jbEdge;

  updateParticles(dt);
  updatePopups(now);
  if (firePop > 0) firePop -= 4;
  if (shake > 0) shake--;

  switch (gstate) {
    case ST_TITLE:
      if (press) startGame();
      break;

    case ST_STAGE_IN:
      if (since(now, stateT) > 1100) { gstate = ST_PLAY; }
      break;

    case ST_PLAY: {
      playerStep(dt);
      for (int i = 0; i < EN_MAX; i++) if (enemies[i].alive) enemyStep(enemies[i], dt);
      updateBombs(now);
      updateFlames(now);
      updateItems(now);

      // enemy vs flame — pixel test so a monster straddling two cells still burns
      for (int i = 0; i < EN_MAX; i++) {
        if (!enemies[i].alive) continue;
        float ex = FX + (enemies[i].cx + 0.5f + DX[enemies[i].dir] * enemies[i].t) * TILE;
        float ey = FY + (enemies[i].cy + 0.5f + DY[enemies[i].dir] * enemies[i].t) * TILE;
        bool burnt = false;
        for (int f = 0; f < FL_MAX; f++) {
          if (!flames[f].alive) continue;
          int fx = FX + flames[f].cx * TILE;
          int fy = FY + flames[f].cy * TILE;
          if (ex > fx - 4 && ex < fx + TILE + 4 && ey > fy - 4 && ey < fy + TILE + 4) { burnt = true; break; }
        }
        if (!burnt) continue;
        enemies[i].alive = false;
        enemyAlive--;
        int pts = (enemies[i].type == 2 ? 400 : enemies[i].type == 1 ? 200 : 100);
        // chain kills inside a 2.5s window multiply the payout
        if (since(now, comboT) < 2500) { if (combo < 8) combo++; }
        else combo = 1;
        comboT = now;
        pts *= combo;
        score += pts;
        spawnBurst(ex, ey, 12);
        spawnPopup(ex, ey - 6, pts);
        if (shake < 3) shake = 3;
        sfxTone(300, 70);
      }

      if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || jbEdge) placeBomb();

      updateEnv(now);
      break;
    }

    case ST_PAUSE:
      if (press) gstate = ST_PLAY;
      break;

    case ST_CLEAR:
      if (since(now, stateT) > 1500) {
        if (level >= 10) {
          won = true;
          gstate = ST_OVER;
          if (score > best) { best = score; prefs.putUInt("best", best); }
          stateT = now;
        } else {
          level++;
          genStage(level);
          gstate = ST_STAGE_IN;
          stateT = now;
        }
      }
      break;

    case ST_OVER:
      if (since(now, stateT) > 900 && press) {
        startGame();
      }
      break;
  }

  // ---------------- render ----------------
  canvas.fillScreen(C_BG);

  if (gstate == ST_TITLE) {
    drawTitle();
  } else if (gstate == ST_STAGE_IN) {
    drawStageIntro();
  } else {
    // field
    if (fieldOk) field.pushSprite(&canvas, FX, FY);

    // items
    for (int i = 0; i < IT_MAX; i++) {
      if (!items[i].alive) continue;
      drawItemIcon(canvas, FX + items[i].cx * TILE + 6, FY + items[i].cy * TILE + 6,
                   items[i].kind, items[i].t0, true);
    }

    // bombs
    for (int i = 0; i < BM_MAX; i++) {
      if (!bombs[i].alive) continue;
      drawBombIcon(canvas, FX + bombs[i].cx * TILE + 6, FY + bombs[i].cy * TILE + 6,
                   (uint32_t)max(0, since(now, bombs[i].t0)), false);
    }

    // enemies
    for (int i = 0; i < EN_MAX; i++) {
      if (!enemies[i].alive) continue;
      float ex = FX + (enemies[i].cx + 0.5f + DX[enemies[i].dir] * enemies[i].t) * TILE;
      float ey = FY + (enemies[i].cy + 0.5f + DY[enemies[i].dir] * enemies[i].t) * TILE;
      drawEnemyIcon(canvas, ex, ey, enemies[i].type, enemies[i].animT, enemies[i].dir);
    }

    // player
    if (ply.alive) {
      float tx = FX + (ply.cx + 0.5f + DX[ply.dir] * ply.t) * TILE;
      float ty = FY + (ply.cy + 0.5f + DY[ply.dir] * ply.t) * TILE;
      if (!visInit) { visX = tx; visY = ty; visInit = true; }
      float k = dt * 24.0f;
      if (k > 1.0f) k = 1.0f;
      visX += (tx - visX) * k;
      visY += (ty - visY) * k;
      drawPlayer(canvas, visX, visY, ply.dir, ply.t > 0.01f, millis() < ply.invulnT);
    }

    // flames on top
    for (int i = 0; i < FL_MAX; i++) {
      if (!flames[i].alive) continue;
      int32_t age = since(now, flames[i].t0);
      if (age < 0) age = 0;
      int c = flames[i].cx, r = flames[i].cy;
      int x = FX + c * TILE;
      int y = FY + r * TILE;
      bool up = flameAt(c, r - 1), dn = flameAt(c, r + 1);
      bool lf = flameAt(c - 1, r), rt = flameAt(c + 1, r);
      int cx = x + 6, cy = y + 6;

      // One silhouette the whole way: core + arms. Only palette and size change,
      // so the flash and the dying ember keep the same shape.
      bool flash = (age < FLASH_MS);
      float k = 1.0f - (age - FLASH_MS) / (float)(FLAME_MS - FLASH_MS);
      if (k < 0) k = 0;
      int cr = flash ? 5 : (k > 0.5f ? 5 : 4);

      uint16_t cOut = flash ? C_FLAME_W : C_FLAME_R;
      uint16_t cMid = flash ? C_FLAME_Y : C_FLAME_O;
      uint16_t cIn  = flash ? C_FLAME_W : C_FLAME_Y;

      // Stretch along the run direction so neighbouring segments overlap by a
      // pixel: a long blast becomes one beam that still has visible beads.
      int rx = cr, ry = cr;
      if ((lf || rt) && !(up || dn)) rx = cr + 1;
      if ((up || dn) && !(lf || rt)) ry = cr + 1;

      canvas.fillEllipse(cx, cy, rx, ry, cOut);
      canvas.fillEllipse(cx, cy, rx - 1, ry - 1, cMid);
      if (cr >= 4) canvas.fillEllipse(cx, cy, 2, 2, cIn);
      if (!flash && k > 0.45f) canvas.fillEllipse(cx, cy, 1, 1, C_FLAME_W);
    }

    // particles
    for (int i = 0; i < PT_MAX; i++) {
      if (parts[i].life <= 0) continue;
      canvas.fillRect((int)parts[i].x, (int)parts[i].y, parts[i].sz, parts[i].sz, parts[i].col);
    }

    // score popups
    for (int i = 0; i < PP_MAX; i++) {
      if (!pops[i].alive) continue;
      int32_t age = since(now, pops[i].t0);
      if (age < 0) age = 0;
      int yy = (int)pops[i].y - (int)(age / 16);
      canvas.setTextFont(0);
      canvas.setTextSize(1);
      canvas.setTextDatum(BC_DATUM);
      canvas.setTextColor(pops[i].col);
      canvas.drawString(pops[i].txt, (int)pops[i].x, yy);
      canvas.setTextDatum(TL_DATUM);
    }

    drawHUD();
    drawBottomBar();

    if (gstate == ST_PAUSE) drawPauseScreen();
    if (gstate == ST_CLEAR) drawClearScreen();
    if (gstate == ST_OVER) drawOverScreen();
  }

  int sx = 0, sy = 0;
  if (shake > 0) {
    sx = (int)random(-shake, shake + 1);
    sy = (int)random(-shake, shake + 1);
  }

  // pickup edge flash: a fast coloured frame around the whole panel
  if (edgeCol != 0) {
    int32_t et = since(now, edgeT);
    if (et >= 0 && et < 170) {
      int w = (et < 70) ? 3 : 2;
      for (int b = 0; b < w; b++) {
        canvas.drawRect(b, b, SW - b * 2, SH - b * 2, edgeCol);
      }
    }
  }

  canvas.pushSprite(sx, sy);

  // persist best on game over
  static bool savedBest = false;
  if (gstate == ST_OVER && !savedBest) {
    if (score > best) { best = score; prefs.putUInt("best", best); }
    savedBest = true;
  }
  if (gstate != ST_OVER) savedBest = false;
}
