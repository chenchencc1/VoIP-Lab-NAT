#include "phone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Two separate processes use the same call and conference bridge as the GUI. */
int main(int argc,char **argv) {
    if (argc!=6) {fprintf(stderr,"probe port peer-uri-or-listen input.wav output.wav accept-or-decline\n");return 2;}
    int caller=strcmp(argv[2],"listen")!=0, decline=strcmp(argv[5],"decline")==0;
    unsigned ring_cursor=0;
    int answered_ice=0, ticks=0, answered=0, live=0, hung=0, rc=1;
    const char *stun=getenv("VOIP_TEST_STUN");
    if (phone_start_nat((unsigned)atoi(argv[1]),stun?NULL:"127.0.0.1",1,argv[3],argv[4],stun)) return 3;
    puts("READY"); fflush(stdout);
    if (caller && phone_dial(argv[2])) goto done;
    while (++ticks<1500) {
        phone_tick(); pj_thread_sleep(10);
        if (connected && (ticks%10)==0) { phone_metrics m; phone_get_metrics(&m);
            if (m.nominated && !answered_ice++) printf("selected %s\n",m.ice);
        }
        if (!caller && incoming && !answered) {
            /* ICE gathering can queue the provisional response. Let it go
               out before simulating the user's answer or rejection. */
            char lines[8][PHONE_EVENT_LEN];
            unsigned i, n=phone_events_since(&ring_cursor,lines,8);
            for (i=0;i<n;++i)
                if (strstr(lines[i],"TX  180 ")) break;
            if (i==n) continue;
            if (decline ? phone_end() : phone_answer()) goto done;
            answered=1;
        }
        if (connected && ++live>=180 && caller && !hung) {
            if (phone_end()) goto done;
            hung=1;
        }
        if (finished) {
            rc=decline ? (live!=0 || strstr(phone_status,"486")==NULL) : live<50;
            break;
        }
    }
done:
    /* Allow final transaction response/ACK to arrive before snapshot. */
    for (int i=0;i<40;++i) { phone_tick(); pj_thread_sleep(10); }
    {
        phone_metrics m;
        char trace[PHONE_EVENT_CAP][PHONE_EVENT_LEN];
        unsigned cursor=0,n,i;
        phone_get_metrics(&m);
        printf("%s; live ticks=%d; RTP tx=%u rx=%u codec=%s\n",phone_status,live,m.tx_packets,m.rx_packets,m.codec);
        n=phone_events_since(&cursor,trace,PHONE_EVENT_CAP);
        for (i=0;i<n;++i) puts(trace[i]);
        if (!decline && (!m.valid || !m.tx_packets || !m.rx_packets)) rc=1;
    }
    phone_stop(); return rc;
}
