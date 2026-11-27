# Massbility 属性与效果扩展 TODO

## 当前落地方案（2026-11-26）

- 属性仍使用现有 `UMassAttributeSet`、Vital 和 Extended 槽位；暂不增加资产继承或护盾专用 Fragment。
- 两种入口：`FMassAttributeAccess::SetClamped/Add` 直接操作数值；`QueueEffectSpec` 通过 Modifier / Execution 操作数值。
- `UMassEffectDefinition::Executions` 持有 Instanced `UMassEffectExecution` 策略。项目用 C++ 派生类重写 `Execute`，配置有序的 `AttributeBindings` 和 `Parameters`；需要自定义绑定时重写 `Compile`。
- 策略 UObject 按定义共享，运行时必须只读；每次执行不创建 UObject。属性 Handle 和参数索引按 Effect + Layout 编译，预热可调用 `PrewarmEffectForLayout`。
- 一个 Effect 最多 4 个 Execution，每个最多 8 个目标属性绑定、8 条 Add 输出；Effect 合计最多 4 个 SetByCaller 参数。参数 Tag 重复但默认值冲突时注册失败。
- `ReadAttribute` 读取绑定槽位；可选属性缺失返回 false。`ReadParameter` 返回已乘倍率的值，避免策略再次乘 `MagnitudeScale`。来源实体仅提供归属标识，当前不实现 GAS 式来源属性捕获或快照。
- 同一执行阶段先应用对应 Modifier，再依资产顺序执行策略；策略读取前面步骤的结果。阶段内使用固定大小临时副本，任一步失败则整个阶段不提交。输出通过 `Result.Add(绑定索引, Delta)` 写入，执行器不能直接写目标 Fragment。
- Execution 支持 OnApplication 和 Periodic；不在移除时反向执行。持续型 Execution 只接受 Reject 叠层。周期按次计算，单槽每帧最多补算 64 次，保留未处理的周期；有限时长只执行严格早于到期 Tick 的周期。
- `UMassDamageExecution` 提供基础扣血策略，默认参数 Tag 为 `Massbility.Data.Damage`，可在资产中修改参数 Tag/默认值。护盾算法在测试策略中验证，未作为核心玩法加入。
- 删除独立 `QueueDamage`、伤害队列、Damage Output 和 GAS Damage 入站策略。Output 必须引用 Effect；GAS 入站必须映射 MassEffect。未提供旧资产兼容：既有伤害配置需要重新配置为 Effect。
- Combat 保留生命损失归属和死亡处理。纯护盾吸收事件、通用事件输出、跨属性约束与自定义 Fragment 访问仍待单独设计。

### 创建即时伤害 Effect

1. 创建 `UMassEffectDefinition` 资产，填写 EffectTag，DurationPolicy 设为 Instant。
2. 在 Executions 中增加 OnApplication 条目，Execution 选择 Mass Basic Damage Execution。
3. 在 Ability Output 中引用该 Effect；SetByCallerValues 填写 `Massbility.Data.Damage` 和伤害值，或使用 Execution 参数的默认值。
4. C++ 调用方注册该 Effect，构建 `FMassEffectSpec`，设置 Target、Source、EffectId，通过 `SetSetByCallerMagnitude` 传伤害值，再调用 `QueueEffectSpec`。
5. GAS 映射使用相同伤害参数语义。Output 注册时会把 Effect 默认参数与显式覆盖合并，供 Mass 和 GAS 两条目标路径使用。

测试入口：`Massbility.Effect.Execution`。下列原始方案保留作为后续研究记录，不代表都要实现。

## 背景

当前 `FMassVitalFragment` 保存 `Health`、`MaxHealth`、`MoveSpeed` 等固定核心属性；扩展属性通过 `UMassAttributeSet` 编译到 `FMassAttributeFragment` 的连续槽位中。

需要评估是否提供类似 GAS `AttributeSet` 与 `ExecutionCalculation` 的可扩展模型，以支持护盾、能量、怒气、元素屏障等玩法，而不为每种新属性持续修改核心 Fragment、枚举和结算代码。

本节以下为原始待决策事项；已选方案以开头的“当前落地方案”为准。

## 目标与约束

- [ ] 作者侧允许以可复用的 Data Asset / C++ 扩展定义组合属性与结算行为。
- [ ] 运行期保持 Mass 数据导向特性：每实体不创建 UObject、ASC、GameplayEffectSpec、动态数组或虚函数对象。
- [ ] 热路径使用编译后的 Handle、连续槽位、固定容量数据和函数表/ID，而不是 GameplayTag 查找。
- [ ] 新增护盾等玩法时，不应要求把领域语义写入 `FMassVitalFragment`、`EMassVitalAttribute` 或核心 Damage Resolver。
- [ ] Mass Entity 与 GAS Actor 对同一伤害语义应有可对齐的结算顺序。

