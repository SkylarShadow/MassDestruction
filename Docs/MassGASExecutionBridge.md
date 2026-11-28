# GAS / Mass Execution 桥接

桥接资产只保留两张表：

- Executions：GAS Execution Class ↔ Mass Execution Class，一对一、精确类匹配。
- Attributes：Mass Attribute Tag ↔ GAS Attribute，一对一属性语义绑定。

不再有 ExecutionTag、可编辑 AttributeBindings、Parameters、DefaultValue 或内嵌
Mass Execution 实例。执行器使用只读 CDO，不允许保存每次施加状态。

## 使用

1. 创建 MassGASBridgeDefinition，在 Massbility GAS 设置中指定。
2. 注册 UMassGASDamageExecution ↔ UMassDamageExecution。
3. 将项目 Mass HealthAttributeTag 对应到实际 GAS Health 属性。
4. GAS GE 使用注册的 GAS Execution；MassEffect 选择注册的 Mass Execution 类。
5. 技能/输出传入同名 SetByCaller，例如 Massbility.Data.Damage = 30。

基本伤害参数必填；缺失会拒绝并记录原因，显式传 0 合法。不自动创建参数默认值。
基础伤害例子处理已经结算的非负伤害，没有自动护甲或暴击逻辑。
UMassGASDamageGameplayEffect 是可直接使用的原生即时伤害 GE。

## 执行器代码

Mass 的 Input.ReadSourceAttribute(Tag, Value)、ReadTargetAttribute(Tag, Value)
读取当前属性；ReadParameter(Tag, Value) 读取显式参数，缺失返回 false。
Output.AddTargetAttribute(Tag, Delta) 暂存目标修改，全部成功后原子提交。

GAS 执行器也通过同名读取接口访问属性和参数，Evaluate 输出 GAS Modifier。
必填和可选参数规则由代码定义：ValidateParameters 校验必填项，可选默认值在
计算代码中明确处理。桥接层不会反射推导两种类的计算等价性，应通过测试保证。

## 时机与边界

- 属性在接收侧执行时读取，桥接不自动捕获来源快照。GAS 来源需要注册 Endpoint。
- 延迟命中需要固定释放时数值时，由 Ability 保存到该次攻击的 SetByCaller。
- 来源被销毁后读取来源属性失败；需要继续结算的投射物应携带独立参数。
- 属性绑定不执行持续同步。Mass 属性解析按 LayoutId 和 Tag 缓存，防止跨布局复用。
- 路由按 Execution 类查表，内部索引仅当前 World 有效，不用于存档或跨机器身份。
- AbilityTag / EffectTag 可保留归因用途，不参与 Execution 配对。
- 仅支持权威端、即时、单 Execution 跨系统执行；Modifier 混合、持续效果、周期、
  叠层、额外 GE 组件与条件执行不自动转换。普通 Mass 本地周期效果仍保留。
- 桥接 MagnitudeScale 必须为 1；动态倍率用显式参数表达。
- SourceMassEntity 和 ExecutionIndex 不进行网络序列化。

## 迁移与验证

这是破坏性配置变更，旧内嵌 Execution 资产需重新选择类。
项目命令 -run=MassGASBridgeSetup 生成 /Game/Test/DA_ClassExecutionBridge（不存在时），
使用测试用 ASCBenchmarkAttributeSet.Health。生产角色应改成自己的属性绑定。
旧测试资产保留但不再由项目设置加载。

Massbility.GAS.ExecutionBridge 验证类配对、双向伤害、必填参数/零值、动态覆盖、
以及入队后修改来源属性仍使用执行时值。
Massbility.Effect.Execution 验证原子回滚、本地周期效果和必填参数。
Massbility.Ability.ExecutionRegression 验证原有能力推进逻辑。
