#ifndef LAB_PHONE_H
#define LAB_PHONE_H
#include <pjsua-lib/pjsua.h>
#include <stddef.h>

extern char phone_status[512], phone_local[128], phone_logfile[48];
extern pjsua_call_id active_call;
extern int connected, finished, incoming;
extern int phone_inv_state, phone_status_code;

#define PHONE_EVENT_LEN 256
#define PHONE_EVENT_CAP 256

typedef struct phone_metrics {
    char ice[96];
    int nominated;
    int valid, audio_active, jitter_valid, rtt_valid;
    unsigned tx_packets, rx_packets, rx_lost, clock_rate, payload_type;
    unsigned long duration_sec;
    double rx_loss_pct, jitter_ms, rtt_ms;
    char codec[48], local_rtp[80], remote_rtp[80];
} phone_metrics;

/* NULL disables ICE. Empty string enables host candidates only. */
pj_status_t phone_start_nat(unsigned port,const char *ipv4,int silent,
                            const char *play,const char *record,const char *stun);
pj_status_t phone_start_at(unsigned port, const char *ipv4, int silent,
                           const char *play, const char *record);
pj_status_t phone_start(unsigned port, int silent, const char *play, const char *record);
pj_status_t phone_dial(char *uri);
pj_status_t phone_answer(void);
pj_status_t phone_end(void);
void phone_tick(void);
void phone_stop(void);
void phone_get_metrics(phone_metrics *out);
unsigned phone_events_since(unsigned *cursor, char (*out)[PHONE_EVENT_LEN], unsigned cap);
pj_status_t phone_select_audio(int capture, int playback);
#endif
