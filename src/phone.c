#include "phone.h"
#include <stdio.h>
#include <stdlib.h>
#include <pjmedia/transport_ice.h>
#include <string.h>

char phone_status[512]="Stopped", phone_local[128]="", phone_logfile[48]="";
pjsua_call_id active_call=PJSUA_INVALID_ID;
int connected, finished, incoming;
int phone_inv_state=PJSIP_INV_STATE_NULL, phone_status_code;
static pjsua_acc_id account;
static int created;
static pjsua_conf_port_id source_slot, sink_slot;
static phone_metrics metrics;
static pjsip_module trace_module;
static pj_pool_t *trace_pool;
static pj_mutex_t *trace_lock;
static int trace_registered;
static unsigned event_count;
static char events[PHONE_EVENT_CAP][PHONE_EVENT_LEN];

/* Observes the actual parsed SIP messages at the transport boundary.
   It never handles or modifies a message, nor injects synthetic messages. */
static void trace_message(const char *direction, const pjsip_msg *msg)
{
    pj_time_val now;
    pj_parsed_time t;
    char summary[112], line[PHONE_EVENT_LEN];
    const pjsip_cseq_hdr *seq;
    const pjsip_cid_hdr *cid;
    const pj_str_t *method;
    if (!msg || !trace_lock) return;
    seq = (const pjsip_cseq_hdr*)pjsip_msg_find_hdr(msg,PJSIP_H_CSEQ,NULL);
    cid = (const pjsip_cid_hdr*)pjsip_msg_find_hdr(msg,PJSIP_H_CALL_ID,NULL);
    if (msg->type == PJSIP_REQUEST_MSG) {
        method = &msg->line.req.method.name;
        snprintf(summary,sizeof(summary),"%.*s",(int)method->slen,method->ptr);
    } else {
        snprintf(summary,sizeof(summary),"%d %.*s",msg->line.status.code,
            (int)msg->line.status.reason.slen,msg->line.status.reason.ptr);
    }
    pj_gettimeofday(&now);
    pj_time_decode(&now,&t);
    snprintf(line,sizeof(line),"%02d:%02d:%02d.%03d  %-2s  %-24s CSeq %ld %.*s  Call-ID %.*s",
        t.hour,t.min,t.sec,t.msec,direction,summary,
        seq?(long)seq->cseq:0L,seq?(int)seq->method.name.slen:0,
        seq?seq->method.name.ptr:"",cid?(int)cid->id.slen:0,cid?cid->id.ptr:"");
    pj_mutex_lock(trace_lock);
    snprintf(events[event_count%PHONE_EVENT_CAP],PHONE_EVENT_LEN,"%s",line);
    ++event_count;
    pj_mutex_unlock(trace_lock);
}
static pj_bool_t trace_rx(pjsip_rx_data *data)
{
    trace_message("RX",data->msg_info.msg);
    return PJ_FALSE;
}
static pj_status_t trace_tx(pjsip_tx_data *data)
{
    trace_message("TX",data->msg);
    return PJ_SUCCESS;
}
unsigned phone_events_since(unsigned *cursor, char (*out)[PHONE_EVENT_LEN], unsigned cap)
{
    unsigned n=0, from;
    if (!cursor || !out || !cap || !trace_lock) return 0;
    pj_mutex_lock(trace_lock);
    from=*cursor;
    if (from>event_count) from=0;
    if (event_count-from>PHONE_EVENT_CAP) from=event_count-PHONE_EVENT_CAP;
    while (from<event_count && n<cap) {
        memcpy(out[n++],events[from%PHONE_EVENT_CAP],PHONE_EVENT_LEN);
        ++from;
    }
    *cursor=from;
    pj_mutex_unlock(trace_lock);
    return n;
}
static void reset_metrics(void)
{
    memset(&metrics,0,sizeof(metrics));
}
static void update_ice(pjsua_call_id id, unsigned idx)
{
    pjmedia_transport_info tp;
    const pjmedia_ice_transport_info *ice;
    pjmedia_transport_info_init(&tp);
    if (pjsua_call_get_med_transport_info(id,idx,&tp)!=PJ_SUCCESS) return;
    ice=(const pjmedia_ice_transport_info*)pjmedia_transport_info_get_spc_info(
        &tp,PJMEDIA_TRANSPORT_TYPE_ICE);
    if (!ice) return;
    metrics.nominated=ice->active && ice->comp_cnt &&
                      ice->sess_state==PJ_ICE_STRANS_STATE_RUNNING;
    if (metrics.nominated) {
        snprintf(metrics.ice,sizeof(metrics.ice),"ICE %s -> %s",
            pj_ice_get_cand_type_name(ice->comp[0].lcand_type),
            pj_ice_get_cand_type_name(ice->comp[0].rcand_type));
        pj_sockaddr_print(&ice->comp[0].lcand_addr,metrics.local_rtp,sizeof(metrics.local_rtp),3);
        pj_sockaddr_print(&ice->comp[0].rcand_addr,metrics.remote_rtp,sizeof(metrics.remote_rtp),3);
    } else {
        snprintf(metrics.ice,sizeof(metrics.ice),"ICE %s",
            ice->active ? pj_ice_strans_state_name(ice->sess_state) : "inactive");
    }
}
static void update_metrics(pjsua_call_id id)
{
    pjsua_call_info ci;
    unsigned i;
    if (pjsua_call_get_info(id,&ci)!=PJ_SUCCESS) return;
    if (ci.connect_duration.sec>=0)
        metrics.duration_sec=(unsigned long)ci.connect_duration.sec;
    metrics.audio_active = (ci.media_status==PJSUA_CALL_MEDIA_ACTIVE);
    for (i=0; i<ci.media_cnt; ++i) {
        pjsua_stream_stat st;
        pjsua_stream_info si;
        unsigned idx=ci.media[i].index;
        if (ci.media[i].type!=PJMEDIA_TYPE_AUDIO ||
            ci.media[i].status!=PJSUA_CALL_MEDIA_ACTIVE) continue;
        if (pjsua_call_get_stream_info(id,idx,&si)!=PJ_SUCCESS ||
            si.type!=PJMEDIA_TYPE_AUDIO ||
            pjsua_call_get_stream_stat(id,idx,&st)!=PJ_SUCCESS) continue;
        metrics.valid=1;
        snprintf(metrics.codec,sizeof(metrics.codec),"%.*s",
            (int)si.info.aud.fmt.encoding_name.slen,si.info.aud.fmt.encoding_name.ptr);
        metrics.clock_rate=si.info.aud.fmt.clock_rate;
        metrics.payload_type=si.info.aud.rx_pt;
        pj_sockaddr_print(&si.info.aud.local_addr,metrics.local_rtp,sizeof(metrics.local_rtp),3);
        pj_sockaddr_print(&si.info.aud.rem_addr,metrics.remote_rtp,sizeof(metrics.remote_rtp),3);
        update_ice(id,idx);
        metrics.tx_packets=st.rtcp.tx.pkt;
        metrics.rx_packets=st.rtcp.rx.pkt;
        metrics.rx_lost=st.rtcp.rx.loss;
        metrics.rx_loss_pct=(metrics.rx_packets+metrics.rx_lost)?
            100.0*(double)metrics.rx_lost/(metrics.rx_packets+metrics.rx_lost):0.0;
        metrics.jitter_valid=st.rtcp.rx.jitter.n>0;
        metrics.rtt_valid=st.rtcp.rtt.n>0;
        metrics.jitter_ms=st.rtcp.rx.jitter.mean/1000.0;
        metrics.rtt_ms=st.rtcp.rtt.mean/1000.0;
        break;
    }
}
void phone_get_metrics(phone_metrics *out)
{
    if (created && active_call!=PJSUA_INVALID_ID) update_metrics(active_call);
    *out=metrics;
}
static void state_changed(pjsua_call_id id, pjsip_event *event)
{
    pjsua_call_info info;
    PJ_UNUSED_ARG(event);
    if (pjsua_call_get_info(id,&info)!=PJ_SUCCESS) return;
    if (active_call!=PJSUA_INVALID_ID && id!=active_call) return;
    snprintf(phone_status,sizeof(phone_status),"%.*s  [%d]  %.*s",
        (int)info.state_text.slen,info.state_text.ptr,info.last_status,
        (int)info.remote_info.slen,info.remote_info.ptr);
    phone_inv_state=info.state;
    phone_status_code=info.last_status;
    connected=(info.state==PJSIP_INV_STATE_CONFIRMED);
    if (info.state==PJSIP_INV_STATE_DISCONNECTED) {
        update_metrics(id);
        metrics.audio_active=0;
        finished=1; incoming=0; active_call=PJSUA_INVALID_ID;
    } else active_call=id;
}
static void receive_call(pjsua_acc_id acc,pjsua_call_id id,pjsip_rx_data *data)
{
    PJ_UNUSED_ARG(acc); PJ_UNUSED_ARG(data);
    if (active_call!=PJSUA_INVALID_ID && active_call!=id) {
        pjsua_call_answer(id,486,NULL,NULL); return;
    }
    reset_metrics();
    active_call=id; finished=0; incoming=1;
    pjsua_call_answer(id,180,NULL,NULL);
}
static void media_changed(pjsua_call_id id)
{
    pjsua_call_info info;
    if (active_call!=PJSUA_INVALID_ID && active_call!=id) return;
    if (pjsua_call_get_info(id,&info)==PJ_SUCCESS && info.media_status==PJSUA_CALL_MEDIA_ACTIVE) {
        pj_status_t a=pjsua_conf_connect(source_slot,info.conf_slot);
        pj_status_t b=pjsua_conf_connect(info.conf_slot,sink_slot);
        if (a || b) snprintf(phone_status,sizeof(phone_status),"Audio routing failed: %d / %d",a,b);
        update_metrics(id);
    }
}
void phone_stop(void)
{
    if (created) {
        /* Remove the observer before freeing its lock and pool. */
        if (trace_registered) pjsip_endpt_unregister_module(pjsua_get_pjsip_endpt(),&trace_module);
        trace_registered=0;
        if (trace_lock) { pj_mutex_destroy(trace_lock); trace_lock=NULL; }
        if (trace_pool) { pj_pool_release(trace_pool); trace_pool=NULL; }
        pjsua_destroy();
    }
    created=connected=incoming=finished=0;
    active_call=PJSUA_INVALID_ID;
    phone_inv_state=PJSIP_INV_STATE_NULL; phone_status_code=0;
    metrics.audio_active=0;
    snprintf(phone_status,sizeof(phone_status),"Stopped");
}
pj_status_t phone_start_at(unsigned port,const char *ipv4,int silent,const char *play,const char *record)
{
    return phone_start_nat(port,ipv4,silent,play,record,NULL);
}

