> 第一轮历史记录。以下机器路径仅用于追溯，现可在 [仓库截图目录](references/current/) 查看实机图。通关自动化使用强化自定义牌组。当前开发入口见 [UI 交接说明](UI_HANDOFF.md)。

# Gemini 交接文档 · 深海机房第一章正式接入

## 0. 交付概览与基线说明

- **可执行文件位置**：
  - 工程构建产物：`E:\期末游戏\spire-project\build\windows\x86\release\spire.exe`
  - 工程外离线独立交付包（含中文与空格路径验证）：`E:\期末游戏\深海机房 独立发布包\spire.exe`（含 13 个运行时 DLL 与 `Resources/` 下 852 个运行时资源文件，不含 `素材参考`、`.zip`、`.html` 及试听拼接音频）
- **工作区基线与备份**：
  - Git 基线提交：`master ae78be5`（保留原有 3 条 stash，未重置工作区、未改写历史、未删除任何源素材、未提交或推送）
  - 开工前完整基线备份（含未跟踪的 `BattleSkin.*`、`BattleMotionPlan.hpp`、`GEMINI.md` 与 `baseline.patch`）：`E:\期末游戏\gemini-baseline-backup-20261220\`
  - 基线验收测试：`79/79` 通过 → 现扩充并全部通过 **`85/85`**
- **构建与运行命令**（工程根目录 `E:\期末游戏\spire-project`）：
  ```powershell
  python scripts/prepare_runtime_assets.py --verify
  xmake f -m release
  xmake build -y spire
  xmake build -y spire_tests
  xmake run spire_tests
  xmake run spire
  ```
- **仍未完成 / 待补事项（如实标注）**：
  1. **完整 BGM 音源（待补）**：`../素材库/07-BGM试听/第一章配乐试听.html` 仅含外部 Apple Music 试听流，本地全盘无完整 BGM 音频文件。当前代码已在 `AudioManager` 内建立全部 13 个场景曲目表（含战地 1 曲目增益衰减 `0.68x`、同场景不重播、达里奥二阶段单次切歌及 `.wav`/`.mp3` 自动优先加载），缺失目标曲目时使用随包分发的本地 `sfx/08-ambient/{abyss,water,room,core,coolant}.wav` 环境循环回退；完整 BGM 放入 `Resources/bgm/` 即可自动生效，详见第 5 节待补清单。
  2. **E / F 项长流程实机录屏（未验证）**：已通过 `windows-mcp` 从工程外中文空格路径独立包 `E:\期末游戏\深海机房 独立发布包\spire.exe` 实机启动并截取 7 张关键画面（主菜单、模式选择、角色选择与商人预设切换、竖向 9 层服务器地图 L01–L05、滚轮翻页 L05–L09 与遗物仓详情、第 01 层接入闸门实机战斗、1280×720 缩放适配），且双角色全章 9 层通关与全部营火/遗物仓/Boss 转阶段已通过正式 `LocalGameSession` 命令在 `spire_tests` 中自动化实测通过；**人工手打双角色各完整通关一局的带音轨录屏及连续重开三次实机录屏**尚未录制，标记为 **未验证**。

---

## 1. 可逆默认值与暂定设计（单列）

1. **中央营火商人配置（可逆）**：
   - 默认模式：`game::MerchantPreset::DefaultDoubaoCenter`（`04 中 · 中央营火` 驻守 **红围巾豆包**，售卖弹性扩容 35 金、并发洪流 50 金、中央特价前置堡垒机 60 金，均限购 1 次；`06 左` GPT 白龙娘；`06 右` Gemini 猫娘；`08 遗物仓` 双商人）。
   - 可逆旧配置：`game::MerchantPreset::LegacyV7RandomCenter`（`04 中` 开局按 `seed` 在白龙娘与猫娘间随机二选一、提前显示且全局不重抽；抽到白龙娘时前置堡垒机固定 60 金特价）。
   - **配置入口**：
     - 界面入口：`CharacterSelectScene` 单人模式「中央营火：豆包（默认） / V7 随机」切换按钮（绑定至 `DebugBattleConfig::merchantPreset` → `session::StartAdventure::merchantPreset`）。
     - 代码入口：`include/spire/game/run/Adventure.hpp` 中 `AdventureConfig::merchantPreset`。
2. **红围巾豆包 `upgrade` 动作预留**：
   - 豆包 `timeline.json` 含 `upgrade` 动作，但当前暂定货架无强化服务，已在 `docs/asset_manifest.json` 标注 `reservedReason`，不凭素材新增玩法。
3. **音频后端实现**：
   - 现有 `packages/cocos2d-x/CMakeLists.txt` 未安装 `libvorbisfile.lib`，直接链接 `cocos2d::AudioEngine` 会触发 7 个 `ov_*` 符号缺失。为避免改动引擎包并保证 Codex 免重编 Cocos2d-x 即可复现构建，`AudioManager` 直接使用包内已安装链接的 `OpenAL32` + `libmpg123` 实现硬件多通道混音（28 路 SFX 声音池 + 独立循环 BGM 源、55ms 限频、同类最多 3 路叠音、独立音乐/音效音量与静音控制）。

---

## 2. 变更文件清单

### 规则与会话 / 协议层
- `include/spire/game/battle/Combatant.hpp` — 扩展 `EnemyIntentKind`、`EnemyIntent`（`secondaryValue` / `kind` / `actionKey`）、`EnemyState`（`archetypeId` / `phase` / `blockBrokenByPlayerThisTurn`）与 `IEnemyAI::currentPhase()`。
- `include/spire/game/battle/BattleEngine.hpp`、`src/game/BattleEngine.cpp` — `EnemySetup::archetypeId`、玩家主动破盾标记（自然清盾不触发）、敌方回合中毒触发后即时刷新响应式意图。
- `src/game/Action.cpp` — `EnemyActAction` 写入稳定 `actionKey`（`cardDefId`）与 `secondaryValue`。
- `include/spire/game/run/Act1Enemies.hpp`、`src/game/content/Act1Enemies.cpp`（新增） — 实现第一章全部 12 类敌人/精英/首领 AI 及全变体。
- `include/spire/game/run/Adventure.hpp`、`src/game/Adventure.cpp` — 替换 4 节点样例为 V7 18 节点 9 层地图（含 `id=17` 双哨岗与全路线枚举）、经济系统、三位商人货架、营火互斥、遗物仓免费二选一与晶石精炼、全局遗物限额。
- `include/spire/session/GameSession.hpp`、`include/spire/session/LocalGameSession.hpp`、`src/session/LocalGameSession.cpp`、`src/session/SessionView.cpp` — 新增 `ClaimFreeRelic`、`BuyOffer`、`RestAtCampfire`、`LeaveStation` 请求及金币/遗物/站点/路线战绩快照字段。
- `include/spire/net/Protocol.hpp`、`src/net/Protocol.cpp` — 协议版本升级至 `v3`，完整编解码并做枚举/长度/预算边界校验，拒绝 `v2` 旧客户端包。

### 表现层、资源与构建
- `scripts/prepare_runtime_assets.py`（新增） — 将运行所需帧序列、V2/V3 特效图集、43 枚战斗 UI 图标图集与 70 条 V2 音效分拣至 `assets/runtime/`，执行缺文件/帧尺寸/重复键/WAV 头校验并生成 `docs/asset_manifest.json`。
- `docs/asset_manifest.json`（新增） — 可追溯素材映射总清单。
- `assets/runtime/**`（新增） — 精简运行期资源（无预览页、无 ZIP、无试听拼接音频）。
- `xmake.lua` — 新增 `spire_assets` 同步目标，增量复制 6 类基础目录与 4 类运行期目录至 `Resources/`，保证资源单独变更即刷新发布包。
- `src/scenes/Act1AssetCatalog.hpp/.cpp`（新增） — 稳定 ID 解析 `timeline.json`、V2/V3 特效清单、43 枚图标图集与中文状态解释。
- `src/scenes/AudioManager.hpp/.cpp`（新增） — OpenAL32/mpg123 音频管理，70 条 SFX 限频防爆音 + 13 场景 BGM 曲目表与环境声回退。
- `src/scenes/TimelineSprite.hpp/.cpp`（新增） — 敌人/首领/商人逐帧毫秒播放器（含静态 4 姿势回退与脚底基线对齐）。
- `src/scenes/VfxOverlay.hpp/.cpp`（新增） — V2 招式序列、V3 系统动画与 `digits.png` 实际扣血/格挡漂浮数字。
- `src/scenes/Act1MapView.hpp/.cpp`（新增） — 竖向 9 层服务器机房地图、真实端口折角网线、6 种节点状态区分、滚轮/拖拽浏览（松手不误入）、右侧详情与确认进入。
- `src/scenes/StationView.hpp/.cpp`（新增） — 营火与遗物仓界面，绑定三位商人 11 组动作、免费二选一、购后余额/不可用原因、回收/精炼选牌与休整互斥。
- `src/scenes/CombatHud.hpp/.cpp`、`src/scenes/GameSessionScene.hpp/.cpp`、`src/scenes/DebugBattleConfig.hpp`、`src/scenes/CharacterSelectScene.cpp`、`src/scenes/MainMenuScene.cpp` — 接入动画敌人、43 图标意图与状态悬停说明、达里奥二阶段红灯告警、VFX/SFX 严格按 `[battleId, eventBegin, eventEnd)` 去重消费、牌组/遗物/音量弹窗拦截与通关结算总览。

### 测试
- `tests/Act1RulesTests.cpp`（新增） — 覆盖 A/B/C/D 全部规则、路线枚举、敌人循环/阈值、经济互斥与 v3 协议往返测试。
- `tests/BattleEngineTests.cpp`、`tests/SessionTests.cpp` — 迁移旧 4 节点样例断言至正式第一章节点，更新 `protocolEnvelope` 与 `protocolListBounds` 至 v3，注册 `runAct1RulesTests`。

---

## 3. 自测记录与命令输出（按 A–F 核对）

### 核心命令实测结果
- `python scripts/prepare_runtime_assets.py --verify` → **退出码 0**（`actors: 14`, `actorFrames: 528`, `staticEnemies: 2`, `playerCharacters: 2`, `v2Clips: 94`, `v2UniqueSheets: 73`, `v3Clips: 34`, `uiIcons: 43`, `sfxCues: 70`，0 缺文件 / 0 越界 / 0 重复键）
- `git diff --check` → **退出码 0**；`git diff --cached --check` → **退出码 0**；`git ls-files -u` → **0 条冲突**
- `xmake build -y spire`（Release, `windows|x86`, `/W4`） → **退出码 0**，0 警告 0 错误
- `xmake build -y spire_tests` → **退出码 0**，0 警告 0 错误
- `xmake run spire_tests` → **退出码 0**，**`Summary: 85/85 tests passed.`**（基线 79 + 新增 6 组第一章综合测试）
- 资源单独变更刷新验证：修改 `assets/runtime/sfx/manifest.json` 时间戳后执行 `xmake build -y spire`（0.125s），`build/windows/x86/release/Resources/sfx/manifest.json` 立即更新（`UPDATED: True`）。

### A–F 逐项对照表

| 编号 | 检查项 | 实测结果 | 证据 / 备注 |
|---|---|---|---|
| **A 路线** | 18 节点、9 层、10 路线、无环/孤点/跨层/零精英；6 单精英 (135 金) + 4 双精英 (170 金)；节点 17 在第 5 层 | **通过** | `tests/Act1RulesTests.cpp::act1MapTopologyAndRoutes` 全部断言通过 |
| **B 敌人** | 全遭遇 HP、完整行动循环、意图==结算、支援落空、双子双方先死、主动破盾 vs 自然清盾、卫士 22→21、达里奥 106→105 及跨阈值击杀不反击 | **通过** | `act1NormalEnemyCycles`、`act1SupporterWhiffAndTwins`、`act1ElitesAndBossThresholds` 全部通过 |
| **C 经济** | 两角色回血 (+24/+21) 与上限、营火互斥、60 金特价、金币不足/售罄/无目标、盲盒同 seed 复现、精炼/回收、遗物 1 付费/3 新增上限、免费领取不扣费、重开清零 | **通过** | `act1EconomyMerchantsAndVault` 全程通过正式 `LocalGameSession` 命令验证（含默认豆包与 V7 随机预设、双角色通关与双精英 170 金封顶） |
| **D 会话与输入** | 单人、双人切换、同角色、手牌 >4、选牌 >10、日志翻页、协议 v3 编解码与旧 v2 拒绝、事件去重、既有传输/协议/战斗测试零回归 | **通过** | 原有 79 项会话/传输/战斗测试 + `act1ProtocolV3RoundTrip` 共 85/85 全部通过 |
| **E 实机** | 离线异目录启动、主菜单→模式→选角→竖向地图→滚轮查看 L01–L09→详情与确认进入→首战界面、1152×819 与 1280×720 缩放适配 | **部分通过（全程手打录屏未验证）** | 7 张实机截图保存于 `E:\期末游戏\深海机房 独立发布包\evidence\`；双角色各完整手打一局与三处营火/双精英/Boss 转阶段实机录屏标记为 **未验证** |
| **F 素材与发布** | 资源校验 0 错、独立发布包位于中文空格路径 `E:\期末游戏\深海机房 独立发布包\`（13 DLL + 852 资源文件，0 违禁文件）、资源单变刷新 | **通过（带音轨录屏与连续重开三次实机未验证）** | 见 `docs/asset_manifest.json` 及 `E:\期末游戏\深海机房 独立发布包\evidence\01_main_menu_offline.png` ~ `07_resized_1280x720.png` |

---

## 4. 实机证据路径

所有实机截图位于工程外独立发布目录 `E:\期末游戏\深海机房 独立发布包\evidence\`：
- `01_main_menu_offline.png` — 中文空格路径独立离线包启动主菜单
- `02_mode_select.png` — 单人冒险 / 双人调试模式选择
- `03_char_select_merchant_preset.png` — 角色选择与「中央营火：豆包（默认）」可逆配置按钮
- `04_act1_map_layers_1_to_5.png` — 竖向服务器机房地图 L01–L05（节点 00–09、17，端口网线与右侧详情）
- `05_act1_map_layers_5_to_9_vault_inspect.png` — 滚轮上翻 L05–L09 并选中未解锁的 `SRV-15 08 遗物仓`
- `06_battle_node0_sentinel_icons_hud.png` — 接入闸门实机战斗（顶部遗物/金币/日志/音量/主菜单、43 图标意图、底部 4 卡手牌槽）
- `07_resized_1280x720.png` — 窗口缩放至 `1280×720` 等比居中适配检查

---

## 5. 待补完整 BGM 清单（Section 7）

所有条目当前在运行期自动回退至对应深海环境音，待补齐完整授权音源（`.wav` 或 `.mp3`）放入 `assets/runtime/bgm/` 并重新同步即可自动替换：

| 场景 | 目标曲目 | 待补文件名（`Resources/bgm/`） | 增益系数 | 当前状态 |
|---|---|---|---|---|
| 主菜单 | Into the Unknown | `into_the_unknown.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/abyss.wav`） |
| 角色选择 | Engi (Explore) | `engi_explore.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/water.wav`） |
| 服务器地图 | Deepspace (Explore) | `deepspace_explore.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/room.wav`） |
| 普通战 | Debris (Battle) | `debris_battle.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/room.wav`） |
| 算力垄断者 | Advance Australia | `advance_australia.wav/.mp3` | 0.68 | 待补（回退 `sfx/08-ambient/core.wav`） |
| 安全偏执狂 | The Ambush | `the_ambush.wav/.mp3` | 0.68 | 待补（回退 `sfx/08-ambient/core.wav`） |
| 双子训练师 | The Swindle | `the_swindle.wav/.mp3` | 0.68 | 待补（回退 `sfx/08-ambient/core.wav`） |
| 豆包营火 | Civil (Explore) | `civil_explore.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/coolant.wav`） |
| 白龙娘营火 | Shallows | `shallows.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/coolant.wav`） |
| 猫娘营火 | Good Riddance | `good_riddance.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/water.wav`） |
| 达里奥一阶段 | Something Big Is Coming | `something_big_is_coming.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/core.wav`） |
| 达里奥二阶段 | Battlefield Classic Theme – Mayhem View | `bf_mayhem_view.wav/.mp3` | 0.68 | 待补（回退 `sfx/08-ambient/core.wav`） |
| 第一章通关 | Battle Victorious | `battle_victorious.wav/.mp3` | 1.00 | 待补（回退 `sfx/08-ambient/water.wav`） |
