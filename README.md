# Spire

基于 Cocos2d-x 4.0 的 C++20 / xmake 工程。启动后进入主菜单；点击 `START` 可进入中文占位模式选择页，支持**单人第一章分支冒险**与**双人本地调试**（其余主菜单选项暂仅保留悬停/按下/点击变色反馈）。主菜单使用 MiSans DemiBold（小米），字形来自设计导出的轮廓，不需要安装字体。

## 当前进度（战斗核心、状态与第一章占位冒险）

### 1. 引擎无关的战斗与冒险规则核心（`src/game/` -> 静态库 `spire_game`）
- **原子动作队列与双语事件流**（`Action.*` / `BattleEngine.*` / `BattleEvent.*`）：
  - 卡牌、被动、遗物与状态只向双端队列压入原子动作（`enqueueBottom` 常规排队、`enqueueTop` 即时插队），带单次清空上限保护与 RAII 重入守卫（`ReentrancyNotAllowed`）。
  - 保留 `toString()` / `formatEvent()` 英文内部调试接口供测试和排查使用，同时提供 `toDisplayName()` / `formatEventDisplay()` 输出解析角色中文名与卡牌中文名的界面展示日志。
- **确定性抽洗与四牌堆管理**（`Deck.*`）：
  - 支持抽牌堆 / 手牌（上限 10 张）/ 弃牌堆 / 消耗堆；使用显式 `uint64_t` 种子驱动确定性 Fisher-Yates 洗牌；抽牌堆空时自动洗入弃牌堆并抛出 `DeckShuffled`，手牌满 10 张时停止抽牌并抛出 `HandFull`（未抽出的牌保留在抽牌堆顶）。打出的牌在自身效果结算完成后再归入弃牌堆或消耗堆，致死出牌保证先发出 `CardMoved` 再发出唯一的 `BattleEnded`。
- **组合式卡牌多态与测试卡目录**（`Card.*`）：
  - 卡牌由 `CardDef` + 多个 `IEffect` 组件组合而成，内置伤害、护盾、施加状态、抽牌、回能 5 个基础效果；`CardRegistry::createTestCatalogRegistry()` 提供 9 张测试卡：`strike`（打击）、`defend`（防御）、`inflame`（测试·力量，消耗）、`neutralize`（测试·虚弱）、`thunderclap`（测试·群体易伤）、`poison_dart`（测试·中毒）、`draw_three`（测试·抽牌）、`barricade_stance`（测试·留盾）、`ally_shield`（测试·友方护盾）。
- **状态规则与实时动态伤害预览**（`BattleEngine.*` / `Action.*` / `Card.*`）：
  - **伤害与护盾**：非穿透伤害按 64 位防溢出流程 `base + 力量 -> max(0) -> 虚弱(×3/4 向下取整) -> 易伤(×3/2 向下取整)` 计算，先扣护盾再扣血；护盾在各自下回合开始时清零（第 1 回合保留 `OnBattleStart` 赋予的护盾；带 `RetainBlock` 时保留）。
  - **状态触发与衰减**：`Poison`（中毒）在目标回合开始时触发、穿透护盾且无视力量/虚弱/易伤，随后衰减 1 层；`Weak`（虚弱）与 `Vulnerable`（易伤）在持有者回合结束时衰减 1 层；`Strength`（力量）不衰减。
  - **动态预览**：`BattleEngine::previewDamage()` 与实际结算共用同一套 `computeModifiedDamage()`，`formatCardDescription()` 与敌人意图均随力量/虚弱/易伤实时更新（多敌群体伤害差异时显示区间如 `6~9`）。
- **同步多玩家回合与扩展钩子**（`Combatant.hpp` / `Types.hpp`）：
  - 支持 1~N 名玩家同步出牌（全部存活玩家结束回合后进入敌方回合）；所有出牌/结束回合返回 `CommandResult`，非法操作不扣能量与手牌并返回 `CommandRejected`。
  - 同一触发时机严格按 **角色被动（`ICharacterPassive`）→ 遗物（`IRelic`，装备顺序）→ 状态（施加顺序）** 结算；护盾事件记录来源与目标（`GainBlockAction(sourceId, targetId, amount)`）并广播 `OnBlockGained`。
- **第一章单人分支冒险状态机**（`Adventure.*`）：
  - 引擎无关的 `AdventureRun` 管理有向图路线节点、跨战斗血量与永久牌组承接、战后 3 选 1 卡牌奖励（可跳过）及胜负结算，并内置半血动态变招的 `ReactiveBruteAI`。

### 2. 中文可点击占位界面（`src/scenes/`）
- **单人冒险链路**：`MainMenuScene (START)` → `ModeSelectScene` → `CharacterSelectScene` → `MapScene`（4 节点分支占位路线）→ `BattleDebugScene` → `RewardScene` → `RunResultScene`。
- **双人本地调试链路**：`ModeSelectScene` → `CharacterSelectScene` → 双人 `BattleDebugScene`（支持 P1/P2 切换操作、`测试·友方护盾`、基础/测试牌组切换与严格目标校验开关）。
- 战斗界面支持动态手牌/意图数值、阵亡目标自动切至首个存活目标、终局禁用战斗操作、窗口缩放自适应与中文战斗日志/拒绝提示。

### 3. 独立单元测试（`tests/` -> 目标 `spire_tests`）
- 共 **25 组**引擎无关回归测试：涵盖基础打/防回合、抽洗与手牌上限、确定性种子复盘、非法指令校验、中毒/留盾/力量/虚弱/易伤与回合末衰减、触发顺序与 `enqueueTop` 插队、动态意图与极大生命值半血边界、动态伤害预览与实算一致性、0 基础伤害与防溢出边界、双人同步回合与出牌阵亡推进、致死 `CardMoved -> BattleEnded` 顺序、友方加盾来源追踪、重入拒绝守卫、第一章双分支冒险/奖励/战败/外源引擎拦截，以及中文错误提示与中文事件格式化。

