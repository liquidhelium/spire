# 局域网双人合作战斗开发交接文档（`LAN_HANDOFF`）

本交付按 [`docs/LAN_COOP_PLAN.md`](LAN_COOP_PLAN.md) 要求完成双人局域网（TCP）合作战斗全流程实现、自动化测试、本机双进程真实 TCP 联机实测与验收整理，供 Codex 独立复验以及 UI 同学并行对接。未修改第一章地图、手牌外观、商人及单人冒险逻辑，保留既有 [`docs/UI_HANDOFF.md`](UI_HANDOFF.md)。

---

## 1. 基线、变更文件与构建测试结果

- **开发基线**：已同步合入 `origin/master` 最新 UI 提交 `266a58e`（`feat(ui): unify adventure and combat screens with a shared sci-fi theme`，含 `f77fc89` 扇形手牌、网络地图与重设计战斗 HUD），在此基线上集成双人局域网联机并将联机大厅与战中联机覆盖层统一至 `ScreenSkin` 视觉体系。未重置仓库、未删除 stash、未提交或推送 GitHub。
- **可执行文件位置**：
  - 主程序：`build/windows/x86/release/spire.exe`（附 `Resources/` 与引擎 DLL，Windows x86 Release）
  - 测试程序：`build/windows/x86/release/spire_tests.exe`
- **构建与验证命令**（仓库根目录 PowerShell）：
  ```powershell
  git status -sb
  xmake f -y -p windows -a x86 -m release
  xmake build -y spire
  xmake build -y spire_tests
  xmake run spire_tests
  git diff --check
  git diff --cached --check
  ```
- **测试结果**：**94/94 通过，0 失败，0 编译警告**（保留全部 85 项既有规则/会话/传输/第一章测试 + 新增 9 项 `tests/LanCoopTests.cpp` 真实 TCP 端到端及复验补测用例）。

### 变更文件与职责清单

