# Spire

基于 Cocos2d-x 4.0、C++20 和 xmake 的《Slay the Spire》式课程设计工程。当前包含双角色正式卡池、确定性战斗、第一章分支地图、奖励与结算，以及本地双人调试。界面使用中文占位控件，便于后续逐屏替换美术。

## 架构

```mermaid
flowchart TD
  App[应用入口 / 依赖组装] --> Scenes[Cocos 场景与导航]
  App --> Local[LocalGameSession]
  Scenes --> Session[IGameSession / Request / Snapshot]
  Local --> Session
  Remote[RemoteGameSession] --> Session
  Local --> Rules[战斗与冒险规则]
  Remote --> Protocol[消息编解码 / TCP 分帧]
  Host[HostGameSession] --> Protocol
  Host --> Local
  Scenes --> Platform[桌面窗口适配]
```

依赖单向指向规则与抽象接口。`src/scenes/` 就是表现层，不再另设一个反向包含场景的 `presentation` 模块。具体会话由 `src/app/` 通过 `SessionFactory` 注入，场景不直接实例化 `LocalGameSession`。

| 路径 | 职责 |
| --- | --- |
| `include/spire/game/` | 引擎无关的规则公共类型；实现位于 `src/game/` |
| `include/spire/session/` | 请求、快照、更新、会话接口与工厂；本地权威会话契约 |
| `include/spire/net/` | 远端/主机会话适配器、版本化消息、长度分帧与传输接口 |
| `include/spire/platform/` | 桌面窗口适配接口 |
| `src/game/` | 战斗、牌堆、卡牌内容、AI 和冒险规则；目标 `spire_game` |
| `src/session/` | 本地权威状态和会话快照映射；目标 `spire_session`，仅依赖规则层 |
| `src/net/` | 协议、远端/主机同步与 libuv TCP 传输；目标 `spire_net` |
| `src/scenes/` | 表现层：Cocos 场景、导航与输入；`GameSessionScene` 渲染地图、战斗、奖励和结算 |
| `src/platform/` | GLFW / Cocos 桌面事件适配 |
| `src/app/` | 程序入口和依赖组装 |
| `tests/` | 规则、会话及主机/远端协议回归测试 |

场景只提交 `session::Request`，读取 `session::GameSnapshot`，不持有或修改 `BattleEngine` / `AdventureRun`。本地与远端会话使用同一接口；请求包含玩家、作用域、编号和单调序列，快照按 revision 更新。

## 卡牌操作

手牌由独立 `HandView` 按数量自适应间距，以扇形排列。悬停会抬升、放大并转正；所有卡牌均通过拖入目标区域打出，点击不会选中或结算。拖动时冻结其他卡牌的悬停动效，目标区域向下延伸至手牌上缘。发牌、出牌飞行、目标连线、待机浮动和效果变色提供反馈；只有实际 HP 下降才显示红色受击反馈。窗口保持等比缩放，卡牌布局不因窗口比例改变而拉伸。

## 构建与运行

要求：Windows、xmake 3.0.8+、Visual Studio「使用 C++ 的桌面开发」工作负载（含 Windows SDK、CMake 3.18+ 和 Ninja）。官方 Cocos2d-x 4.0 Windows 预编译依赖为 32 位，因此工程默认使用 Windows x86。

```powershell
xmake -y
xmake run spire

xmake build -y spire_tests
xmake run spire_tests
```

首次构建会从 GitHub 下载、校验并编译 Cocos2d-x，依赖存入 xmake 用户缓存；无需手工安装引擎或复制 DLL。`packages/cocos2d-x/` 仅包含包定义与构建适配。运行时美术按 `assets/cards/`、`characters/`、`enemies/`、`backgrounds/`、`relics/` 分类，并复制到可执行文件旁的 `Resources/`；原始参考、生成规范和旧版本保留在[素材库](assets/素材参考/README.md)，不会复制进游戏包。

Release：

```powershell
xmake f -m release
xmake -y
```

## 当前规则内容

- `CardRegistry::createOfficialRegistry()` 注册双角色 56 张基础/升级卡，含稀有度、卡池、X 费和插画路径元数据。
- `RelicRegistry::createOfficialRegistry()` 注册 6 个正式遗物（大肥鱼初始 `自动备份`、小肥鱼初始 `预加载缓存`，以及 `前置堡垒机`、`涡轮散热扇`、`恶意载荷芯片`、`UPS备用电源`），覆盖战斗开始/回合开始/出牌/施加幻觉/回合结束/战斗结束 6 个触发时机；`AdventureRun` 默认装配角色初始遗物、跨战按装备顺序注入，并预留 `addRelic()` / `rollRelicRewards()` 供后续地图节点挂载（当前 `spire_tests` 共 53 项回归测试全通过）。
- 显式 `uint64_t` 种子驱动洗牌、遭遇和奖励；支持抽牌堆、手牌、弃牌堆和量化堆。
- 攻击、效果、穿透三类伤害；算力、幻觉、虚弱、易伤、留盾、反伤等状态。
- 原子动作队列、触发顺序、战内选牌挂起、动态伤害预览和中文事件日志。
- 1～N 名玩家同步回合；局域网主机持有权威规则，远端通过相同请求/快照接口操作。

新增卡牌从 `src/game/content/OfficialCards.cpp` 与规则效果接口入手，新增遗物从 `include/spire/game/battle/Relic.hpp` 与 `src/game/content/OfficialRelics.cpp` 入手；新增界面只消费快照，不应重新引入场景到可变规则对象的依赖。
