# VoIP Lab NAT

基于 C、Win32 API 和 PJSIP 2.15.1 的 Windows 网络语音通信客户端，支持 SIP URI 直拨、双向语音、STUN/ICE 及实时 RTP/RTCP 统计。

## 代码目录

| 路径 | 说明 |
| --- | --- |
| `src/window.c` | Win32 图形界面 |
| `src/phone.c`、`src/phone.h` | 通话控制、媒体及网络配置 |
| `src/probe.c` | 自动化测试入口 |
| `tests/` | 自动化测试脚本与本地 STUN 服务 |
| `pjproject-2.15.1/` | PJSIP 依赖源码及 Visual Studio 工程 |
| `build-vs2019.cmd` | Windows x64 构建脚本 |
| `Makefile` | 基于 PJDIR 的备用构建入口 |

## 编译与运行

1. 安装 Visual Studio 2019，选择“使用 C++ 的桌面开发”、MSVC v142 工具集和 Windows 10 SDK。
2. 克隆仓库：

   ```bat
   git clone https://github.com/chenchencc1/VoIP-Lab-NAT.git
   cd VoIP-Lab-NAT
   ```

3. 在 VS2019 Developer Command Prompt 中进入项目根目录，执行：

   ```bat
   build-vs2019.cmd
   ```

4. 运行生成的 `VoipLab-Enhanced.exe`。在界面选择本机 IPv4、SIP 端口和音频设备，启动监听，然后输入对方可达的 SIP URI 进行呼叫。
5. 如需启用 ICE，填写可达的 STUN 服务器地址及端口；本地 STUN 服务可通过 Python 启动（将示例 IPv4 替换为实际绑定地址）：

   ```bat
   python tests\stun_local.py --host 192.168.1.10 --port 3478
   ```

如需在 Visual Studio 中打开源码工程，使用 `pjproject-2.15.1/pjproject-vs14.sln`（Release / x64）。

## 许可证

PJSIP 及第三方依赖的许可证与声明见 `pjproject-2.15.1/COPYING` 及对应目录。
