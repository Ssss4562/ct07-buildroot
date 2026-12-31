#pragma once
// A short press is delivered on release, or just before the next key down.
// Never replay a delayed key into a call, an incoming prompt or another page.
static int64_t left_due;
static int left_page, left_panel, left_mode, left_consumed;
static void left_cancel(void){left_due=0;left_consumed=0;}
static int left_valid(void){
    return page==left_page && panel_owner==left_panel && client_mode==left_mode && shot_safe();
}
static int left_timeout(void){
    if(!left_due || tick<left_due)return 0;
    left_cancel();
    left_consumed=1;
    if(!left_valid())return 0;
    shot_request();
    return 1;
}
static int left_event(int code,int value){
    if(code==KEY_LEFTALT && left_consumed){
        if(value!=2)left_consumed=0;
        if(value!=1)return 1;
    }
    if(code==KEY_LEFTALT && value==1 && !left_due && shot_safe()){
        left_page=page;left_panel=panel_owner;left_mode=client_mode;
        left_due=tick+800;
        last_input=tick;
        return 1;
    }
    if(!left_due)return 0;
    if(code==KEY_LEFTALT && value)return 1;
    if(code!=KEY_LEFTALT && value!=1)return 0;
    if(tick>=left_due){
        left_timeout();
        if(code==KEY_LEFTALT){left_consumed=0;return 1;}
    }
    else{
        left_cancel();
        if(left_valid()){
            int old=physical_key;
            physical_key=1;
            press('l');
            menu_click('l');
            physical_key=old;
        }else if(code==KEY_LEFTALT)return 1;
    }
    // The normal release path also delivers Java/ART key-up events.
    return 0;
}
