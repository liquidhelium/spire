# UI 开发交接 · 第一章「深海机房」

接手目标是让玩家从主菜单进入第一场战斗时，看到风格统一的深海科幻界面。当前提交是可运行的开发基线。**先做战斗手牌，再做服务器地图，最后统一开场界面。** 每项可以单独开 PR。先看下表中的实机图与目标图，具体交互和验收以 [第二轮返工单](CODEX_REVIEW.md) 为准。

| 顺序 | 当前实机 | 目标与首个验收点 | 主要文件（src/scenes） |
|---|---|---|---|
| 1 手牌与牌堆 | [首战](references/current/06_battle_node0_sentinel_icons_hud.png) | [布局参考](references/battle-hand-layout.png)。五张牌同时呈浅扇形，取消常驻四槽滑条。左抽右弃，悬停完整放大，拖放可取消，数量随实际牌堆更新 | HandView、BattleSkin、CombatHud、GameSessionScene |
| 2 服务器地图 | [下半段](references/current/04_act1_map_layers_1_to_5.png) · [上半段](references/current/05_act1_map_layers_5_to_9_vault_inspect.png) | [V7 局部](../assets/素材参考/第一章深海机房/关卡地图/深海机房-服务器地图局部-V7.png) · [全览](../assets/素材参考/第一章深海机房/关卡地图/深海机房-服务器地图全览-V7.png)。机柜内显示敌人或商人，网线独立接入，选中后右侧显示大图和攻略 | Act1MapView、GameSessionScene、Act1AssetCatalog、TimelineSprite |
| 3 开场流程 | [主菜单](references/current/01_main_menu_offline.png) · [模式](references/current/02_mode_select.png) · [角色](references/current/03_char_select_merchant_preset.png) | 主菜单、模式、选角、组牌统一材质。双鱼在各自圆台待机。设置可用，未实现的继续等入口需禁用或隐藏 | MainMenuScene、MainMenuDecorations、ModeSelectScene、CharacterSelectScene、DeckBuilderScene |

## 第一次运行

从 GitHub 的 master 拉取本次交接版本，建议新建个人分支。已提交运行素材和此前未跟踪的代码，不需要其他同学机器上的工作区、stash 或压缩包。准备 Windows、Visual Studio 2022 的 C++ 桌面开发工具、Windows SDK、CMake、Ninja 和 xmake 3.0.8+。首次配置需联网获取引擎依赖，使用 x86。

~~~powershell
git switch -c ui/hand-layout
xmake f -y -p windows -a x86 -m release
xmake build -y spire
xmake build -y spire_tests
xmake run spire_tests
xmake run spire
~~~

启动后选 START → 单人冒险 → 任一角色 → 开始冒险 → 接入闸门 → 确认进入。此路径能依次复现三个待优化区域。基线在独立导出的源码目录用本机引擎缓存构建通过，测试 85/85，Resources 共 852 个文件。该数字仅用于排查初始缺件。双角色自动通关使用强化自定义牌组，标准牌组通关和视觉效果仍需实机验证。

## 素材和代码边界

- 新增界面资源放入工程并检查 [xmake.lua](../xmake.lua) 的 spire_assets。程序读取构建目录的 Resources，修改源文件后重新构建。不要只改生成目录。截图和预览仅作开发参考。
- [素材导航](../assets/素材参考/README.md) 可查原画与动作。运行帧、特效、图标、音效位于 assets/runtime 的 actors、vfx、icons、sfx。可用 Python 运行 `python -X utf8 scripts/prepare_runtime_assets.py --verify` 校验并刷新 [资源清单](asset_manifest.json)。不带 --verify 的重新生成步骤依赖原作者仓库外的图标源，正常开发无需运行。
- 用 [GameSnapshot](../include/spire/session/GameSession.hpp) 读取状态。UI 通过命令提交操作。查看抽牌堆时现有计数不足以还原牌面，需和负责会话的同学协调新增无序视图及协议往返测试。不要在 UI 里模拟牌堆或公开未来抽牌顺序。
- 保留现有选牌分页、日志、双人切换、角色动作和状态反馈。地图的 18 个节点、10 条路线已对齐 V7。中央默认豆包、左白龙娘、右猫娘，旧随机配置保留。不要照抄原型的试算功能。
- 已知缺口还有状态动画、商人售罄与送行时长。完整 BGM 未入库，目前使用环境音。首轮 [交付记录](GEMINI_HANDOFF.md) 和根目录 GEMINI.md 供查历史需求，原作者的绝对路径与旧测试数不适用于新克隆。

## 提交给下一轮验收

每个 PR 附修改范围、复现路径、构建测试结果、未完成项，以及 1152×819 和 [1280×720](references/current/07_resized_1280x720.png) 实机对比图。手牌要录悬停、拖牌、取消、洗牌和切换双人，地图要展示 03→04 分支和滚动返回，开场要演示返回与禁用项。运行 git diff --check，提交时保留新增素材，排除 build、缓存、私人路径和发布包。完成后将分支或 PR 链接交给项目负责人复验。
