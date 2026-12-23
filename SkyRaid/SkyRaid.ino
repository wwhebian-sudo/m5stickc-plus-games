/*
 * SKY RAID —— 竖版弹幕射击（雷电型）
 * 硬件：M5StickC Plus（135x240 竖屏）+ Hat Mini JoyC（I2C 0x54, SDA=G0, SCL=G26）
 * 库：M5Unified / M5GFX / M5Hat-Mini-JoyC
 *
 * 操作
 *   摇杆   ：八方向移动战机（曲线+低通，带死区）
 *   按下摇杆：暂停 / 继续
 *   板载 A ：投炸弹（清屏 + 全屏伤害）；标题/结算页为开始
 *
 * 玩法
 *   - 自动开火；火力等级 1→4，越级弹道越宽（单发 / 双发 / 双侧斜射 / 五向）
 *   - 击毁敌机累计到本关指标后出 BOSS，BOSS 三阶段弹幕；击破过关，共 5 关
 *   - 掉落道具：P 火力 +1、S 护盾 6 秒、B 炸弹 +1、H 补一条命（稀有）
 *   - 连击：2.5 秒内连续击毁叠倍率（最高 x8），得分随倍率放大
 *   - 3 条命；被击中掉 1 命、火力降 1 级、连击清零，并有 2 秒无敌闪烁
 *
 * 说明：内置字体无中文，界面用英文；全屏 sprite 双缓冲，无闪屏。
 */

#include <M5Unified.h>
#include <M5HatMiniJoyC.h>

// ============================ 屏幕与场地 ============================
#define SW 135
#define SH 240
#define HUD_H 14
#define FIELD_TOP HUD_H

// ============================ 对象池 ============================
#define PB_MAX 20          // 玩家子弹
#define EB_MAX 56          // 敌弹
#define EN_MAX 12          // 敌机
#define PT_MAX 64          // 粒子
#define IT_MAX 4           // 道具
#define STAR_N 32          // 星点

// ============================ 参数 ============================
#define PLAYER_SPEED 2.55f
#define PLAYER_FIRE_MS 105
#define PLAYER_HIT_R 3.2f
#define INVINCIBLE_MS 2000
#define SHIELD_MS 6000
#define COMBO_MS 2500
#define STAGE_MAX 5
#define JOY_DEAD 8
#define SFX_GAP 25
#define FRAME_MS 16
#define JOY_Y_SIGN 1        // 若上推飞机下移，把这里改成 -1
#define REF_FRAME_MS 16.0f  // 速度参数的设计基准帧间隔，实际按 dt 缩放

// ============================ 配色 ============================
#define C_SPACE   M5.Display.color888(0x05, 0x07, 0x12)
#define C_HUD     M5.Display.color888(0x0D, 0x14, 0x24)
#define C_HUDLINE M5.Display.color888(0x24, 0x3A, 0x58)
#define C_BODY    M5.Display.color888(0x9C, 0xB4, 0xD8)
#define C_BODY_HI M5.Display.color888(0xE6, 0xF2, 0xFF)
#define C_WING    M5.Display.color888(0x3E, 0x6A, 0xB4)
#define C_WING_HI M5.Display.color888(0x63, 0xC8, 0xFF)
#define C_TAIL    M5.Display.color888(0x2A, 0x46, 0x78)
#define C_GLASS   M5.Display.color888(0x64, 0xEE, 0xFF)
#define C_FLAME   M5.Display.color888(0xFF, 0x8A, 0x2A)
#define C_FLAME2  M5.Display.color888(0xFF, 0xD8, 0x6A)

#define C_SHOT    M5.Display.color888(0x8A, 0xF0, 0xFF)
#define C_SHOT_HI WHITE
#define C_EB_SHOT M5.Display.color888(0xFF, 0x7A, 0x5A)
#define C_EB_AIM  M5.Display.color888(0xC8, 0x76, 0xFF)
#define C_EB_BIG  M5.Display.color888(0xFF, 0x5A, 0x9C)

#define C_E_SCOUT M5.Display.color888(0xE0, 0x5A, 0x8A)
#define C_E_WING  M5.Display.color888(0x4A, 0xD8, 0xC0)
#define C_E_TUR   M5.Display.color888(0xF0, 0x9A, 0x3C)
#define C_E_EYE   M5.Display.color888(0xFF, 0xF0, 0xA0)

#define C_BOSS    M5.Display.color888(0x6A, 0x4A, 0x9A)
#define C_BOSS_W  M5.Display.color888(0x4A, 0x30, 0x74)
#define C_BOSS_D  M5.Display.color888(0x2C, 0x1C, 0x44)
#define C_BOSS_HI M5.Display.color888(0xA8, 0x8A, 0xE0)
#define C_CORE    M5.Display.color888(0xFF, 0x4A, 0x6A)

#define C_I_POWER   M5.Display.color888(0x4B, 0xC8, 0x5E)
#define C_I_SHIELD  M5.Display.color888(0x4A, 0xC8, 0xF0)
#define C_I_BOMB    M5.Display.color888(0xF0, 0xC8, 0x3A)
#define C_I_LIFE    M5.Display.color888(0xF0, 0x6A, 0x9A)

// ============================ 状态/枚举 ============================
enum GState { ST_TITLE, ST_PLAY, ST_PAUSE, ST_OVER, ST_WIN };
enum EType  { E_SCOUT = 0, E_WING, E_TURRET, E_BOSS };
enum IType  { I_POWER = 0, I_SHIELD, I_BOMB, I_LIFE };

GState state = ST_TITLE;

// ============================ 对象 ============================
struct PBullet { bool on; float x, y, vx, vy; };
struct EBullet { bool on; float x, y, vx, vy; uint8_t kind; };
struct Enemy {
  bool on;
  float x, y, baseX, vx, vy;
  uint8_t type, phase, flash;
  int hp, maxHp;
  uint16_t t;          // 生命周期帧
  uint16_t fireT;      // 开火冷却
  uint16_t moveT;
};
struct Part { bool on; float x, y, vx, vy; uint8_t life, maxLife, kind; };
struct Drop { bool on; float x, y, vy; uint8_t type; };
struct Star { float x, y; uint8_t layer; };

struct JoyState { int x, y; bool btn; };

M5HatMiniJoyC joyc;
M5Canvas canvas(&M5.Display);
bool joycReady = false;

PBullet pbs[PB_MAX];
EBullet ebs[EB_MAX];
Enemy   ens[EN_MAX];
Part    pts[PT_MAX];
Drop    its[IT_MAX];
Star    stars[STAR_N];

