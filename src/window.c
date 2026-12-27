#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <commdlg.h>
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "phone.h"

enum { START=101,DIAL,ANSWER,END,STOP,LOCAL_IP,CAPTURE,PLAYBACK,EXPORT };
static HWND win_main, ip_edit, port, target, start, stop, dial, answer, end;
static HWND capture, playback, local_info, call_state, detail, media_info, timer_text;
static HWND ice_box, stun_edit, ice_state;
static HWND log_box, export_btn, header, subtitle;
static HFONT normal_font, title_font, status_font, log_font;
static HBRUSH header_brush, log_brush, body_brush;
static int running, old_capture=0, old_playback=0;
static unsigned trace_cursor, ui_ticks;
static const wchar_t AUTO_IP[]=L"自动选择（PJSIP）";

static void to_wide(const char *src,wchar_t *out,int len)
{
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,src,-1,out,len))
        if (!MultiByteToWideChar(CP_ACP,0,src,-1,out,len)) out[0]=0;
}
static void set_text(HWND h,const wchar_t *value)
{
    wchar_t current[768];
    GetWindowTextW(h,current,768);
    if (wcscmp(current,value)!=0) SetWindowTextW(h,value);
}
static HWND control(LPCWSTR type,LPCWSTR value,DWORD style,int x,int y,int w,int h,int id)
{
    HWND c=CreateWindowW(type,value,WS_VISIBLE|WS_CHILD|style,x,y,w,h,
                          win_main,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(c,WM_SETFONT,(WPARAM)normal_font,TRUE);
    return c;
}
static HWND label(const wchar_t *s,int x,int y,int w,int h)
{
    return control(L"STATIC",s,SS_LEFT,x,y,w,h,0);
}
static void group(const wchar_t *s,int x,int y,int w,int h)
{
    control(L"BUTTON",s,BS_GROUPBOX,x,y,w,h,0);
}
static void error_box(pj_status_t rc)
{
    char text[PJ_ERR_MSG_SIZE]; wchar_t wtext[PJ_ERR_MSG_SIZE];
    pj_strerror(rc,text,sizeof(text)); to_wide(text,wtext,PJ_ERR_MSG_SIZE);
    MessageBoxW(win_main,wtext,L"操作失败，请检查网络或音频设备",MB_OK|MB_ICONERROR);
}
static void fill_ip(void)
{
    ULONG bytes=15000, rc;
    IP_ADAPTER_ADDRESSES *buf=NULL,*a;
    wchar_t address[64];
    SendMessageW(ip_edit,CB_ADDSTRING,0,(LPARAM)AUTO_IP);
    SendMessageW(ip_edit,CB_ADDSTRING,0,(LPARAM)L"127.0.0.1");
    for (int attempt=0;attempt<3;++attempt) {
        free(buf); buf=(IP_ADAPTER_ADDRESSES*)malloc(bytes);
        if (!buf) break;
        rc=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|
            GAA_FLAG_SKIP_DNS_SERVER,NULL,buf,&bytes);
        if (rc==ERROR_BUFFER_OVERFLOW) continue;
        if (rc!=NO_ERROR) break;
        for (a=buf;a;a=a->Next) {
            IP_ADAPTER_UNICAST_ADDRESS *u;
            if (a->OperStatus!=IfOperStatusUp) continue;
            for (u=a->FirstUnicastAddress;u;u=u->Next) {
                struct sockaddr_in *sa;
                const unsigned char *b;
                if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family!=AF_INET) continue;
                sa=(struct sockaddr_in*)u->Address.lpSockaddr;
                b=(const unsigned char*)&sa->sin_addr;
                if (b[0]==0 || b[0]==127) continue;
                swprintf(address,64,L"%u.%u.%u.%u",(unsigned)b[0],(unsigned)b[1],
                    (unsigned)b[2],(unsigned)b[3]);
                if (SendMessageW(ip_edit,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)address)==CB_ERR)
                    SendMessageW(ip_edit,CB_ADDSTRING,0,(LPARAM)address);
            }
        }
        break;
    }
    free(buf);
    /* Local demo default is deterministic; LAN calls require selecting a LAN address. */
    SendMessageW(ip_edit,CB_SETCURSEL,1,0);
    SendMessageW(ip_edit,CB_LIMITTEXT,63,0);
}
static void fill_devices(void)
{
    /* Use the PJSUA device enumeration; index is the device identifier. */
    pjmedia_aud_dev_info devices[64];
    unsigned count=64;
    SendMessageW(capture,CB_RESETCONTENT,0,0);
    SendMessageW(playback,CB_RESETCONTENT,0,0);
    SendMessageW(capture,CB_ADDSTRING,0,(LPARAM)L"系统默认麦克风");
    SendMessageW(playback,CB_ADDSTRING,0,(LPARAM)L"系统默认扬声器");
    if (pjsua_enum_aud_devs(devices,&count)==PJ_SUCCESS) {
        for (unsigned i=0;i<count;++i) {
            wchar_t name[160], item[192]; LRESULT idx;
            to_wide(devices[i].name,name,160);
            swprintf(item,192,L"[%u] %ls",i,name);
            if (devices[i].input_count) {
                idx=SendMessageW(capture,CB_ADDSTRING,0,(LPARAM)item);
                if (idx>=0) SendMessageW(capture,CB_SETITEMDATA,idx,(LPARAM)i);
            }
            if (devices[i].output_count) {
                idx=SendMessageW(playback,CB_ADDSTRING,0,(LPARAM)item);
                if (idx>=0) SendMessageW(playback,CB_SETITEMDATA,idx,(LPARAM)i);
            }
        }
    }
    SendMessageW(capture,CB_SETCURSEL,0,0);
    SendMessageW(playback,CB_SETCURSEL,0,0);
    old_capture=old_playback=0;
}
static void append_log(const wchar_t *s)
{
    int len=GetWindowTextLengthW(log_box);
    if (len>55000) {
        LRESULT n=SendMessageW(log_box,EM_LINEINDEX,100,0);
        if(n>0) {
            SendMessageW(log_box,EM_SETSEL,0,n);
            SendMessageW(log_box,EM_REPLACESEL,FALSE,(LPARAM)L"");
        }
    }
    SendMessageW(log_box,EM_SETSEL,(WPARAM)-1,(LPARAM)-1);
    SendMessageW(log_box,EM_REPLACESEL,FALSE,(LPARAM)s);
    SendMessageW(log_box,EM_REPLACESEL,FALSE,(LPARAM)L"\r\n");
    SendMessageW(log_box,EM_SCROLLCARET,0,0);
}
static void drain_events(void)
{
    char lines[20][PHONE_EVENT_LEN];
    unsigned n;
    do {
        n=phone_events_since(&trace_cursor,lines,20);
        for (unsigned i=0;i<n;++i) {
            wchar_t wide[PHONE_EVENT_LEN*2];
            to_wide(lines[i],wide,PHONE_EVENT_LEN*2);
            append_log(wide);
        }
    } while (n==20);
}
static int save_summary(void)
{
    OPENFILENAMEW ofn;
    wchar_t path[MAX_PATH]=L"sip-summary.txt";
    wchar_t *wtext;
    char *utf8;
    int n,len;
    HANDLE f;
    DWORD written;
    static const unsigned char bom[]={0xEF,0xBB,0xBF};
    ZeroMemory(&ofn,sizeof(ofn)); ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=win_main;
    ofn.lpstrFilter=L"UTF-8 文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile=path; ofn.nMaxFile=MAX_PATH; ofn.lpstrDefExt=L"txt";
    ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return 0;
    len=GetWindowTextLengthW(log_box);
    wtext=(wchar_t*)malloc((len+1)*sizeof(wchar_t));
    if (!wtext) return -1;
    GetWindowTextW(log_box,wtext,len+1);
    n=WideCharToMultiByte(CP_UTF8,0,wtext,-1,NULL,0,NULL,NULL);
    if (n<=0) {free(wtext);return -1;}
    utf8=(char*)malloc(n);
    if (!utf8) {free(wtext);return -1;}
    WideCharToMultiByte(CP_UTF8,0,wtext,-1,utf8,n,NULL,NULL);
    free(wtext);
    f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f==INVALID_HANDLE_VALUE) {free(utf8);return -1;}
    int ok=WriteFile(f,bom,sizeof(bom),&written,NULL) && written==sizeof(bom);
    if (ok) ok=WriteFile(f,utf8,(DWORD)(n-1),&written,NULL) && written==(DWORD)(n-1);
    CloseHandle(f);free(utf8);
    return ok?1:-1;
}
static void refresh(void)
{
    wchar_t wline[768], raw[512], local[128], logname[48];
    const wchar_t *state;
    phone_metrics m;
    int idle=(active_call==PJSUA_INVALID_ID);
    phone_get_metrics(&m);
    if (!running) state=L"服务未启动";
    else if (incoming) state=L"收到来电 / 等待接听";
    else if (phone_inv_state==PJSIP_INV_STATE_CONFIRMED) state=L"通话已建立";
    else if (phone_inv_state==PJSIP_INV_STATE_CONNECTING) state=L"会话确认中";
    else if (phone_inv_state==PJSIP_INV_STATE_CALLING) state=L"正在拨号";
    else if (phone_inv_state==PJSIP_INV_STATE_EARLY) state=L"对方振铃";
    else if (phone_inv_state==PJSIP_INV_STATE_DISCONNECTED) state=L"会话已结束";
    else state=L"就绪 / 等待呼叫";
    set_text(call_state,state);
    to_wide(phone_status,raw,512); set_text(detail,raw);
    if (running) {
        to_wide(phone_local,local,128); to_wide(phone_logfile,logname,48);
        swprintf(wline,768,L"SIP 公布地址：%ls  |  UDP  |  原始协议日志：%ls",local,logname);
    } else swprintf(wline,768,L"未监听。单机测试选 127.0.0.1；双机测试选本机局域网 IP。");
    set_text(local_info,wline);
    to_wide(m.ice,wline,768);
    set_text(ice_state,wline);
    EnableWindow(ice_box,!running);
    EnableWindow(stun_edit,!running && SendMessageW(ice_box,BM_GETCHECK,0,0)==BST_CHECKED);
    swprintf(wline,768,L"%02lu:%02lu:%02lu",m.duration_sec/3600,(m.duration_sec/60)%60,m.duration_sec%60);
    set_text(timer_text,wline);
    if (m.valid) {
        wchar_t codec[48], lr[80], rr[80], jitter[32], rtt[32], loss[32];
        to_wide(m.codec,codec,48);to_wide(m.local_rtp,lr,80);to_wide(m.remote_rtp,rr,80);
        if (m.jitter_valid) swprintf(jitter,32,L"%.2f ms",m.jitter_ms); else wcscpy(jitter,L"未采样");
        if (m.rtt_valid) swprintf(rtt,32,L"%.2f ms",m.rtt_ms); else wcscpy(rtt,L"未采样");
        if (m.rx_packets+m.rx_lost) swprintf(loss,32,L"%.2f%%",m.rx_loss_pct); else wcscpy(loss,L"未采样");
        swprintf(wline,768,L"%ls / %u Hz / PT %u  |  发送 %u 包  接收 %u 包  丢包 %ls\r\n"
                 L"接收抖动：%ls  |  RTCP 往返：%ls  |  %ls\r\n本地 RTP：%ls  →  对端：%ls",
                 codec,m.clock_rate,m.payload_type,m.tx_packets,m.rx_packets,loss,jitter,rtt,
                 connected&&m.audio_active?L"实时采样":L"最近一次采样",lr,rr);
    } else swprintf(wline,768,L"等待媒体协商；暂时没有 RTP 统计。\r\n编码、收发包数、丢包率、接收抖动及 RTCP RTT 将在接通后显示。");
    set_text(media_info,wline);
    EnableWindow(start,!running); EnableWindow(stop,running&&idle);
    EnableWindow(ip_edit,!running); EnableWindow(port,!running);
    EnableWindow(dial,running&&idle); EnableWindow(answer,running&&incoming);
    EnableWindow(end,running&&!idle); EnableWindow(target,idle);
    EnableWindow(capture,running&&idle); EnableWindow(playback,running&&idle);
    EnableWindow(export_btn,GetWindowTextLengthW(log_box)>0);
    InvalidateRect(call_state,NULL,TRUE);
}
static void start_service(void)
{
    wchar_t p[16], address[64], *tail;
    char ip[80];
    long n;
    pj_status_t rc;
    GetWindowTextW(port,p,16); n=wcstol(p,&tail,10);
    if (!*p || *tail || n<1 || n>65535) {
        MessageBoxW(win_main,L"请输入 1～65535 的有效 SIP 端口。",L"端口",MB_ICONWARNING);return;
    }
    GetWindowTextW(ip_edit,address,64);
    if (!wcscmp(address,AUTO_IP)) ip[0]=0;
    else {
        if (!*address || !WideCharToMultiByte(CP_UTF8,0,address,-1,ip,sizeof(ip),NULL,NULL)) {
            MessageBoxW(win_main,L"请选择或输入本机 IPv4 地址。",L"IP 地址",MB_ICONWARNING);return;
        }
    }
    if (SendMessageW(ice_box,BM_GETCHECK,0,0)==BST_CHECKED) {
        char server[256];
        GetWindowTextA(stun_edit,server,sizeof(server));
        if (strpbrk(server," /@") || strstr(server,"://") ||
            (!strncmp(ip,"127.",4) && *server)) {
            MessageBoxW(win_main,L"请使用自动选择或本机网卡地址，STUN 填写 主机:端口。",L"ICE",MB_ICONWARNING);
            return;
        }
        rc=phone_start_nat((unsigned)n,ip,0,NULL,NULL,server);
    } else rc=phone_start_at((unsigned)n,ip,0,NULL,NULL);
    if (rc) {error_box(rc);return;}
    running=1; trace_cursor=0;
    SetWindowTextW(log_box,L"");
    fill_devices();
    append_log(L"--- SIP 服务已启动；以下仅记录真实收发的 SIP 消息 ---");
}
static LRESULT CALLBACK handler(HWND win,UINT msg,WPARAM wp,LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        win_main=win;
        normal_font=CreateFontW(-17,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        title_font=CreateFontW(-25,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        status_font=CreateFontW(-20,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        log_font=CreateFontW(-14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
        header_brush=CreateSolidBrush(RGB(25,58,101));
        log_brush=CreateSolidBrush(RGB(19,33,52));
        body_brush=CreateSolidBrush(RGB(248,250,253));
        header=label(L"  VoIP 网络语音通信系统",0,0,780,40);
    
        SendMessageW(header,WM_SETFONT,(WPARAM)title_font,TRUE);

        ice_box=control(L"BUTTON",L"启用 ICE",BS_AUTOCHECKBOX|WS_TABSTOP,22,46,110,26,0);
        label(L"STUN 主机:端口",138,48,138,24);
        stun_edit=control(L"EDIT",L"",WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,277,45,259,27,0);
        SendMessageW(stun_edit,EM_SETLIMITTEXT,250,0);
        ice_state=label(L"",548,48,210,25);
        group(L" 01  本地网络配置 ",12,76,756,107);
        label(L"本地 IPv4",28,101,86,22);
        ip_edit=control(L"COMBOBOX",L"",CBS_DROPDOWN|CBS_AUTOHSCROLL|WS_VSCROLL|WS_TABSTOP,114,97,225,190,LOCAL_IP);
        fill_ip();
        label(L"SIP 端口",355,101,80,22);
        port=control(L"EDIT",L"5060",WS_BORDER|ES_NUMBER|WS_TABSTOP,435,97,74,27,0);
        SendMessageW(port,EM_SETLIMITTEXT,5,0);
        start=control(L"BUTTON",L"启动监听",BS_PUSHBUTTON|WS_TABSTOP,526,96,105,30,START);
        stop=control(L"BUTTON",L"停止服务",BS_PUSHBUTTON|WS_TABSTOP,641,96,105,30,STOP);
        local_info=label(L"",28,143,721,30);

        group(L" 02  SIP 呼叫控制 ",12,190,756,151);
        label(L"目标 SIP URI",28,217,110,24);
        target=control(L"EDIT",L"sip:bob@127.0.0.1:5062",WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,144,211,602,28,0);
        SendMessageW(target,EM_SETLIMITTEXT,450,0);
        dial=control(L"BUTTON",L"呼叫 / Call",BS_PUSHBUTTON|WS_TABSTOP,28,250,156,34,DIAL);
        answer=control(L"BUTTON",L"接听 / Answer",BS_PUSHBUTTON|WS_TABSTOP,196,250,156,34,ANSWER);
        end=control(L"BUTTON",L"挂断 / 拒接 / 取消",BS_PUSHBUTTON|WS_TABSTOP,364,250,180,34,END);
        timer_text=label(L"00:00:00",610,250,134,32);
        SendMessageW(timer_text,WM_SETFONT,(WPARAM)status_font,TRUE);
        call_state=label(L"",28,290,260,28);
        SendMessageW(call_state,WM_SETFONT,(WPARAM)status_font,TRUE);
        detail=label(L"",292,292,454,40);

        group(L" 03  音频设备 ",12,348,756,68);
        label(L"采集",28,376,46,24);
        capture=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,77,371,290,165,CAPTURE);
        label(L"播放",387,376,48,24);
        playback=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,438,371,308,165,PLAYBACK);

        group(L" 04  RTP / RTCP 真实媒体统计 ",12,423,756,102);
        media_info=label(L"",28,449,720,68);

        group(L" 05  实时 SIP 信令摘要 ",12,532,756,136);
        label(L"TX = 发送，RX = 接收；显示实际消息、CSeq 与 Call-ID",28,556,540,27);
        export_btn=control(L"BUTTON",L"导出摘要",BS_PUSHBUTTON|WS_TABSTOP,630,549,116,30,EXPORT);
        log_box=control(L"EDIT",L"",WS_BORDER|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_AUTOHSCROLL|
            WS_VSCROLL|WS_HSCROLL|WS_TABSTOP,28,584,718,72,0);
        SendMessageW(log_box,WM_SETFONT,(WPARAM)log_font,TRUE);
        SendMessageW(log_box,EM_SETLIMITTEXT,64000,0);
        SetTimer(win,1,15,NULL);refresh();
        return 0;
    case WM_TIMER:
        if (running) phone_tick();
        if (++ui_ticks%10==0) {
            if (running) drain_events();
            refresh();
        }
        return 0;
    case WM_COMMAND: {
        int id=LOWORD(wp), notify=HIWORD(wp);
        pj_status_t rc=0;
        if (id==START && !running) start_service();
        else if (id==STOP && running && active_call==PJSUA_INVALID_ID) {
            drain_events();phone_stop();running=0;
            append_log(L"--- SIP 服务已停止；原始日志已关闭 ---");
        } else if (id==DIAL && running) {
            char uri[512]; wchar_t wuri[512];
            GetWindowTextW(target,wuri,512);
            if (!WideCharToMultiByte(CP_UTF8,0,wuri,-1,uri,sizeof(uri),NULL,NULL)) rc=PJ_EINVAL;
            else rc=phone_dial(uri);
        } else if (id==ANSWER && running) rc=phone_answer();
        else if (id==END && running) rc=phone_end();
        else if ((id==CAPTURE || id==PLAYBACK) && notify==CBN_SELCHANGE && running && active_call==PJSUA_INVALID_ID) {
            int ci=(int)SendMessageW(capture,CB_GETCURSEL,0,0), pi=(int)SendMessageW(playback,CB_GETCURSEL,0,0);
            int cd=ci>0?(int)SendMessageW(capture,CB_GETITEMDATA,ci,0):PJMEDIA_AUD_DEFAULT_CAPTURE_DEV;
            int pd=pi>0?(int)SendMessageW(playback,CB_GETITEMDATA,pi,0):PJMEDIA_AUD_DEFAULT_PLAYBACK_DEV;
            rc=phone_select_audio(cd,pd);
            if (rc) {
                SendMessageW(capture,CB_SETCURSEL,old_capture,0);
                SendMessageW(playback,CB_SETCURSEL,old_playback,0);
            } else {old_capture=ci;old_playback=pi;}
        } else if (id==EXPORT) {
            if (running) drain_events();
            int result=save_summary();
            if (result>0) MessageBoxW(win,L"已保存 UTF-8 信令摘要。完整 SIP 报文仍位于 sip-端口.log。",L"导出成功",MB_OK);
            else if (result<0) MessageBoxW(win,L"写入失败，请检查目录权限。",L"导出失败",MB_ICONERROR);
        }
        if (rc) error_box(rc);
        if (running) drain_events();
        refresh();
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc=(HDC)wp; HWND c=(HWND)lp;
        if (c==header || c==subtitle) {
            SetTextColor(dc,RGB(255,255,255));SetBkColor(dc,RGB(25,58,101));
            return (LRESULT)header_brush;
        }
        if (c==log_box) {
            SetTextColor(dc,RGB(224,239,255));SetBkColor(dc,RGB(19,33,52));return (LRESULT)log_brush;
        }
        SetTextColor(dc,c==call_state?(connected?RGB(10,120,70):incoming?RGB(177,99,12):RGB(25,58,101)):RGB(32,48,66));
        SetBkColor(dc,RGB(248,250,253));return (LRESULT)body_brush;
    }
    case WM_ERASEBKGND: {
        RECT r;GetClientRect(win,&r);FillRect((HDC)wp,&r,body_brush?body_brush:(HBRUSH)(COLOR_WINDOW+1));return 1;
    }
    case WM_DESTROY:
        KillTimer(win,1);phone_stop();
        DeleteObject(normal_font);DeleteObject(title_font);DeleteObject(status_font);DeleteObject(log_font);
        DeleteObject(header_brush);DeleteObject(log_brush);DeleteObject(body_brush);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(win,msg,wp,lp);
}
int WINAPI WinMain(HINSTANCE app,HINSTANCE prev,LPSTR cmd,int show)
{
    WNDCLASSW wc={0}; MSG msg;
    RECT size={0,0,780,676}; HWND win;
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    (void)prev;(void)cmd;
    wc.lpfnWndProc=handler;wc.hInstance=app;wc.lpszClassName=L"VoipLabPhoneEnhanced";
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    if (!RegisterClassW(&wc)) return 1;
    AdjustWindowRect(&size,style,FALSE);
    win=CreateWindowW(wc.lpszClassName,L"VoIP Lab | NAT · SIP 网络语音客户端",style,
        CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,NULL,NULL,app,NULL);
    if (!win) return 2;
    ShowWindow(win,show);
    while (GetMessageW(&msg,NULL,0,0)>0) {
        if (!IsDialogMessageW(win,&msg)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    return (int)msg.wParam;
}
