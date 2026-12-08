# MassDriven NavMesh 导航

## 配置与使用

1. 关卡放置 NavMeshBoundsVolume，构建地面导航数据。用 UE 的导航显示检查道路、拐角和门口。
2. UnitDefinition 配置 Ground Movement Trait 和 MovementShape。NavigationTrait 选择 **NavMesh Navigation**。
3. BehaviorTrait 选择 StateTree 行为，使用 **Massbility Behavior** Schema。
4. 在状态中添加 **Massbility Navigate To**。Mode 选择 Location，Destination 填世界地面坐标；或选择 Target 跟随当前索敌目标。
5. 成功后转入攻击或 Idle，失败后转入重选目标或等待状态。退出状态自动取消导航。任务不会在失败后偷偷改走直线。

导航由任务启动，单独添加 NavigationTrait 不会产生运动。不为每个单位创建 AIController。现有 Move 任务仍用于直线移动、方向移动及后退。

测试单次 Move To 时，请给 StateTree 配置 On State Succeeded → Succeeded、On State Failed → Failed；没有完成转换的根状态可能重新进入任务。游戏行为可改为转入其他状态。

首版覆盖由 Mass 行为控制的地面实体。OwnerDriven Actor、不使用行为的 Actor 桥接、空中寻路、特殊 NavLink 跳跃/攀爬不在此流程中。当前 AgentComponent 的 Actor 实体默认不初始化 StateTree；纯 Mass 生成流程可以使用本功能。

## 参数

任务复用 Move 的 StopDistance、SpeedScale、AbilityRole、StopRangeScale 和距离维度。AbilityRole 使用绑定技能射程作为停止距离；导航到达要求终点方向在 NavMesh 上可直接通行，不能隔墙报告到达。Location 输入是地面位置，Target 自动使用目标运动形状脚底位置。目标应落在可走区域；投影不能代替到达原目标的判断。

| NavigationTrait 参数 | 默认值 | 用途 |
| --- | --- | --- |
| SupportedAgentIndex | -1 | 按运动形状选择 NavData；>=0 对应项目 Supported Agents 下标 |
| QueryFilter | 空 | 默认导航过滤器；可配置区域成本和禁行区域 |
| ProjectionExtent | (100,100,200) cm | 起终点投影搜索范围；起点不允许跨墙投影 |
| RepathInterval | 0.5 s | 重新提交查询的最小间隔 |
| TargetMoveThreshold | 100 cm | 移动目标超过该距离触发重新规划 |
| StuckTimeout | 3 s | 沿路径无进展时重寻路 |
| MaxStuckRepaths | 2 | 卡住重试次数，耗尽返回 Stuck |
| PathDeviationDistance | 200 cm | 偏离原路径后重新规划 |

导航代理半径和高度必须覆盖运动形状。导航网格对代理半径做侵蚀；过小的 NavData 会被拒绝，避免规划进身体无法通过的门。点形状可通过显式 Agent 配置选择导航网格。

Project Settings → **Massbility Navigation**：MaxRequestsPerFrame=32，MaxInFlightRequests=64，QueryTimeout=10 秒，MaxCachedPaths=1024，CacheLifetime=2 秒，CacheCellSize=300 cm。数值是初始预算，不是性能承诺。配置存放于 Game config。

## 调度与生命周期

Navigation → AIMovement → GroundMovement → UnitMovement → NavigationBoundary → SpatialBuild → Targeting → AI StateTree → Ability。

任务进入后从下一模拟 tick 开始跟随。请求按 FIFO 调度，每帧有限量异步派发。首次查询等待；目标移动重寻路期间仍可使用有效旧路径。路径失效、偏离或强制位移结束后，停止普通导航移动并重新请求。

路径集中存放于世界子系统，按起终点网格、NavData 和过滤器分桶缓存。缓存复用前检查接入段和末端连接段是否可通行；不因目标相同而无条件共享整条路径。路径失效后禁用引擎自动重算，统一经过本插件预算。

异步结果只更新子系统，不访问 Mass EntityManager。实体完整句柄、任务 OwnerSerial 和请求 Revision 防止销毁、取消或任务替换后的旧结果接管移动。任务退出和实体销毁会清理请求。

普通位移在世界碰撞后检查导航边界，包括 Separation 引起的位移；越界时回退到本步起点。强制位移（包括结束的最后一步）跳过导航边界限制，后续重新接入导航。此边界保护可能使狭窄处的拥堵更加明显，应使用卡住反馈或调整代理配置，而不是放宽到穿墙。

地面胶囊保留 2 cm 离地容差，避免 Chaos 在精确贴地时因初始重叠阻断水平移动；点形状仍直接贴地。AvoidanceTrait 可选 Separation 软分离或 ORCA 局部避障，详见 [MassUnitAvoidance.md](MassUnitAvoidance.md)。两种模式都不提供拥堵情况下的通行保证。

NavigationFailure 保留在 MoveIntent，便于 C++ 调试：InvalidConfiguration、InvalidTarget、NoNavigationData、ProjectionFailed、Unreachable、UnsupportedLink、QueryTimeout、Stuck。仅接受完整路径；含特殊导航链接的路径明确失败。

## 调试与验证

全局 bDrawPaths 开启有数量上限的路径线。UMassbilityNavigationSubsystem::GetStats 提供提交数、缓存命中、重寻路、失败、在途、排队数与最大排队时间。Unreal Insights CPU scope：MassNavigationRequests、MassNavigationFollow、MassNavigationBoundary。

自动化测试前缀 `Massbility.AI.Navigation`：任务编译与配置校验、缺少导航数据、取消后的迟到回调、内存生成真实 NavMesh 绕墙、缓存接入检查、不可达目标、3000 请求派发预算和取消清理，以及两个真实地面实体结合 StateTree、胶囊碰撞、Separation 和导航边界绕墙到达并结束任务。规模调度测试不等同于完整游戏中 3000 单位的帧率测试；最终还需在项目地图结合碰撞、Separation、StateTree 和表现测量。
