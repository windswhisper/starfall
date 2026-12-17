# 武器曳光

![美国大兵射出的子弹带有金色曳光](media/gi-weapon-tracer.webp)
[查看武器规则](../../../examples/ActSp/example_rules_2.ini#M60,Para,M60E,ParaE)
[查看美术配置](../../../examples/ActSp/example_art_2.ini#SFDemo_GIRifleTracer)

[返回目录](../index.md)

武器曳光从开火位置沿直线飞向开火时的瞄准点。武器在 `rulesmd.ini` 中直接引用 `artmd.ini` 的[移动拖尾](motion-trails.md)样式。多个武器可共用样式，分别设置速度和显示频率。

```ini
[武器 ID]
Tracer=(移动拖尾样式 ID)
; 未设置时不绘制曳光。

Tracer.Speed=(正整数 leptons 每帧)
; 曳光的视觉移动速度，不影响实际命中时间。256 leptons 为一格。
; 默认 192，范围 1–2147483647。

Tracer.Every=(正整数)
; 每隔多少次射击绘制一次曳光。
; 默认 1，范围 1–2147483647。
```

下例让第 1、4、7 发及之后每隔三发显示一次金色曳光，每帧前进 20 leptons。

```ini
; rulesmd.ini
[M60]
Tracer=GoldTrail
Tracer.Speed=20
Tracer.Every=3

; artmd.ini
[GoldTrail]
Color=255,205,96
Length=256
Width=3
FadeDuration=6
```

每个单位按武器分别计数，连发的每一发分别计数。多重射击的各分支共用本次判定。在 `ShrapnelWeapon` 指定的子武器节配置 `Tracer` 时，碎片从爆点飞向各自的目标，按实际发射的碎片计数。

曳光支持 `Inviso=yes`。若抛射体美术段也配置了拖尾，两者会分别绘制。
