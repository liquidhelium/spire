# Gemini 开发任务书 · 双人局域网合作战斗

请直接在 Spire 当前 C++ 工程实现双机联机，从真实游戏入口完成一场合作战斗，再交给 Codex 复验。请交付代码、测试、操作说明和实测证据。本文中的“已具备”指已有组件，下面所有验收项须重新验证。

**本轮只负责局域网联机。** 根目录 GEMINI.md 与 docs/CODEX_REVIEW.md 的手牌、地图和开场美术返工已由另一位同学接手。本轮只为联机添加必要入口、房间控件和状态提示。若合并时两份任务书有冲突，联机部分按本文执行。

## 开工与协作

1. 在含 xmake.lua 的仓库根目录运行 `git status -sb`、`git log -1 --oneline`，阅读 [README](../README.md) 和 [UI 交接说明](UI_HANDOFF.md)。从当前版本增量修改，保护已有工作区。建议独立分支 `feature/lan-coop`。不要重置、覆盖同学的改动、自动提交或推送。
2. 先按文末命令构建并运行基线。现有 libuv TCP、协议、主机和远端会话可复用，无需云服务或第二个引擎。房主同时是玩家，客户端是第二名玩家。两个进程必须通过真实 TCP 交换数据。
3. 按“无界面联调 → 房间 → 游戏入口 → 双人战斗 → 异常恢复 → 复验”推进。每一步都有可复查结果。没有第二台电脑时先完成所有可在本机验证的工作，交付可直接用于双机实测的同一份程序。

## 课程范围

本任务以提交 `6a59730` 为审查基线。课程说明第 3 页选题三第 7 项要求两台设备建房或加入、准备、进入并结束一场合作战斗。每人独立角色、手牌和能量。第 4 页将整章联机、断线重连、房间发现列为选做，并要求 README 说明联机准备步骤。

## 第一阶段交付范围

模式选择增加「局域网合作」，保留单人冒险和同机调试。两台电脑运行同一构建。房主创建房间，显示可复制的局域网 IPv4 和端口（建议默认 TCP 24680，可改）。另一台输入地址加入。房间显示双方连接、选角、准备状态。可同角色，改角色清除本人准备。两人就绪后仅房主能开战。先用现有 StartCoopBattle 的巡逻兵和狂暴怪。胜负同步后双方返回房间并清空准备，可再次开战。

## 先读这些文件

| 文件 | 已具备或需要关注的部分 |
|---|---|
| [Application.cpp](../src/app/Application.cpp)、[ModeSelectScene.cpp](../src/scenes/ModeSelectScene.cpp)、[CharacterSelectScene.cpp](../src/scenes/CharacterSelectScene.cpp) | 当前工厂只创建 LocalGameSession。同机双人调试选完两人后直接开战，不能当作局域网入口 |
| [TcpTransport.cpp](../src/net/TcpTransport.cpp)、[Transport.hpp](../include/spire/net/Transport.hpp) | IPv4、libuv、单连接、收发回调、poll。检查第二位访客连接时不挤掉已入房的玩家 |
| [Protocol.hpp](../include/spire/net/Protocol.hpp)、[Protocol.cpp](../src/net/Protocol.cpp) | 当前协议 v3 已有 Request、Update、Hello。解码时不兼容版本直接返回空值，须避免客户端一直停在连接中 |
| [RemoteGameSession.cpp](../src/net/RemoteGameSession.cpp)、[LocalGameSession.cpp](../src/session/LocalGameSession.cpp) | 复用主机去重、分发、私有视图过滤与 StartCoopBattle。现有 HostGameSession 自身没有实现 IGameSession |
| [GameSession.hpp](../include/spire/session/GameSession.hpp)、[GameSessionScene.cpp](../src/scenes/GameSessionScene.cpp) | UI 只消费快照、提交请求。关注 controlledPlayers、选牌归属、待确认操作与单机重新开始按钮 |
| [TransportTests.cpp](../tests/TransportTests.cpp)、[SessionTests.cpp](../tests/SessionTests.cpp) | 已有真实回环和会话单测。须增加串起房间与战斗的端到端测试 |

## 实现顺序和代码归属

