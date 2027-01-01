// SPDX-License-Identifier: GPL-2.0-or-later
// DoomGeneric effects only. The game has no access to ALSA or the filesystem
// outside its chroot. Send one aligned 25 ms period per audio packet.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include "doomgeneric.h"
#include "i_sound.h"
#include "w_wad.h"
#include "doom-pcm.h"

enum { CHANNELS=8, MAX_BYTES=1<<20 };
struct voice {
    uint8_t *sample;
    uint32_t length, rate, index, fraction;
    int left, right;
};
static struct voice voices[CHANNELS];
static uint32_t due;
static int running, quiet;

static boolean init_audio(boolean prefix) {
    (void)prefix;
    return true;
}
static void stop_voice(int ch) {
    if ((unsigned)ch>=CHANNELS) return;
    free(voices[ch].sample);
    voices[ch]=(struct voice){0};
}
static boolean playing(int ch) {
    return (unsigned)ch<CHANNELS && voices[ch].sample;
}
static void shutdown_audio(void) {
    for (int ch=0;ch<CHANNELS;ch++) stop_voice(ch);
    running=0;
}
static int lump_index(sfxinfo_t *s) {
    if (s->link) s=s->link;
    char name[9];
    snprintf(name,sizeof name,"DS%.6s",s->name);
    return W_CheckNumForName(name);
}
static void pan(int ch,int volume,int sep) {
    if (!playing(ch)) return;
    voices[ch].left=volume*(254-sep);
    voices[ch].right=volume*sep;
}
static int start_voice(sfxinfo_t *s,int ch,int volume,int sep) {
    if ((unsigned)ch>=CHANNELS) return -1;
    stop_voice(ch);
    if (s->lumpnum<0) return -1;
    int bytes=W_LumpLength(s->lumpnum);
    if (bytes<10 || bytes>MAX_BYTES) return -1;
    uint8_t *raw=malloc(bytes);
    if (!raw) return -1;
    W_ReadLump(s->lumpnum,raw);
    uint32_t rate=raw[2]+256u*raw[3];
    uint32_t count=raw[4]+256u*raw[5]+65536u*raw[6]+16777216u*raw[7];
    if (raw[0]!=3 || raw[1] || rate<4000 || rate>48000 ||
        count<2 || count>(uint32_t)bytes-8) {
        free(raw);
        return -1;
    }
    // Standard DMX effects have 16 guard samples on either side.
    unsigned guard=count>48?16:0;
    voices[ch]=(struct voice){.sample=raw,.rate=rate,.index=8+guard,.length=8+count-guard};
    pan(ch,volume,sep);
    quiet=0;
    if (!running) { due=DG_GetTicksMs(); running=1; }
    return ch;
}
static int16_t limit(int sample) {
    return sample>32767?32767:sample< -32768?-32768:sample;
}
static void mix_period(struct doom_pcm *out) {
    int acc[DOOM_FRAMES*2]={0};
    for (int ch=0;ch<CHANNELS;ch++) {
        struct voice *v=&voices[ch];
        if (!v->sample) continue;
        for (int i=0;i<DOOM_FRAMES;i++) {
            int a=v->sample[v->index];
            int b=v->index+1<v->length?v->sample[v->index+1]:128;
            int value=a-128+(b-a)*(int)v->fraction/48000;
            acc[2*i]+=value*v->left/128;
            acc[2*i+1]+=value*v->right/128;
            v->fraction+=v->rate;
            if (v->fraction>=48000) {
                v->fraction-=48000;
                if (++v->index>=v->length) { stop_voice(ch); break; }
            }
        }
    }
    for (int i=0;i<DOOM_FRAMES*2;i++) out->samples[i]=limit(acc[i]);
}
static void update_audio(void) {
    if (!running) return;
    uint32_t now=DG_GetTicksMs();
    // Bound the backlog after a stall. A long pause must not produce a burst.
    if ((int32_t)(now-due)>75) due=now;
    while ((int32_t)(now-due)>=0) {
        struct doom_pcm out;
        mix_period(&out);
        due+=25;
        running=0;
        for (int i=0;i<CHANNELS;i++) running|=playing(i);
        // Let DL1 consume its four buffered periods before releasing the route.
        if (!running && ++quiet<=5) running=1;
        out.last=!running;
        if (send(0,&out,sizeof out,MSG_NOSIGNAL)!=sizeof out || !running) break;
    }
}
static snddevice_t devices[]={SNDDEVICE_SB};
sound_module_t DG_sound_module={
    .sound_devices=devices, .num_sound_devices=1, .Init=init_audio,
    .Shutdown=shutdown_audio, .GetSfxLumpNum=lump_index, .Update=update_audio,
    .UpdateSoundParams=pan, .StartSound=start_voice, .StopSound=stop_voice,
    .SoundIsPlaying=playing
};