| 文件路径 | 变更类型 | 职责说明 |
|---|---|---|
| `include/spire/session/GameSession.hpp` | 修改 | 在 `GameSnapshot` 新增 `drawPile`（按席位过滤的无序抽牌堆视图）；在 `RequestContext` 新增独立 `battleId` 字段供同种子再战隔离 |
| `src/session/LocalGameSession.cpp` | 修改 | 生成规范排序的 `drawPile`（不泄露真实抽取顺序）；`nextContext` 自动携带当前 `battleId` |
| `include/spire/net/Transport.hpp`、`src/net/TcpTransport.cpp` | 修改 | 新增 `boundPort()`、`onRejectExtraConnection`（满房发送 `RoomFull` 并 `uv_shutdown` 优雅关闭，不挤掉 P2）、`LocalNetworkInterface` / `rankLocalNetworkInterfaces()` / `detectLocalNetworkInterfaces()`（优先物理 Wi-Fi/以太网，识别 WSL/VMware/Mihomo/Clash/Tailscale 等虚拟网卡，兼容校园网物理 `WLAN` 的 `100.64/10` 网段）与严格 `isValidConnectIPv4()` |
| `include/spire/net/Protocol.hpp`、`src/net/Protocol.cpp` | 修改 | 协议升级至 **v4**；新增 `RoomCommand`、`RoomState`、`RoomError`、`Ping`、`Pong`、`LanRoomPhase`、`LanSeatState`、`MessageCodec::encodeFrame()`、`MessageCodec::peekVersion()`、`RequestContext::battleId` 与 `GameSnapshot::drawPile` 编解码（范围校验完整，拒绝 v2/v3 旧包） |
| `include/spire/net/RemoteGameSession.hpp`、`src/net/RemoteGameSession.cpp` | 修改 | 新增 `HostGameSession::createLocalSession()` 本地 P1 适配器；`setBattleOnlyPolicy(true)` 限制战斗期仅允许 `PlayCard`/`EndTurn`/`SelectCard` 并强制校验 `context.battleId == current.battleId`（同种子再战仍拒旧战局请求）；拒绝回执仅发请求者；`tailorFor` 同步过滤 `drawPile`；`RemoteGameSession` 校验 `battleId` 并支持 `markDisconnected()` |
| `include/spire/net/LanRoomController.hpp`、`src/net/LanRoomController.cpp` | 新增 | 独立房间控制器与状态机、心跳/握手超时、版本不兼容显式报错、物理网卡优先排序、手工切换默认网卡（`selectHostAddress` / `formattedHostAddress`）、端口释放与重监听 |
| `src/app/Application.cpp` | 修改 | 在应用启动时通过 `net::setDefaultLanControllerFactory(...)` 装配真实 TCP 联机工厂，保留本地 `SessionFactory` |
| `src/scenes/ModeSelectScene.cpp` | 修改 | 保留新版双海报 `ScreenSkin` 布局，在右轨底部增加「局域网合作 (2P) · TCP 联机」主按钮，保留「单人冒险 (1P)」与「双人调试 (2P)」 |
| `src/scenes/LanLobbyScene.hpp`、`src/scenes/LanLobbyScene.cpp` | 新增 | 统一至 `ScreenSkin` 科幻主题的可操作联机大厅：建房/加入双切角卡片、按网卡名展示 `[物理]`/`[虚拟]` 候选列表、手工设为默认与逐项独立复制、IP/端口键鼠输入与剪贴板粘贴、对标选角页的斜切英雄立绘席位卡、准备/房主开战与断线提示 |
| `src/scenes/GameSessionScene.hpp`、`src/scenes/GameSessionScene.cpp` | 修改 | 新增 `createForLan(...)`；完整保留 `266a58e` 新版扇形手牌、`BattleSkin` 与 `ScreenSkin` 弹窗；每帧在动画提前返回前调用 `lan_->poll(dt)`；按 `(playerId, requestId)` 异步锁定；联机模式禁用切人与单机重开；顶部双切角联机信息条固定于 `x=28..444, y=752..808`（完整避让中央回合牌 `x>=461` 与玩家血条名称 `y<=732`）；新增 `ScreenSkin`「抽牌堆（无序展示）」弹窗、同步结算双方确认返回与断线遮罩 |
| `tests/LanCoopTests.cpp`、`tests/BattleEngineTests.cpp` | 新增/修改 | 新增 9 项真实 TCP 端到端与复验回归测试并注册到 `spire_tests` 总数 |
| `tests/Act1RulesTests.cpp` | 修改 | 适配协议升级至 v4：`act1ProtocolV3RoundTrip` 中将当前版本断言改为 `net::protocolVersion`，并同时保留 **v2 与 v3 旧版本拒绝验证** |
| `README.md` | 修改 | 补充双人局域网联机准备步骤、默认端口（TCP 24680）、防火墙说明、操作路径与故障排查 |

> **现有协议测试变更说明**：因新增房间消息类型（`RoomCommand`/`RoomState`/`RoomError`/`Ping`/`Pong`）及 `GameSnapshot::drawPile` 改变了线格式，协议版本号由 `3` 升级为 `4`。据此仅调整了 `tests/Act1RulesTests.cpp` 第 801-808 行（校验当前版本并同时断言 v2 与 v3 均被 `MessageCodec::decode` 拒绝）；`tests/SessionTests.cpp` 全部 22 项既有测试未作任何修改即全部通过。

---

## 2. 协议设计、消息时序与异常策略

### 2.1 建房至结算再战消息时序

