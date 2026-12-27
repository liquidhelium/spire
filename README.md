# Spire

单人冒险从本机出发，沿网络拓扑向上选择关卡。拖动或滚动地图查看路线，点选节点查看详情，确认后进入可达节点。

基于 Cocos2d-x 4.0、C++20 和 xmake 的回合制卡组构筑课程项目。单人可以完成一章冒险，双人可以通过局域网合作完成一场战斗。

## 直接运行

- Windows：完整解压运行包，将 `spire.exe`、随附 DLL 和 `Resources/` 保持在同一目录，双击 `spire.exe`。缺少运行库时见下方「构建与运行」。
- Android：在支持 arm64-v8a 的 Android 7.0 及以上设备上安装同版本的 `spire.apk`，横屏操作。
- 主菜单选 `START` 进入单人冒险或局域网合作。`SETTINGS` 与局内「音量」共用音乐、环境声和音效设置。`ABOUT` 显示成员分工及素材来源。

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
  Scenes --> Platform[公共视口 / 输入 / 音频]
  Platform --> Windows[GLFW / OpenAL]
  Platform --> Android[Android Surface / Cocos AudioEngine]
  Platform --> iOS[Metal / UIKit / AVAudioPlayer]
```

依赖单向指向规则与抽象接口。`src/scenes/` 就是表现层，不再另设一个反向包含场景的 `presentation` 模块。具体会话由 `src/app/` 通过 `SessionFactory` 注入，场景不直接实例化 `LocalGameSession`。

| 路径 | 职责 |
| --- | --- |
| `include/spire/game/` | 引擎无关的规则公共类型；实现位于 `src/game/` |
| `include/spire/session/` | 请求、快照、更新、会话接口与工厂；本地权威会话契约 |
| `include/spire/net/` | 远端/主机会话适配器、版本化消息、长度分帧与传输接口 |
| `src/game/` | 战斗、牌堆、卡牌内容、AI 和冒险规则；目标 `spire_game` |
| `src/session/` | 本地权威状态和会话快照映射；目标 `spire_session`，仅依赖规则层 |
| `src/net/` | 协议、远端/主机同步与 libuv TCP 传输；目标 `spire_net` |
| `src/scenes/` | 表现层：Cocos 场景、导航与输入；`GameSessionScene` 渲染地图、战斗、奖励和结算 |
| `src/platform/` | 共享视口、安全区与音频接口，以及桌面实现 |
| `android/` | Android 启动、系统边距、音频、网卡枚举与 APK 打包，不参与桌面构建 |
| `ios/` | iOS Metal/UIKit 启动、安全区、AVAudioPlayer 音频、网卡枚举与未签名 IPA 打包，不参与桌面构建 |
| `src/app/` | 程序入口和依赖组装 |
| `tests/` | 规则、会话及主机/远端协议回归测试 |

场景只提交 `session::Request`，读取 `session::GameSnapshot`，不持有或修改 `BattleEngine` / `AdventureRun`。本地与远端会话使用同一接口；请求包含玩家、作用域、编号和单调序列，快照按 revision 更新。

## 冒险与卡牌操作

从 `START` 选择「单人冒险」或「局域网合作」。两者均按所选角色使用标准开局牌组。需要单人自由构筑或同机双人试玩时，使用模式页右下角的「调试模式」。调试用的自选牌组允许跨卡池和选择升级牌，不代表标准开局。

单人冒险每局随机生成 16 层路线。选角时可点「换一张地图」，结算时可用同种子重开。第一层任选起点，之后沿连线前进。点击节点预览敌人和收益，再确认进入；问号可能是普通战或带商店的营火，进入后才揭晓。战后可选一张卡或跳过。精英可以绕开，第 9 层是遗物补给仓，第 15 层必有营火，下一层迎战首领。

点击地图上的「牌组」「遗物」查看收藏。战斗日志按最新记录在前的顺序显示；「音量」可以分别调节或静音音乐和音效。按 `Esc` 返回，若有战斗选牌请求，仍需选牌才能继续。

手牌在底部呈扇形展开，数量较多时自动收紧间距。悬停可抬起、转正并放大卡牌；按住可用牌拖入战场，松开打出。拖回手牌区或按右键取消。需要指定目标时会显示连线和目标标记。仅同机双人调试时可点击角色名牌或切换按钮，结束个人回合后会自动切换至仍可行动的队友。局域网合作时各自操作自己的角色。

`BattleMotionPlan` 根据本次操作新增的战斗事件安排攻击、防御、技能、受击和倒地动作。`BattleSkin` 使用角色和敌人的原有透明动作图，以固定地面线对齐。动作播放结束后更新手牌、血量和能量，窗口按原比例缩放。

双方血量与护盾显示在角色上方。手牌左侧显示能量和抽牌堆，右侧显示结束回合与弃牌堆。卡面从原图提取插画，按战斗快照显示费用、牌名和效果。

## 构建与运行

要求：Windows、xmake 3.0.8+、Visual Studio「使用 C++ 的桌面开发」工作负载（含 Windows SDK、CMake 3.18+ 和 Ninja）。官方 Cocos2d-x 4.0 Windows 预编译依赖为 32 位，因此工程默认使用 Windows x86。

Windows 版静态链接 libuv 1.52.1，不使用引擎附带的调试版 `uv.dll`。若自行构建后缺少 `MSVCR110.dll`，请安装 [Visual C++ 2012 Update 4 x86 运行库](https://www.microsoft.com/zh-cn/download/details.aspx?id=30679)；缺少 `MSVCP140.dll` 或 `VCRUNTIME140.dll` 时安装 [Visual C++ v14 x86 运行库](https://aka.ms/vs/17/release/vc_redist.x86.exe)。64 位系统也需使用 x86 版本。

```powershell
xmake -y
xmake run spire

