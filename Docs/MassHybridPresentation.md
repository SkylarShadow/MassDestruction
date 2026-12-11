# 混合动画表现：代码与资源接入

在单位定义的 Visual Trait 中选择 Hybrid Skeletal / Niagara VAT。
Animations 使用 GameplayTag → FMassVisualClip 映射。Animation.Idle、Animation.Move、Animation.Death 必填；Animation.Attack、Animation.Hit 可选。可加入任意自定义动画 Tag。Idle/Move 通常循环，Death 必须不循环。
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

死亡是终止状态，清除覆盖请求并拒绝新请求。其他动作使用每条动画配置的 Priority 仲裁：高优先级覆盖、同优先级新动作替换、低优先级拒绝。基础动作为当前 Idle/Move；最多一个覆盖动作，不做暂停堆栈，不恢复被替换的旧请求。
攻击和死亡时间锚定模拟 tick；运动动画按实际速度/参考速度调整速率。
两种后端共用整数 AnimationId 与播放记录，切换不会从零重播。Tag 注册时编译为当前 Trait 的共享表索引，不占用单位 RuntimeTagMask。骨骼通过两个 SequenceEvaluator 混合，旧动画保持退出时姿势；切入时使用目标动画的 BlendSeconds。
SequenceEvaluator 使用显式时间，不触发 AnimNotify，不提取 RootMotion。命中仍由 Mass Ability 事件执行。
受击通过血量下降和 DamageTick 检测，并请求可选的 Animation.Hit。新活动能力在没有显式覆盖请求时请求可选 Animation.Attack；能力结束仅取消自己持有的句柄。被受击打断后不会恢复旧攻击。自动检测只是兼容入口，扩展动作应显式调用 RequestAnimation。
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

自动化测试 HybridPlayback / HybridLifecycle / HybridRequests 覆盖播放时间、生命周期、优先级、重复请求、旧句柄误取消、循环/非循环结束、自定义语义、恢复当前基础动作及死亡拒绝请求。
仍需编辑器资源验收：同一单位在骨骼/VAT 间切换；攻击与命中同步；连续受击；死亡保留；删除/重生；停止 PIE；预算缩减。
尚未提供可直接运行的 Niagara/VAT 示例资产，未宣称一万单位性能达标。

## 可扩展动画请求

每条动画配置包含 Priority（默认 10）、BlendSeconds（默认 0.15 秒）、bRestartOnRepeat（默认 true）。
请求和取消须在游戏线程调用：

```cpp
FMassAnimationRequestHandle Handle = Presentation->RequestAnimation(Entity, AnimationTag);
// Ability/StateTree 自行保存句柄；生命周期结束时只取消自己的请求。
Presentation->CancelAnimation(Entity, Handle);
```

也提供同名蓝图节点。无效句柄 Value=0 表示请求被拒绝。
未知 Tag、无效/死亡实体、较低优先级、同 Tag 禁止重播均拒绝，不改变当前播放。
同 Tag 禁止重播时不返还旧句柄；否则新调用方会获得取消旧调用方动作的权限。
非循环动作按 Duration/PlayRate 自动结束；循环动作持续到主动取消、被替换或死亡。
结束后重新按当前移动状态选择 Idle/Move。不要每帧重复请求：在动作开始时请求，保存句柄。
取消已过期、已被覆盖、其他实体的句柄均不影响当前动作。句柄在当前 World 内单调生成，不作为网络标识。
动画请求不能通过请求 Animation.Death 伪造死亡；死亡由模拟生命周期驱动。
角色出生后、第一次表现提交之前即可请求；实例需为使用 Hybrid Trait 的 Mass 单位。

旧 enum Clips 仅保留为序列化迁移字段，不在详情面板显示。PostLoad 把旧五状态映射为原生 Tag，
保留 Sequence/VAT/时长等数据，将旧全局 BlendSeconds 复制到每条配置，Hit 优先级设为20、Attack为10。
已存在的新 Tag 配置优先，迁移不会覆盖它。打开旧资产后保存以写入新映射。
资源配置在注册后视为只读，修改后重新启动 PIE。
