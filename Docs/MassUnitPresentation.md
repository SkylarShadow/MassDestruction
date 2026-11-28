# 单位表现（第一版）

## 配置与使用

编译并重启编辑器后，在 `UMassUnitDefinition` 资产的 **Massbility > Visual > Visual Trait** 中选择 **ISM Visual**。
填写 Mesh，可选配置 Materials、Local Offset 和 Cast Shadow。空材质项沿用 Mesh 默认材质。
通过现有 CreateUnit / Spawn 流程生成单位即可，无需放置额外的表现 Actor。
Visual Trait 为空或 Mesh 为空时单位仍正常模拟，但不显示模型。

表现由 MassbilityPresentation 模块负责。每个有活跃实例的 UnitDefinition 在当前世界中对应一个 ISM 组件；不同定义暂不合并绘制批次。
组件不参与碰撞、Overlap 或导航，碰撞继续由现有 Mass 逻辑负责。
Processor 在 UnitMovement 和 Death 之后更新；进入 Dying 或 Dead 即移除模型，最迟在下一次表现处理时反映显式实体销毁。
最后一个单位移除时释放对应组件，世界结束时清理表现容器。

## 配置与运行时边界

- Massbility 仅定义 UMassUnitVisualTrait 配置基类，UnitDefinition 可选引用该内联对象。
- MassbilityPresentation 单向依赖 Massbility，包含 ISM 配置、Processor 和 WorldSubsystem。
- 已有 FMassUnitFragment.UnitDefinitionId 是共享定义索引，无需再为第一版复制一个 VisualDefinitionId。
- ISM 使用每帧压紧的渲染槽位，批量更新 Transform；只在数量变化时增删尾部实例，不逐帧重建组件。
- 渲染槽位不代表稳定 Entity 身份，不可保存实例索引用于点击、动画历史或业务判断。未来需要这些功能时应由后端添加完整 EntityHandle 到稳定实例句柄的映射。
- 配置视为运行时只读；修改 Mesh/Materials 等后重新启动 PIE。移动使用当前模拟 Transform，第一版不含插值。
- 专用服务器不创建表现 Subsystem；该模块不提供 Mass 实体网络复制。

## 扩展后端

新增 UMassActorVisualTrait 或 UMassNiagaraVisualTrait，继承核心配置基类，并在表现模块中增加对应 Processor/Subsystem。
Processor 仅消费自己支持的 Trait；Actor 池句柄、Niagara 数据槽位由相应后端持有，不进入核心单位数据。
新增后端无需修改能力、伤害、移动或实体 Factory。官方 MassRepresentation 后端还需要适配其 Fragment、共享配置和生命周期。
运行时 ISM/Actor LOD 切换未实现，后续需增加统一的表现选择和交接层。

死亡特效可复用 UMassCombatSubsystem.GetDeathEventsForCurrentTick，按 SimulationTick 去重；当前版仅隐藏死亡单位，不消费或清空已有死亡事件。

## 验证

自动化测试：`Massbility.Presentation.ISMLifecycle`，覆盖初始实例、局部偏移、无碰撞、数量缩减与槽位重排、空帧清理、再次生成和多个定义。
场景验收：创建带 ISM Visual 的单位，检查移动；施加致死伤害应立即隐藏；直接销毁实体后应无残留；重复停止和启动 PIE 后不应有旧实例。
