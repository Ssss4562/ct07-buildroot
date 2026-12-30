#pragma once
static pid_t click_pid;
static int64_t click_at;
static void menu_click(char key) {
    if (!real || !menu_sound || profile || sleeping || alerting || phone_state || tone_pid ||
        click_pid || audio_pid || fm_pid || cam_pid || jpid || wired_headphones ||
        tick - click_at < 140 || !strchr("UDLRolr", key) || !access("/run/bt-pcm", F_OK))
        return;
    if (!(page == MENU || page == QUICK || page == FILES || page == SETTINGS || page == SOUNDS ||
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
        int16_t samples[3072] = {0};
        for (int i = 0; i < 960; i++) {
            int amp = i < 80 ? i * 11 : 960 - i;
            samples[i * 2] = samples[i * 2 + 1] = wave[(i / (key == 'o' ? 3 : 4)) % 16] * amp / 96;
        }
        snd_pcm_nonblock(pcm, 0);
        if (snd_pcm_writei(pcm, samples, 1536) > 0)
            snd_pcm_drain(pcm);
    }
    snd_pcm_close(pcm);
    _exit(0);
}
