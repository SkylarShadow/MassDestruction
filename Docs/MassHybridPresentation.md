# 混合动画表现：代码与资源接入

在单位定义的 Visual Trait 中选择 Hybrid Skeletal / Niagara VAT。
Clips 必须填写 Idle、Move、Attack、Hit、Death。Idle/Move 通常循环，Hit/Death 不循环。
Sequence 指定近景动画，VATAnimationIndex 指向同一动画的烘焙条目；Duration 是统一播放时长。
配置 SkeletalMesh 后所有 Sequence 必须使用相同 Skeleton。模型和动画应为原地动画。
配置运行时只读；修改后重新启动 PIE。资源校验失败会记录一次错误并停止提交该配置。

## 手动表现与预算

通过 World Subsystem 的 SetModeOverride 在 Skeletal、NiagaraVAT、Hidden 间切换，关闭 override 后使用各 Trait 的 DefaultMode。
SetUnitMode 可单独覆盖已经提交过表现数据的单位，优先于全局覆盖；实体销毁后覆盖自动移除。
SetSkeletalBudget 设置世界级骨骼数量预算，默认 100。超过预算时回退 VAT，无 VAT 时隐藏。
预算按当前提交顺序分配，没有相机距离排序；100 和总量一万仅为测试目标。
骨骼组件回池时隐藏并停止 tick。实体键使用完整 Mass Handle，销毁后移除播放记录。
ActorPresentationTag 单位沿用 Actor 表现，不被此处理器重复绘制。
GetSocketWorldTransform 可查询已分配骨骼组件的真实骨骼挂点；远景 VAT、隐藏或不存在的挂点返回 false。

## 动画时序

优先级为死亡、受击、活动能力、移动、待机。当前所有能力映射通用 Attack，后续可扩展 AbilityTag 映射。
攻击和死亡时间锚定模拟 tick；运动动画按实际速度/参考速度调整速率。
两种后端共用播放记录，切换不会从零重播。骨骼通过两个 SequenceEvaluator 混合，旧动画保持退出时姿势。
SequenceEvaluator 使用显式时间，不触发 AnimNotify，不提取 RootMotion。命中仍由 Mass Ability 事件执行。
受击通过血量下降和 DamageTick 检测；同 tick 多次命中合并为一次视觉反馈。
瞬时能力若在表现采样前已经结束，不保证播放 Attack；要覆盖这种情况需要补充能力表现事件流。
表现一直隐藏也会推进动画状态。死亡模型保留到模拟销毁实体，Dying/Dead 时长必须足够容纳动画。

## Niagara VAT 必需资源与数组协议

代码不生成 Niagara 图、VAT 材质、烘焙纹理或模型。必须配置满足以下协议的 VATSystem。
每个 Trait 一个 System，世界空间，Mesh Renderer 使用你的 VAT 模型和材质。

| User 参数 | 类型 | 内容 |
| --- | --- | --- |
| Count | Int | 当前批次单位数 |
| Positions | Position Array | 世界坐标 |
| Rotations | Quaternion Array | 世界旋转 |
| Scales | Vector Array | 缩放 |
| AnimationIndices / PreviousAnimationIndices | Int Array | 新旧 VAT 条目 |
| AnimationTimes / PreviousAnimationTimes | Float Array | 动画秒数 |
| BlendWeights | Float Array | 旧姿势到新姿势的 0–1 权重 |

所有数组等长。每帧按压紧后的索引重新对应，索引不代表稳定单位身份。
Niagara 图必须确保当前恰有 Count 个可见槽位，在 Spawn/Update 中完整覆盖上述字段，缩减时杀死多余槽位；增长时补足。
不能简单每帧 Spawn Count 个长寿命粒子，否则数量会累积。不要在槽位中保留单位历史、拖尾或附着状态。
材质将秒数转换为所选烘焙片段的帧，分别采样新旧姿势并按 BlendWeights 混合。
烘焙格式（顶点或骨骼纹理）、帧表及 UV 布局由资源约定；代码未绑定某一 AnimToTexture 版本。
目前每帧上传全部可见实例；空间分区、数据增量提交、GPU 时间推进和自动 LOD 未实现，需性能测试后优化。

## 批量特效

HitFX/DeathFX 自动将事件位置排队；也可以从游戏线程调用 QueueBurst(System, Position)。
每种 System 共用一个组件，读取 User.Count 与 User.Positions；每帧为新事件生成粒子，已生成粒子自行存活。
事件提交后清空队列，下帧 Count 为零。持续附着特效不适用此协议。
批量特效应设置合理粒子寿命及包围盒。当前没有屏幕预算和空间分区。

## 验证边界

自动化测试 Massbility.Presentation.HybridPlayback 验证速率、状态切换、重播、循环和末帧保持。
仍需编辑器资源验收：同一单位在骨骼/VAT 间切换；攻击与命中同步；连续受击；死亡保留；删除/重生；停止 PIE；预算缩减。
尚未提供可直接运行的 Niagara/VAT 示例资产，未宣称一万单位性能达标。
