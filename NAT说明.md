# VoIP Lab — NAT 穿透实验指南

## 客户端配置

运行 `VoipLab-Enhanced.exe`。在启动监听前选择本地联网网卡、SIP 端口，并勾选“启用 ICE”。STUN 栏填写可访问的 STUN 服务器 IPv4 或域名与端口。指定的 STUN 不可达时，启动可能等待超时或报错。不填 STUN 地址时，使用本机候选和已配置的 TURN 候选。

向对方可达的 SIP URI 拨号。界面显示 SIP 公布地址，UDP 传输通过 STUN 取得观察到的映射地址。若被叫没有收到 INVITE，请检查 UDP 防火墙、路由和入站端口映射；TURN 中继媒体，不能替代 SIP 信令可达性。

## VMware NAT 双端测试

1. 在宿主机确认 IPv4 地址，虚拟机使用 VMware NAT 网络。
2. 在宿主机项目目录启动实验 STUN 响应器（下列为示例地址）：

   ```powershell
   python tests\stun_local.py --host 192.168.1.10 --port 3478
   ```

3. 宿主机和虚拟机均启用 ICE，STUN 地址设置为宿主机的可达地址与 3478 端口。
4. 宿主机监听 UDP 5060，虚拟机监听 UDP 5062。在 VMware NAT 设置中将宿主机 UDP 5062 转发至虚拟机 IPv4:5062。
5. 虚拟机呼叫宿主机监听地址；宿主机呼叫虚拟机时使用其可达的 SIP 映射地址。按需允许实验网络中的 UDP 流量。
6. 接听后核对 ICE 选中路径、RTP 双向包数、真实听音和 SIP 信令。
7. 测试双方分别发起呼叫、接听、拒接和挂断，检查 BYE、200 OK、486 与 ACK 等实际消息。

## ICE 候选类型

| 类型 | 含义 |
| --- | --- |
| host | 主机本地地址 |
| srflx | 服务器反射地址 |
| prflx | 对端反射地址 |
| relay | TURN 中继地址 |

界面左侧候选类型对应本地端，右侧对应远端。应结合双方 RTP 收发统计和实际音频判断媒体传输是否成功。

## 可选 TURN

在启动应用前配置环境变量 `VOIP_TURN_SERVER`（主机:端口）、`VOIP_TURN_USER`、`VOIP_TURN_PASSWORD`。客户端使用 UDP 与长期凭据。请使用获得授权的测试账户，不要将凭据写进源码。启用 TURN 不代表一定选择 relay 候选。

## 自动化验证

在 VS2019 开发者命令行运行 `build-vs2019.cmd`，构建 GUI 和 `probe.exe`。安装 Python 3.8+ 后执行：

```powershell
python tests\check.py test-result
python tests\check_nat.py nat-result
```

自动测试验证 SIP 消息、双向音频频率与 ICE 协商；单机 STUN 只返回观察到的源地址，不模拟真实路由器。跨网络实验还需要独立检查 SIP 可达性和媒体路径。

## 抓包与隐私

Wireshark 显示过滤器：`sip || sdp || stun || rtp || rtcp`。以相同 Call-ID 分析同一次呼叫，结合 STUN Binding、SDP ICE 属性和 RTP 数据验证通信。原始 `sip-端口.log` 可能含网络地址、SDP 和临时 ICE 凭据，请勿公开分享。
