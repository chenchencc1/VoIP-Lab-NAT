# VoIP Lab NAT — Windows 网络语音通信系统

基于 PJSIP 2.15.1 和原生 Win32 图形界面的 SIP 网络语音通信课程项目。实现 SIP 会话控制、双向语音、实时 RTP/RTCP 统计、SIP 信令记录以及 PJSIP 原生 STUN/ICE NAT 穿透。

## 主要功能

- 本地 IPv4、SIP 监听端口和音频设备配置。
- SIP URI 直拨、接听、拒接、挂断与通话计时。
- SDP 媒体协商、音频编解码与 RTP/RTCP 双向传输。
- STUN 地址映射、ICE 候选收集与连通性检查，支持可选 TURN 媒体中继配置。
- 实时 SIP 信令摘要、RTP 收发包、丢包率、抖动和 RTCP 往返时延统计。
- 信令摘要导出与单机自动化测试。

## 项目结构

| 路径 | 用途 |
| --- | --- |
| `src/phone.c`、`src/phone.h` | PJSUA 通话控制、网络与媒体配置、统计接口 |
| `src/window.c` | Win32 图形界面 |
| `src/probe.c` | 自动化通话测试入口 |
| `tests/check.py` | SIP 消息与双向音频频率校验 |
| `tests/check_nat.py` | STUN Binding 与 ICE 协商自动化测试 |
| `tests/stun_local.py` | 实验用 STUN Binding 响应器 |
| `pjproject-2.15.1/` | PJSIP 依赖源码和 Visual Studio 工程 |
| `build-vs2019.cmd` | Windows x64 构建脚本 |
| `NAT说明.md` | NAT 配置和实验指南 |

## 系统架构

```mermaid
flowchart TD
    GUI["Win32 GUI"] --> PHONE["PJSUA 通话管理"]
    PHONE --> SIP["PJSIP：SIP / SDP"]
    PHONE --> MEDIA["PJMEDIA：音频桥与编解码"]
    PHONE --> NAT["PJNATH：STUN / ICE"]
    SIP --> NET["UDP 网络"]
    MEDIA --> RTP["RTP / RTCP"]
    NAT --> RTP
    RTP --> NET
```

## Windows x64 构建

1. 安装 Visual Studio 2019，选择“使用 C++ 的桌面开发”、MSVC v142 和 Windows 10 SDK。
2. 下载或克隆完整项目，进入项目根目录。
3. 打开 Developer Command Prompt for VS 2019，运行：

   ```bat
   build-vs2019.cmd
   ```

4. 构建成功后，运行根目录的 `VoipLab-Enhanced.exe`；`probe.exe` 用于自动化测试。
5. 如需在 IDE 中阅读项目，打开 `pjproject-2.15.1/pjproject-vs14.sln`，选择 Release / x64。构建脚本会指定 v142 工具集和 Windows 10 SDK。

## 单机自动化测试

安装 Python 3.8+，在生成 `probe.exe` 后执行：

```powershell
python tests\check.py test-result
python tests\check_nat.py nat-result
```

第一项检查接听、拒接、挂断的实际 SIP 消息及双向测试音频；第二项启动本地 STUN 响应器并检查 ICE 候选对。以实际测试输出为准。本机回环实验不等同于真实路由器上的 NAT 穿透实验。

## 单机图形界面测试

启动两个客户端，分别监听 127.0.0.1:5060 与 127.0.0.1:5062。关闭 ICE，第一端呼叫 `sip:bob@127.0.0.1:5062`，第二端接听。观察通话计时、双向 RTP 统计和 SIP 消息，随后任意一端挂断。重复呼叫并在接听前拒接，检查 486 响应。

## 双端 NAT 实验

以 Windows 宿主机和 VMware NAT 模式虚拟机为例：

- 宿主机启动 STUN 响应器：`python tests\stun_local.py --host 192.168.1.10 --port 3478`（请替换为宿主机实际可达 IPv4）。
- 两端均勾选 ICE，STUN 地址填写宿主机可达地址及 3478 端口。
- 宿主机监听 UDP 5060，虚拟机监听 UDP 5062。
- VMware NAT 中设置 UDP 5062 转发到虚拟机 IPv4:5062；呼叫目标填写对方可达的 SIP 地址。允许实验网络相应的 SIP、STUN 和 RTP/RTCP UDP 流量。
- 接通后核对 ICE 候选类型、实际媒体地址、双向 RTP 包数，并使用耳麦验证语音。
- Wireshark 可使用显示过滤器 `sip || sdp || stun || rtp || rtcp` 分析信令、地址映射、媒体与挂断过程。

详细说明见 [NAT 实验指南](NAT说明.md)。

## 实现范围

本项目采用 SIP URI 直接呼叫，不提供 SIP 注册服务器或账号认证功能。实现音频通信，不包含视频通信。ICE 主要解决媒体路径连通性，SIP 入站请求仍需要可达地址、端口映射或 SIP 基础设施。TURN 中继和公网双 NAT 场景需要具备相应服务器及网络条件后另行验证。

## 许可证与隐私

PJSIP 及第三方依赖的许可证与声明见 `pjproject-2.15.1/COPYING` 及对应目录。个人通话日志、录音、抓包、编译缓存及认证凭据不纳入仓库。