// ============================ 运行数据 ============================
float px = SW / 2.0f, py = SH - 44;
float pvx = 0, pvy = 0;
uint8_t power = 1;
uint8_t lives = 3;
uint8_t bombs = 2;
int score = 0;
uint8_t combo = 0;
uint32_t comboUntil = 0;
uint32_t invUntil = 0;
uint32_t shieldUntil = 0;
uint32_t fireClock = 0;
uint32_t lastSfx = 0;
uint32_t shockUntil = 0;      // 白屏/红屏
uint8_t  shockKind = 0;       // 1 白 2 红

uint8_t stage = 1;
int killsNeed = 0;
int killed = 0;
bool bossAlive = false;
uint8_t bossPhase = 0;
uint32_t spawnClock = 0;
uint16_t spawnGap = 700;
uint32_t warnUntil = 0;       // BOSS 警告
uint32_t stageClearAt = 0;    // 过关过渡
bool stageClear = false;

bool prevBtn = false;
uint32_t frameClock = 0;
uint32_t lastFrameMs = 0;
float dtScale = 1.0f;      // 本帧相对设计帧的倍率，保证不同帧率下手感一致
uint32_t fpsClock = 0;
uint16_t fpsFrames = 0;
int dbgJoyX = 0, dbgJoyY = 0;

// ============================ 工具 ============================
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float frand() { return (float)random(0, 10000) / 10000.0f; }

bool circleHit(float ax, float ay, float ar, float bx, float by, float br) {
  float dx = ax - bx, dy = ay - by, r = ar + br;
  return dx * dx + dy * dy <= r * r;
}

// ============================ 音效 ============================
void sfx(uint16_t freq, uint16_t ms, uint8_t vol = 2) {
  uint32_t now = millis();
  if (now - lastSfx < SFX_GAP) return;
  lastSfx = now;
  M5.Speaker.setVolume(vol * 70);
  M5.Speaker.tone(freq, ms);
}
void sfxHit()    { sfx(1500, 18); }
void sfxBoom()   { sfx(260, 40); }
void sfxBossHit(){ sfx(900, 12); }
void sfxItem()   { sfx(1200, 55); delay(35); sfx(1700, 70); }
void sfxHurt()   { sfx(150, 220, 3); }
void sfxBomb()   { sfx(90, 260, 3); }
void sfxWarn()   { sfx(420, 90, 3); delay(80); sfx(420, 90, 3); }
void sfxClear()  { sfx(880, 90); delay(80); sfx(1180, 90); delay(80); sfx(1560, 180); }

// ============================ 星空 ============================
void initStars() {
  for (int i = 0; i < STAR_N; i++) {
    stars[i].x = frand() * SW;
    stars[i].y = frand() * SH;
    stars[i].layer = (uint8_t)random(0, 3);
  }
}

void updateStars() {
  for (int i = 0; i < STAR_N; i++) {
    float sp = (stars[i].layer == 0) ? 0.30f : (stars[i].layer == 1) ? 0.75f : 1.55f;
    stars[i].y += sp * dtScale;
    if (stars[i].y > SH + 4) {
      stars[i].y = -4;
      stars[i].x = frand() * SW;
      stars[i].layer = (uint8_t)random(0, 3);
    }
  }
}

void drawStars() {
  for (int i = 0; i < STAR_N; i++) {
    int x = (int)stars[i].x, y = (int)stars[i].y;
    if (stars[i].layer == 0) {
      canvas.drawPixel(x, y, M5.Display.color888(0x25, 0x30, 0x50));
    } else if (stars[i].layer == 1) {
      canvas.drawPixel(x, y, M5.Display.color888(0x55, 0x70, 0xA8));
      if (y > 1) canvas.drawPixel(x, y - 1, M5.Display.color888(0x33, 0x46, 0x6A));
    } else {
      canvas.drawFastVLine(x, y, 4, M5.Display.color888(0x9C, 0xC0, 0xFF));
      canvas.drawPixel(x, y, WHITE);
    }
  }
}

// ============================ 粒子 ============================
void spawnPart(float x, float y, float vx, float vy, uint8_t life, uint8_t kind) {
  for (int i = 0; i < PT_MAX; i++) {
    if (pts[i].on) continue;
    pts[i].on = true;
    pts[i].x = x; pts[i].y = y;
    pts[i].vx = vx; pts[i].vy = vy;
    pts[i].life = life; pts[i].maxLife = life;
    pts[i].kind = kind;
    return;
  }
}

void explode(float x, float y, uint8_t n, float spread) {
  for (int i = 0; i < n; i++) {
    float a = frand() * 6.2831f;
    float s = 0.25f + frand() * spread;
    spawnPart(x, y, cosf(a) * s, sinf(a) * s, (uint8_t)(8 + random(0, 12)), 0);
  }
}

void updateParts() {
  for (int i = 0; i < PT_MAX; i++) {
    Part &p = pts[i];
    if (!p.on) continue;
    p.x += p.vx * dtScale;
    p.y += p.vy * dtScale;
    p.vx *= 0.94f;
    p.vy *= 0.94f;
    if (p.life > 0) p.life--;
    if (p.life == 0) p.on = false;
  }
}

void drawParts() {
  for (int i = 0; i < PT_MAX; i++) {
    Part &p = pts[i];
    if (!p.on) continue;
    int t = p.life;
    int x = (int)p.x, y = (int)p.y;
    uint16_t c;
    if (t > 10)      c = WHITE;
    else if (t > 6)  c = M5.Display.color888(0xFF, 0xD0, 0x6A);
    else if (t > 3)  c = M5.Display.color888(0xFF, 0x7A, 0x2A);
    else             c = M5.Display.color888(0x8A, 0x2A, 0x1A);
    if (t > 8) canvas.fillRect(x - 1, y - 1, 2, 2, c);
    else       canvas.drawPixel(x, y, c);
  }
}

