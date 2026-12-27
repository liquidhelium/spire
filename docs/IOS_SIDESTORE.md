# iOS 侧载构建指南（Windows + GitHub Actions + SideStore）

本项目无需本地 Mac 或付费苹果开发者账号：通过在 GitHub Actions 的 `macos-latest` 云端构建机上编译未签名 `arm64` IPA，再使用 iPhone 上的 **SideStore** 重签名侧载即可游玩，并支持与 Windows / Android 进行局域网或 Tailscale 跨平台双人联机。

## 0. 预编译 IPA 下载（推荐）

已通过 GitHub Actions `macos-latest` 为最新 `master` 分支构建好未签名 `arm64` 安装包（联机协议 **v6**，可与同版本 Windows / Android 跨端联机；课程现场演示移动端默认采用 Android）：

- **直接下载 `Spire.ipa`**：https://github.com/liquidhelium/spire/releases/download/v0.1.0-ios/Spire.ipa
- **GitHub Release 页面**：https://github.com/liquidhelium/spire/releases/tag/v0.1.0-ios
- **版本与校验**：`d73c7d1`（93.29 MB，arm64 未签名），SHA-256 `8ab7fafe503650c6d8953b6629e5a7b0fa43691358e642ee19a1ce4c5e2d51bf`

## 1. 触发云端构建

1. 将包含 `ios/` 与 `.github/workflows/ios-ipa.yml` 的分支（例如 `feat/ios-sidestore`）推送到 GitHub。
2. 打开仓库页面的 **Actions → Build iOS IPA (SideStore)**：
   - 推送到 `feat/ios-*` 分支会自动触发构建；
   - 也可在任意分支点击右上角 **Run workflow** 手动触发。
3. 构建完成后，在运行详情页底部 **Artifacts** 下载 `Spire-iOS-SideStore-<commit>.zip`，解压得到 `Spire.ipa`。

## 2. 使用 SideStore 安装到 iPhone

1. 将 `Spire.ipa` 传到 iPhone（iCloud / 微信 / AirDrop / 浏览器直接下载均可）。
2. 在 iPhone 上打开 **SideStore**，点击左上角 `+` 选择 `Spire.ipa`。
3. 等待 SideStore 自动使用个人免费 Apple ID 重签名并安装完成。
4. 首次打开若提示“未受信任的开发者”，前往 **设置 → 通用 → VPN 与设备管理** 信任对应 Apple ID。

> 说明：免费 Apple ID 通过 SideStore 侧载的 App 需每 7 天在 SideStore 内点一次刷新（Wi-Fi + WireGuard/StosVPN，无需连电脑），同时最多激活 3 个侧载 App（含 SideStore 本身）。

## 3. 平台特性与联机说明

- **横屏与全面屏适配**：锁定横屏并自动读取 `safeAreaInsets`，适配刘海、灵动岛和底部 Home 条；已开启系统边缘手势延迟（`UIRectEdgeAll`）减少拖拽底部手牌时的误触。
- **内置字体**：`Info.plist` 已通过 `UIAppFonts` 注册得意黑（`SmileySans-Oblique`）、MiSans（`MiSans-Demibold`）和 Chakra Petch（`ChakraPetch-SemiBold`）。
- **BGM 与体积控制**：`ios/build.py` 在 macOS 构建阶段会使用系统自带的 `afconvert` 将 13 首 BGM 转码为 `128kbps` AAC（`.m4a`），将卡图缩至 `512×768`，并将序列帧/特效/背景 PNG 转为保持原始像素尺寸与透明通道的 8-bit 调色板 PNG（不改变任何碰撞框或帧坐标），将最终 IPA 控制在 SideStore 非常稳定的体积区间；BGM 在 iOS 端由原生 `AVAudioPlayer` 播放并支持跨曲目淡入淡出。
- **局域网 / Tailscale 跨平台联机**：首次进入联机大厅会弹出“本地网络”权限请求，点击**允许**即可与同局域网内的 Windows / Android 建房或加入；异地可在 iPhone 与电脑同时开启 Tailscale 后直接填 Tailscale IP 联机。

## 4. 本地检查（Windows / Linux）

在没有 macOS 的机器上，可运行以下自检命令验证 Cocos2d-x 4.0 补丁幂等性、图标合成、资源打包与 IPA 结构校验：

```bash
python ios/build.py --verify-local
```
