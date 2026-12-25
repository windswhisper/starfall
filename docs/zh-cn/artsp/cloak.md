# 隐形淡影

[返回目录](../index.md)

完全隐形的敌方步兵、载具和建筑可在当前视野内显示淡影。淡影只改变显示效果，选取、索敌和反隐仍遵循原版规则。

```ini
[AudioVisual]
Cloak.Visible=no
; 全局默认是否显示淡影。可选 yes、no；默认 no。

Cloak.Opacity=60%
; 原生隐形暗影的显示强度，所有启用的类型共用。范围 0%–100%，默认 60%。
; 0% 完全隐藏，100% 显示完整的原生隐形暗影。

[MTNK]
Cloak.Visible=yes
; 该步兵、载具或建筑类型是否显示淡影。可选 yes、no，省略时继承全局设置。
```

以上字段可写在 rulesmd.ini 或地图中。己方、友军和已被反隐探测的单位沿用原生表现。

要让淡影只在某个[持续被动](../passives/continuous/weapons-abilities.md)生效时出现，可在被动中设置以下两项。类型和全局设置保持默认即可。

```ini
[PillboxCloak]
Trigger=WhileState
Modifier.Cloakable=yes
Modifier.Cloak.Visible=yes
```

多项效果同时启用淡影时，只绘制一次。最后一项失效后恢复类型原有的显示设置。