```mermaid
sequenceDiagram
    participant P1 as 房主 P1 (Host + LocalAdapter)
    participant P2 as 访客 P2 (RemoteGameSession)

    Note over P1: hostRoom(24680) -> Hosting (监听 0.0.0.0:24680)
    P2->>P1: TCP Connect + Hello(playerName, protocolVersion=4)
    P1-->>P2: Update(初始空快照) + RoomState(Lobby, seatId=2)
    Note over P1,P2: 双方握手完成，进入 Lobby

    P1->>P1: RoomCommand(SelectCharacter / SetReady)
    P1-->>P2: RoomState(roomRevision++)
    P2->>P1: RoomCommand(SelectCharacter / SetReady)
    P1-->>P2: RoomState(roomRevision++)

    Note over P1: 双方选角且就绪 -> 仅房主可调用 startBattle()
    P1->>P1: HostGameSession::startAuthoritativeBattle(官方属性与起始牌组)
    P1-->>P1: LocalSink Update(tailorFor P1, battle-1)
    P1-->>P2: Update(tailorFor P2, battle-1) + RoomState(InBattle, battle-1)

    loop 玩家回合（双方可依次或并发提交）
        P1->>P1: submitLocal(PlayCard / SelectCard / EndTurn)
        P2->>P1: Request(PlayCard / SelectCard / EndTurn)
        alt 合法指令
            P1-->>P1: Update(accepted=true, tailorFor P1)
            P1-->>P2: Update(accepted=true, tailorFor P2)
        else 规则拒绝 / 越权
            P1-->>P2: Update(accepted=false) 仅回复请求者，不广播队友
        end
    end

    Note over P1: 战斗胜负判定 -> syncHostBattleCompletion()
    P1-->>P2: RoomState(Result, returnConfirmed={false,false})
    P1->>P1: ConfirmReturnLobby -> RoomState(Result, {true,false})
    P2->>P1: RoomCommand(ConfirmReturnLobby)
    Note over P1: 双方均确认 -> 清空 ready、clearBattle()
    P1-->>P2: RoomState(Lobby, ready={false,false})
    Note over P1,P2: 同连接返回大厅，可再次开战 (battle-2)
```

### 2.2 权限、隐私、去重与容错策略

- **协议版本与不兼容处理**：`protocolVersion = 4`。`MessageCodec::decode()` 严格拒绝非 v4 帧；收包前通过 `MessageCodec::peekVersion()` 提取前 4 字节版本号，一旦发现版本不匹配立即向界面报告 `协议版本不兼容（本地 v4，对方 vX）` 并断开，不会卡在「连接中」。
- **唯一权威与控制权限**：全局仅房主 `HostGameSession` 持有一个 `LocalGameSession`/`BattleEngine`。房主 P1 通过 `HostLocalSession` 本地适配器与 P2 共用 `processAuthoritative()`。开战时角色属性与牌组完全由房主按官方注册表生成；战斗期 `battleOnlyPolicy_` 严格只放行 `PlayCard`、`EndTurn`、`SelectCard`，拒绝一切客户端开局/重开/跨席位指令。
- **隐私过滤（`tailorFor`）**：
  - `controlledPlayers` 仅保留本席位 `ActorId`（P1 仅 `{1}`，P2 仅 `{2}`）。
  - `hand`、`discard`、`drawPile` 仅保留 `card.ownerId == recipient`。
  - `drawPile` 在权威快照生成时按 `(ownerId, definitionId, name, cost, uid)` 规范排序，不暴露真实抽牌顺序。
  - `selection->candidates` 在队友选牌时清空，保留 `selection->playerId` 供界面显示「等待 XX 选择卡牌...」。
  - `events` 中属于他人的 `CardDrawn` / `CardMoved` / `CardUpgraded` 统一脱敏为 `kInvalidCardInstanceId` 与 `"卡牌"`，保持 `[eventBegin, eventEnd)` 索引对齐。
