# 移动拖尾

[返回目录](../index.md)

拖尾沿抛射体或单位走过的路径绘制，转弯时保留轨迹。单位停下后可保留一段喷气尾焰。样式和固定挂点写在 `artmd.ini`，也可通过[持续被动](../passives/continuous/visuals.md)为单位添加挂点。

```ini
[抛射体美术段]
MotionTrail=(拖尾样式 ID)
; 直接引用一个样式段，无需注册。Inviso=yes 时不绘制。

[步兵、载具或飞行器美术段]
MotionTrail0.Type=(拖尾样式 ID)
; 从 0 连续编号到 7。省略 Type 时停止读取后续编号。

MotionTrail0.FLH=(前后,左右,高度)
; 拖尾起点偏移，单位为 leptons。负值向后、向右或向下。
; 默认值为 0,0,0，各分量范围为 -4096–4096。

MotionTrail0.IsOnTurret=(布尔值)
; yes 随炮塔转动。默认 no，跟随车身。没有炮塔时跟随车身。

[拖尾样式 ID]
Texture=(贴图文件名，可省略后缀)
; 留空使用线条。贴图左端为尾，右端为头。支持 WebP、PNG（含 APNG）和 SHP。
; 填 sfglow 时依次查找 sfglow.webp、sfglow.png、sfglow.shp。指定后缀时只查找该格式。
; 同格式优先游戏目录，再查 MIX。
; SHP 使用 anim.pal，索引 0 透明。无需启用 SHP.ExtendedFormats。
; 贴图解码后共用 32 MiB 缓存，同文件只计一次。加载失败时跳过该样式并记录日志。

Texture.Mode=(Stretch 或 Tile)
; Stretch 将整张贴图沿当前拖尾拉伸一次。Tile 按宽高比从头部向后重复铺图。
; 默认 Stretch。

Texture.Blend=(Alpha 或 Additive)
; Alpha 按透明度混合，适合烟雾。Additive 将颜色加到背景上，黑色不产生亮度，适合发光拖尾。
; 默认 Alpha。

Texture.FrameDelay=(整数帧数)
; 动态贴图每帧停留的游戏帧数，循环播放。默认 1，范围 1–120。

Color=(红,绿,蓝)
; 默认 255,205,96，各分量范围为 0–255。使用贴图时为乘色，默认白色，保留原色。

IsHouseColor=(布尔值)
; 使用所属方颜色替代 Color。抛射体取发射者所属方。默认 no。

Gradient=(布尔值)
; 启用头尾渐变，越靠近尾端越透明。默认 no。

TailColor=(红,绿,蓝)
; Gradient=yes 时的尾部颜色。线条默认 210,92,28，贴图默认白色。

Width=(整数像素)
; 线条默认 2，范围 1–8。贴图默认取原图高度，最多 64，范围 1–64。

Length=(整数 leptons)
; 沿轨迹测量的最大长度。默认 256，范围 1–4096。256 为一格。

JetLength=(整数 leptons)
; 单位静止时从挂点向后保留的尾焰长度，随车身或炮塔转向。
; 移动时沿路径延伸至多 Length，停下后在 FadeDuration 帧内收回。
; 仅对单位挂点生效。默认 0，范围 0–Length。

FadeDuration=(整数帧数)
; 每段轨迹从生成到消失的时间。默认 12，范围 1–120。

SegmentLength=(整数 leptons)
; 同方向的短线段合并到此长度，转弯时提前分段。默认 32，范围 1–4096。

IgnoreVertical=(布尔值)
; 仅垂直升降时断开拖尾。默认 no。

BreakDistance=(整数 leptons)
; 单帧位移超过此值时重新起笔，避免瞬移连线。默认 1024，范围 1–8192。
```

```ini
[BlueWake]
Color=155,235,255
Gradient=yes
TailColor=28,90,235
Width=3
Length=384
FadeDuration=18

[GoldStreak]
Color=255,205,96
Width=2
Length=256
FadeDuration=6

[GlowWake]
Texture=sfglow
Texture.Mode=Stretch
Texture.Blend=Additive
Width=12
Length=512
JetLength=192
FadeDuration=16

; 载具车尾左右各一条
[MTNK]
MotionTrail0.Type=BlueWake
MotionTrail0.FLH=-96,48,32
MotionTrail1.Type=BlueWake
MotionTrail1.FLH=-96,-48,32

; 使用 Image=120MM 的抛射体
[120MM]
MotionTrail=GoldStreak

; 将 examples/ArtSp/sfglow.png 放入游戏目录
[HTNK]
MotionTrail0.Type=GlowWake
MotionTrail0.FLH=-96,0,32
```

在 `rulesmd.ini` 中给灰熊坦克添加移动时生效的双拖尾，样式沿用上面的 `GlowWake`。

```ini
[Starfall.PassiveTypes]
0=TwinWake

[MTNK]
Starfall.Passives=TwinWake

[TwinWake]
Trigger=WhileState
Condition.SelfMoving=yes
Modifier.MotionTrail0.Type=GlowWake
Modifier.MotionTrail0.FLH=-96,72,32
Modifier.MotionTrail1.Type=GlowWake
Modifier.MotionTrail1.FLH=-96,-72,32
```

单位和抛射体按实际位移绘制。[武器曳光](tracers.md)可用 `Tracer` 引用同一套样式，按武器的 `Tracer.Speed` 飞向瞄准点。

单位隐形、进入运输工具或进入迷雾时断开拖尾。读档后从当前位置重新记录。
