#pragma once
// Some compatible keypads report volume events. CT07 screenshots use the left soft key.
static int vol_mask,vol_repeat;
static void volume_reset(void){vol_mask=vol_repeat=0;}
static void volume_press(int bit,char *held,int64_t *repeat){
    char k=bit==1?'U':'D';
    if(!phone_state && !alerting && (music_active() || fm_fd>=0) && page!=AUDIO && page!=FM_PANEL){
        headset_dispatch(k);
        return;
    }
    if(!phone_state && page!=FM_PANEL){
        if(page==AUDIO && job!=1){
            if(play_fd<0)k=bit==1?'R':'L';
        }else if(!alerting && (page==HOME || page==VOLUME || page==MENU ||
                               page==SOUNDS || page==MEDIA || page==LIGHT)){
            if(page!=LIGHT && page!=VOLUME)go(VOLUME);
            k=bit==1?'R':'L';
        }else return;
    }
    if(vol_mask&bit){*held=k;*repeat=tick+400;vol_repeat=bit;}
    physical_key=1;
    press(k);menu_click(k);
    physical_key=0;
}
static int volume_event(int bit,int value,char *held,int64_t *repeat){
    if(!value){
        vol_mask&=~bit;
        if(vol_repeat==bit){*held=0;vol_repeat=0;}
        return 0;
    }
    if(value!=1 || (vol_mask&bit))return 0;
    vol_mask|=bit;
    volume_press(bit,held,repeat);
    return 1;
}
