#pragma once
#include "../ctapp/protocol.h"
static int cta_fd = -1, cta_ready;
static pid_t cta_pid;
static struct cta_frame cta;

static void cta_close(void) {
    if (cta_fd >= 0) close(cta_fd);
    if (cta_pid > 0) kill(cta_pid, SIGKILL);
    cta_pid = cta_ready = 0;
    cta_fd = -1;
    memset(&cta, 0, sizeof cta);
}
static void cta_render(void) {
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
