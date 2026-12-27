# VoIP Lab 第二版 · PJSIP 2.15.1 原生 NAT 穿透

## 使用

运行 VoipLab-Enhanced.exe。默认关闭 ICE，保留原来的局域网和回环直拨。跨网测试时，两端都选择“自动选择（PJSIP）”或实际联网网卡，在启动监听前勾选“启用 ICE”，填写自己可访问的 STUN 域名或 IPv4 和端口（例如 stun.example.org:3478，仅格式示例），再启动监听。留空只收集本机候选及选配的 TURN 候选。没有内置第三方服务器。指定的 STUN 不可达时，启动可能等待超时或报错。

向对方可达的 SIP 地址拨号，例如 sip:bob@203.0.113.10:5060（示例）。界面显示 SIP 公布地址。原生 UDP 传输通过 STUN 获取映射，手选网卡只负责绑定。直接拨号没有 SIP 注册服务器，映射可能过期，部分路由器会丢弃入站 INVITE。若被叫日志无 INVITE，请先检查 UDP 防火墙和入站端口映射，或通过已有的可达 SIP 基础设施路由呼叫。TURN 仅中继媒体，无法解决信令不可达。

通话时右上角显示 ICE 实际选中路径，左侧为本地，右侧为远端。host 表示主机地址，srflx 表示服务器反射地址，prflx 表示对端反射地址，relay 表示中继。inactive 表示没有活动 ICE 会话。确认双方 RTP 包数持续增长并能互相听到。原始 sip-端口.log 含地址、SDP 及临时 ICE 凭据，请勿公开分享。

## 可选 TURN

启动程序前在同一进程环境设置 VOIP_TURN_SERVER（主机:端口）、VOIP_TURN_USER、VOIP_TURN_PASSWORD，再勾选 ICE。使用 UDP 和长期凭据，缺少账号或密码时启动报错。使用临时授权的测试账号，避免把密码写进源码或分发包。PJSIP 自动检查候选对，配置 TURN 不代表一定走中继。

## 构建和测试

在 VS 2019 开发者命令行运行 build-vs2019.cmd，生成根目录 GUI 和 probe.exe。脚本最后一次构建为控制台测试程序，请使用根目录的 GUI。Python 3.8+ 依次运行 python tests/check.py 和 python tests/check_nat.py。后者在本机启动临时 STUN 响应器，并验证两端选出 ICE 候选对。原使用说明和 evidence 为旧版资料。

本次 Windows x64 测试通过直拨、STUN Binding、ICE 协商、接听、拒接、挂断和双向音频频率校验。回环 STUN 只返回观察到的源地址，未模拟真实路由器。公网及 TURN 中继仍需两端独立网络和可用服务器验证。