// ============================ 玩家 ============================
void drawPlayerShip(int cx, int cy) {
  bool blink = (millis() < invUntil) && ((millis() / 90) % 2 == 0);
  if (blink) return;

  // 尾焰（两段闪烁）
  int f = 3 + (int)((millis() / 45) % 3);
  canvas.fillTriangle(cx - 3, cy + 8, cx + 3, cy + 8, cx, cy + 8 + f, C_FLAME);
  canvas.fillTriangle(cx - 1, cy + 8, cx + 1, cy + 8, cx, cy + 6 + f, C_FLAME2);

  // 主翼
  canvas.fillTriangle(cx - 11, cy + 7, cx - 2, cy - 2, cx - 2, cy + 7, C_WING);
  canvas.fillTriangle(cx + 11, cy + 7, cx + 2, cy - 2, cx + 2, cy + 7, C_WING);
  // 翼尖灯
  canvas.fillRect(cx - 11, cy + 4, 2, 4, C_WING_HI);
  canvas.fillRect(cx + 9, cy + 4, 2, 4, C_WING_HI);
  // 尾翼
  canvas.fillTriangle(cx - 5, cy + 9, cx + 5, cy + 9, cx, cy + 4, C_TAIL);
  // 机身
  canvas.fillRect(cx - 2, cy - 9, 4, 17, C_BODY);
  canvas.fillRect(cx - 1, cy - 12, 2, 5, C_BODY_HI);
  // 座舱
  canvas.fillRect(cx - 1, cy - 6, 3, 6, C_GLASS);
  canvas.drawPixel(cx, cy - 6, WHITE);

  // 护盾环
  if (millis() < shieldUntil) {
    uint16_t sc = ((millis() / 70) % 2) ? M5.Display.color888(0x4A, 0xC8, 0xF0)
                                        : M5.Display.color888(0x9C, 0xE8, 0xFF);
    for (int a = 0; a < 16; a++) {
      float rad = a * 0.3927f;
      int x = cx + (int)(cosf(rad) * 13);
      int y = cy + (int)(sinf(rad) * 13);
      canvas.drawPixel(x, y, sc);
    }
  }
}

void firePlayer() {
  int cx = (int)px, cy = (int)py - 12;
  switch (power) {
    case 1:
      spawnShot(cx, cy, 0, -6.3f);
      break;
    case 2:
      spawnShot(cx - 3, cy, 0, -6.3f);
      spawnShot(cx + 3, cy, 0, -6.3f);
      break;
    case 3:
      spawnShot(cx - 3, cy, 0, -6.3f);
      spawnShot(cx + 3, cy, 0, -6.3f);
      spawnShot(cx - 6, cy + 2, -1.5f, -6.0f);
      spawnShot(cx + 6, cy + 2, 1.5f, -6.0f);
      break;
    default:
      spawnShot(cx, cy - 2, 0, -6.6f);
      spawnShot(cx - 5, cy, 0, -6.3f);
      spawnShot(cx + 5, cy, 0, -6.3f);
      spawnShot(cx - 8, cy + 3, -2.6f, -5.6f);
      spawnShot(cx + 8, cy + 3, 2.6f, -5.6f);
      break;
  }
}

void spawnShot(float x, float y, float vx, float vy) {
  for (int i = 0; i < PB_MAX; i++) {
    if (pbs[i].on) continue;
    pbs[i].on = true;
    pbs[i].x = x; pbs[i].y = y;
    pbs[i].vx = vx; pbs[i].vy = vy;
    return;
  }
}

void updatePlayerShots() {
  for (int i = 0; i < PB_MAX; i++) {
    if (!pbs[i].on) continue;
    pbs[i].x += pbs[i].vx * dtScale;
    pbs[i].y += pbs[i].vy * dtScale;
    if (pbs[i].y < FIELD_TOP - 4 || pbs[i].x < -4 || pbs[i].x > SW + 4) pbs[i].on = false;
  }
}

void drawPlayerShots() {
  for (int i = 0; i < PB_MAX; i++) {
    if (!pbs[i].on) continue;
    int x = (int)pbs[i].x, y = (int)pbs[i].y;
    canvas.drawFastVLine(x, y - 3, 6, C_SHOT);
    canvas.drawPixel(x, y - 4, C_SHOT_HI);
  }
}

// ============================ 敌弹 ============================
void spawnEB(float x, float y, float vx, float vy, uint8_t kind) {
  for (int i = 0; i < EB_MAX; i++) {
    if (ebs[i].on) continue;
    ebs[i].on = true;
    ebs[i].x = x; ebs[i].y = y;
    ebs[i].vx = vx; ebs[i].vy = vy;
    ebs[i].kind = kind;
    return;
  }
}

void aimAtPlayer(float x, float y, float speed, uint8_t kind) {
  float dx = px - x, dy = py - y;
  float d = sqrtf(dx * dx + dy * dy);
  if (d < 0.01f) { dx = 0; dy = 1; d = 1; }
  spawnEB(x, y, dx / d * speed, dy / d * speed, kind);
}

void updateEBullets() {
  for (int i = 0; i < EB_MAX; i++) {
    if (!ebs[i].on) continue;
    ebs[i].x += ebs[i].vx * dtScale;
    ebs[i].y += ebs[i].vy * dtScale;
    if (ebs[i].y > SH + 6 || ebs[i].y < FIELD_TOP - 12 || ebs[i].x < -8 || ebs[i].x > SW + 8) {
      ebs[i].on = false;
    }
  }
}

void drawEBullets() {
  for (int i = 0; i < EB_MAX; i++) {
    if (!ebs[i].on) continue;
    int x = (int)ebs[i].x, y = (int)ebs[i].y;
    uint16_t c = (ebs[i].kind == 1) ? C_EB_AIM : (ebs[i].kind == 2) ? C_EB_BIG : C_EB_SHOT;
    if (ebs[i].kind == 2) {
      canvas.fillCircle(x, y, 3, c);
      canvas.drawPixel(x, y, WHITE);
    } else {
      // 带拖尾的短弹
      canvas.drawLine(x, y, x - (int)(ebs[i].vx * 1.6f), y - (int)(ebs[i].vy * 1.6f), c);
      canvas.drawPixel(x, y, WHITE);
    }
  }
}

// ============================ 敌机 ============================
void drawScout(int cx, int cy, bool flash) {
  uint16_t b = flash ? WHITE : C_E_SCOUT;
  canvas.fillTriangle(cx - 6, cy - 5, cx + 6, cy - 5, cx, cy + 6, b);
  canvas.fillRect(cx - 1, cy - 6, 3, 7, flash ? WHITE : M5.Display.color888(0xFF, 0xA0, 0xC0));
  canvas.drawPixel(cx, cy, C_E_EYE);
}

void drawWing(int cx, int cy, bool flash) {
  uint16_t b = flash ? WHITE : C_E_WING;
  canvas.fillTriangle(cx - 9, cy - 2, cx, cy - 6, cx, cy + 5, b);
  canvas.fillTriangle(cx + 9, cy - 2, cx, cy - 6, cx, cy + 5, b);
  canvas.fillRect(cx - 2, cy - 7, 4, 12, flash ? WHITE : M5.Display.color888(0x9C, 0xF0, 0xE4));
  canvas.drawPixel(cx, cy + 1, C_E_EYE);
}

