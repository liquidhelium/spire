# Spire

基于 Cocos2d-x 4.0 的 C++20 / xmake 工程。启动后进入主菜单；悬停、按下和点击会改变选项颜色，暂不跳转或执行功能。主菜单使用 MiSans DemiBold（小米），字形来自设计导出的轮廓，不需要安装字体。

## 构建

需要 Windows、xmake 3.0.8+，以及 Visual Studio 的「使用 C++ 的桌面开发」工作负载（含 Windows SDK、CMake 3.18+ 和 Ninja）。官方 v4.0 Windows 预编译库是 **32 位**，所以项目默认目标为 x86，可以在 64 位 Windows 上运行。

```powershell
xmake -y
xmake run spire
```

直接在项目根目录构建，不需要先运行 `xmake f`。默认构建 Windows x86 Debug，产物为 `build/windows/x86/debug/spire.exe`。不带 `-y` 运行 `xmake` 也可以，首次安装依赖时按提示确认。

首次构建需要访问 GitHub。xmake 自动下载、校验并编译引擎，复用用户级包缓存；不需要手动安装 Cocos2d-x 或复制 DLL。`packages/cocos2d-x/` 只存包定义和构建适配，不存引擎文件。

如需 Release，可运行 `xmake f -m release` 后再运行 `xmake`。用 `xmake project -k compile_commands` 可生成编辑器索引。

## 目录

| 路径 | 用途 |
| --- | --- |
| `src/app/` | 平台入口与应用生命周期 |
| `src/scenes/` | Cocos2d-x 场景和界面交互 |
| `src/game/` | 不依赖引擎的游戏规则 |
| `assets/` | 游戏资源，构建时复制到可执行文件旁的 `Resources/` |
| `packages/cocos2d-x/` | 引擎依赖及构建适配 |
