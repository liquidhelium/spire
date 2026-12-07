# Spire

基于 Cocos2d-x 4.0 的 C++20 / xmake 工程。启动后进入主菜单；点击 `START` 可进入中文占位模式选择页，支持**单人第一章分支冒险**与**双人本地调试**（其余主菜单选项暂仅保留悬停/按下/点击变色反馈）。主菜单使用 MiSans DemiBold（小米），字形来自设计导出的轮廓，不需要安装字体。

## 当前进度（第一版双角色卡池、战斗核心、自选开局与第一章占位冒险）

### 1. 引擎无关的战斗与冒险规则核心（`src/game/` -> 静态库 `spire_game`）
- **原子动作队列与双语事件流**（`Action.*` / `BattleEngine.*` / `BattleEvent.*`）：
  - 卡牌、被动、遗物与状态只向双端队列压入原子动作（`enqueueBottom` 常规排队、`enqueueTop` 即时插队），带单次清空上限保护与 RAII 重入守卫（`ReentrancyNotAllowed`）。
  - 保留 `toString()` / `formatEvent()` 英文内部调试接口供测试和排查使用，同时提供 `toDisplayName()` / `formatEventDisplay()` 输出解析角色中文名与卡牌中文名的界面展示日志（界面术语统一映射为 `算力` / `幻觉` / `量化堆`）。
- **确定性抽洗与四牌堆管理**（`Deck.*`）：
  - 支持抽牌堆 / 手牌（上限 10 张）/ 弃牌堆 / 量化堆（消耗堆）；使用显式 `uint64_t` 种子驱动确定性 Fisher-Yates 洗牌；抽牌堆空时自动洗入弃牌堆并抛出 `DeckShuffled`，手牌满 10 张时停止抽牌并抛出 `HandFull`。
  - 支持弃牌堆定向回顶、手牌本场升级与精确复制；能力牌（`Power`）打出后触发 `PowerRemoved` 移出本场战斗，**不进入量化堆也不触发 `OnCardExhausted`**；致死出牌保证先发出 `CardMoved` 再发出唯一的 `BattleEnded`。
- **正式第一版双角色卡池（28 × 2 = 56 张）**（`Card.*` / `OfficialCards.cpp`）：
  - 已下线全部旧测试卡，由 `CardRegistry::createOfficialRegistry()` 统一注册 **28 张基础卡 + 28 张升级 `+` 卡**，支持稀有度（`Starter / Common / Uncommon / Rare`）、卡池归属（`大肥鱼 / 小肥鱼 / 共用`）、`isXCost` 与 `artPath` 元数据（插画资源暂未拷入仓库，后续可直接按 `artPath` 挂载）。
  - 角色配置：`大肥鱼`（80 HP，初始 10 张含 `提示词越狱`，16 张奖励池）与 `小肥鱼`（70 HP，初始 10 张含 `数据投毒`，15 张奖励池）。
- **伤害分级、状态规则与实时动态预览**（`BattleEngine.*` / `Action.*` / `Card.*`）：
  - **三类伤害（`DamageKind`）**：`Attack`（攻击伤害，64 位防溢出结算 `base + 算力×倍率 -> max(0) -> 虚弱(×3/4) -> 易伤(×3/2)`，先扣护盾再扣血，并触发受击者 `反向代理` 反伤）；`Effect`（反伤与亡语爆炸，先扣护盾再扣血、无视算力/虚弱/易伤且不二次触发反伤）；`Piercing`（`幻觉` 穿透护盾且无视增减伤）。
  - **完整状态体系**：除 `算力`（`Strength`）、`幻觉`（`Poison`）、`虚弱`（`Weak`）、`易伤`（`Vulnerable`）、`留盾`（`RetainBlock`）外，新增 `每回合算力`（`StrengthPerTurn`）、`每回合群体幻觉`（`PoisonAllEnemiesPerTurn`）、`反向代理`（`ThornsThisTurn`，下回合开始失效）、`权重泄露`（`WeightLeak`，阵亡时按层数 × 最大生命对全体敌方造成 `Effect` 伤害并支持连锁引爆）与 `量化护盾`（`BlockOnExhaust`）。
  - **特殊机制与动态预览**：支持 X 费（`并发洪流`，≥0 费可打并动态显示 `×X`）、按当前护盾造伤（`算力反冲`）、多倍算力（`思维链爆发` 3×/5×）、条件追加段数（`闭源崩塌` 实时提示 `当前 1/2 段`）以及 64 位安全翻倍护盾/幻觉。
- **战内选卡状态机**（`BattleEngine.*`）：
  - 通过 `PendingCardSelection` + `submitCardSelection()` 挂起需要选牌的结算流程（`量化压缩` 选量化手牌、`热补丁` 选升级手牌、`上下文回溯` 选弃牌回顶；`热补丁+` 直接全手牌升级不弹窗），挂起期间拒绝出牌/结束回合（`PendingSelectionRequired`），非法选择返回 `InvalidSelection` 且不破坏挂起状态。
- **同步多玩家回合与扩展钩子**（`Combatant.hpp` / `Types.hpp`）：
  - 支持 1~N 名玩家同步出牌；同一触发时机严格按 **角色被动（`ICharacterPassive`）→ 遗物（`IRelic`，装备顺序）→ 状态（施加顺序）** 结算，含 `OnCardExhausted` 与 `OnBlockGained` 广播。
- **第一章单人分支冒险状态机**（`Adventure.*`）：
  - 引擎无关的 `AdventureRun` 管理有向图路线节点、跨战斗血量与永久牌组承接、按稀有度权重（普通 60 / 罕见 30 / 稀有 10）不重复抽取的战后 3 选 1 奖励、可选自定义初始卡组（`customStarterDeckIds`）及半血动态变招的 `ReactiveBruteAI`。