void drawTurret(int cx, int cy, bool flash) {
  uint16_t b = flash ? WHITE : C_E_TUR;
  canvas.fillRoundRect(cx - 8, cy - 7, 16, 13, 3, b);
  canvas.fillRect(cx - 6, cy - 4, 12, 2, flash ? WHITE : M5.Display.color888(0xFF, 0xD0, 0x92));
  canvas.fillRect(cx - 2, cy + 5, 4, 4, M5.Display.color888(0x6A, 0x36, 0x14));
  canvas.fillCircle(cx, cy, 2, C_E_EYE);
}

void drawBoss(Enemy &e) {
  int cx = (int)e.x, cy = (int)e.y;
  int w = 86, h = 38;
  int l = cx - w / 2, t = cy - h / 2;
  bool flash = e.flash > 0;

  // 侧翼
  canvas.fillTriangle(l, t + 14, l + 28, t + 2, l + 28, t + 32, flash ? WHITE : C_BOSS_W);
  canvas.fillTriangle(l + w, t + 14, l + w - 28, t + 2, l + w - 28, t + 32, flash ? WHITE : C_BOSS_W);
  // 主体
  canvas.fillRoundRect(l + 20, t + 5, 46, 27, 5, flash ? WHITE : C_BOSS);
  // 顶部装甲线
  canvas.drawFastHLine(l + 24, t + 9, 38, C_BOSS_HI);
  canvas.drawFastHLine(l + 24, t + 11, 38, C_BOSS_HI);
  // 炮口
  canvas.fillRect(l + 6, t + 24, 9, 11, C_BOSS_D);
  canvas.fillRect(l + w - 15, t + 24, 9, 11, C_BOSS_D);
  canvas.fillRect(l + 8, t + 30, 5, 5, C_EB_SHOT);
  canvas.fillRect(l + w - 13, t + 30, 5, 5, C_EB_SHOT);
  // 核心
  uint16_t core = (e.phase == 0) ? M5.Display.color888(0xFF, 0x6A, 0x4A)
                : (e.phase == 1) ? M5.Display.color888(0xFF, 0xC0, 0x3A)
                                 : M5.Display.color888(0xFF, 0x2A, 0x5A);
  if (!flash) {
    canvas.fillCircle(cx, cy, 8, core);
    canvas.fillCircle(cx, cy, 5, M5.Display.color888(0xFF, 0xF0, 0xC8));
    canvas.fillCircle(cx, cy, 2, WHITE);
    // 核心外环
    for (int a = 0; a < 12; a++) {
      float rad = a * 0.5236f + millis() / 300.0f;
      canvas.drawPixel(cx + (int)(cosf(rad) * 11), cy + (int)(sinf(rad) * 8), core);
    }
  }
}

void drawEnemy(Enemy &e) {
  int cx = (int)e.x, cy = (int)e.y;
  bool flash = e.flash > 0;
  switch (e.type) {
    case E_SCOUT:  drawScout(cx, cy, flash); break;
    case E_WING:   drawWing(cx, cy, flash); break;
    case E_TURRET: drawTurret(cx, cy, flash); break;
    case E_BOSS:   drawBoss(e); break;
  }
}

Enemy *newEnemy() {
  for (int i = 0; i < EN_MAX; i++) {
    if (!ens[i].on) {
      ens[i] = Enemy();
      ens[i].on = true;
      return &ens[i];
    }
  }
  return nullptr;
}

void spawnEnemy(uint8_t type) {
  Enemy *e = newEnemy();
  if (!e) return;
  e->type = type;
  e->t = 0;
  e->fireT = 40 + random(0, 60);
  e->moveT = 0;
  e->flash = 0;

  float diff = 1.0f + (stage - 1) * 0.10f;   // 关卡速度系数

  if (type == E_SCOUT) {
    e->x = 16 + frand() * (SW - 32);
    e->y = FIELD_TOP - 10;
    e->baseX = e->x;
    e->vx = (frand() - 0.5f) * 0.4f;
    e->vy = 1.30f * diff;
    e->hp = e->maxHp = 2;
  } else if (type == E_WING) {
    e->x = 24 + frand() * (SW - 48);
    e->y = FIELD_TOP - 10;
    e->baseX = e->x;
    e->vx = 0;
    e->vy = 0.82f * diff;
    e->hp = e->maxHp = 3;
  } else {  // TURRET
    e->x = 24 + frand() * (SW - 48);
    e->y = FIELD_TOP - 14;
    e->baseX = e->x;
    e->vx = (frand() < 0.5f ? -1 : 1) * 0.55f;
    e->vy = 0.9f * diff;
    e->hp = e->maxHp = 6;
  }
}

void spawnBoss() {
  Enemy *e = newEnemy();
  if (!e) return;
  e->type = E_BOSS;
  e->x = SW / 2.0f;
  e->y = FIELD_TOP - 30;
  e->baseX = SW / 2.0f;
  e->vx = 0.85f;
  e->vy = 1.0f;
  e->hp = e->maxHp = 70 + (int)(stage - 1) * 28;
  e->phase = 0;
  e->t = 0;
  e->fireT = 70;
  e->moveT = 0;
  e->flash = 0;
  bossAlive = true;
  bossPhase = 0;
}

void enemyFire(Enemy &e) {
  float diff = 1.0f + (stage - 1) * 0.08f;
  switch (e.type) {
    case E_SCOUT:
      spawnEB(e.x, e.y + 8, 0, 2.0f * diff, 0);
      break;
    case E_WING: {
      // 三发扇形，中间一发瞄准
      aimAtPlayer(e.x, e.y + 8, 1.95f * diff, 1);
      float base = atan2f(py - e.y, px - e.x);
      for (int k = -1; k <= 1; k += 2) {
        float a = base + k * 0.34f;
        spawnEB(e.x, e.y + 8, cosf(a) * 1.75f * diff, sinf(a) * 1.75f * diff, 1);
      }
      break;
    }
    case E_TURRET: {
      // 五发扇形
      float base = atan2f(py - e.y, px - e.x);
      for (int k = -2; k <= 2; k++) {
        float a = base + k * 0.20f;
        spawnEB(e.x, e.y + 8, cosf(a) * 1.9f * diff, sinf(a) * 1.9f * diff, 0);
      }
      break;
    }
    case E_BOSS: {
      float ratio = (float)e.hp / (float)e.maxHp;
      if (ratio > 0.66f) {
        // 阶段 0：双炮口瞄准三连
        for (int side = -1; side <= 1; side += 2) {
          float gx = e.x + side * 34, gy = e.y + 16;
          float base = atan2f(py - gy, px - gx);
          for (int k = -1; k <= 1; k++) {
            float a = base + k * 0.16f;
            spawnEB(gx, gy, cosf(a) * 2.05f, sinf(a) * 2.05f, 1);
          }
        }
      } else if (ratio > 0.33f) {
        // 阶段 1：12 发环形（旋转偏移）
        float off = fmodf(e.t * 0.055f, 0.5236f);
        for (int k = 0; k < 12; k++) {
          float a = k * 0.5236f + off;
          spawnEB(e.x, e.y + 4, cosf(a) * 1.75f, sinf(a) * 1.75f, 0);
        }
      } else {
        // 阶段 2：环形 + 瞄准追击
        float off = fmodf(e.t * 0.075f, 0.5236f);
        for (int k = 0; k < 8; k++) {
          float a = k * 0.7854f + off;
          spawnEB(e.x, e.y + 4, cosf(a) * 1.95f, sinf(a) * 1.95f, 2);
        }
        aimAtPlayer(e.x, e.y + 12, 2.5f, 1);
        for (int side = -1; side <= 1; side += 2) {
          float gx = e.x + side * 34, gy = e.y + 16;
          aimAtPlayer(gx, gy, 2.35f, 1);
        }
      }
      break;
    }
  }
}

