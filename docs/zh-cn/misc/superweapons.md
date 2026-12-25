# 自定义超武

[返回目录](../index.md)

## 发射提示

原版超武和流火自定义超武均可在发射时向不同玩家显示不同的左上角消息。只填 `Starfall.Message` 时，仅发射方自己可见。

```ini
[超武 ID]
Starfall.Message=(文本)
; 发射方自己看到的消息。

Starfall.Message.Allies=(文本)
; 其他友方玩家看到的消息，不含发射方。

Starfall.Message.Enemies=(文本)
; 敌方玩家看到的消息。
```

```ini
[IronCurtainSpecial]
Starfall.Message=已启动铁幕。
Starfall.Message.Allies=盟友已启动铁幕。
Starfall.Message.Enemies=敌方已启动铁幕。
```

各项默认留空，不显示提示。可直接填写中文或使用 `csf:标签名`。提示使用发射方颜色和原版消息时长，观察者不显示。

## 点选结果序列

ActionSequence 是由流火提供的点选超武类型，可以顺序执行位置类结果、玩家奖励或 Lua 脚本。超武通过原版超武注册和建筑授权使用。

```ini
[SuperWeaponTypes]
注册键=(超武 ID)
; 按原版规则注册超武类型。

[建筑类型 ID]
SuperWeapon=(超武 ID)
; 按原版规则为建筑授权超武。

SuperWeapon2=(超武 ID)
; 按原版规则为建筑授权第二个超武。

[超武 ID]
Type=ActionSequence
; 使用流火的点选结果序列。

Starfall.Actions=(结果节 ID 列表)
; 指定按顺序执行的结果节。
; 必填且不能为空；重复 ID 保留为重复步骤。

Starfall.Target=(Point)
; 指定以地图点为目标。
; 默认值：Point；仅支持 Point。

SW.RequiresHouse=(none、owner、allies、team、enemies、others、all)
; 限制选点格内单位的所属关系，默认 none（不限）。空格只按 RequiresTarget 判断。

SW.RequiresTarget=(none、land、water、empty、infantry、units、buildings、all)
; 限制选点的地形和格内对象，默认 none（不限）。无效选点保留充能。

SW.AffectsHouse=(none、owner、allies、team、enemies、others、all)
; 限制单位结果的受影响方，默认 all；none 表示任何单位都不受影响。

SW.AffectsTarget=(none、land、water、empty、infantry、units、buildings、all)
; 限制单位结果的地形和对象类别，默认 all。none 表示不限。

Money.Amount=(整数)
; 发射时的资金变化，负数扣费，正数奖励。默认值：0。
; 例如 -500 表示需要 500 资金。余额不足时无法发射，保留充能。

SW.Shots=(整数)
; 每个玩家使用该超武的总次数上限，随对局存档。默认值：-1，不限次数。

SW.AllowPlayer=(布尔值)
SW.AllowAI=(布尔值)
; 分别允许人类和电脑玩家发射。默认值：yes。

SW.RequiredHouses=(国家 ID 列表)
SW.ForbiddenHouses=(国家 ID 列表)
; 限定可用国家和禁用国家，禁用优先。默认不限。

SW.AuxBuildings=(建筑 ID 列表)
; 要求至少拥有其中一种建筑。默认不限。

SW.NegBuildings=(建筑 ID 列表)
; 拥有其中任意一种建筑时禁止发射。默认不限。

SW.RangeMinimum=(小数格数)
SW.RangeMaximum=(小数格数)
; 目标到同一座可用发射建筑中心的最小、最大距离。各项默认值：-1，不限。

SW.Designators=(单位或建筑 ID 列表)
SW.AnyDesignator=(布尔值)
; 目标须在至少一个己方引导者的范围内。yes 时任意己方类型均可引导。
; 默认列表为空、开关为 no，不要求引导。

SW.Inhibitors=(单位或建筑 ID 列表)
SW.AnyInhibitor=(布尔值)
; 目标在敌方干扰者范围内时禁止发射。yes 时任意敌方类型均可干扰。
; 默认列表为空、开关为 no，不检查干扰。

SW.FireIntoShroud=(布尔值)
; 手动选点时是否允许选择未探索区域。默认值：yes。

RechargeTime=(数字)
; 原版超武充能时间，单位为游戏分钟。

[单位或建筑 ID]
DesignatorRange=(非负整数)
InhibitorRange=(非负整数)
; 引导半径和干扰半径，单位为格。默认取本类型的 Sight。
```

例如，以下超武每次发射花费 500 资金，需拥有雷达，且目标须在己方侦察车的引导范围内。

```ini
[SF_Strike]
Type=ActionSequence
Starfall.Actions=SF_Hit
Money.Amount=-500
SW.AuxBuildings=GAAIRC,AMRADR
SW.Designators=FV
SW.Inhibitors=NARADR

[FV]
DesignatorRange=8

[SF_Hit]
Action=DetonateWarhead
Action.Warhead=HE
Action.Amount=150
```

普通发射通过检查后，在执行首个结果前结算资金和次数。`Action=LaunchSuperWeapon` 额外释放时沿用目标和受影响对象筛选，不检查上述发射条件，也不结算资金和次数。

位置类 INI 结果使用 `Point`，资金和科研点结果使用 `Owner`；`RunScript` 不显式指定目标。需要治疗、伤害或移动具体单位时，可由 Lua 查询单位后传递句柄。

`SW.RequiresHouse`、`SW.RequiresTarget`、`SW.AffectsHouse` 和 `SW.AffectsTarget` 沿用 Ares 写法，流火可独立使用。多个值用英文逗号分隔。`team` 包含自己和盟友，`others` 包含盟友和敌人，`units` 包含载具和飞机。地形和对象分别判断，如 `land,buildings` 表示陆地上的建筑。

例如，`SW.RequiresHouse=enemies` 配合 `SW.RequiresTarget=buildings` 只允许点敌方建筑；再设 `SW.AffectsHouse=enemies` 和 `SW.AffectsTarget=infantry`，脚本对具体单位执行的结果就只影响敌方步兵。每次延迟执行都会重新检查。按坐标引爆时，爆炸范围内的伤害仍由弹头决定。

超武脚本可读取 `ctx.point`、`ctx.owner`、`ctx.superWeapon` 和 `ctx.castId`；初始 `ctx.self`、`ctx.target` 为空。状态和延迟任务属于该次超武调用，详见[Lua 上下文](../lua/context.md)。