### 2. 中文可点击占位界面（`src/scenes/`）
- **单人冒险链路**：`MainMenuScene (START)` → `ModeSelectScene` → `CharacterSelectScene`（可进入 `DeckBuilderScene` 自选开局卡牌）→ `MapScene`（4 节点分支占位路线）→ `BattleDebugScene` → `RewardScene`（含稀有度与 `[X 费]` 标签）→ `RunResultScene`。
- **双人本地调试链路**：`ModeSelectScene` → `CharacterSelectScene`（支持自定义 P1/P2 开局卡组）→ 双人 `BattleDebugScene`（支持 P1/P2 切换操作、初始/体验牌组切换与严格目标校验开关）。
- **交互细节**：`DeckBuilderScene` 支持按卡池筛选、基础/升级卡混搭、分页增删与空卡组拦截；`BattleDebugScene` 在战内触发选卡时自动切换独占分页选牌面板，并支持阵亡目标自动重选、终局锁定与窗口缩放自适应；`Application.cpp` 已修复桌面端冷启动 `_viewPortRect` 未初始化导致主界面必须先缩放才能点击的问题。

### 3. 独立单元测试（`tests/` -> 目标 `spire_tests`）
- 共 **39 组**引擎无关回归测试：覆盖第一版 56 张正式卡全部核心机制（状态、三类伤害、`反向代理` 满盾反伤与下回合失效、`权重泄露` 攻击/幻觉/连锁引爆、能力牌不入量化堆、`KV 缓存复用` 量化加盾、X 费与动态描述、战内三类选卡状态机与挂起/非法拦截）、双人同步回合与致死 `CardMoved -> BattleEnded` 顺序、确定性种子复盘、重入拒绝守卫、稀有度权重奖励与自定义开局卡组，以及中文错误提示与中文事件格式化。

---

## 队友协作与功能接入口

后端规则集中在 `src/game/`（零 Cocos2d-x 依赖），界面集中在 `src/scenes/`，两者通过清晰的数据接口隔离，队友可按需独立替换或扩展：

| 扩展方向 | 核心文件 | 接入口与修改方式 |
| --- | --- | --- |
| **新增/调整卡牌与效果** | `src/game/OfficialCards.cpp`<br>`src/game/Card.hpp/.cpp`<br>`src/game/Action.hpp/.cpp` | 正式双角色卡池集中在 `OfficialCards.cpp`（含基础/升级 `+` 成对注册与 `artPath` 元数据）；新效果继承 `IEffect` 实现 `enqueue()` 与 `describeDynamic()`，新状态/原子动作分别扩展 `Types.hpp` 与 `Action.*`。 |
| **接入卡牌插画资源** | `src/game/Card.hpp`<br>`src/game/OfficialCards.cpp`<br>`src/scenes/BattleDebugScene.cpp` | 每张 `CardDef` 已预留 `artPath` 字段；将压缩后的插画放入 `assets/` 后，即可在场景卡片渲染层按 `def.artPath` 加载贴图，无需改动战斗核心。 |
| **新增角色被动与遗物** | `src/game/Combatant.hpp`<br>`src/game/BattleEngine.hpp` | 分别继承 `ICharacterPassive` 和 `IRelic` 实现 `onTrigger(TriggerTiming, BattleEngine&, ActorId, const BattleEvent&)`，通过 `PlayerSetup::passive` / `PlayerSetup::relics` 注入开战。 |
| **新增敌人与动态意图 AI** | `src/game/Combatant.hpp`<br>`src/game/Adventure.hpp/.cpp` | 继承 `IEnemyAI` 实现 `decideIntent()`、`enqueueIntentActions()` 与可选的 `refreshIntentOnStateChange()`（状态/血量变化时即时变招）；在 `AdventureRun::populateEncounter()` 替换或扩充遭遇表。 |
| **接入正式地图系统** | `src/game/Adventure.hpp/.cpp`<br>`src/scenes/MapScene.cpp` | 1. 将 `Adventure.cpp` 中的 `buildAct1Map()` 替换为正式地图生成器（或外部传入 `std::vector<MapNode>`），并在 `availableNextNodes()` 支持多起点（返回所有 `row == 0` 节点）。<br>2. 扩充 `MapNodeKind` 与 `RunPhase`（如精英、营火、商店、事件、宝箱），让 `enterNode()` 按节点类型推进阶段。<br>3. 在 `AdventureRun` 扩展金币/遗物列表/角色被动，并在 `enterNode()` 组装 `PlayerSetup` 时注入。<br>4. 正式地图美术界面直接重写或替换 `MapScene.cpp`，通过 `std::shared_ptr<AdventureRun>` 读取节点和触发进入即可。 |
| **替换美术与交互界面** | `src/scenes/ModeSelectScene.*`<br>`CharacterSelectScene.*` / `DeckBuilderScene.*`<br>`MapScene.*` / `BattleDebugScene.*`<br>`RewardScene.*` / `RunResultScene.*` | 上述 7 个场景均为纯文字占位层，可按场景逐个替换为正式 Cocos2d-x 美术界面而无需改动 `src/game/`。主菜单仅在 `MainMenuScene.cpp` 挂了 `START` 跳转钩子，并在 `Application.cpp` 补齐了启动期视口尺寸同步，未改动主菜单动画与装饰文件。 |
| **后续接入 2P 局域网联机** | `src/game/BattleEngine.hpp` | `BattleEngine` 完全由显式 `seed` + `PlayCardCommand` / `EndTurnCommand` / `CardSelectionCommand` 确定性推进并输出 `BattleEvent`，后续只需在场景与引擎间加一层会话适配（本地直连 / 局域网指令同步）即可复用全部规则。 |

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
