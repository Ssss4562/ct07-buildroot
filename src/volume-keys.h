#pragma once
// Hold the first volume event briefly so a screenshot never changes volume.
static int vol_mask,vol_pending,vol_repeat;
static int64_t vol_due;
static void volume_reset(void){vol_mask=vol_pending=vol_repeat=0;}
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
    if(!bit){
        if(!vol_pending || tick<vol_due)return 0;
        bit=vol_pending;
        vol_pending=0;
        if(!sleeping && !phone_state && !alerting)volume_press(bit,held,repeat);
        return 1;
    }
    if(!value){
        vol_mask&=~bit;
        if(vol_repeat==bit){*held=0;vol_repeat=0;}
        if(vol_pending==bit){
            vol_pending=0;
            if(!sleeping && !phone_state && !alerting)volume_press(bit,held,repeat);
            return 1;
        }
        return 0;
    }
    if(value!=1 || (vol_mask&bit))return 0;
    vol_mask|=bit;
    if(phone_state || alerting){vol_pending=0;volume_press(bit,held,repeat);return 1;}
    if(vol_mask==3){
        int chord=vol_pending && tick<=vol_due;
        vol_pending=vol_repeat=0;*held=0;
        if(chord)shot_request();
        return chord;
    }
    vol_pending=bit;vol_due=tick+260;
    return 0;
}