- **重复请求与并发安全**：回执缓存键为 `(hostGeneration_, playerId, context.id)`（FIFO 上限 256），因此 P1 与 P2 使用相同 `requestId` 互不冲突；重发同一请求直接回放缓存回执而不重复扣能或结算；每次新开局递增 `hostGeneration_`、分配新 `battleId`（`battle-1`、`battle-2`...）与独立种子 `scopeId` 并清空旧缓存。
- **异步待确认与去重**：`GameSessionScene` 按 `(playerId, requestId)` 锁定本人本地操作直到收到本人对应的接受/拒绝回执，队友更新不会解除本人等待；超过 8 秒给出超时提示并允许随时退出。事件日志与动作播放严格按 `battleId` 与 `[eventBegin, eventEnd)` 去重；`lan_->poll(dt)` 位于 `update(dt)` 最顶部，不受战斗动画提前返回阻断。
- **超时、房满与断线恢复**：
  - 握手超时默认 5 秒；心跳每 2 秒发 `Ping`、8 秒无流量判超时（测试可注入短超时）。
  - 第 3 位访客接入已满房间时，`TcpTransport` 使用独立 `ExtraClient` 句柄发送 `RoomError(RoomFull)` 并 `uv_shutdown` 优雅关闭，不干扰已连接的 P2。
  - Lobby 阶段 P2 掉线时房主重置席位 2 并在原端口重新监听；战斗/结算阶段任一方退出或掉线时，对端停止输入、显示断线原因遮罩并释放监听端口，点击「返回联机大厅」即可重新建房或加入（不静默切回同机控制队友）。

---

## 3. UI 同学对接接口表（`LanRoomController`）

UI 同学美化大厅界面时，**无需接触套接字或协议编解码**，直接消费 `spire::net::LanRoomController`（头文件 [`include/spire/net/LanRoomController.hpp`](../include/spire/net/LanRoomController.hpp)）：

### 只读状态视图（`controller->view()` 返回 `LanLobbyView`）

| 字段 | 类型 | 说明 |
|---|---|---|
| `role` | `LanRole` (`None / Host / Guest`) | 本机身份 |
| `phase` | `LanRoomPhase` (`Idle / Hosting / Connecting / Lobby / InBattle / Result`) | 当前房间阶段 |
| `localSeatId` | `ActorId` (`1` 或 `2`) | 本机席位编号 |
| `port` | `uint16_t` | 监听或连接端口（默认 `24680`） |
| `hostInterfaces` / `selectedHostAddressIndex` | `vector<LocalNetworkInterface>` / `size_t` | 按物理优先排序的带名称网卡列表（含 `name`/`ipv4`/`isVirtual`/`isPhysicalLan`）及当前默认索引 |
| `hostLanAddresses` / `primaryHostAddress` | `vector<string>` / `string` | 本机检测到的局域网 IPv4 列表 / 当前选中的可复制 `IP:端口` |
| `connectedHostIp` | `string` | 访客连接的目标房主 IP |
| `seats[0]`、`seats[1]` | `LanSeatState` | 双方席位状态：`occupied`、`connected`、`playerName`、`character`（`optional<CharacterId>`）、`ready`、`returnConfirmed` |
| `roomRevision` / `matchNumber` / `activeBattleId` | `uint64_t` / `uint64_t` / `string` | 房间快照版本、局次、当前战斗编号 |
| `statusText` / `lastError` | `string` | 中文状态提示与最新错误原因 |
| `disconnected` / `disconnectReason` | `bool` / `string` | 是否发生断线及中文断线原因 |
| `canCreateRoom` / `canJoinRoom` / `canSelectCharacter` / `canToggleReady` / `canStartBattle` / `canConfirmReturn` / `canLeaveRoom` | `bool` | 界面各操作按钮的可点击权限 |

### 控制调用入口（`LanRoomController` 成员函数）

