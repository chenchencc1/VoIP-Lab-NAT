# VoIP Lab NAT — Windows 网络语音通信系统

基于 PJSIP 2.15.1 与原生 Win32 GUI 的 SIP 直拨语音通信课程实验。使用 SIP/SDP 建立会话、协商媒体；使用 RTP/RTCP 实际传输音频与统计；支持 PJSIP 原生 STUN/ICE 和可选 TURN。

## 目录

| 路径 | 用途 |
| --- | --- |
| `src/phone.c`、`src/phone.h` | SIP 初始化、呼叫控制、媒体连接及统计、NAT 配置 |
| `src/window.c` | Win32 图形界面 |
| `src/probe.c` | 自动化通话测试程序 |
| `tests/check.py` | 双向音频频率校验、接听、拒接和挂断 |
| `tests/check_nat.py` | 本机 STUN 响应与 ICE 协商回归测试 |
| `tests/stun_local.py` | 独立运行的实验用 STUN Binding 响应器 |
| `pjproject-2.15.1/` | 随实验提供的 PJSIP 依赖源码、VS 工程与许可证 |
| `build-vs2019.cmd` | Visual Studio 2019 构建脚本 |
| `NAT说明.md`、`使用说明.md` | 原项目说明（其中历史 evidence 文件未公开） |

## Windows x64 构建

1. 安装 Visual Studio 2019，选择“使用 C++ 的桌面开发”、MSVC v142 和 Windows 10 SDK。
2. 下载/克隆整个仓库，解压打开项目根目录。
3. 在 VS 2019 Developer Command Prompt 中进入根目录，执行：

   ```bat
   build-vs2019.cmd
   ```

4. 编译完成后运行根目录生成的 `VoipLab-Enhanced.exe`。脚本同时生成 `probe.exe` 供自动测试使用。
5. 如需在 IDE 阅读代码，可打开 `pjproject-2.15.1/pjproject-vs14.sln`；构建脚本负责指定 v142、Release、x64，建议用脚本完整编译。

本公开仓库不包含已编译的 EXE、LIB 或本地 VS 缓存，需要按上述步骤生成。配置文件 `pjproject-2.15.1/pjlib/include/pj/config_site.h` 已保留。

## 单机自动测试

安装 Python 3.8+，在项目根目录运行：

```powershell
python tests\check.py test-result
python tests\check_nat.py nat-result
```

第一项检查实际 SIP 消息与双向测试音频，第二项使用本机 STUN 检查 ICE 协商和媒体。原实验记录有 PASS；曾出现一次 ICE 选中路径日志断言失败，重试通过。本机回环测试不是跨真实 NAT 的证明。

## 双端实验

同一局域网可以分别启动程序，选真实网卡地址，监听不同或各自可用的 SIP UDP 端口，输入对方可达的 SIP URI（例如 `sip:bob@192.168.1.20:5062`）。

VMware NAT 实验示例（地址须换成自己的）：

- 宿主机运行实验 STUN 响应器：`python tests\stun_local.py --host 192.168.1.10 --port 3478`。
- 主机与虚拟机勾选 ICE，STUN 地址均为主机可达地址（例：`192.168.1.10:3478`）。
- 主机监听 UDP 5060，虚拟机监听 UDP 5062；通过 VMware NAT 设置 UDP 5062 转发到虚拟机的 IPv4:5062，使主机可使用可达的映射地址呼叫虚拟机。虚拟机可拨主机可达地址:5060。实验网络需要放行相关 SIP、STUN 和媒体 UDP 流量。
- 通话时查看 ICE 选中路径与 RTP 收发统计，实际用麦克风/耳机核验双向语音。Wireshark 可查看 SIP、SDP、STUN、RTP、RTCP，按本次 Call-ID 定位呼叫。

原 Windows/VMware 实验中观测到 STUN 映射、ICE host/srflx 候选对、双向 RTP 流、正常接听/拒接与挂断信令。ICE 主要解决媒体地址连通性，不保证任意网络中的 SIP 入站可达；信令可依赖可达地址、端口映射或 SIP 基础设施。本项目不包含 SIP 注册认证服务器；视频未实现；公网双 NAT 和 TURN 中继尚未验证。

## 技术架构

- Win32 GUI → PJSUA 通话管理 → PJSIP SIP/SDP 信令。
- 音频设备 → PJMEDIA 编解码与音频桥 → RTP/RTCP。
- PJNATH STUN/ICE → 媒体候选收集、连通性检测、候选路径选择。

## 许可证与隐私

依赖 PJSIP 的许可证和第三方声明见 `pjproject-2.15.1/COPYING` 及其对应目录。公开版不包含个人实验日志、抓包、录音、编译缓存或无关的私钥文件。独立 STUN 脚本的绑定 IP 已改为可配置参数，应用核心源文件保持原样。
