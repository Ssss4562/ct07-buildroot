#pragma once
#include "../ctapp/doom-pcm.h"
#include "../player/sink.h"
_Static_assert((int)DOOM_FRAMES==(int)DL1_FRAMES,"game audio must match DL1");

static int cta_pcm_fd=-1;
static pid_t cta_pcm_pid;
static int64_t cta_pcm_retry;

static void cta_pcm_close(void) {
    if (cta_pcm_fd>=0) close(cta_pcm_fd);
    if (cta_pcm_pid>0) kill(cta_pcm_pid,SIGTERM);
    cta_pcm_fd=-1;
    cta_pcm_pid=0;
}
static int cta_pcm_allowed(void) {
    return cta_game && (cta_caps&CTA_SOUND) && page==CT_APP && real &&
           !profile_muted() && level>0 && level<=5 && !sleeping && !phone_state &&
           !alerting && !audio_pid && !fm_pid && !tone_pid;
}
static int cta_pcm_open(void) {
    int pair[2];
    if (tick<cta_pcm_retry || socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) return 0;
    pid_t parent=getpid(), pid=fork();
    if (!pid) {
        struct sigaction action={.sa_handler=pcm_interrupt};
        sigaction(SIGTERM,&action,NULL);
        if (prctl(PR_SET_PDEATHSIG,SIGTERM) || getppid()!=parent) _exit(1);
        for (int i=3;i<4096;i++) if (i!=pair[1]) close(i);
        _exit(sink(pair[1],0,level));
    }
    close(pair[1]);
    if (pid<0) { close(pair[0]); return 0; }
    cta_pcm_fd=pair[0];
    cta_pcm_pid=pid;
    return 1;
}
static void cta_pcm_send(const struct doom_pcm *packet) {
    if (!cta_pcm_allowed() || (cta_pcm_fd<0 && !cta_pcm_open())) return;
    if (send(cta_pcm_fd,packet->samples,sizeof packet->samples,MSG_NOSIGNAL|MSG_DONTWAIT)<0 &&
        errno!=EAGAIN) {
        cta_pcm_close();
        cta_pcm_retry=tick+1000;
    } else if (packet->last)
        send(cta_pcm_fd,"x",1,MSG_NOSIGNAL|MSG_DONTWAIT);
}
