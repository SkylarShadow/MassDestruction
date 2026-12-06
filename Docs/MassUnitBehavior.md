# UnitDef 行为支持（初版）

## 配置入口

`UMassUnitDefinition.BehaviorTrait` 是可内联编辑的 `UMassUnitBehaviorTrait` 子类。

- 不配置：保持旧自动索敌、自动施法。
- 配置 `MassStateTreeBehaviorTrait`：由行为系统接管目标和主动技能。
- 完全静止也应配置 Idle 树，不能以空 BehaviorTrait 表示关闭旧自动逻辑。
- Trait 是共享配置；当前任务、目标、技能请求都属于 Entity，不可写回 Trait。

创建 StateTree 资产时选择 **Massbility Behavior** Schema。选择 **Mass State Tree Behavior Trait** 后，在 StateTreeRef 中指定树资产并覆盖树参数。

同一树资产可以被多个 UnitDef 共享，实例数据在引擎 Mass StateTree 实例池中按实体独立分配。运行时不支持修改 Trait 或更换树；修改配置后重新生成单位。

## Trait 参数

| 参数 | 说明 |
| --- | --- |
| StateTreeRef | 树资产和参数覆盖 |
| Targeting.bEnableTargetAcquisition | 默认关闭；开启后自动按刷新周期查找最近敌人 |
| SenseRadius / LoseTargetRadius | 感知范围与丢失目标范围，后者必须不小于前者 |
| TargetRefreshInterval | 索敌周期，秒，运行时向上取整为模拟 Tick |
| bKeepCurrentTarget | 有效目标优先保留 |
| RequiredTargetTags / BlockedTargetTags | 感知过滤，纳入现有 Runtime Tag Generate / Validate |
| AbilityBindings | 行为角色 Tag → 当前 UnitDef 的 AbilityTag，注册时解析为槽位 |
| DecisionRefreshInterval | 周期重评估间隔；目标变化、移动结果、技能请求结果可提前到下一模拟 Tick 更新 |

Role Tag 仅作映射键，不额外占用 Runtime Tag bit。绑定必须在当前授予的技能栏中唯一匹配。`CreateUnitWithoutAbilities` 可以生成无技能行为，但会拒绝配置了技能绑定的 Trait。

## 可用任务与条件

| 节点 | 用法 |
| --- | --- |
| Massbility Wait / Idle | Duration < 0 无限等待，0 立即完成；默认停止移动 |
| Massbility Move | Direction、Location、Target、AwayFromTarget、None（停止） |
| Massbility Navigate To | 地面 MassDriven 的 NavMesh 寻路；Location 或 Target；需要 NavigationTrait |
| Massbility Acquire Target | 请求刷新并等待有效目标，需要开启自动感知 |
| Massbility Clear Target | 清空当前目标；若自动感知开启，之后仍会重新索敌 |
| Massbility Activate Ability | 按 AbilityRole 请求技能，等待完整结果；默认停止移动 |
| Massbility Target Valid / In Range | Role 为空检查目标有效性；指定 Role 同时检查射程和目标 Tag；可启用 bTestDistance / Distance 追加独立距离条件，支持反转 |

Move 的 Destination 在进入任务时读取；Target/AwayFromTarget 模式每模拟 Tick 读取目标最新位置。
Move 可指定 AbilityRole，停止距离使用技能射程 × StopRangeScale，距离维度跟随技能；否则使用 StopDistance / bUse2DDistance。
Direction 一直运行；Location/Target 到达后成功，AwayFromTarget 达到指定分离距离后成功。失效目标返回失败。
速度复用单位 MoveSpeed，SpeedScale 在 [0,1] 内。带 Move 节点的树要求 UnitDef 配置 MovementTrait。

技能 Task 的 Pending、Running 不表示成功。瞬时成功、拒绝和取消均保留在技能 Fragment 中，供调用者读取；Task 退出释放邮箱。退出时尚未消费的请求会取消，已经开始的技能继续执行，不默认强制中断。
技能成功表示能力生命周期完成，不保证每个命中事件都命中（目标移动等情况仍可导致 miss）。

## 行为搭建示例

### 静止

根状态一个 Wait / Idle，Duration = -1，感知关闭，无技能绑定，无 MovementTrait。

### 简单移动

根状态一个 Move，Mode = Direction，Destination = (1,0,0)，配置 Ground/Floating MovementTrait，感知关闭，无技能绑定。
移动到地点则改为 Location，在完成后转入 Idle。

### 近战

开启感知，绑定 `PrimaryAttack` 角色到本单位实际技能。树中配置：

1. Acquire：Acquire Target；成功转入选择状态。
2. Attack：进入条件为目标在 PrimaryAttack 射程内；Activate Ability 使用 PrimaryAttack。
3. Chase：进入条件为目标有效；Move(Target)，AbilityRole = PrimaryAttack，StopRangeScale = 0.9。
4. 无目标返回 Acquire；Attack/Chase 完成后重新选择。
5. 攻击失败（例如冷却）转入短 Wait（如 0.1 秒）再选择，避免同一次树更新内立即重试循环。

所有持续行为都应显式配置循环或返回选择状态的转移。整棵树完成/失败后本实例停止，不自动重新启动。

### 固定炮台与远程

固定炮台：Acquire → 射程内 Attack → 短 Wait → 重新选择；不放 Move 节点，也不需要 MovementTrait。
远程：增加 Move(Target) 接近和 Move(AwayFromTarget) 后撤状态。后撤状态的进入条件开启 bTestDistance（例如 Distance = 300），后撤任务 StopDistance 设置为更大的值（例如 500），形成距离缓冲。后撤任务距离可用树参数绑定。远程投射物、伤害和冷却仍由 Ability/Output 配置决定。

## 执行和扩展约定

顺序：AI 移动意图 → Ground/Floating → UnitMovement → SpatialBuild → 旧 Targeting → AI 感知及 StateTree → Ability。
本轮决策的移动意图从下一模拟 Tick 生效；技能请求由后续 Ability 阶段消费，结果在下一次 AI 更新可见。
死亡停止树并释放实例，销毁观察器清理仍存活的实例。AI 只在 Standalone / Server 执行。

`MassbilityAI` 依赖 `Massbility`。核心只定义抽象 Trait 和接管 Tag。C++ 可直接派生 UMassUnitBehaviorTrait 实现其他行为驱动；派生类负责校验、添加组成和初始化，配套 Processor 执行，观察器负责释放。

StateTree 的初版 Schema 仅开放 Massbility 任务/条件，避免引擎导航任务隐式依赖尚未配置的 Fragment。自定义任务可派生 FMassbilityTaskBase，但必须同步维护 Processor 的访问依赖；不得在任务中直接修改实体组成。

Move 保持直线移动；Navigate To 使用有预算的异步 NavMesh 查询、路径跟随、目标重寻路与卡住超时，详见 `MassUnitNavigation.md`。Separation 继续处理近距离挤压；RVO2 尚未接入。暂停/击退遵循已有移动系统，行为不自行取消强制位移。没有新增 UBehaviorTree/UBTTask 兼容层。

## 验证

自动化测试前缀：`Massbility.AI`。包括树编译、无技能静止/移动、共享实例隔离、能力配置校验、死亡/销毁释放和可追踪技能请求语义。示例树由测试在内存中构建，不会修改项目现有 UnitDef 或生成资产文件。
