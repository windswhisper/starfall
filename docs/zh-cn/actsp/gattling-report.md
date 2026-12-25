# 盖特开火音效

[返回目录](../index.md)

控制盖特坦克和盖特机炮开始播放武器音效的时机。

```ini
[CombatDamage]
Gattling.ReportOnFire=(布尔值)
; yes 时，IsGattling=yes 的单位和建筑在每轮攻击实际开火后才播放 Report。
; 默认值：no，沿用原版时机，瞄准期间即可播放。
```

```ini
[CombatDamage]
Gattling.ReportOnFire=yes
```

设置了 [Report.Resume=yes](../artsp/report-resume.md) 的武器始终在实际开火时开始续播。

不改变盖特升降档速度、装填间隔和各档音效。停火降速后，下一轮攻击重新等待首发。
