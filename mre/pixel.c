// A small original ARM MRE app for testing the keypad and RGB565 layer.
typedef unsigned short pixel;
typedef void *(*resolver)(const char *);
static pixel *canvas;
static int layer;
static void (*flush)(int *,int);
static unsigned char cells[18][18];
static int x, y, color;
static const pixel palette[] = {0x1125,0xffff,0xfacb,0xf52a,0xff64,0x268e,0x4f7f,0x53ff,0xb47f,0xfaff};

static void rect(int a,int b,int w,int h,pixel c){
    for(int j=b;j<b+h;j++) for(int i=a;i<a+w;i++)canvas[j*240+i]=c;
}
static void word(int a,int b,const unsigned short *s,int scale,pixel c){
    for(;*s;s++,a+=4*scale)
        for(int i=0;i<5;i++)for(int j=0;j<3;j++)
            if(*s&(1<<(14-3*i-j)))rect(a+j*scale,b+i*scale,scale,scale,c);
}
static void cell(int col,int row){
    int a=12+12*col,b=40+12*row;
    rect(a,b,11,11,palette[cells[row][col]]);
}
static void draw(void) {
    int a=12+12*x,b=40+12*y;
    cell(x,y);
    rect(a,b,11,11,0xffff);
    rect(a+1,b+1,9,9,0x0);
    rect(a+2,b+2,7,7,palette[color]);
    for(int i=0;i<10;i++){
        rect(10+i*22,265,20,20,i==color?0xffff:0x0010);
        rect(12+i*22,267,16,16,palette[i]);
    }
    flush(&layer,1);
}
static void key(int event,int code) {
    if(event!=2)return;
    cell(x,y);
    if(code==-1)y=y?y-1:17;
    if(code==-2)y=y==17?0:y+1;
    if(code==-3)x=x?x-1:17;
    if(code==-4)x=x==17?0:x+1;
    if(code>=48&&code<=57)color=code-48;
    if(code==42 || code==-6)color=color?color-1:9;
    if(code==35 || code==-7)color=color==9?0:color+1;
    if(code==-5)cells[y][x]=color;
    draw();
}
void vm_main(resolver sym) {
    int (*create)(int,int,int,int,int)=sym("vm_graphic_create_layer");
    pixel *(*buffer)(int)=sym("vm_graphic_get_layer_buffer");
    void (*keyboard)(void (*)(int,int))=sym("vm_reg_keyboard_callback");
    flush=sym("vm_graphic_flush_layer");
    layer=create(0,0,240,320,-1);
    canvas=buffer(layer);
    rect(0,0,240,320,0x0823);
    const unsigned short title[]={0x6ba4,0x7497,0x5aad,0x79a7,0x4927,0}; // PIXEL
    const unsigned short mre[]={0x5fed,0x6bad,0x79a7,0};
    const unsigned short ok[]={0x7b6f,0x5bad,0};
    word(12,9,title,4,0xffff);word(184,13,mre,3,0x4f7f);
    word(112,296,ok,3,0xffff);
    rect(10,38,219,219,0x29ea);
    for(int j=0;j<18;j++)for(int i=0;i<18;i++)cell(i,j);
    x=y=8;color=6;
    keyboard(key);
    draw();
}