1. **先打通无界面回环联调。** [Transport.hpp](../include/spire/net/Transport.hpp) 的 createTcpTransport 已提供 listen、connect、poll 和断开回调。新增 LanRoomController 持有传输和会话，独立于场景生命周期。每帧非阻塞 poll，切场景保持连接，退房解绑回调并关闭。不要把 poll 放在 GameSessionScene 动画提前返回之后。TcpTransport 已拆帧，向 receive 交付解帧后的消息体，发送只加一次长度前缀。
2. **让房主同时成为可操作的 P1。** [HostGameSession](../src/net/RemoteGameSession.cpp) 已有内部 LocalGameSession、请求去重、广播和按接收者过滤。增加本地 IGameSession 适配器，P1 提交到同一权威处理函数，本地通过队列收到 P1 过滤后的更新。P2 使用 RemoteGameSession。全局只有房主执行 BattleEngine。不要让房主 UI 再建第二个 LocalGameSession，也不要让两台机器各自开战。
3. **建立房间状态和命令权限。** 建议 Idle → Connecting/Hosting → Lobby → InBattle → Result → Lobby。扩展 [Protocol.hpp](../include/spire/net/Protocol.hpp) 和编解码，区分握手、选角、准备、房间快照、离开和战斗消息。如改变线格式更新协议版本和测试。房主绑定连接到席位，按席位构造角色配置，用实际分配的 ActorId 绑定战斗控制权。客户端只上送自己的选择和操作，不能指定角色属性、战斗结果、另一人配置或强制开局。版本不兼容、房满、地址错误、端口占用与超时要可见。
4. **收紧已有战斗入口。** 当前 HostGameSession::receive 允许开局类请求，不能直接暴露给访客。房间层仅允许房主在双方准备后开战。战斗期客户端只允许 PlayCard、EndTurn、SelectCard，校验当前战斗、所属席位与请求编号。拒绝只反馈给请求者，不打断队友操作。重复请求不能二次结算。每场有独立标识，重新开局清理上一局待处理命令。
5. **接游戏入口。** [Application.cpp](../src/app/Application.cpp) 目前工厂只创建本地会话。新增局域网分支，Lobby 收到有效开战快照后把已有会话交给 [GameSessionScene](../src/scenes/GameSessionScene.cpp)。保留单人路径。联网禁用切人、客户端自行重开和同机调试入口。显示自己与队友的角色、生命、护盾、能量和是否结束回合。自己手牌、弃牌及选牌候选按现有 tailorFor 过滤，新增抽牌堆查看同样按席位过滤，不发送实际抽取顺序。队友选牌时显示等待。双方都结束后统一进入敌方回合。
6. **处理异步交互。** 出牌后按玩家和请求 ID 跟踪待确认操作，收到本人的成功或拒绝再解除锁定。超时、断线可退出。队友更新不能解除本人的等待。按 battleId、revision 和事件区间去重，动画、日志与网络收发分开。心跳超时或连接关闭时停止输入，显示原因并回到可重新建房或加入的页面。首版不承诺原局恢复。

## 房间与回合行为

| 时机 | 双方应观察到的行为 |
|---|---|
| 创建、加入 | 房主占 P1，等待 P2。访客输入房主 IPv4 与端口，握手成功才显示加入。没有可用地址、格式错误或无法连接时可返回重试 |
| 选角、准备 | 每人只改自己。角色使用游戏注册的初始属性和标准起始牌组。未选角不能准备，可取消准备。P2 未到或有人未准备时开战按钮禁用，主机也要拒绝对应命令 |
| 开战 | 只由主机生成一次初始状态。双方收到同一个 battleId，公共状态一致，各自只能控制一个角色。大厅消息和前一局请求不得作用到新战斗 |
| 玩家回合 | 允许双方依次或接近同时提交操作，按主机接收与结算顺序处理。若先到的操作令后续目标失效，后者按规则拒绝、恢复手牌并显示原因，不能扣牌或扣能 |
| 结束回合 | 已结束者等待，队友仍可操作。按现有引擎的存活与回合判定进入敌方阶段，只结算一次。状态、意图、阵亡与胜负均跟随主机 |
| 结算、退出 | 胜负两端一致。双方确认返回后清空准备，可在同一连接再战。任一方主动退房或异常掉线时对方收到提示并能退出，释放监听端口。不得静默切回同机控制队友 |

## 与 UI 同学并行

