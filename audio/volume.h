#pragma once
#include <alsa/asoundlib.h>
// Keep all media and alert clients on the same softvol control. Voice_MD1
// has a separate mixer and never opens this PCM.
static int media_volume(int step) {
    if (step < 1 || step > 5)
        return -1;
    snd_ctl_t *ctl;
    if (snd_ctl_open(&ctl, "hw:0", 0) < 0)
        return -1;
    snd_ctl_elem_id_t *id;
    snd_ctl_elem_value_t *v;
    snd_ctl_elem_id_alloca(&id);
    snd_ctl_elem_value_alloca(&v);
    snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_id_set_name(id, "CT07 Playback");
    snd_ctl_elem_value_set_id(v, id);
    // Softvol index 0 is mute. The next 40 indices are -39 through 0 dB.
    static const int index[] = {0, 9, 23, 33, 37, 40};
    snd_ctl_elem_value_set_integer(v, 0, index[step]);
    int rc = snd_ctl_elem_write(ctl, v);
    if (rc == -ENOENT && !snd_ctl_elem_add_integer(ctl, id, 1, 0, 40, 0))
        rc = snd_ctl_elem_write(ctl, v);
    snd_ctl_close(ctl);
    return rc < 0 ? -1 : 0;
}