xmake build -y spire_tests
xmake run spire_tests
```

首次构建会从 GitHub 下载、校验并编译 Cocos2d-x 和 libuv，依赖存入 xmake 用户缓存；无需手工安装引擎。运行时美术按 `assets/cards/`、`characters/`、`enemies/`、`backgrounds/`、`relics/` 分类，并复制到可执行文件旁的 `Resources/`。课程源码包已包含构建所需的运行资源，无需重新生成。原始参考、生成规范和旧版本另存于[仓库素材库](https://github.com/liquidhelium/spire/tree/master/assets/素材参考)，不随课程包分发。

Release：

```powershell
xmake f -m release
xmake -y
```

### Android 横屏版

Windows 上使用 `xmake apk`，不需要切换桌面的 `xmake f` 配置。该任务调用独立的 NDK CMake/Ninja 工程，再用官方 SDK 工具编译 Java、打包资源、调试签名并校验对齐。不会启动 adb 或自动安装。APK 使用网络权限支持局域网双人合作；单人冒险和同机双人调试仍可离线运行。

- 需要 Android SDK Platform 35、Build Tools 35.0.0、NDK r27d (27.3.13750724)、JDK 17 或 21、CMake 3.22+、Ninja、Python 3.11+ 和 Pillow 9.1+。使用系统 `curl`、`tar` 获取并校验与桌面相同版本的引擎及依赖。首次构建需联网。
- 设置 `ANDROID_HOME` 指向 SDK，`ANDROID_NDK_HOME` 指向 NDK（默认使用 SDK 内上述版本），`JAVA_HOME` 指向 JDK；确保 `cmake`、`ninja` 和 `python` 可执行。也可在 `build/android-tools/` 下放 `sdk/`、`android-ndk-r27d/`，工具、缓存、密钥和产物都不进 Git。
- 输出 `build/android/spire.apk`，适用于 Android 7.0 及以上、支持 arm64-v8a 的设备。测试签名不用于商店发布。删除 `build/android/debug.keystore` 会导致重建后的包不能直接覆盖之前的安装。
- 点击开始、选角和确认；地图上下滑动、点选节点。将手牌拖到目标松开出牌；拖回手牌区或移出战场取消，卡牌回到原位。点按状态徽记查看说明，弹窗点「关闭」返回。手机系统手势区和刘海不参与画布布局，切后台会取消拖动并暂停声音。
- 资源根目录直接映射到 APK 的 `assets/`，卡图缩到 512×768，角色、图集和特效保留原始像素坐标，音频保持未压缩以供 Android 按文件描述符读取。没有独立乐曲文件的场景沿用桌面的环境音。

### iOS 侧载版（SideStore）

提供基于 `d73c7d1`（联机协议 v6）在 GitHub Actions `macos-latest` 构建的未签名 `arm64` IPA，可通过 SideStore 重签名侧载，并可与同版本的 Windows / Android 跨端联机（课程现场演示移动端仍默认使用 Android）：

- **直接下载**：[Spire.ipa（93.29 MB）](https://github.com/liquidhelium/spire/releases/download/v0.1.0-ios/Spire.ipa) · [GitHub Release（`v0.1.0-ios`）](https://github.com/liquidhelium/spire/releases/tag/v0.1.0-ios)
- **SHA-256**：`8ab7fafe503650c6d8953b6629e5a7b0fa43691358e642ee19a1ce4c5e2d51bf`
- **安装与构建说明**：见 [SideStore 构建说明](docs/IOS_SIDESTORE.md)

## 当前规则内容

- `CardRegistry::createOfficialRegistry()` 注册双角色 56 张基础/升级卡，含稀有度、卡池、X 费和插画路径元数据。
- `RelicRegistry::createOfficialRegistry()` 注册 6 个正式遗物（大肥鱼初始 `自动备份`、小肥鱼初始 `预加载缓存`，以及 `前置堡垒机`、`涡轮散热扇`、`恶意载荷芯片`、`UPS备用电源`），覆盖战斗开始、回合开始、出牌、施加幻觉、回合结束和战斗结束。冒险中可通过精英战、补给仓或商店获得遗物，进入下一战时按装备顺序生效。
- 显式 `uint64_t` 种子驱动洗牌、遭遇和奖励；支持抽牌堆、手牌、弃牌堆和量化堆。
- 攻击、效果、穿透三类伤害；算力、幻觉、虚弱、易伤、留盾、反伤等状态。
- 原子动作队列、触发顺序、战内选牌挂起、动态伤害预览和中文事件日志。
- 1～N 名玩家同步回合；局域网主机持有权威规则，远端通过相同请求/快照接口操作。

## 双人局域网合作联机（TCP）

Windows 和 Android 可以互相建房、加入，进行双人单场合作战斗，不包含整章冒险。两台 Windows 电脑也可联机，或在本机双开通过 `127.0.0.1` 联调。

### 联机前准备

1. **同一版本**：两台设备使用同一版源码构建的 Windows 游戏或 Android APK。
2. **网络互通**：连接允许设备互访的同一 Wi-Fi、热点或有线网络。也可让两端登录同一 Tailscale 网络，使用房主的 Tailscale IPv4，确保访问策略允许该端口。仅和可信设备联机，无需向公网映射端口。
3. 建房后请**按网卡名称核对地址**。使用 Tailscale 时请核对对应的 IPv4，不能只看 `100.` 前缀。切换 Wi-Fi 或开启 Tailscale 后，房主可在 Android 上切回游戏，或在 Windows 上还原最小化的窗口，刷新大厅地址。Android 上轻触地址或端口输入框会打开数字键盘。
4. **保持前台**：手机切后台过久会心跳超时，断线需重新开局。端口默认 **TCP 24680**，可改为 `1~65535` 的空闲端口。Windows 当房主时，防火墙需允许可信网络上的游戏入站连接，也可改用手机建房。

### 操作路径与流程

1. **进入联机大厅**：启动游戏 → `START` → `局域网合作`。
2. **房主（P1）**在左侧确认监听端口（默认 `24680`），点击「创建房间」，再将 `IP:端口` 发给队友。
   - Windows 列出 1～4 个地址时，可点对应网卡旁的「复制」，也可点「复制当前地址」。
   - Android 端和列出超过 4 个地址的 Windows 端，先点「切换地址」选中目标，再点「复制当前地址」。只有一个地址时可直接复制。
3. **访客加入（P2）**：在右侧输入房主的 IPv4 和同一端口，点击 `加入房间`。可用 `粘贴地址` 或电脑的 `Ctrl+V` 输入 `IP:端口`。双机请勿填写 `127.0.0.1` 或 `0.0.0.0`。
4. **选角与准备**：双方握手成功后进入房间，每人只能为自己席位选择角色（大肥鱼 80 HP / 小肥鱼 70 HP，允许同角色，切换角色会清除本人准备），选角后点击 `准备`。
5. **开战与合作回合**：双方均已准备后，仅房主可点击 `开始战斗`。双方同步进入同一战斗编号的合作战局（各自拥有独立私有手牌、能量与无序抽牌堆查看，禁用切人；一方结束回合后等待，另一方继续操作，双方都结束后统一结算敌方回合）。
6. **结算与同连接再战**：胜负两端同步显示；双方均点击 `返回房间（再战）` 后自动清空准备状态并返回大厅，可在同一 TCP 连接上重新准备开战。任一方离开或掉线时，对方立即收到断线提示并可安全退回大厅重新建房或加入。

### 常见故障排查

- **端口已被占用**：更换其他端口（如 `24681`）后重试，或确认本机未残留旧的 `spire.exe` 监听进程。
- **连接超时 / 无法连接**：检查两端地址、端口、网络隔离与防火墙。若使用 Tailscale，请确认两端均在线且没有误选其他虚拟网卡。
- **协议版本不兼容 / 房间已满**：请使用相同版本；房间固定为 2 人，第三位访客会被拒绝并提示「房间已满」，不会挤掉已入房的 P2。

新增卡牌从 `src/game/content/OfficialCards.cpp` 与规则效果接口入手，新增遗物从 `include/spire/game/battle/Relic.hpp` 与 `src/game/content/OfficialRelics.cpp` 入手；新增界面只消费快照，不应重新引入场景到可变规则对象的依赖。

## 制作与素材说明

项目组负责游戏设计、美术制作与程序开发，使用 AI 辅助生成和修改部分代码、卡图、角色立绘及动作帧。成员分工、代表提交及 AI 辅助范围见[报告附录 G](docs/report/Spire-程序设计范式期末项目报告.pdf)。玩法参考 Mega Crit 的《Slay the Spire》。下列第三方内容的权利归各自权利人所有。

- 引擎与网络：[Cocos2d-x 4.0](https://github.com/cocos2d/cocos2d-x) 及 [libuv](https://github.com/libuv/libuv) 主体采用 MIT 许可；附带组件分别遵循各自许可。引擎许可随构建包提供。
- 界面字体：本软件使用小米 [MiSans](https://hyperos.mi.com/font/zh/download/)，按小米字体许可原样嵌入；[得意黑](https://github.com/atelier-anchor/smiley-sans) 与 [Chakra Petch](https://github.com/google/fonts/tree/main/ofl/chakrapetch) 采用 SIL OFL 1.1。字体声明和 libuv 许可见 [assets/licenses](assets/licenses/)。
- 音效：团队合成及加工，并使用 [CC0 Sounds](https://cc0-sounds.exi.software/) 标注为 CC0 1.0 的素材，详见[音效来源与用途](assets/runtime/sfx/来源与用途.csv)。
- 配乐仅供课程作业与课堂展示，不作为本项目的开放授权内容。下表按本地音频的专辑和演出者标签列出来源；公开分发前应移除未获分发授权的录音，游戏可使用环境声替代。

| 原声专辑 | 署名 | 游戏内用途 |
| --- | --- | --- |
| Battlefield 1 | Johan Söderqvist、Patrik Andrén | 精英战、首领战、通关 |
| War Thunder: Air Forces, Vol. 1 | Gaijin Entertainment | 算力垄断者战斗 |
| FTL: Faster Than Light | Ben Prunty | 选角、地图、普通战与营火 |
| Subnautica | Simon Chylinski | 主菜单、营火 |
| Hades | Darren Korb、Ashley Barrett | 营火 |