Gemini 负责联机功能闭环，包括房间控制器、协议、会话、**可直接操作的基础房间页**、进入按钮、等待与断线提示、测试和联机说明。UI 同学负责整体视觉样式与后续控件美化。已有房间页时对接现有控件，避免另造一套。没有现成页面时用现有项目控件先做可操作版本，不能只留接口等待 UI 同学。

建议将页面放在独立的 LanLobbyScene，将连接和房间状态放在独立的 LanRoomController。ModeSelectScene 只增加入口，GameSessionScene 只增加必要的联机行为。保留本地双人调试的角色切换与重开，不改地图、手牌外观、商人和单人流程。

向 UI 同学交付一份接口表，列出房间阶段、双方席位与准备状态、房主地址、错误原因、本人可操作项，以及创建、加入、选角、准备、取消、开战、退房与再战的调用入口。界面文案用中文，避免让场景直接处理套接字。

## 构建与回归

Windows x86、Visual Studio C++、Cocos2d-x 4.0、C++20、xmake。以下命令在项目根目录执行。

~~~powershell
git status -sb
xmake f -y -p windows -a x86 -m release
xmake build -y spire
xmake build -y spire_tests
xmake run spire_tests
git diff --check
git diff --cached --check
xmake run spire
~~~

建议新增 `tests/LanCoopTests.cpp`，在 [BattleEngineTests.cpp](../tests/BattleEngineTests.cpp) 的测试入口注册并计入总数。每个网络测试设置超时、清理连接，失败时报告卡在哪个阶段。覆盖 P1 和 P2 同时使用相同请求号、重复提交、非法目标、版本不匹配、准备后改角、回合结束、断开再建房。只要更改现有协议测试，就说明为什么，并保留旧版本拒绝验证。

## 验收与演示

- 本机启动两进程，访客连接 127.0.0.1。新测试必须串起真实 TCP、房间状态、主机本地操作和远端会话。验证未准备不能开、访客不能重开、不越权、重复包、无效牌、同时出牌、选牌等待、双方结束回合、胜负、再战及断开。保留既有 85 项测试。
- 两台电脑接入彼此可达的同一局域网，运行相同版本。房主显示或用 ipconfig 查询活动网卡的 IPv4，访客填写该地址和同一端口。检查 Windows 专用网络对该程序的入站许可。访客不能填 127.0.0.1 或 0.0.0.0。
- 分别录下两端建房到结算。对比双方公共状态、伤害和回合；确认手牌、能量消耗和选牌权限各自独立。模拟一方离开，另一方可退回。最后把实际菜单路径、端口、准备步骤和故障处理写入 README。回环成功不能替代双机验收。

## 交付给 Codex 复验

请更新 [README](../README.md) 的联机准备与双机操作说明，新增 `docs/LAN_HANDOFF.md`。保留 UI 同学的交接文档。联机交接至少包含以下内容。

1. 基线、变更文件与职责、可执行文件位置、构建命令、测试通过数和失败项。
2. 建房至结算的消息时序、协议版本、玩家控制权限、隐私过滤、重复请求、超时和退出策略。
3. UI 对接入口、两端实机截图或录屏位置、复现用角色与操作顺序。截图覆盖双方准备、不同手牌、单方结束、同步结算和断开提示。
4. 按下表逐项填写“通过／失败／未验证”，附证据和已知限制。不要把单进程模拟、双进程回环和真实双机混为同一个结果。

| 编号 | 验收项 | 证据 |
|---|---|---|
| LAN-01 | 构建、原有规则和新增网络测试 | 完整命令、退出码与结果摘要 |
| LAN-02 | 本机两个游戏进程完成一局并再战 | 两端画面、战斗编号、关键回合与结算 |
| LAN-03 | 不可越权或重复扣费，选牌与私有手牌正确 | 用例名与结果 |
| LAN-04 | 无效地址、端口占用、掉线后不死锁，可再次建房 | 复现步骤与提示 |
| LAN-05 | 两台设备同局域网实战并结束 | 两端实测记录，缺第二台设备则标未验证 |
| LAN-06 | 单人冒险、同机双人调试仍可正常进入 | 回归结果 |

本轮不要求整章联机、断线续局、自动搜房或公网服务。先确保双人合作战斗稳定完成，不在这轮改变第一章经济和多人冒险规则。
