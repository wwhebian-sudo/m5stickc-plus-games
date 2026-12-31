<!-- en-overview-added -->
> **English Overview** · *Full Chinese documentation is preserved below.*

# m5stickc-plus-games

Collection of 7 single-file joystick mini-games for **M5StickC Plus + Hat Mini JoyC**.

- **Hardware / Platform**: M5StickC Plus + Hat Mini JoyC
- **Author**: [Hebian (`wwhebian-sudo`)](https://github.com/wwhebian-sudo)

---

# M5StickC Plus 小游戏合集

给 **M5StickC Plus + Hat Mini JoyC 摇杆**（也就是 StackChan 官方遥控器的组合）写的 7 个单文件小游戏。每个游戏都是独立的 Arduino sketch（`<名字>/<名字>.ino`），直接打开就能编译烧录。

屏幕 135×240，摇杆走 I2C（Hat Mini JoyC，默认 0x54），全部用 M5Unified + M5GFX 驱动，无外部素材、无网络、无字库依赖（英文界面）。

| 游戏 | 方向 | 一句话 |
|---|---|---|
| [PipeRun](PipeRun/) | 横屏 240×135 | 像素平台跳跃，8 关 + BOSS |
| [BombRaid](BombRaid/) | 竖屏 135×240 | 炸弹人，连锁爆炸 + 4 种道具 + 10 关 |
| [SkyRaid](SkyRaid/) | 竖屏 135×240 | 竖版弹幕射击（雷电型），5 关 + 三阶段 BOSS |
| [TankRaid](TankRaid/) | 竖屏 135×240 | 俯视坦克大战，砖墙可破 + 基地守卫 + 5 种道具 |
| [ClawMachine](ClawMachine/) | 竖屏 135×240 | 2.5D 抓娃娃机，20 只毛绒 |
| [Tetris](Tetris/) | 竖屏 135×240 | NEON TETRIS：7-bag / Hold / Ghost / 连击 |
| [Breakout](Breakout/) | 竖屏 135×240 | 像素格墙弹球（PixelBreak），多球分裂道具 |

每个子目录下都有一张 `preview.png` 效果图。

---

## 硬件与依赖

- **主控**：M5StickC Plus（ESP32，4 MB Flash）
- **输入**：M5Stack Hat Mini JoyC（插在 HAT 口上；代码里 `joyc.begin(&Wire, MiniJoyC_ADDR, 0, 26, 100000UL)`）
- **库**（Arduino IDE 库管理器安装）：
  - `M5Unified`（自带 M5GFX）
  - `M5Hat-Mini-JoyC`（头文件 `M5HatMiniJoyC.h`）
- **开发板**：M5StickC Plus（FQBN `m5stack:esp32:m5stack_stickc_plus`）
- 无摇杆也能起，但只能看标题画面——这些游戏都是为摇杆设计的。

## 编译 / 烧录

Arduino IDE：打开对应 `<游戏>/<游戏>.ino`，选好板子和端口，上传。

命令行（arduino-cli）：

```bash
arduino-cli compile --fqbn m5stack:esp32:m5stack_stickc_plus PipeRun
arduino-cli upload  --fqbn m5stack:esp32:m5stack_stickc_plus -p COM7 PipeRun
```

## 操作速查

### PipeRun — 像素平台跳跃

| 输入 | 作用 |
|---|---|
| 摇杆 左右 | 移动 |
| A 键 | 跳跃（按住跳得更高；短按是小跳） |
| B 键 | 按住 = 冲刺（跑得更快） |
| B 键 | 变身（大）之后发射火球 |

20×11 格地图，8 关 + BOSS 战，有金币、生命、无敌帧、存档关进度（Preferences/NVS）。

### BombRaid — 炸弹人

| 输入 | 作用 |
|---|---|
| 摇杆 | 四方向移动 |
| 摇杆键 / A / B | 放炸弹 |

11×13 格；炸弹连锁爆炸；4 种道具；10 关；每关有计时与敌人 AI。

### SkyRaid — 弹幕射击

| 输入 | 作用 |
|---|---|
| 摇杆 | 八方向移动（带死区与曲线平滑） |
| 摇杆键 | 暂停 / 继续 |
| A 键 | 放炸弹（清屏 + 全屏伤害）；标题/结算页为开始 |

自动开火；火力 1→4 级（单发 / 双发 / 双侧斜射 / 五向）；击毁够数量后出 BOSS（三阶段弹幕），5 关；掉落 P 火力 / S 护盾 / B 炸弹 / H 加命；连击倍率最高 ×8；3 条命。

### TankRaid — 坦克大战

| 输入 | 作用 |
|---|---|
| 摇杆 | 移动与转向 |
| A / B 键 | 开炮（按住连发） |

13×19 格；砖墙可打穿；老巢（基地）守卫；5 种道具；逐关递进。摇杆方向在文件开头的 `JOY_*_SIGN` 宏里可以按自己板子改。

### ClawMachine — 抓娃娃机

| 输入 | 作用 |
|---|---|
| 摇杆 | XY 定位爪子 |
| 摇杆键 / A | 落爪 / 开始 / 再来一局 |

2.5D 视角，20 只毛绒玩具，瞄准精度决定抓力。

### Tetris — NEON TETRIS

| 输入 | 作用 |
|---|---|
| 摇杆 左/右 | 左右移动（带 DAS） |
| 摇杆 上/下 | 软降（任意上下推都加速） |
| A 键 | 旋转 |
| B 键 | 硬降 |
| 摇杆键 短按 | Hold |
| 摇杆键 长按 >700ms | 暂停 |

10×20，7-bag 随机器，Ghost 落点预览，消行粒子，连击，最高分存 NVS。

### Breakout — PixelBreak

| 输入 | 作用 |
|---|---|
| 摇杆 | 移动挡板 |
| 摇杆键 | 暂停 / 继续 |
| A 键 | 开始 / 发射 / 重开 |

上半屏橙色像素格墙，球撞到哪格啃掉哪格（深色障碍格不可破坏）；道具：绿 2 / 黄 3 / 橙 4 球分裂，青 W 挡板加宽，紫 S 球减速；3 条命，清空整面墙过关。

## 开源说明

- 7 个游戏在 `Documents\Arduino` 里是分开开发的，这里原样收进一个仓库，仅做了目录规整。
- 封面图 `preview.png` 是用 PIL 脚本按真实界面尺寸画的 1200×675 封面裁出来的展示图。
- 已发布到 M5Burner 的版本：PIPE RUNNER（固件库搜 "PIPE RUNNER"）。

## 许可

MIT