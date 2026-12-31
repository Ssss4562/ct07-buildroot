// Host-only Linux UI target. No framebuffer, modem, root or writable device
// storage is required. Keep CT07's hardware initialization out of this loop.
#define SYM_DEVICE "../devices/desktop/device.h"
#define main ct07_device_main
#include "../../src/phone.c"
#undef main
#include <SDL/SDL.h>
static char translate(SDLKey code) {
    if(code>=SDLK_0 && code<=SDLK_9)return '0'+code-SDLK_0;
    switch(code){
    case SDLK_UP:return 'U';case SDLK_DOWN:return 'D';
    case SDLK_LEFT:return 'L';case SDLK_RIGHT:return 'R';
    case SDLK_RETURN:case SDLK_KP_ENTER:return 'o';
    case SDLK_F1:return 'l';case SDLK_BACKSPACE:case SDLK_F2:return 'r';
    case SDLK_F3:return 'g';case SDLK_ESCAPE:return 'e';
    case SDLK_KP_MULTIPLY:case SDLK_ASTERISK:case SDLK_a:return '*';
    case SDLK_HASH:case SDLK_h:return '#';
    default:return 0;
    }
}
static int draw_screen(SDL_Surface *screen){
    render();visuals();
    if(SDL_MUSTLOCK(screen)&&SDL_LockSurface(screen)<0)return 0;
    for(int y=0;y<2*H;y++){
        Uint32 *row=(Uint32*)((char*)screen->pixels+y*screen->pitch);
        for(int x=0;x<2*W;x++){
            unsigned c=fb[y/2][x/2];
            row[x]=SDL_MapRGB(screen->format,c>>16,c>>8,c);
        }
    }
    if(SDL_MUSTLOCK(screen))SDL_UnlockSurface(screen);
    return SDL_Flip(screen)==0;
}
int main(int argc,char **argv){
    if(!getuid()){fprintf(stderr,"Run the simulator as a regular user.\n");return 1;}
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)<0)return 1;
    atexit(SDL_Quit);
    SDL_Surface *screen=SDL_SetVideoMode(W*2,H*2,32,SDL_SWSURFACE);
    if(!screen || screen->format->BytesPerPixel!=4)return 1;
    SDL_WM_SetCaption("SymLinux | F1 F2 · Enter · F3 · Esc",NULL);
    menu_sound=real=0;physical_key=1;booting=1;boot_time=tick=now();
    stats();wallpaper();
    if(argc==2&&!strcmp(argv[1],"--test")){
        for(const char *s="o4614e";*s;s++){press(*s);if(!draw_screen(screen))return 2;}
        if(page!=HOME||profile!=3||DEVICE_OTA)return 3;
        task_open();if(page!=TASKS||!draw_screen(screen))return 4;
        puts("SymLinux desktop: menu, profiles and tasks OK");return 0;
    }
    int64_t next=0;
    for(;;){
        SDL_Event ev;
        tick=now();
        if(tick>=next){stats();next=tick+1000;}
        if(tick-boot_time>1350)booting=0;
        while(SDL_PollEvent(&ev)){
            if(ev.type==SDL_QUIT)return 0;
            if(ev.type!=SDL_KEYDOWN&&ev.type!=SDL_KEYUP)continue;
            char k=translate(ev.key.keysym.sym);
            if(task_event(k,ev.type==SDL_KEYDOWN))continue;
            if(k&&ev.type==SDL_KEYDOWN)press(k);
        }
        task_timeout();
        if(!draw_screen(screen))return 1;
        SDL_Delay(33);
    }
}
