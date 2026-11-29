# 主动技能结果

[返回目录](../index.md)

主动技能可直接执行治疗、伤害、晋升、授予被动、生成单位、引爆弹头等[一次性结果](../passives/actions/catalog.md)。一个结果写 `Action`，多个结果写 `Actions`，按列出的结果节顺序执行。至少一个结果成功才进入冷却。

```ini
[主动技能 ID]
Trigger=Active
TriggerAnim=(动画 ID)
; 成功释放时播放一次。
TriggerAnim.Target=(Self 或 Target)
; 默认 Self，在施法者身上播放。Target 取点选单位、地格、区域中心或方向终点。
; 无目标技能在施法者身上播放。
TriggerSound=(音效 ID 或 wav:文件路径)
; 成功释放时在施法者位置播放一次，默认无。

Active.InfantrySequence=(步兵动作名)
; 在施法步兵身上播放一遍指定的美术序列。需要该兵种有对应帧。
; 默认 FireUp，填 None 可关闭。
; 姿态与移动：Ready、Guard、Prone、Walk、Down、Crawl、Up、Tread、Swim、Hover、Fly、Tumble、Paradrop、Panic。
; 攻击：FireUp、FireProne、WetAttack、FireFly、DeployedFire、SecondaryFire、SecondaryProne。
; 待机与作业：Idle1、Idle2、WetIdle1、WetIdle2、DeployedIdle、Cheer、Shovel、Carry。
; 部署：Deploy、Deployed、Undeploy。
; 死亡：Die1、Die2、Die3、Die4、Die5、WetDie1、WetDie2、AirDeathStart、AirDeathFalling、AirDeathFinish。

Active.VehicleAnim=(Fire 或 None)
; 播放载具自身的攻击动作。无炮塔 SHP 载具使用 FiringFrames 开火帧；
; VXL 载具使用已配置的炮塔或炮管后坐。该参数不会下达攻击指令。
; 默认 Fire，填 None 可关闭。

Active.BuildingAnim=(建筑美术中的动画槽名)
; 例如 SpecialAnim，取施法建筑在 artmd.ini 中为这个槽配置的动画，从头播放。
; 可选 SpecialAnim、SpecialAnimTwo、SpecialAnimThree、SpecialAnimFour、
; ActiveAnim、ActiveAnimTwo、ActiveAnimThree、ActiveAnimFour、
; SuperAnim、SuperAnimTwo、SuperAnimThree、SuperAnimFour、IdleAnim、
; PreProductionAnim、ProductionAnim、TurretAnim、LowPower、SuperLowPower。
```

动画和音效可以与结果并用。只需播放动画或音效时，可以省略 `Action` 和 `Actions`，释放后照常进入冷却。

三个施法者参数均可省略，也可以写在同一个技能里，按施法者类别选用。仅用这三个字段配置纯动作技能时，只对明确填写的类别播放。缺少对应美术的单位在纯动作技能上显示灰色按钮；若技能另有治疗等结果，仍可正常释放。

`Active.InfantrySequence=FireUp` 只播放站立开火画面，武器、弹药、部署和生命状态继续按原有规则结算。仅配置施法者动作且包含步兵序列的技能默认保留现有指令；与 `Action` 或 `Actions` 合用时，可写 `Active.InterruptOrders=no` 保留移动或攻击。若要真正开火，可另配 `Action=FireWeapon`。

例如，恐怖机器人用 `Active.VehicleAnim=Fire` 播放自身扑击帧，磁暴线圈用 `Active.BuildingAnim=SpecialAnim` 播放线圈的特殊动画。建筑按当前受损、驻军或正常状态取对应美术，循环方式沿用该槽动画的设置。

## 普通结果

施法动作与结果可以错开。例如在治疗前插入 `Action=Delay`、`Action.Frames=15` 的结果节，施法者立即播放动作，15 帧后执行治疗。参见[多结果](../passives/actions/multiple.md)。

| 释放方式 | 结果如何取目标 |
| --- | --- |
| `Active.Target=None` | 点击技能即释放。用 `Action.Target=Self` 作用于施法者。 |
| `Active.Target=Unit` | 用 `Action.Target=Target` 作用于点选单位。可用 `Active.Houses` 限制可选所属方。 |
| `Active.Target=Point / Area / Direction` | 支持坐标的结果用 `Action.Target=VictimLocation` 取选定地格、区域中心或方向终点。超时空传送可用 `Action.Destination=Target` 取该位置。区域半径用于瞄准，逐个影响区域内单位可通过弹头范围或 Lua 实现。 |

下面的技能可为己方或盟友单位恢复 50 点生命，并在目标处播放动画。两个结果节可以被其他技能复用。

```ini
[FieldRepair]
Trigger=Active
Active.Target=Unit
Active.Houses=Self,Allies
Active.Range=8
Active.InfantrySequence=Cheer
Cooldown=150
Actions=FieldRepair_Heal,FieldRepair_Flash

[FieldRepair_Heal]
Action=Heal
Action.Target=Target
Action.Amount=50

[FieldRepair_Flash]
Action=PlayAnim
Action.Target=Target
Action.Anim=IRONFX
```

只需治疗时，可将 `FieldRepair_Heal` 的三行直接写在技能节中，替换 `Actions`。此时对满血单位释放会保留冷却。生成单位后，后续结果可用 `Action.Target=Spawned` 访问本次生成的单位。

## Lua 脚本结果

```ini
[主动技能 ID]
Action=RunScript
; 在释放时调用 Lua 脚本函数。

Action.Script=(Lua 文件名)
; 指定已发现的 Lua 脚本文件。
; 必填；省略 .lua 时自动补全。

Action.Function=(函数名)
; 指定脚本导出的回调函数。
; 必填。

Script.Param.参数名=(数值或文本)
; 向脚本传递自定义参数，通过 ctx.params 中的小写参数名读取。
; 可按需要配置多个不同参数名。
```

脚本通过 `ctx.self` 访问施法者；单位目标通过 `ctx.target` 访问，点目标通过 `ctx.point` 访问。区域目标提供 `ctx.area`，方向目标提供 `ctx.direction` 和终点 `ctx.point`。延迟任务若需使用原始目标数据，应将需要的数据保存到任务参数中。

## 专用指令

```ini
[主动技能 ID]
Action=JumpTo
; 支持的地面载具跳向选定地点；目标类型必须为 Point。

Action=EjectPassengers
; 从运输工具依次弹射合格步兵乘客；目标类型必须为 Point。

Action=StartUnitOrder
; 启动已注册的 ActSp 持续单位指令；目标类型必须为 Area。

Action=CancelUnitOrder
; 取消持续单位指令；目标类型必须为 None。
```

这些 `Action` 是互斥选项。`StartUnitOrder` 必须指定已注册的 `Action.Order`，`CancelUnitOrder` 可选填 `Action.Order` 限制取消的指令。跳跃和弹射的范围通过 `Active.Range` 配置；其他可用参数见[载具跳跃](../passives/actions/jump.md)和[弹射乘客与单位](../passives/actions/ejection.md)。

这四种指令直接写在技能节中。普通结果可与 `RunScript` 在同一 `Actions` 列表中使用。主动释放不提供开火或伤害拦截上下文，因而不能使用 `ReplaceWeapon`、`SetDamage`、`BlockDamage`。主动技能也不接受 `RandomActions` 或等待降落的 `Action.LandFirst=yes`。