void damageEnemy(Enemy &e, int dmg) {
  e.hp -= dmg;
  e.flash = 4;
  if (e.hp > 0) {
    if (e.type == E_BOSS) { sfxBossHit(); }
    else sfxHit();
    return;
  }

  // 击毁
  e.on = false;
  killed++;

  int base = 0;
  switch (e.type) {
    case E_SCOUT:  base = 60; break;
    case E_WING:   base = 90; break;
    case E_TURRET: base = 150; break;
    case E_BOSS:   base = 2000; break;
  }

  // 连击
  uint32_t now = millis();
  if (now > comboUntil) combo = 0;
  if (combo < 8) combo++;
  comboUntil = now + COMBO_MS;
  score += base * combo;

  if (e.type == E_BOSS) {
    explode(e.x, e.y, 26, 3.0f);
    shockKind = 1;
    shockUntil = now + 140;
    bossAlive = false;
    sfxClear();
    stageClear = true;
    stageClearAt = now + 1500;
    // BOSS 必掉两件
    for (int k = 0; k < 2; k++) {
      Drop *d = nullptr;
      for (int i = 0; i < IT_MAX; i++) if (!its[i].on) { d = &its[i]; break; }
      if (!d) break;
      d->on = true;
      d->x = e.x + (k == 0 ? -18 : 18);
      d->y = e.y;
      d->vy = 1.0f;
      d->type = (k == 0) ? I_POWER : I_BOMB;
    }
  } else {
    explode(e.x, e.y, 9, 2.0f);
    sfxBoom();
    // 掉落判定
    if (random(0, 100) < 17) {
      for (int i = 0; i < IT_MAX; i++) {
        if (its[i].on) continue;
        its[i].on = true;
        its[i].x = e.x;
        its[i].y = e.y;
        its[i].vy = 0.95f;
        int r = random(0, 100);
        its[i].type = (r < 42) ? I_POWER : (r < 72) ? I_SHIELD : (r < 92) ? I_BOMB : I_LIFE;
        break;
      }
    }
  }
}

void updateEnemies() {
  for (int i = 0; i < EN_MAX; i++) {
    Enemy &e = ens[i];
    if (!e.on) continue;
    e.t++;
    if (e.flash > 0) e.flash--;

    if (e.type == E_SCOUT) {
      e.y += e.vy * dtScale;
      e.x += e.vx * dtScale;
    } else if (e.type == E_WING) {
      e.y += e.vy * dtScale;
      e.x = e.baseX + sinf(e.t * 0.055f) * 20.0f;
      e.x = clampf(e.x, 10, SW - 10);
    } else if (e.type == E_TURRET) {
      if (e.y < 54) e.y += e.vy * dtScale;
      else {
        e.x += e.vx * dtScale;
        if (e.x < 20 || e.x > SW - 20) e.vx = -e.vx;
      }
    } else {  // BOSS
      if (e.y < FIELD_TOP + 34) {
        e.y += e.vy * dtScale;
      } else {
        e.x += e.vx * dtScale;
        if (e.x < 52) { e.x = 52; e.vx = fabsf(e.vx); }
        if (e.x > SW - 52) { e.x = SW - 52; e.vx = -fabsf(e.vx); }
        e.y = FIELD_TOP + 34 + sinf(e.t * 0.03f) * 6.0f;
      }
      float ratio = (float)e.hp / (float)e.maxHp;
      e.phase = (ratio > 0.66f) ? 0 : (ratio > 0.33f) ? 1 : 2;
      bossPhase = e.phase;
    }

    // 开火
    if (e.fireT > 0) e.fireT--;
    else {
      if (e.y > FIELD_TOP + 6 && e.y < SH - 20) {
        enemyFire(e);
      }
      uint16_t baseGap;
      if (e.type == E_SCOUT)       baseGap = 150 - stage * 8;
      else if (e.type == E_WING)   baseGap = 120 - stage * 7;
      else if (e.type == E_TURRET) baseGap = 95 - stage * 6;
      else {
        if (e.phase == 0)      baseGap = 78 - stage * 6;
        else if (e.phase == 1) baseGap = 62 - stage * 5;
        else                   baseGap = 46 - stage * 4;
      }
      e.fireT = (uint16_t)constrain((int)baseGap + (int)random(-12, 12), 24, 400);
    }

    // 出屏回收
    if (e.y > SH + 22) e.on = false;
    if (e.x < -30 || e.x > SW + 30) e.on = false;
  }
}

// ============================ 道具 ============================
void drawDrop(Drop &d) {
  int x = (int)d.x, y = (int)d.y;
  uint16_t c = (d.type == I_POWER) ? C_I_POWER : (d.type == I_SHIELD) ? C_I_SHIELD
             : (d.type == I_BOMB) ? C_I_BOMB : C_I_LIFE;
  // 菱形
  canvas.fillTriangle(x, y - 6, x - 6, y, x + 6, y, c);
  canvas.fillTriangle(x, y + 6, x - 6, y, x + 6, y, c);
  canvas.drawRect(x - 6, y - 1, 13, 2, c);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(BLACK, c);
  const char *lbl = (d.type == I_POWER) ? "P" : (d.type == I_SHIELD) ? "S" : (d.type == I_BOMB) ? "B" : "H";
  canvas.drawString(lbl, x, y + 1);
}

