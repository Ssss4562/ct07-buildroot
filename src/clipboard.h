#pragma once
// Single RAM-only text slot. Never copy from a password editor.
static char clipboard[8193];
static void clip_clear(void) {
    explicit_bzero(clipboard,sizeof clipboard);
}
static int clip_set(const char *s) {
    if(!s || !*s || strlen(s)>=sizeof clipboard) return 0;
    clip_clear();
    copy_text(clipboard, sizeof clipboard, s);
    return 1;
}
static void clip_copy(const char *s) {
    info(clip_set(s)?tr("Скопировано"):tr("Нет текста или слишком длинный"));
}
static void clip_paste(void) {
    if(editing==5 || editing==8 || !*clipboard) return;
    size_t len=strlen(entry);
    if(len+strlen(clipboard)>=sizeof entry) {info(tr("Текст не помещается"));return;}
    char buf[sizeof entry];
    copy_text(buf, sizeof buf, entry);
    copy_text(buf + len, sizeof buf - len, clipboard);
    for(char *s=buf+len;*s;s++) if((unsigned char)*s<32)*s=' ';
    int n=0;
    for(const char *s=buf;*s;glyph(0,&s))n++;
    if(editing==3 && strspn(buf,"0123456789*#+")!=strlen(buf)){
        info(tr("Нужен номер"));return;
    }
    if(n>(editing==2?18:editing==3?30:editing==4||editing==7?399:108) ||
       (editing==2 && (strlen(buf)>=sizeof tmpname || width(0,buf)>215))){
        info(tr("Текст не помещается"));return;
    }
    copy_text(entry, sizeof entry, buf);
    lastkey=-1;
}
