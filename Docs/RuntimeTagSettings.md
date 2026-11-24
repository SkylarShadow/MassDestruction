# Runtime Tag Settings

运行时 Tag 目录保存在 Project Settings → Plugins → Massbility 的 Runtime Tags 中，使用 DefaultGame.ini；不再引用 Catalog Data Asset。

## 使用

1. 在单位、能力、效果资产及 Project Settings → Plugins → Massbility 的 State Tag Bindings 中填写 Gameplay Tag。
2. 点击 Generate，查看新增/移除项、最终 Bit 数和来源字段。点击 Apply 才替换列表并保存 DefaultGame.ini；Cancel 不修改配置。再次 Generate 会重新提出完整列表，包括手动删除后仍被资产引用的 Tag。
3. 可手动编辑 Runtime Tags。点击 Validate / Inspect Bits 查看全部编译后的 Bit Index、来源及错误。只给实际收集到的 Tag 分配 Bit，不自动补齐父 Tag。例如仅使用 Ability.Test.Melee 时不会加入 Ability 或 Ability.Test；若其他资产也使用 Ability，则它会被收录，子 Tag 的 Mask 仍会设置该父 Tag 的 Bit。显式 Parent Overrides 的目标 Tag 仍会被保留。
4. 如需用父 Tag 概括特定子 Tag，在 Runtime Tag Parent Overrides 添加“子 Tag → 严格父 Tag”，再 Generate。规则只作用于指定子 Tag，不隐式作用于兄弟或后代；会丢失该子 Tag 的独立身份。不能同时保留子 Tag 的 Bit，不能串联规则。
5. 提交 DefaultGame.ini 与业务资产。Bit Index 由排序后的完整列表决定，不作为跨版本存档或网络协议中的持久 ID。

## 收集和校验

扫描 /Game 与所有已启用的项目内容插件中的相关资产（包含软引用和未被当前关卡引用的资产），按明确字段白名单收集：

类改名后尚未重新保存的资产也会依据 Core Redirects 中的旧类名参与扫描，无需先打开或重新保存资产。

- Unit：InitialRuntimeTags。
- Ability：AbilityTag、AbilityTags、RequiredOwnerTags、BlockedOwnerTags、RequiredTargetTags、BlockedTargetTags。
- Effect：GrantedTags、BlockedAbilityTags。
- Project Settings：StateTagBindings[].GrantedTags，同时检查 StateFlag 为单个非零状态位。

属性 Tag 与 EffectTag 不占 Bit。GAS 的外部 OwnedTags 继续投影到已存在的目录；这条过滤路径不要求收录全部 GAS Tag。

PIE 前执行全项目 Validate；失败时显示报告并禁用该次 PIE 中的 Mass 单位创建。Cook 开始时强制 Validate，报错并取消 by-the-book Cook。两者都不会 Generate 或写配置。运行时每个 World 初始化校验配置，资产首次编译时检查 Tag 是否精确收录或存在显式父 Tag 规则。

首次升级需要手动 Generate 并 Apply。旧 /Game/Test/TagCatlog 已不再被 Settings 引用；旧资产中的代码专用 Tag 若没有业务资产引用，需要手动补入 Runtime Tags。State Tag Bindings 保存在 DefaultGame.ini，不再需要 StateTagMapping 资产。

## 验证

自动化测试前缀为 Massbility.RuntimeTags，覆盖精确匹配、显式父 Tag 规则、确定性排序、非法配置、预览不修改 Settings，以及当前项目资产的扫描结果。ProjectScan 只在临时 Settings 对象中验证候选列表，不保存配置。
