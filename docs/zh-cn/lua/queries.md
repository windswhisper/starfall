# 玩家与附近单位查询

[返回目录](../index.md)

Lua 可读取玩家状态快照，并按地图位置或单位周围的范围查找当前单位。

## 玩家快照

| 方法 | 返回值 | 含义 |
| --- | --- | --- |
| `ctx:house(index)` | 玩家快照表或 `nil` | 读取指定玩家；省略索引时读取持有者或本次调用所属玩家。 |

玩家快照字段包括 `index`、`powerOutput`、`powerDrain`、`powerBalance`、`credits`、`researchPoints`、`researchPurchases`（付费科研次数）和 `maxResearchCount`（上限，0 为无限）。快照是读取时的副本；修改返回表不会改变玩家状态，需要更新数据时应重新查询。

## 玩家与资源

| 方法 | 返回值 | 含义 |
| --- | --- | --- |
| `ctx:players()` | 索引数组 | 尚未战败的非中立玩家，排除观察者。 |
| `ctx:isAllied(a,b)` | 布尔值 | a 与 b 是同一玩家，或 a 视 b 为盟友。 |
| `ctx:ownedUnits(house,filters)` | 单位句柄数组 | 玩家在场的单位和建筑，可用 `types` 筛选。 |
| `ctx:unitCount(house,types)` | 整数 | 按类型统计在场单位，省略类型时统计全部。 |
| `ctx:canBuild(house,id)` | 布尔值 | 对指定型号执行原版建造检查，暂时不可建造也返回假。 |
| `ctx:hasSuperWeapon(id,house)` | 布尔值 | 玩家是否持有指定超武。 |
| `ctx:superWeaponInfo(id,house)` | 表或 `nil` | 返回 `present`、`ready`、`suspended`、`oneTime`、`remaining`（剩余帧数）。 |
| `ctx:spendCredits(amount,house)`、`ctx:spendResearchPoints(amount,house)` | 布尔值 | 分别扣除资金、科研点。金额必须为正整数，余额不足时不扣。扣点不计入科研购买次数。 |

## 科研查询

`house` 省略或传 `nil` 时使用当前所属玩家。查询不会发卡、扣点或抽取随机数。

| 方法 | 返回值 | 含义 |
| --- | --- | --- |
| `ctx:hasResearch(id,house)` | 布尔值 | 是否持有项目。 |
| `ctx:researchList(house)` | 字符串数组 | 按获得顺序列出当前持有的项目，同一项目只列一次。 |
| `ctx:researchCount(id,house)` | 整数 | 项目持有次数，含重复获得，未持有为 0。 |
| `ctx:researchCounter(id,key,house)` | 整数或 `nil` | 指定项目的计数器值，未知计数器为空。 |
| `ctx:researchInfo(id,house)` | 表或 `nil` | 返回 `id`、`name`、`summary`、`detail`、`rarity`、`repeatable`、`grantOnly`。 |
| `ctx:bondCount(id,house)` | 整数或 `nil` | 已拥有的羁绊成员数，未知羁绊为空。 |
| `ctx:canResearch(id,house)` | 布尔值 | 单独指定该项目时，能否免费选择并执行。忽略点数和付费上限。 |
| `ctx:researchCandidates(options)` | 字符串数组 | 抽卡前的免费候选池，参数同 [免费科研选择](actions.md)。 |

```lua
local scope = {minRarity="Rare", maxRarity="Epic"}
if #ctx:researchCandidates(scope) > 0 then
    ctx:grantFreeResearch(scope)
end
```

## 附近单位

| 方法 | 返回值 | 含义 |
| --- | --- | --- |
| `ctx:nearbyUnits(center, radius, filters)` | 单位句柄数组 | 在单位或地图坐标周围查找单位；坐标可带小数，半径为 0–128 格，结果按对象 ID 排序。 |
| `ctx:nearestUnit(center,radius,filters)` | 单位句柄或 `nil` | 最近的匹配单位，同距时取较小 ID。半径可省略，默认 128 格。 |
| `ctx:lineUnits(a,b,width,filters)` | 单位句柄数组 | 到线段的距离不超过宽度一半，含两端半圆。宽度 0–128 格。 |
| `ctx:coneUnits(center,angle,arc,radius,filters)` | 单位句柄数组 | 按中心朝向和完整夹角查扇形，夹角 0–360°，半径 0–128 格。 |
| `ctx:distance(a,b)`、`ctx:angle(a,b)` | 数值 | 水平距离（格）、从 a 指向 b 的角度（北为 0°，顺时针）。 |
| `ctx:offset(point,angle,distance)` | 坐标表或 `nil` | 沿指定方向偏移 −512 至 512 格，越界为空。 |
| `ctx:cell(point)` | 表 | 读取 `x`、`y`、`land`、`level`、`bridge` 和 `building`。 |
| `ctx:findFreeCell(point,typeId,radius)` | 坐标表或 `nil` | 按单位或建筑类型寻找最近空位，半径 0–32 格，默认 3 格。 |
| `ctx:canEnter(unit,point)` | 布尔值 | 检查目标格能否容纳该单位，不检查途中是否可达。 |

在伤害结算前的 Lua 回调中，读取 `ctx.damage`、`ctx.self`、`ctx.target` 的属性或修改待扣伤害均无须遍历全场。第一次有效的 `ctx:nearbyUnits(...)` 查询会建立存活单位索引，同一次回调中的后续查询复用该索引，各自按中心、半径和筛选条件返回结果。

`filters` 使用以下区分大小写的键：

| 字段 | 含义 | 默认值 |
| --- | --- | --- |
| `houses` | 所属关系列表；关系相对执行上下文的所属玩家。 | `All` |
| `types` | 具体类型 ID 或科研分类选择器。 | `*` |
| `includeSelf` | 中心为单位时，是否包含该中心单位。 | `false` |
| `visibleOnly` | 是否排除无法被所属方侦测的敌方隐形或伪装单位。 | `false` |

`houses` 和 `types` 支持逗号分隔的字符串或字符串数组。`visibleOnly` 使用同步的侦测状态，不表示本地视野或迷雾是否显示。
