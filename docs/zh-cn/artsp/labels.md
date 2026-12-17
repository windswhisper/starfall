# 单位头顶注释

[返回目录](../index.md)

在可见单位或建筑的生命条上方显示一行文字，未选中时也可见。

```ini
[步兵、载具、飞机或建筑类型 ID]
TipsLabel=(文本，可包含公式)
; 用 $(公式) 插入数值，按每个单位的当前状态更新，最多显示两位小数。
; Self 指当前单位，Target 指当前攻击目标。读取被动层数使用 Self.Passive.被动ID.Stack。
; 公式缺少所需目标时隐藏整行。默认留空，地图可在同名类型节覆盖。
```

```ini
[MTNK]
TipsLabel=灰熊坦克 $(Self.Health)/$(Self.MaxHealth)
```
