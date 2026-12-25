# Lua 结果调用

[返回目录](../index.md)

Lua 可以直接执行流火结果、按顺序执行结果列表，或引用已有的 INI 单结果节。各入口仍受其上下文限制。

| 方法 | 返回值 | 含义 |
| --- | --- | --- |
| `ctx:action(name, args)` | 布尔值 | 执行一个指定名称的流火结果。 |
| `ctx:actions(list)` | 布尔值 | 按数组顺序执行多个结果；至少一个成功时返回真。 |
| `ctx:runAction(section, overrides)` | 布尔值 | 执行已有 INI 单结果节，并覆盖该接口允许的目标或位置字段。 |
| `ctx:spawnUnit(id,point)` | 单位句柄或 `nil` | 在指定点附近生成一个单位，沿用 `SpawnUnit` 规则。 |
| `ctx:spawnedUnits()` | 单位句柄数组 | 本次事件最近一批 `SpawnUnit` 中仍存活的单位，按生成顺序返回。 |
| `ctx:spawnBuilding(id,point,radius)` | 建筑句柄或 `nil` | 在附近放置建筑，搜索半径默认 3 格，可填 0–32。 |
| `ctx:spawnTerrain(id,point,radius)` | 坐标表或 `nil` | 放置地形对象并返回实际落点，搜索半径默认 0 格，可填 0–32。 |
| `ctx:message(text)` | 布尔值 | 调用 `ShowMessage` 向本次所属玩家显示提示。 |
| `ctx:log(...)` | 无 | 将字符串、数字、布尔值或 `nil` 写入 `Starfall.log`，单行最多 1024 字节。 |
| `ctx:debug()` | 表 | 读取当前技能 `skill`、触发时机 `trigger`、已用预算 `operations` 和剩余预算 `remaining`。 |
| `ctx:spawnDeathCopy()` | 单位句柄或 `nil` | 在 `OnDeath` 回调中于死亡位置附近创建同类型新单位；放置失败返回 `nil`。 |

`args` 中的字段名不区分大小写，通常省略 INI 中的 `Action.` 前缀；Lua 布尔值对应 `yes` 或 `no`。`Target` 可按结果要求使用单位句柄、当前上下文支持的目标名称或地图点。

`ctx:runAction` 只允许覆盖受支持的目标、位置和特定结果字段，不能任意替换结果类型或数值。不要同时传入同一字段的多个别名；未知字段或重复别名会报错。

Lua 结果不能递归调用 `RunScript`，也不能使用 `ReplaceWeapon`。同步伤害拦截只能通过结果接口使用 `SetDamage` 或 `BlockDamage`；地图和序列上下文不能使用需要不受支持施法者上下文的结果。结果字段见[一次性结果参数](../passives/actions/catalog.md)。

```lua
local tank = ctx:spawnUnit("MTNK", ctx.self:position())
if tank then
    tank.data.Reinforcement = true
    ctx:action("Promote", {Target=tank, Levels=1})
end
```

## 发放免费科研选择

`ctx:grantFreeResearch(options)` 为一名玩家增加一次免费科研选择，成功返回 `true`。省略参数时从全部符合条件的项目中抽取。科研关闭、玩家无效或没有合格候选时返回 `false`。

| 参数 | 含义 |
| --- | --- |
| `house` | 玩家索引，默认与 `ctx:house().index` 一致。可传入 `ctx.target:owner()`。 |
| `projects` | 项目 ID 数组。去重后 1–3 项按列表顺序提供，超过 3 项按权重抽取，空数组不发放。 |
| `rarity` | 限定单档，可填 `Common`、`Rare`、`Epic`、`Insane`。不能与上下限同时使用。 |
| `minRarity`、`maxRarity` | 稀有度下限和上限，包含两端。省略的一端默认为 `Common` 或 `Insane`。 |

```lua
-- 三种写法任选一种，每次成功调用增加一次选择
ctx:grantFreeResearch({projects={"Armor", "Repair", "Speed"}})
ctx:grantFreeResearch({minRarity="Rare", maxRarity="Epic"})
ctx:grantFreeResearch({house=ctx.target:owner(), rarity="Insane"})
```

列表与稀有度同时指定时取交集。多档随机抽取使用全局权重，指定单档允许权重为 0。候选不足三项时不补其他项目。奖励从科研按钮领取，不消耗科研点，也不占购买次数。同步伤害拦截期间不可调用。

## 查询与注册类型

Lua 可查询和注册单位、建筑、武器与弹头类型，详见 [Lua 规则查询与注册](type-recipes.md)。

`GrantPassive` 允许在 Lua 参数中使用 `TauntTarget` 单位句柄指定嘲讽目标；省略时使用施法者。`FireWeapon` 可选用 `Origin` 指定本次开火的起点，详见[武器开火脚本](weapon.md)。

使用 `ctx:action("ShowMessage", {Text="补给已送达", ["Text.Allies"]="盟友已收到补给"})` 向自己和其他盟友分别显示左上角文本。敌方文本用 `["Text.Enemies"]`。

例如 `ctx:action("PlayEVA", {EVA="EVA_InsufficientFunds", ["EVA.Audience"]="Self"})` 仅向自己播放语音。音效使用 `["Sound.Audience"]`。

在被动脚本中调用 `ctx:action("SpawnUnit", ...)` 后，可以用 `ctx:action("Promote", {Target="Spawned", Levels=1})` 晋升这一批新单位。`SpawnUnit` 的返回值仍为布尔值。`ctx:schedule` 的回调另起一次执行，不继承这一批目标。
