# 开火音效续播

[返回目录](../index.md)

武器首次开火时循环播放 `Report` 音效。停火时暂停，再次开火时从上次的位置继续播放。

```ini
[武器 ID]
Report.Resume=(布尔值)
; 连射时保持同一段开火音效，按单位和武器分别记录进度。
; 默认值：no。

Report.ResumeTimeout=(非负整数帧数)
; 停火达到指定帧数后，下次开火从头播放。仅在 Report.Resume=yes 时生效。
; 默认值：0，不主动清除暂停进度。

Report.StopSound=(音效 ID)
; 主音效停播时，在开火单位当前位置播放一次尾音。再次开火会截断尾音。
; 默认留空。仅在 Report.Resume=yes 时生效，填写 soundmd.ini 中的音效 ID。
```

```ini
[CoilBolt]
Report=TeslaCoilAttack
Report.Resume=yes
Report.ResumeTimeout=30

[AGGattling]
Report=GattlingGunAttackLoop1
Report.Resume=yes
Report.StopSound=GattlingGunDecreaseLoop1
```

盖特武器按各档实际使用的武器 ID 分别配置。启用续播的武器从第一发开始播放，降速时暂停，不受 `Gattling.ReportOnFire` 开关影响。

最后一发的实际装填时间加 3 帧后自动暂停。收到停止、移动命令或失去攻击目标时提前暂停。超时从判定停火时开始计算。播放进度不写入存档。

停火、盖特降速或成功变形时播放尾音。装填、正常升档、单位死亡、主音效未开始播放或声道被回收时不播放。尾音不影响续播超时。

音效由原版管理，沿用 `soundmd.ini` 的样本选择、音量、音高、延迟、优先级和并发限制。续播期间忽略 `Loop` 次数限制，无需额外填写 `Control=loop`。同一单位连续发射相同武器时，若原版选用的 `Report` 音效 ID 改变，则切换到新音效。

同名音效达到 `Limit` 时，优先回收该音效已暂停的开火声。声道占满时，优先回收已暂停且优先级较低的开火声，同级先回收暂停最久的。被回收后，下次开火从头播放。