| 操作 | 调用入口 | 说明 |
|---|---|---|
| 每帧轮询 | `poll(float dt)` | 必须在场景 `update(dt)` 开头无条件调用 |
| 创建房间 | `hostRoom(uint16_t port, std::string name)` | 返回 `false` 时从 `view().lastError` 读取端口占用等错误 |
| 加入房间 | `joinRoom(string_view ip, uint16_t port, string name, bool allowLoopback = true)` | 格式非法立即返回 `false`；握手成功才进入 `Lobby` |
| 选角 | `selectCharacter(CharacterId)` | 只修改本人席位，并自动清除本人准备 |
| 准备 / 取消准备 | `setReady(bool)` | 未选角时拒绝 |
| 开战 | `startBattle()` | 仅房主且双方就绪时生效 |
| 确认返回大厅 | `confirmReturnToLobby()` | 结算阶段确认返回；双方均确认后自动回 `Lobby` 清空准备 |
| 切换房主默认网卡 / 读取单项地址 | `selectHostAddress(size_t)` / `formattedHostAddress(size_t)` | 手工切换房主默认复制网卡，或获取指定网卡的 `IP:端口` 供逐项复制 |
| 退出 / 取消连接 | `leaveRoom()` | 发送离房通知、释放监听端口并回到 `Idle` |
| 清除断线状态 | `clearDisconnectNotice()` | 用户确认断线弹窗后复位提示 |
| 判断可切入战斗场景 | `hasReadyBattleSession()` | 为 `true` 时调用 `GameSessionScene::createForLan(controller, sessions)` |

---

## 4. 本机双进程实机复现与截图证据

**复现配置**：同一主机同时启动两个 `build/windows/x86/release/spire.exe` 进程，左窗为 **房主 P1（大肥鱼 80 HP）**，右窗为 **访客 P2（小肥鱼 70 HP）**，通过真实本机回环 TCP `127.0.0.1:24680` 联机。

**复现操作顺序**：
1. 两端依次点击 `START` → `局域网合作 (2P)`；
2. 左窗点击 `创建房间`（监听 `24680`）；右窗点击 `填入本机 127.0.0.1` → `加入房间`；
3. 左窗选 `大肥鱼` 并点 `准备`，右窗选 `小肥鱼` 并点 `准备`；
4. 左窗点击 `开始战斗`，双方同步进入 `battle-1`（敌人：狂暴怪 24 HP + 巡逻兵 30 HP）；
5. 第 1 回合：P1 打出 `防火墙`（获 5 护盾）并点 `结束回合`，验证 P1 显示「已结束回合」而 P2 仍可继续行动；随后 P2 出牌并结束回合，敌方回合统一结算一次进入第 2 回合（P1 73/80 HP）；
6. 第 2~3 回合：查看 P1 「抽牌堆（无序展示 · 共 5 张）」；双方配合用 `提示词越狱` + `Token 冲击` 击杀狂暴怪（0/24）；
7. 第 4 回合：P1 打出 `提示词越狱` + `Token 冲击`、P2 打出 `数据投毒` 击杀巡逻兵（0/30），双端同步弹出 `合作战斗胜利！`（`battle-1`）；
8. 双方分别点击 `返回房间（再战）`，同 TCP 连接返回大厅且准备状态自动清空；双方重新准备，房主点击 `开始战斗` 进入新战斗 `battle-2`；
9. 在 `battle-2` 中右窗 P2 点击 `退出房间`，左窗 P1 立即弹出 `联机连接已中断 / 访客已主动离开房间`，点击 `返回联机大厅` 后端口释放，且右侧可正常退回模式选择页。

### 实机截图证据清单（位于 `docs/lan-evidence/`）