void updateDrops() {
  for (int i = 0; i < IT_MAX; i++) {
    Drop &d = its[i];
    if (!d.on) continue;
    d.y += d.vy * dtScale;
    if (d.y > SH + 8) { d.on = false; continue; }

    // 吸附判定
    if (circleHit(d.x, d.y, 8, px, py, 11)) {
      d.on = false;
      sfxItem();
      switch (d.type) {
        case I_POWER:
          if (power < 4) power++;
          else score += 200;
          break;
        case I_SHIELD: shieldUntil = millis() + SHIELD_MS; break;
        case I_BOMB:   if (bombs < 5) bombs++; else score += 150; break;
        case I_LIFE:   if (lives < 5) lives++; else score += 400; break;
      }
    }
  }
}

// ============================ 玩家受击/炸弹 ============================
void hurtPlayer() {
  uint32_t now = millis();
  if (now < invUntil) return;
  if (now < shieldUntil) { shieldUntil = 0; invUntil = now + 700; sfxHurt(); return; }

  explode(px, py, 16, 2.4f);
  lives--;
  combo = 0;
  if (power > 1) power--;
  invUntil = now + INVINCIBLE_MS;
  shockKind = 2;
  shockUntil = now + 120;
  sfxHurt();

  if (lives == 0) {
    state = ST_OVER;
    sfx(120, 400, 3);
  }
}

void useBomb() {
  if (bombs == 0) return;
  bombs--;
  shockKind = 1;
  shockUntil = millis() + 160;
  sfxBomb();
  // 敌弹转粒子
  for (int i = 0; i < EB_MAX; i++) {
    if (!ebs[i].on) continue;
    spawnPart(ebs[i].x, ebs[i].y, (frand() - 0.5f) * 1.2f, -0.4f - frand() * 0.8f, 12, 0);
    ebs[i].on = false;
  }
  // 全屏伤害
  for (int i = 0; i < EN_MAX; i++) {
    if (!ens[i].on) continue;
    damageEnemy(ens[i], 10);
  }
}

// ============================ 关卡 ============================
void startStage(uint8_t n) {
  stage = n;
  killed = 0;
  killsNeed = 10 + n * 4;
  bossAlive = false;
  stageClear = false;
  spawnGap = (uint16_t)constrain(760 - n * 70, 300, 900);
  spawnClock = millis() + 600;
  warnUntil = 0;
  for (int i = 0; i < EN_MAX; i++) ens[i].on = false;
  for (int i = 0; i < EB_MAX; i++) ebs[i].on = false;
  px = SW / 2.0f;
  py = SH - 44;
  pvx = pvy = 0;
}

void resetGame() {
  score = 0;
  lives = 3;
  bombs = 2;
  power = 1;
  combo = 0;
  invUntil = millis() + 1200;
  shieldUntil = 0;
  state = ST_PLAY;
  for (int i = 0; i < PB_MAX; i++) pbs[i].on = false;
  for (int i = 0; i < PT_MAX; i++) pts[i].on = false;
  for (int i = 0; i < IT_MAX; i++) its[i].on = false;
  startStage(1);
}

void updateStageFlow() {
  uint32_t now = millis();

  if (stageClear) {
    if ((int32_t)(now - stageClearAt) >= 0) {
      if (stage >= STAGE_MAX) {
        state = ST_WIN;
        sfxClear();
      } else {
        startStage(stage + 1);
      }
    }
    return;
  }

  if (!bossAlive) {
    // 达标且场上无普通敌机 → 出 BOSS
    bool anyNormal = false;
    for (int i = 0; i < EN_MAX; i++) {
      if (ens[i].on && ens[i].type != E_BOSS) { anyNormal = true; break; }
    }
    if (killed >= killsNeed && !anyNormal) {
      if (warnUntil == 0) {
        warnUntil = now + 1400;
        sfxWarn();
      } else if ((int32_t)(now - warnUntil) >= 0) {
        spawnBoss();
        warnUntil = 0;
      }
      return;
    }
    // 常规刷怪
    if ((int32_t)(now - spawnClock) >= 0) {
      int r = random(0, 100);
      uint8_t t;
      if (stage == 1) t = (r < 70) ? E_SCOUT : E_WING;
      else if (stage == 2) t = (r < 50) ? E_SCOUT : (r < 85) ? E_WING : E_TURRET;
      else t = (r < 38) ? E_SCOUT : (r < 72) ? E_WING : E_TURRET;
      spawnEnemy(t);
      spawnClock = now + spawnGap / 2 + random(0, spawnGap / 2);
    }
  }
}

// ============================ 碰撞 ============================
void checkCollisions() {
  // 玩家子弹 → 敌机
  for (int i = 0; i < PB_MAX; i++) {
    if (!pbs[i].on) continue;
    for (int j = 0; j < EN_MAX; j++) {
      Enemy &e = ens[j];
      if (!e.on) continue;
      float r = (e.type == E_SCOUT) ? 7.0f : (e.type == E_WING) ? 8.0f
              : (e.type == E_TURRET) ? 8.5f : 26.0f;
      if (!circleHit(pbs[i].x, pbs[i].y, 2.0f, e.x, e.y, r)) continue;
      pbs[i].on = false;
      // 命中火花
      spawnPart(pbs[i].x, pbs[i].y - 2, (frand() - 0.5f) * 0.8f, -0.6f, 6, 0);
      damageEnemy(e, 1);
      break;
    }
  }

  // 敌弹 → 玩家
  if (millis() >= invUntil) {
    for (int i = 0; i < EB_MAX; i++) {
      if (!ebs[i].on) continue;
      float r = (ebs[i].kind == 2) ? 3.5f : 2.0f;
      if (circleHit(ebs[i].x, ebs[i].y, r, px, py, PLAYER_HIT_R)) {
        ebs[i].on = false;
        hurtPlayer();
        break;
      }
    }
  }

  // 敌机本体 → 玩家
  if (millis() >= invUntil) {
    for (int j = 0; j < EN_MAX; j++) {
      Enemy &e = ens[j];
      if (!e.on) continue;
      float r = (e.type == E_SCOUT) ? 6.0f : (e.type == E_WING) ? 7.0f
              : (e.type == E_TURRET) ? 7.5f : 24.0f;
      if (circleHit(e.x, e.y, r, px, py, PLAYER_HIT_R + 1.0f)) {
        hurtPlayer();
        if (e.type != E_BOSS) damageEnemy(e, 3);
        break;
      }
    }
  }
}

