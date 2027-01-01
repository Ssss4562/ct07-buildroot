#pragma once
static pid_t click_pid;
static int64_t click_at;
// 48 kHz telephone keypad feedback. Stop at zero gain to avoid a click.
static void dial_wave(int16_t *pcm, int index) {
    static const unsigned row[] = {697,770,852,941}, col[] = {1209,1336,1477};
    static const int sine[] = {0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,
                               0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25};
    for (unsigned i=0; i<2880; i++) {
        int envelope = i < 240 ? i : i >= 2640 ? 2879-i : 240;
        int sample = sine[i*row[index/3]/1500%32] + sine[i*col[index%3]/1500%32];
        pcm[2*i] = pcm[2*i+1] = sample * envelope / 32;
    }
}
static void click_play(char key,int hz,int ms) {
    const char *pad = "123456789*0#";
    const char *digit = (page == NUMBER || (page == EDITOR && editing == 3) ||
                         (page == DEVICE_ID && key == '#')) && key ? strchr(pad, key) : NULL;
    if (digit && click_pid > 0 && waitpid(click_pid, NULL, WNOHANG) == click_pid)
        click_pid = 0;
    if (!real || (!hz && !menu_sound) || profile_muted() || sleeping || alerting || phone_state || tone_pid ||
        click_pid || audio_pid || fm_pid || cam_pid || jpid || wired_headphones ||
        (!digit && (tick - click_at < 140 || (!hz && !strchr("UDLRolr", key)))) || !access("/run/bt-pcm", F_OK))
        return;
    if (!hz && !digit && !(page == MENU || page == QUICK || page == FILES || page == SETTINGS || page == SOUNDS ||
          (page >= MSG && page <= NET) || panel_owner == page || symbol_page))
        return;
    click_at = tick;
    pid_t pid = fork();
    if (pid < 0)
        return;
    if (pid) {
        click_pid = pid;
        return;
    }
    // A short, tapered tactile click. No changes to the shared media volume.
    for (int i = 3; i < 256; i++)
        close(i);
    snd_pcm_t *pcm;
    if (jack_connected() != 0 ||
        snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) < 0)
        _exit(1);
    if (!snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 1,
                            40000)) {
        static const int wave[] = {0, 49,  90,  117,  127,  117,  90,  49,
                                   0, -49, -90, -117, -127, -117, -90, -49};
        static int16_t samples[2*480*40];
        int frames=hz?ms*48:digit?3072:1536;
        if (hz) {
            for (int i=0;i<frames;i++) {
                int env=i<240?i:frames-i<240?frames-i:240;
                samples[2*i]=samples[2*i+1]=wave[(i*hz/3000)%16]*env/20;
            }
        } else if (digit)
            dial_wave(samples, digit-pad);
        else for (int i = 0; i < 960; i++) {
            int amp = i < 80 ? i * 11 : 960 - i;
            samples[i * 2] = samples[i * 2 + 1] = wave[(i / (key == 'o' ? 3 : 4)) % 16] * amp / 96;
        }
        snd_pcm_nonblock(pcm, 0);
        if (snd_pcm_writei(pcm, samples, frames) > 0)
            snd_pcm_drain(pcm);
    }
    snd_pcm_close(pcm);
    _exit(0);
}
static void menu_click(char key) { click_play(key,0,0); }
static void cta_tone(int hz,int ms) { click_play(0,hz,ms); }