---

## 队友协作与功能接入口

后端规则集中在 `src/game/`（零 Cocos2d-x 依赖），界面集中在 `src/scenes/`，两者通过清晰的数据接口隔离，队友可按需独立替换或扩展：

| 扩展方向 | 核心文件 | 接入口与修改方式 |
| --- | --- | --- |
| **新增卡牌与效果** | `src/game/Card.hpp/.cpp`<br>`src/game/Action.hpp/.cpp`<br>`src/game/Types.hpp` | 继承 `IEffect` 实现 `enqueue()` 与 `describeDynamic()`，在 `CardRegistry` 注册 `CardDef`；如需新状态或原子操作，在 `Types.hpp` 增补枚举/中文名并在 `Action.*` 新增 `IAction` 子类。 |
| **新增角色被动与遗物** | `src/game/Combatant.hpp`<br>`src/game/BattleEngine.hpp` | 分别继承 `ICharacterPassive` 和 `IRelic` 实现 `onTrigger(TriggerTiming, BattleEngine&, ActorId, const BattleEvent&)`，通过 `PlayerSetup::passive` / `PlayerSetup::relics` 注入开战。 |
| **新增敌人与动态意图 AI** | `src/game/Combatant.hpp`<br>`src/game/Adventure.hpp/.cpp` | 继承 `IEnemyAI` 实现 `decideIntent()`、`enqueueIntentActions()` 与可选的 `refreshIntentOnStateChange()`（状态/血量变化时即时变招）；在 `AdventureRun::populateEncounter()` 替换或扩充遭遇表。 |
| **接入正式地图系统** | `src/game/Adventure.hpp/.cpp`<br>`src/scenes/MapScene.cpp` | 1. 将 `Adventure.cpp` 中的 `buildAct1Map()` 替换为正式地图生成器（或外部传入 `std::vector<MapNode>`），并在 `availableNextNodes()` 支持多起点（返回所有 `row == 0` 节点）。<br>2. 扩充 `MapNodeKind` 与 `RunPhase`（如精英、营火、商店、事件、宝箱），让 `enterNode()` 按节点类型推进阶段。<br>3. 在 `AdventureRun` 扩展金币/遗物列表/角色被动，并在 `enterNode()` 组装 `PlayerSetup` 时注入。<br>4. 正式地图美术界面直接重写或替换 `MapScene.cpp`，通过 `std::shared_ptr<AdventureRun>` 读取节点和触发进入即可。 |
| **替换美术与交互界面** | `src/scenes/ModeSelectScene.*`<br>`CharacterSelectScene.*` / `MapScene.*`<br>`BattleDebugScene.*` / `RewardScene.*`<br>`RunResultScene.*` | 上述 6 个场景均为纯文字占位层，可按场景逐个替换为正式 Cocos2d-x 美术界面而无需改动 `src/game/`。主菜单仅在 `MainMenuScene.cpp` 挂了 `START` 跳转钩子，未改动主菜单动画与装饰文件。 |
| **后续接入 2P 局域网联机** | `src/game/BattleEngine.hpp` | `BattleEngine` 完全由显式 `seed` + `PlayCardCommand` / `EndTurnCommand` 确定性推进并输出 `BattleEvent`，后续只需在场景与引擎间加一层会话适配（本地直连 / 局域网指令同步）即可复用全部规则。 |

---

## 构建与测试

需要 Windows、xmake 3.0.8+，以及 Visual Studio 的「使用 C++ 的桌面开发」工作负载（含 Windows SDK、CMake 3.18+ 和 Ninja）。官方 v4.0 Windows 预编译库是 **32 位**，所以项目默认目标为 x86，可以在 64 位 Windows 上运行。`xmake.lua` 已为所有目标统一启用 C++20、`/utf-8` 与 `/W4`（当前全目标 0 警告）。

```powershell
# 构建并运行主程序（点击 START 进入中文冒险/双人调试链路）
xmake -y
xmake run spire

# 构建并运行独立战斗核心单元测试（不依赖 Cocos2d-x）
xmake build -y spire_tests
xmake run spire_tests
```

直接在项目根目录构建，不需要先运行 `xmake f`。默认构建 Windows x86 Debug，产物为 `build/windows/x86/debug/spire.exe`。不带 `-y` 运行 `xmake` 也可以，首次安装依赖时按提示确认。

首次构建需要访问 GitHub。xmake 自动下载、校验并编译引擎，复用用户级包缓存；不需要手动安装 Cocos2d-x 或复制 DLL。`packages/cocos2d-x/` 只存包定义和构建适配，不存引擎文件。

如需 Release，可运行 `xmake f -m release` 后再运行 `xmake`。用 `xmake project -k compile_commands` 可生成编辑器索引。

## 目录

| 路径 | 用途 |
| --- | --- |
| `src/app/` | 平台入口与应用生命周期 |
| `src/scenes/` | Cocos2d-x 场景与界面交互（主菜单 + 中文占位冒险/战斗调试链路） |
| `src/game/` | 不依赖引擎的战斗与冒险规则（静态库 `spire_game`） |
| `tests/` | 独立于引擎的战斗与冒险核心单元测试（目标 `spire_tests`） |
| `assets/` | 游戏资源，构建时复制到可执行文件旁的 `Resources/` |
| `packages/cocos2d-x/` | 引擎依赖及构建适配 |