// ============================ 更新总入口 ============================
void updatePlaying(JoyState &j) {
  // 移动
  float nx = j.x / 127.0f, ny = j.y / 127.0f;
  float cx = copysignf(powf(fabsf(nx), 0.72f), nx);
  float cy = copysignf(powf(fabsf(ny), 0.72f), ny);
  float k = 1.0f - powf(1.0f - 0.55f, dtScale);   // 与帧率无关的指数平滑
  pvx += (cx * PLAYER_SPEED - pvx) * k;
  pvy += (cy * PLAYER_SPEED - pvy) * k;
  px += pvx * dtScale;
  py -= JOY_Y_SIGN * pvy * dtScale;
  px = clampf(px, 12, SW - 12);
  py = clampf(py, FIELD_TOP + 16, SH - 10);

  // 自动开火
  uint32_t now = millis();
  if (now - fireClock >= PLAYER_FIRE_MS) {
    fireClock = now;
    firePlayer();
  }

  updatePlayerShots();
  updateEBullets();
  updateEnemies();
  updateDrops();
  updateParts();
  updateStars();
  checkCollisions();
  updateStageFlow();

  // 尾流
  if ((now / 40) % 2 == 0) {
    spawnPart(px + (frand() - 0.5f) * 2, py + 10, (frand() - 0.5f) * 0.4f, 1.1f, 8, 0);
  }
}

// ============================ HUD 与画面 ============================
void drawHUD() {
  canvas.fillRect(0, 0, SW, HUD_H, C_HUD);
  canvas.drawFastHLine(0, HUD_H - 1, SW, C_HUDLINE);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  canvas.setTextColor(WHITE, C_HUD);
  canvas.setCursor(3, 3);
  canvas.printf("%05d", score % 100000);

  // 命
  for (int i = 0; i < 3; i++) {
    int x = 44 + i * 7, y = 4;
    uint16_t c = (i < lives) ? C_WING_HI : M5.Display.color888(0x2A, 0x34, 0x48);
    canvas.fillTriangle(x, y + 6, x + 5, y + 6, x + 2, y, c);
  }
  // 炸弹
  canvas.setTextColor(C_I_BOMB, C_HUD);
  canvas.setCursor(68, 3);
  canvas.printf("B%d", bombs);

  // 火力
  canvas.setTextColor(C_I_POWER, C_HUD);
  canvas.setCursor(88, 3);
  canvas.printf("P%d", power);

  // 关卡
  canvas.setTextDatum(top_right);
  canvas.setTextColor(M5.Display.color888(0xA8, 0xC0, 0xE0), C_HUD);
  canvas.setCursor(SW - 3, 3);
  canvas.printf("L%d", stage);
}

void drawBossBar() {
  for (int i = 0; i < EN_MAX; i++) {
    if (!ens[i].on || ens[i].type != E_BOSS) continue;
    int w = SW - 8;
    int filled = (int)((float)w * ens[i].hp / ens[i].maxHp);
    canvas.fillRect(4, HUD_H + 1, w, 3, M5.Display.color888(0x4A, 0x18, 0x28));
    canvas.fillRect(4, HUD_H + 1, filled, 3, M5.Display.color888(0xFF, 0x44, 0x66));
    break;
  }
}

void drawCombo() {
  if (combo < 2) return;
  if (millis() > comboUntil) return;
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(top_right);
  uint16_t c = (combo >= 6) ? M5.Display.color888(0xFF, 0xC0, 0x3A)
             : (combo >= 4) ? M5.Display.color888(0x9C, 0xE0, 0x6A)
                            : M5.Display.color888(0x9C, 0xC8, 0xFF);
  canvas.setTextColor(c, C_SPACE);
  canvas.setCursor(SW - 4, 24);
  canvas.printf("x%d", combo);
}

void drawWarn() {
  if (warnUntil == 0) return;
  if ((millis() / 160) % 2) return;
  canvas.fillRect(0, SH / 2 - 18, SW, 26, M5.Display.color888(0x50, 0x0A, 0x14));
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(M5.Display.color888(0xFF, 0x5A, 0x6A), M5.Display.color888(0x50, 0x0A, 0x14));
  canvas.drawString("WARNING", SW / 2, SH / 2 - 5);
}

void drawStageClear() {
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(middle_center);
  canvas.fillRect(0, SH / 2 - 26, SW, 22, C_SPACE);
  canvas.setTextColor(M5.Display.color888(0x7C, 0xF0, 0xA8), C_SPACE);
  canvas.printf("STAGE %d CLEAR", stage);
}

void overlayShock() {
  if (millis() > shockUntil) return;
  uint16_t c = (shockKind == 2) ? M5.Display.color888(0xFF, 0x30, 0x40) : WHITE;
  // 隔行铺色：像素风闪屏，不阻塞
  for (int y = 0; y < SH; y += 2) canvas.drawFastHLine(0, y, SW, c);
}

void textMono(const char *s, int y, uint16_t fg, uint16_t bg) {
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(fg, bg);
  canvas.drawString(s, SW / 2, y);
}

void textMono(const char *s, int y, uint16_t fg) { textMono(s, y, fg, C_SPACE); }

void drawTitle() {
  updateStars();
  canvas.fillScreen(C_SPACE);
  drawStars();

  // 装饰敌机
  int yy = (int)((millis() / 22) % (SH + 60)) - 30;
  drawScout(30, yy, false);
  drawWing(SW - 28, (yy * 7 / 5) % (SH + 60) - 20, false);

  // 标题
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(M5.Display.color888(0x63, 0xC8, 0xFF), C_SPACE);
  canvas.drawString("SKY", SW / 2, 62);
  canvas.drawString("RAID", SW / 2, 90);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(M5.Display.color888(0x88, 0xA0, 0xC0), C_SPACE);
  canvas.drawString("VERTICAL SHOOTER", SW / 2, 112);

  // 小飞机展示
  drawPlayerShip(SW / 2, 150);

  if ((millis() / 380) % 2 == 0) {
    textMono("PRESS A", 196, WHITE);
  }
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(M5.Display.color888(0x60, 0x74, 0x94), C_SPACE);
  canvas.drawString("JOY: MOVE   A: BOMB", SW / 2, 216);
  canvas.drawString("BEST 00000", SW / 2, 228);
}

void drawPause() {
  for (int y = 0; y < SH; y += 2) canvas.drawFastHLine(0, y, SW, 0x0000);
  canvas.fillRect(0, SH / 2 - 26, SW, 52, C_HUD);
  canvas.drawRect(0, SH / 2 - 26, SW, 52, C_HUDLINE);
  textMono("PAUSED", SH / 2 - 8, WHITE, C_HUD);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(M5.Display.color888(0x90, 0xA8, 0xC8), C_HUD);
  canvas.drawString("PUSH STICK TO RESUME", SW / 2, SH / 2 + 12);
}