pj_status_t phone_start_nat(unsigned port,const char *ipv4,int silent,
                            const char *play,const char *record,const char *stun)
{
    pjsua_config cfg; pjsua_logging_config log; pjsua_media_config media;
    pjsua_transport_config udp; pjsua_transport_id tid;
    pjsua_transport_info ti;
    pj_status_t rc;
    int explicit_ip=ipv4 && *ipv4;
    if (created || port==0 || port>65535) return PJ_EINVAL;
    if ((rc=pjsua_create())!=PJ_SUCCESS) return rc;
    created=1;
    reset_metrics(); event_count=0;
    phone_local[0]=0;
    pjsua_config_default(&cfg); cfg.thread_cnt=0; cfg.max_calls=2;
    cfg.cb.on_incoming_call=receive_call; cfg.cb.on_call_state=state_changed;
    cfg.cb.on_call_media_state=media_changed;
    pjsua_logging_config_default(&log);
    snprintf(phone_logfile,sizeof(phone_logfile),"sip-%u.log",port);
    log.log_filename=pj_str(phone_logfile); log.console_level=0; log.msg_logging=PJ_TRUE;
    pjsua_media_config_default(&media); media.clock_rate=8000; media.snd_clock_rate=0;
    media.has_ioqueue=PJ_FALSE; media.thread_cnt=0;
    if (stun) {
        char *server=getenv("VOIP_TURN_SERVER");
        media.enable_ice=PJ_TRUE;
        if (*stun) {
            cfg.stun_srv_cnt=1;
            cfg.stun_srv[0]=pj_str((char*)stun);
            cfg.stun_ignore_failure=PJ_FALSE;
        }
        if (server && *server) {
            char *user=getenv("VOIP_TURN_USER"), *pass=getenv("VOIP_TURN_PASSWORD");
            pj_stun_auth_cred *cred=&media.turn_auth_cred;
            if (!user || !*user || !pass || !*pass) { rc=PJ_EINVAL; goto fail; }
            media.enable_turn=PJ_TRUE;
            media.turn_server=pj_str(server);
            media.turn_conn_type=PJ_TURN_TP_UDP;
            cred->type=PJ_STUN_AUTH_CRED_STATIC;
            cred->data.static_cred.realm=pj_str("*");
            cred->data.static_cred.username=pj_str(user);
            cred->data.static_cred.data_type=PJ_STUN_PASSWD_PLAIN;
            cred->data.static_cred.data=pj_str(pass);
        }
    }
    if ((rc=pjsua_init(&cfg,&log,&media))) goto fail;
    trace_pool=pjsua_pool_create("lab-trace",4096,4096);
    if (!trace_pool) { rc=PJ_ENOMEM; goto fail; }
    if ((rc=pj_mutex_create_simple(trace_pool,"lab-trace",&trace_lock))) goto fail;
    memset(&trace_module,0,sizeof(trace_module));
    trace_module.name=pj_str("mod-lab-trace");
    trace_module.id=-1;
    trace_module.priority=PJSIP_MOD_PRIORITY_TRANSPORT_LAYER-1;
    trace_module.on_rx_request=trace_module.on_rx_response=trace_rx;
    trace_module.on_tx_request=trace_module.on_tx_response=trace_tx;
    if ((rc=pjsip_endpt_register_module(pjsua_get_pjsip_endpt(),&trace_module))) goto fail;
    trace_registered=1;
    pjsua_transport_config_default(&udp); udp.port=port;
    if (explicit_ip) {
        pj_in_addr addr;
        pj_str_t ip=pj_str((char*)ipv4);
        if (!pj_inet_aton(&ip,&addr) || addr.s_addr==0 || addr.s_addr==PJ_INADDR_NONE) {
            rc=PJ_EINVAL; goto fail;
        }
        udp.bound_addr=ip;
        if (!stun) udp.public_addr=ip;
    }
    if ((rc=pjsua_transport_create(PJSIP_TRANSPORT_UDP,&udp,&tid))) goto fail;
    if ((rc=pjsua_transport_get_info(tid,&ti))) goto fail;
    snprintf(phone_local,sizeof(phone_local),"%.*s:%d",(int)ti.local_name.host.slen,
        ti.local_name.host.ptr,ti.local_name.port);
    if (explicit_ip) {
        pjsua_acc_config acfg;
        char uri[160];
        pjsua_acc_config_default(&acfg);
        snprintf(uri,sizeof(uri),"sip:%s",phone_local);
        acfg.id=pj_str(uri); acfg.transport_id=tid;
        acfg.rtp_cfg.bound_addr=pj_str((char*)ipv4);
        if (!stun) acfg.rtp_cfg.public_addr=acfg.rtp_cfg.bound_addr;
        if ((rc=pjsua_acc_add(&acfg,PJ_TRUE,&account))) goto fail;
    } else {
        if ((rc=pjsua_acc_add_local(tid,PJ_TRUE,&account))) goto fail;
    }
    if ((rc=pjsua_start())) goto fail;
    source_slot=sink_slot=0;
    if (silent && (rc=pjsua_set_null_snd_dev())) goto fail;
    if (play) {
        pj_str_t path=pj_str((char *)play); pjsua_player_id player;
        if ((rc=pjsua_player_create(&path,0,&player))) goto fail;
        source_slot=pjsua_player_get_conf_port(player);
    }
    if (record) {
        pj_str_t path=pj_str((char *)record); pjsua_recorder_id recorder;
        if ((rc=pjsua_recorder_create(&path,0,NULL,0,0,&recorder))) goto fail;
        sink_slot=pjsua_recorder_get_conf_port(recorder);
    }
    snprintf(phone_status,sizeof(phone_status),"Listening on UDP %s",phone_local);
    return PJ_SUCCESS;
fail:
    phone_stop(); return rc;
}
pj_status_t phone_start(unsigned port,int silent,const char *play,const char *record)
{
    return phone_start_at(port,NULL,silent,play,record);
}
pj_status_t phone_select_audio(int capture,int playback)
{
    pjsua_snd_dev_param prm;
    if (!created || active_call!=PJSUA_INVALID_ID) return PJ_EINVALIDOP;
    pjsua_snd_dev_param_default(&prm);
    prm.capture_dev=capture; prm.playback_dev=playback;
    prm.mode=PJSUA_SND_DEV_NO_IMMEDIATE_OPEN;
    return pjsua_set_snd_dev2(&prm);
}
void phone_tick(void) { if (created) pjsua_handle_events(1); }
pj_status_t phone_dial(char *uri)
{
    pj_str_t target=pj_str(uri);
    if (!created || active_call!=PJSUA_INVALID_ID || pjsua_verify_sip_url(uri)!=PJ_SUCCESS) return PJ_EINVAL;
    reset_metrics(); finished=0;
    return pjsua_call_make_call(account,&target,NULL,NULL,NULL,&active_call);
}
pj_status_t phone_answer(void)
{
    pj_status_t rc;
    if (!incoming || active_call==PJSUA_INVALID_ID) return PJ_EINVALIDOP;
    rc=pjsua_call_answer(active_call,200,NULL,NULL);
    if (!rc) incoming=0;
    return rc;
}
pj_status_t phone_end(void)
{
    if (active_call==PJSUA_INVALID_ID) return PJ_EINVALIDOP;
    update_metrics(active_call);
    return pjsua_call_hangup(active_call,incoming?486:0,NULL,NULL);
}