| 截图文件 | 覆盖场景 |
|---|---|
| [`01_mode_select.png`](lan-evidence/01_mode_select.png) | 模式选择页新增「局域网合作 (2P)」，同时保留「单人冒险 (1P)」与「双人调试 (2P)」 |
| [`02_lobby_idle.png`](lan-evidence/02_lobby_idle.png) | 联机大厅初始界面：左建房（含检测到的局域网 IPv4）/ 右加入（含 IP/端口与快捷按钮） |
| [`03_lobby_both_ready.png`](lan-evidence/03_lobby_both_ready.png) | **双方准备**：P1 大肥鱼与 P2 小肥鱼均已连接、选角并准备，仅房主「开始战斗」亮起 |
| [`04_battle_distinct_hands.png`](lan-evidence/04_battle_distinct_hands.png) | **不同手牌**：同场 `battle-1` 第 1 回合，公共状态一致，P1 与 P2 显示各自独立私有手牌，禁用切人 |
| [`05_single_side_end_turn.png`](lan-evidence/05_single_side_end_turn.png) | **单方结束**：P1 已结束回合（护盾 5、能量 2/3），P2 仍为行动中（能量 3/3、手牌可操作） |
| [`06_draw_pile_unordered.png`](lan-evidence/06_draw_pile_unordered.png) | **抽牌堆无序查看**：P1 打开抽牌堆弹窗，按规范序展示本席位 5 张牌，不泄露抽取顺序 |
| [`07_sync_victory_settlement.png`](lan-evidence/07_sync_victory_settlement.png) | **同步结算**：第 4 回合击杀全部敌人，双端同步显示 `合作战斗胜利！`（`battle-1`）与确认状态 |
| [`08_rematch_lobby_cleared.png`](lan-evidence/08_rematch_lobby_cleared.png) | **同连接返回大厅**：双方确认返回后回到大厅，准备状态清空，「开始战斗」重新禁用 |
| [`09_rematch_battle2.png`](lan-evidence/09_rematch_battle2.png) | **再战开局**：同一连接再次准备开战，双端同步进入新战斗 `battle-2` 与全新起手牌 |
| [`10_disconnect_notice.png`](lan-evidence/10_disconnect_notice.png) | **断开提示**：P2 在战中退出房间，P1 立即冻结输入并弹出 `联机连接已中断 / 访客已主动离开房间` |
| [`11_rehost_and_local_coop_regression.png`](lan-evidence/11_rehost_and_local_coop_regression.png) | **退回大厅与模式页回归**：P1 退出断线弹窗回到大厅可重新建房，P2 退回模式选择页 |

---

## 5. 验收项核对表

| 编号 | 验收项 | 状态 | 证据与说明 |
|---|---|---|---|
| **LAN-01** | 构建、原有规则和新增网络测试 | **通过** | `xmake f -y -p windows -a x86 -m release`、`xmake build -y spire`（0 警告）、`xmake build -y spire_tests`（0 警告）、`xmake run spire_tests` 退出码 `0`，**94/94 通过**（含原有 85 项 + 新增 9 项 `LanCoopTests`，覆盖虚拟/物理网卡排序与校园网 CGNAT `WLAN`、同种子再战拒旧请求、双人仅结束回合阵亡失败结算）；`git diff --check` 退出码 `0` |
| **LAN-02** | 本机两个游戏进程完成一局并再战 | **通过** | 本机双开两个 `spire.exe` 经真实回环 TCP `127.0.0.1:24680` 完成 `battle-1` 建房→加入→选角→准备→4 回合击杀双怪胜利→双方确认返回大厅清空准备→同连接再战进入 `battle-2`，全程截图见 `docs/lan-evidence/01..09_*.png`（注：此项为**本机双进程回环**验证，不替代 LAN-05 真实双机） |
| **LAN-03** | 不可越权或重复扣费，选牌与私有手牌正确 | **通过** | `tests/LanCoopTests.cpp` 中 `lanRoomHandshakeCharacterReadyAndAuthority`（未选角不可准备、访客开战被拒、第 3 人 `RoomFull` 不挤掉 P2）与 `lanFullBattlePrivacySimultaneousPlayAndSelection`（P1/P2 同请求号不冲突、重发同包不重复扣能/伤害、伪造席位与战中开局请求被单播拒绝、目标失效退手不扣能、私有手牌/弃牌/无序抽牌堆/选牌候选隔离）全部通过；实机截图 `04`/`06` 同步印证 |
| **LAN-04** | 无效地址、端口占用、掉线后不死锁，可再次建房 | **通过** | `lanRoomHandshakeCharacterReadyAndAuthority`（`0.0.0.0`/`999.1.1.1`/`abc`/禁用回环均即时报错、端口占用返回中文提示）、`lanVersionMismatchVisibleWithoutHang`（v3 包不卡连接中且房主自动恢复）、`lanDisconnectHeartbeatTimeoutAndRehost`（战中强断、握手超时、心跳超时后释放端口并在原端口成功再次建房）全部通过；实机截图 `10`/`11` 验证战中离房即时弹窗退出 |
| **LAN-05** | 两台设备同局域网实战并结束 | **未验证** | 当前开发环境仅有一台 Windows 主机，缺少第二台物理局域网设备进行跨机实测。本构建已具备活动网卡 IPv4 自动枚举、可复制 `IP:端口`、可配置端口及防火墙说明，可直接拷至第二台电脑按 `README.md` 完成双机实测 |
| **LAN-06** | 单人冒险、同机双人调试仍可正常进入 | **通过** | `spire_tests` 中单人冒险（含第一章 18 节点地图/商人/Boss 规则与 `localAdventureUsesSessionCommands`）及本地双人调试（`coopSnapshotAllowsSameCharacter`、`coopSetupsAndRestart` 等）全部通过；实机 `01_mode_select.png` 与 `11_rehost_and_local_coop_regression.png` 确认模式选择页保留原有入口 |