void drawOver() {
  for (int y = 0; y < SH; y += 2) canvas.drawFastHLine(0, y, SW, 0x0000);
  canvas.fillRect(0, 54, SW, 118, C_HUD);
  canvas.drawRect(0, 54, SW, 118, C_HUDLINE);
  textMono("GAME OVER", 76, M5.Display.color888(0xFF, 0x6A, 0x7A), C_HUD);
  canvas.setFont(&fonts::FreeMonoBold9pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(WHITE, C_HUD);
  canvas.setCursor(0, 0);
  char b1[24], b2[24];
  snprintf(b1, sizeof(b1), "SCORE %05d", score);
  snprintf(b2, sizeof(b2), "STAGE %d", stage);
  textMono(b1, 102, WHITE, C_HUD);
  textMono(b2, 124, M5.Display.color888(0xA8, 0xC0, 0xE0), C_HUD);
  if ((millis() / 380) % 2 == 0) textMono("PRESS A", 158, M5.Display.color888(0x7C, 0xF0, 0xA8), C_HUD);
}

void drawWin() {
  for (int y = 0; y < SH; y += 2) canvas.drawFastHLine(0, y, SW, 0x0000);
  canvas.fillRect(0, 46, SW, 130, C_HUD);
  canvas.drawRect(0, 46, SW, 130, C_HUDLINE);
  textMono("MISSION", 70, M5.Display.color888(0x7C, 0xF0, 0xA8), C_HUD);
  textMono("COMPLETE", 92, M5.Display.color888(0x7C, 0xF0, 0xA8), C_HUD);
  char b1[24];
  snprintf(b1, sizeof(b1), "SCORE %05d", score);
  textMono(b1, 120, WHITE, C_HUD);
  textMono("5 STAGES CLEARED", 140, M5.Display.color888(0xA8, 0xC0, 0xE0), C_HUD);
  if ((millis() / 380) % 2 == 0) textMono("PRESS A", 166, WHITE, C_HUD);
}

void drawPlaying() {
  canvas.fillScreen(C_SPACE);
  drawStars();

  for (int i = 0; i < EN_MAX; i++) if (ens[i].on) drawEnemy(ens[i]);
  drawEBullets();
  drawPlayerShots();
  for (int i = 0; i < IT_MAX; i++) if (its[i].on) drawDrop(its[i]);
  drawPlayerShip((int)px, (int)py);
  drawParts();

  drawHUD();
  drawBossBar();
  drawCombo();
  drawWarn();
  if (stageClear) drawStageClear();
  overlayShock();
}

// ============================ 摇杆 ============================
JoyState readJoy() {
  JoyState j;
  j.x = 0; j.y = 0; j.btn = false;
  if (!joycReady) return j;
  // _8bit 返回有符号补码：必须强转 int8_t，否则负半轴被当成 128~255
  int8_t ax = (int8_t)(uint8_t)joyc.getPOSValue(POS_X, _8bit);
  int8_t ay = (int8_t)(uint8_t)joyc.getPOSValue(POS_Y, _8bit);
  int ix = (int)ax, iy = (int)ay;
  if (abs(ix) < JOY_DEAD) ix = 0;
  if (abs(iy) < JOY_DEAD) iy = 0;
  j.x = clampi(ix, -127, 127);
  j.y = clampi(iy, -127, 127);
  j.btn = joyc.getButtonStatus();
  return j;
}

void setLed(uint32_t rgb) {
  if (joycReady) joyc.setLEDColor(rgb);
}

// ============================ setup / loop ============================
void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.fillScreen(BLACK);
  Serial.begin(115200);

  canvas.createSprite(SW, SH);
  canvas.fillScreen(C_SPACE);

  for (int i = 0; i < 20 && !joycReady; i++) {
    joycReady = joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL);
    if (!joycReady) delay(100);
  }

  randomSeed(esp_random());
  initStars();
  setLed(0x3355FF);
  Serial.printf("\nSKY RAID boot ok, joyc=%d\n", (int)joycReady);
}

void loop() {
  M5.update();
  uint32_t now = millis();
  if (now - frameClock < FRAME_MS) return;
  frameClock = now;

  // 帧时间倍率：保证 30fps / 45fps 下运动速度与手感一致
  if (lastFrameMs != 0) {
    dtScale = (float)(now - lastFrameMs) / REF_FRAME_MS;
    dtScale = constrain(dtScale, 0.45f, 2.6f);
  }
  lastFrameMs = now;

  // FPS 统计（串口）
  fpsFrames++;
  if (now - fpsClock >= 1000) {
    int ne = 0, nb = 0, np = 0;
    for (int i = 0; i < EN_MAX; i++) if (ens[i].on) ne++;
    for (int i = 0; i < EB_MAX; i++) if (ebs[i].on) nb++;
    for (int i = 0; i < PT_MAX; i++) if (pts[i].on) np++;
    Serial.printf("fps=%u en=%d eb=%d part=%d stage=%u joy=%d,%d\n",
                  (unsigned)fpsFrames, ne, nb, np, (unsigned)stage, dbgJoyX, dbgJoyY);
    fpsFrames = 0;
    fpsClock = now;
  }

  JoyState j = readJoy();
  dbgJoyX = j.x; dbgJoyY = j.y;

  // 摇杆按下：暂停 / 继续
  if (j.btn && !prevBtn) {
    if (state == ST_PLAY) {
      state = ST_PAUSE;
      setLed(0xFFAA00);
    } else if (state == ST_PAUSE) {
      state = ST_PLAY;
      setLed(0x22FF66);
    }
  }
  prevBtn = j.btn;

  // 板载 A
  if (M5.BtnA.wasPressed()) {
    if (state == ST_TITLE) {
      resetGame();
      setLed(0x22FF66);
    } else if (state == ST_OVER || state == ST_WIN) {
      state = ST_TITLE;
      setLed(0x3355FF);
    } else if (state == ST_PLAY) {
      useBomb();
    } else if (state == ST_PAUSE) {
      state = ST_PLAY;
      setLed(0x22FF66);
    }
  }

  switch (state) {
    case ST_TITLE:
      drawTitle();
      break;
    case ST_PLAY:
      updatePlaying(j);
      drawPlaying();
      break;
    case ST_PAUSE:
      drawPlaying();
      drawPause();
      break;
    case ST_OVER:
      drawOver();
      break;
    case ST_WIN:
      drawWin();
      break;
  }

  canvas.pushSprite(0, 0);
}
