#pragma once
#include "../ctapp/protocol.h"
static int cta_fd = -1, cta_ready;
static pid_t cta_pid;
static int cta_caps, cta_pending=-1, cta_game, cta_wide;
static uint16_t cta_pixels[200][320];
static struct cta_frame cta;

#include "ctapp-audio.h"
#include "ctapp-bundle.h"
static void cta_close(void) {
    cta_pcm_close();
    cta_worker_clean();
    if (cta_pending>=0) close(cta_pending);
    cta_pending=-1;
    cta_caps=cta_game=cta_wide=0;
    if (cta_fd >= 0) close(cta_fd);
    if (cta_pid > 0) kill(cta_pid, SIGKILL);
    cta_pid = cta_ready = 0;
    cta_fd = -1;
    memset(&cta, 0, sizeof cta);
}
static void cta_render(void) {
    if (cta_pending>=0) {
        header("CT Apps 2",0);
        selection(4,59,232,218,0);
        compact_title(12,86,215,2,INK,cta.title);
        center(120,115,1,INK,tr("Разрешить доступ?"));
        if (cta_caps==CTA_TIMER) center(120,146,1,INK,tr("Таймер"));
        int y=146;
        const char *names[]={tr("Интернет (HTTPS)"),tr("Системные сведения"),
            tr("Команды диагностики"),tr("Звуковые сигналы"),"DoomGeneric (IWAD)"};
        for (int i=0;i<5;i++) if (cta_caps&(1<<i)) {
            text(17,y,1,INK,names[i]);
            y+=27;
        }
        soft("",tr("Да"),tr("Назад"));
        return;
    }
    if (cta_game && cta_ready) {
        if (!cta_wide) {
            header("DoomGeneric",0);
            box(0,49,240,240,0x101419,255);
            center(120,69,0,0x9fe5dc,tr("0 — повернуть экран"));
            center(120,278,0,WHITE,tr("Зелёная — действие"));
            soft(tr("Меню"),"OK",tr("Назад"));
        }
        for (int y=0;y<(cta_wide?320:180);y++) for (int x=0;x<240;x++) {
            unsigned c=cta_wide?cta_pixels[199-x*200/240][y]:cta_pixels[y*200/180][x*320/240];
            fb[cta_wide?y:y+79][x]=((c&0xf800)<<8)|((c&0x7e0)<<5)|((c&31)<<3);
        }
        return;
    }
    if (!cta_ready) {
        header("CT Apps",0);
        center(120,160,1,WHITE,tr("Загрузка…"));
        soft("","",tr("Назад"));
        return;
    }
    header(NULL,0);
    compact_title(6,42,226,1,WHITE,cta.title);
    box(0,49,W,240,cta.bg,255);
    for (unsigned j=0; j<cta.count; j++) {
        struct cta_item *i = &cta.item[j];
        int x=i->x, y=i->y;
        if ((unsigned)x>=240 || (unsigned)y>=240) continue;
        if (i->text && i->font <= 4) {
            i->str[sizeof i->str-1]=0;
            if (i->centered) x -= width(i->font,i->str)/2;
            if (y >= 12) text(x,49+y,i->font,i->rgb,i->str);
        } else if (!i->text && i->w>0 && i->w<=240 && i->h>0 && i->h<=240)
            box(x,49+y,i->w,y+i->h>240?240-y:i->h,i->rgb,255);
    }
    soft(width(1,cta.left)<=80?cta.left:"…",width(2,cta.ok)<=78?cta.ok:"…",tr("Назад"));
}
