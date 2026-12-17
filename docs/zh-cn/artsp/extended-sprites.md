# PNG 与 WebP 贴图

[返回目录](../index.md)

同名 WebP 或 PNG 可替换普通非平铺动画、步兵、SHP 载具、建筑及组件、可见 SHP 弹体、地形物体、覆盖物和地面印记。支持 APNG、动态 WebP、逐像素透明和阵营色遮罩。

```ini
; rulesmd.ini
[AudioVisual]
SHP.ExtendedFormats=(布尔值)
; 按 WebP、PNG、SHP 的顺序查找贴图。同名同格式优先读取游戏目录，再查找 MIX。
; 默认值：no。

; artmd.ini
[单位美术段或动画 ID]
Remapable=(布尔值)
; 沿用原版美术设置。为 yes 且未提供 .remap 遮罩时，按原版 16 级纯红识别阵营色。
```

```ini
; rulesmd.ini
[AudioVisual]
SHP.ExtendedFormats=yes

[Animations]
9900=SFSPARK

; artmd.ini
[SFSPARK]
Rate=80

; 使用带有原版阵营色的 GI.png 或 GI.webp
[GI]
Remapable=yes

[GAPOWR]
Buildup=GAPOWRMK

[GAWEAP]
BibShape=GAWEAPBB
```

将 8 帧 APNG 保存为 `SFSPARK.png`，或放入 8 帧动态 `SFSPARK.webp`。流火自动读取完整动画帧，播放速度和循环由游戏控制，忽略文件内的帧时长和循环次数。静态 PNG 和 WebP 整张按一帧读取。联机各方应使用相同资源。

单位沿用原版动作、朝向和受损帧。替换已有主体时，总帧数须与原 SHP 一致，保留原来的帧序和阴影帧。美国大兵的 `[E1]` 使用 `Image=GI`，替换用的 `GI.png` 或 `GI.webp` 需包含 744 帧。自定义步兵可直接使用完整的多帧文件，无需占位 SHP。

同一格式下优先使用游戏实际加载的文件名，再查找美术段同名文件。例如加载 `GGPOWR.SHP` 时，优先查找 `GGPOWR.png`，再查找 `GAPOWR.png`。

建造动画和地基分别按 `Buildup` 和 `BibShape` 的文件名查找，帧数须与对应的原 SHP 一致。示例中电厂建造动画为 50 帧，战车工厂地基为 4 帧，均包含阴影帧。

场景贴图沿用原版光照、状态染色和隐形判定。弹体保留原有方向帧、阴影和体型缩放，跳过 `Inviso=yes` 和 VXL 弹体。

建筑独立组件支持 `DeployingAnim`、`RoofDeployingAnim`、`UnderDoorAnim`、`UnderRoofDoorAnim`、`DoorAnim` 和 `Rubble`。

界面支持单位的 `Cameo`、`AltCameo`、超武侧栏图标、`mouse` 鼠标贴图和流火高级指令栏按钮。替换时保留原 SHP 的单帧尺寸、帧数和顺序。新增指令栏按钮使用多帧文件，前三帧依次为正常、按下、禁用。

**原版红色**对应单位调色板的第 16–31 号色。G、B 均为 0，R 从亮到暗依次为 `252,236,220,208,192,176,164,148,132,120,104,88,76,60,44,32`。只匹配这些精确值，保留原透明度。建议用 PNG 或无损 WebP。纯红 `255,0,0` 保留原色。

**阵营色遮罩**优先于红色识别。与实际使用的图片同名，在扩展名前加 `.remap`，优先读取 WebP，再读取 PNG。例如 `GI.png` 可配 `GI.remap.png`。单帧尺寸、帧数和顺序须一致。黑色或透明处保留原色，灰色到白色对应由暗到亮的阵营色，遮罩透明度控制混合强度。提供遮罩后，未标记的红色也保留原色。

单个文件最大 32 MiB，宽高各不超过 4096 像素，最多 4096 帧。解码后的图像与遮罩共用 96 MiB 缓存。资源损坏、帧数不匹配或超出限制时，继续尝试下一种格式。不替换 VXL 模型、平铺动画和其他界面 SHP。
