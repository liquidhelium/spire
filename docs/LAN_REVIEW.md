# 双人联机复验记录

基线为 6a59730 上的 Gemini 未提交工作区。Windows x86 Release 强制重建游戏与测试程序，原始测试 91/91 通过，git diff --check 通过。以下补测在工程外副本完成，未修改交付源码。当前结论为本机功能通过，跨设备待验收。

## 优先修复

1. **默认复制地址可能无法让另一台电脑加入。** [TcpTransport.cpp](../src/net/TcpTransport.cpp) 第 372 行起按私有地址优先排序，[LanRoomController.cpp](../src/net/LanRoomController.cpp) 第 128 行起直接取首项。本机四次建房均选中 WSL 虚拟网卡。建议显示网卡名并允许逐项复制，优先已连接的物理 Wi-Fi 或以太网，保留手工选择。回归时同时启用虚拟网卡并核对实际复制值。
2. **相同种子再战会接受上一场请求。** [LocalGameSession.cpp](../src/session/LocalGameSession.cpp) 第 299 行只用种子生成 scopeId，[RemoteGameSession.cpp](../src/net/RemoteGameSession.cpp) 第 238 行用它判断战局。将 [LanCoopTests.cpp](../tests/LanCoopTests.cpp) 第 940 行第二局种子改为与第一局相同的 2026，原用例发送旧 scope 的 EndTurn 后收到成功回执。默认界面按场次换种子，常规再战通过。建议让联机请求携带独立的战斗编号并在主机校验。补测同种子时旧请求被拒，当前席位仍可操作。
3. **联机信息条遮挡回合数。** [双端战斗截图](lan-evidence/04_battle_distinct_hands.png) 中央回合牌被左上方底板覆盖。调整 [GameSessionScene.cpp](../src/scenes/GameSessionScene.cpp) 第 855 行的信息条宽度及文字层级，给回合牌留出固定空间。

## 已验证与待验证

- 原始测试覆盖回环 TCP、角色与准备、席位权限、私有手牌、回合、胜利、再战、版本不符、断开与重新建房。双进程画面来自 Gemini 提供的 [实机记录](LAN_HANDOFF.md)，本次独立执行的是测试程序。
- 补测中双方只结束回合直至阵亡，双方均收到失败结算。使用本机 WLAN IPv4 替换回环地址，正常换种子再战通过。两端仍在同一台电脑，没有验证另一台设备到房主的实际网络路径。
- LAN-05 待两台 Windows 电脑解压同一个测试包。房主创建房间，按 ipconfig 核实当前 Wi-Fi 或以太网 IPv4，访客使用该地址与房间端口加入。默认端口 TCP 24680。双方选角、准备、开战，核对个人手牌、能量和公共状态，完成结算、再战及断开，记录两端画面。若校园网隔离设备，可换到允许设备互访的热点。
