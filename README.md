# Spire

基于 Cocos2d-x 4.0 的 C++20 / xmake 工程。启动后进入主菜单；点击 `START` 可进入模式选择、角色选择占位页以及纯文字可点击战斗调试台（其余主菜单选项暂仅保留悬停/按下/点击变色反馈）。主菜单使用 MiSans DemiBold（小米），字形来自设计导出的轮廓，不需要安装字体。

## 当前进度（战斗核心与调试链路）

### 1. 引擎无关的战斗规则核心（`src/game/` -> 静态库 `spire_game`）
- **原子动作队列与事件解析流**（`Action.*` / `BattleEngine.*` / `BattleEvent.*`）：卡牌、被动、遗物与状态只向双端队列压入原子动作（支持 `enqueueBottom` 常规排队与 `enqueueTop` 即时插队），逐步结算并输出结构化 `BattleEvent` 日志（提供 `formatEvent()` 单行 Debug 输出），带单次清空上限保护防止死循环。
- **确定性抽洗与四牌堆管理**（`Deck.*`）：支持抽牌堆 / 手牌（上限 10 张）/ 弃牌堆 / 消耗堆；使用显式 `uint64_t` 种子驱动确定性 Fisher-Yates 洗牌；抽牌堆空时自动洗入弃牌堆并抛出 `DeckShuffled`，双堆均空时停止抽牌，手牌满 10 张时停止抽牌并抛出 `HandFull`（未抽出的牌保留在抽牌堆顶）。打出的牌在其自身效果结算完成后再进入弃牌堆或消耗堆。
- **组合式卡牌多态与注册表**（`Card.*`）：卡牌由静态元数据 `CardDef` + 多个 `IEffect` 多态组件拼装而成，内置伤害、护盾、施加状态、抽牌、回能 5 个基础效果，并预置初始打/防牌：`strike`（1 费单体打 6）与 `defend`（1 费自身 5 盾）。
- **核心结算规则与扩展钩子**（`Combatant.hpp` / `Types.hpp`）：
  - 伤害先扣护盾再扣血；护盾在各自下回合开始时清零（第 1 回合保留 `OnBattleStart` 赋予的开局护盾；带 `RetainBlock` 状态时不清除）；中毒（`Poison`）在目标回合开始时触发、绕过护盾直接掉血并衰减 1 层。
  - 预留 `ICharacterPassive`、`IRelic`、`IEnemyAI` 接口，同一触发时机严格按 **角色被动 → 遗物（装备顺序） → 状态（施加顺序）** 结算，并支持敌人在状态变化时即时刷新意图（`EnemyIntentUpdated`）。
- **同步玩家回合与 Debug 指令校验**：底层支持 1~N 名玩家同步出牌（按出牌先后顺序串行结算，全部存活玩家结束回合后进入敌方回合）；所有出牌/结束回合指令均返回 `CommandResult`，非法操作（能量不足、目标缺失/错误/已死亡、非本人手牌、已结束回合等）不消耗能量与卡牌，并输出 `CommandRejected` 事件与可读 Debug 信息。

### 2. 纯文字可点击占位界面（`src/scenes/`）
- 跳转链路：`MainMenuScene (START)` → `ModeSelectScene`（`1P Solo` / `2P Co-op`）→ `CharacterSelectScene`（占位角色 `Vanguard` / `Alchemist` 与卡组预设 `Basic` / `Extended`）→ `BattleDebugScene`（纯文字色块可点击战斗调试台）。
- 调试台支持点选目标（含已死亡敌人与友方）、出牌、切换 `Basic`（5 Strike + 5 Defend）/ `Extended`（含中毒/抽牌/留盾/友方护盾测试卡）卡组、测试动态变意图敌人（`Enraging Brute` 半血切换意图）、切换 `Strict Target` 严格目标校验，并实时显示最近 8 条事件流日志与红/绿校验反馈条。

### 3. 独立单元测试（`tests/` -> 目标 `spire_tests`）
- 覆盖 15 组核心流程与边界用例：初始打/防回合闭环、抽洗与双空牌堆、手牌上限 10、同种子确定性复盘、9 类非法指令 Debug 拒绝、中毒穿盾衰减与留盾状态、`enqueueTop` 插队与触发优先级顺序、敌人半血即时变意图、双人同步交替出牌与胜负结算、双人出牌期间阵亡回合推进、致死出牌先 `CardMoved` 后唯一 `BattleEnded`（含中毒/反伤/`OnTurnEnd` 终局）、友方加盾来源追踪与广播、以及指令重入拒绝守卫。

## 构建与测试

需要 Windows、xmake 3.0.8+，以及 Visual Studio 的「使用 C++ 的桌面开发」工作负载（含 Windows SDK、CMake 3.18+ 和 Ninja）。官方 v4.0 Windows 预编译库是 **32 位**，所以项目默认目标为 x86，可以在 64 位 Windows 上运行。

```powershell
# 构建并运行主程序（点击 START 进入调试战斗链路）
xmake -y
xmake run spire

# 构建并运行独立战斗核心单元测试（不依赖 Cocos2d-x）
xmake build spire_tests
xmake run spire_tests
```

直接在项目根目录构建，不需要先运行 `xmake f`。默认构建 Windows x86 Debug，产物为 `build/windows/x86/debug/spire.exe`。不带 `-y` 运行 `xmake` 也可以，首次安装依赖时按提示确认。

首次构建需要访问 GitHub。xmake 自动下载、校验并编译引擎，复用用户级包缓存；不需要手动安装 Cocos2d-x 或复制 DLL。`packages/cocos2d-x/` 只存包定义和构建适配，不存引擎文件。

如需 Release，可运行 `xmake f -m release` 后再运行 `xmake`。用 `xmake project -k compile_commands` 可生成编辑器索引。

## 目录

| 路径 | 用途 |
| --- | --- |
| `src/app/` | 平台入口与应用生命周期 |
| `src/scenes/` | Cocos2d-x 场景和界面交互（含模式/选角占位页与战斗调试台） |
| `src/game/` | 不依赖引擎的游戏规则（静态库 `spire_game`） |
| `tests/` | 独立于引擎的战斗核心单元测试（目标 `spire_tests`） |
| `assets/` | 游戏资源，构建时复制到可执行文件旁的 `Resources/` |
| `packages/cocos2d-x/` | 引擎依赖及构建适配 |