---

## 6. 复验修改项闭环记录（回应 `LAN_REVIEW.md`）

1. **物理网卡优先与逐项复制**：已在 `TcpTransport.cpp` 实现带网卡名的 `detectLocalNetworkInterfaces()` / `rankLocalNetworkInterfaces()`，优先物理 Wi-Fi/以太网（含校园网 `WLAN 100.81.87.238`），并将 `vEthernet (WSL)`、`Mihomo`、`Clash`、`Tailscale` 等标为 `[虚拟]` 后置。大厅展示全部网卡名，支持「设为默认」与逐项「复制」。在本机同时启用 WSL 与 Mihomo 虚拟网卡的情况下，实机点击「复制当前地址」读取 Windows 剪贴板确认实际值为 `100.81.87.238:24680`（非 WSL `172.31.240.1`），并新增 `lanHostInterfaceRankingAndManualSelection` 回归测试。
2. **同种子再战隔离旧请求**：在 `session::RequestContext` 中增加独立 `battleId` 并接入 Protocol v4 编解码；主机 `HostGameSession` 在联机模式下强制校验 `context.battleId == current.battleId`。新增 `lanSameSeedRematchRejectsStaleBattleRequest`（两局均用种子 `2026`，验证上一局 `battle-1` 的 `EndTurn` 与空 `battleId` 请求均被主机拒绝，且当前席位后续出牌/结束回合正常）及 `lanCoopDefeatSyncWhenBothPlayersOnlyEndTurn`（双人仅结束回合直至阵亡同步失败结算）。
3. **战斗联机信息条与新版 `BattleSkin` 无遮挡**：合并 `266a58e` 新版 UI 后，将 `GameSessionScene.cpp` 左上联机信息条重构为 `ScreenSkin` 双切角面板并固定在 `x = 28..444, y = 752..808`（距中央 `BattleSkin::roundPlate` 左边界 `x = 461` 留出 17px、距下方 `BattleSkin::health` 玩家姓名/HP 顶边 `y ≈ 732` 留出 20px），同步将 `LanLobbyScene` 全面迁移至 `ScreenSkin`，并已在合并后的最新 `spire.exe` 上重拍更新 `01..06` 与 `10` 号实机双窗截图确认全流程视觉无重叠、无错位。

## 7. 已知限制（首版范围）

1. **真实双机验收（LAN-05）待补测**：需使用两台接入同一局域网的 Windows 设备运行同一构建，按 `README.md` 完成联机实战并留存双端记录（注意在房主端允许 Windows 专用网络防火墙放行 `spire.exe`；若校园网存在 AP 隔离，可切换至手机热点或允许局域网互通的路由器）。
2. **不包含选做扩展**：按任务书首版范围，不提供整章冒险联机、断线原局重连、UDP 自动发现房间或公网穿透服务；断线后停止输入并安全返回大厅重新开局。