## 待决策：属性承载方式

### 方案 A：护盾等高频属性并入 Vital

- 优点：最短访问路径；可直接复用 Vital 的读取、钳制与批处理。
- 缺点：所有实体承担内存；每种新玩法都修改核心枚举、Fragment 和访问代码；不满足长期扩展目标。

### 方案 B：Attribute Set 编译为 Extended Attribute

- 定义可继承/可组合的 `UMassAttributeSetDefinition`，如 `Shield`、`Energy`、`Boss`。
- 加载或 Cook 时将多个 Set 展平到稳定 `FMassCompiledAttributeSchema` 布局。
- 实体运行期通过 `FMassAttributeHandle` 和连续 `Values[]` 访问。
- 优点：新增普通数值无需更改全局枚举；符合已有 Schema 设计。
- 待确认：Handle 是否需要携带 Schema 身份，防止跨 Schema 错用相同 Index。

### 方案 C：Attribute Set + 可选专用 Fragment

- 基础数值（例如 Shield / MaxShield）走 Extended Attribute。
- 有复杂状态时由扩展模块声明专用 Fragment，例如破盾 Tick、回复延迟、护盾类型。
- 优点：避免所有单位携带稀有状态，也避免把复杂状态塞进通用属性数组。
- 待确认：如何由 Unit Trait / Archetype Recipe 声明该 Fragment，且避免运行期频繁结构迁移。

## 待决策：效果与伤害执行扩展点

### 方案 A：继续向核心枚举添加专用 Output / Damage 类型

- 优点：首个功能实现直接。
- 缺点：护盾、减伤、无敌、伤害分摊等都会持续扩大核心分支；不推荐作为长期方向。

### 方案 B：可注册的 Effect Execution / Damage Layer

- 核心只调度通用的 `Combat.Damage`、`Combat.Heal`、Effect Modifier 等语义。
- 扩展模块注册编译后的执行器或 Damage Layer，并定义优先级。
- 示例结算：`Shield Layer` 消耗伤害并返回剩余值，随后 `Health Layer` 处理剩余伤害。
- 执行器作者侧可采用可继承 Definition；运行期应编译为 ID、固定数据和无分配调用表。
- 待确认：注册时机、优先级/稳定顺序、失败语义、跨模块依赖和卸载规则。

## 护盾最小验证用例

- [ ] Shield / MaxShield 可作为扩展属性定义，不修改 Vital 枚举。
- [ ] 100 点伤害命中 Shield=60、Health=100 的单位后，结果为 Shield=0、Health=60。
- [ ] 无 Shield Set 的单位接收同一 Damage 时，结果为 Health=0。
- [ ] Shield 不超过 MaxShield，且 MaxShield 降低时 Shield 同步钳制。
- [ ] 可定义破盾事件、回复延迟和回复速率，而不影响无护盾单位的 Archetype。
- [ ] Mass → GAS 与 GAS → Mass 的护盾优先级及最终生命变化可对齐。
- [ ] 批量受击/周期效果中不发生每实体 UObject 分配、GameplayTag 查找或动态容器扩容。

## 建议的后续决策顺序

1. 确认 Shield 是否为所有单位的基础属性，还是可选战斗模块。
2. 确认现有 Effect / Output 层的最小通用执行器注册接口。
3. 先以 Shield 实现一条端到端验证链路，再决定是否抽象为公开扩展 API。
4. 在确定 API 前，不向 `EMassVitalAttribute` 增加 Shield，也不向核心 Output 枚举添加 Shield 专用类型。

## 待决策：战斗队列的 Project Settings 容量

独立 `PendingDamageRequests` 已删除。剩余 Effect 请求队列与 `PendingDeathCandidates` 的预留容量仍属于项目级性能预算，可单独评估是否暴露到 Project Settings。

- [ ] 评估 Effect 请求队列预留容量与 `InitialPendingDeathCandidateCapacity`，仅用于 World 初始化时的 `TArray::Reserve`。
- [ ] 在设置项说明中明确：Initial Capacity 不是队列最大容量；超过预留值时数组仍可扩容。
- [ ] 若未来需要限流或溢出保护，单独设计 `MaxPending...`、预算和拒绝/延迟策略，不与 Reserve 复用同一配置。
- [ ] 使用项目配置（建议 `DefaultGame.ini`）而非每个 Subsystem 实例的 `UPROPERTY`；值应在重新创建 World/重新开始 PIE 后生效。
- [ ] 对配置值设置非负校验，并通过压测确定各目标平台的推荐默认值。
