#include <stdint.h>
#include <stddef.h>

/*
 * RanD OS - Raspberry Pi (AArch64) from-scratch
 * Target: Raspberry Pi 3 (BCM2837, peripheral base 0x3F000000)
 * GUI on framebuffer + UART keyboard control.
 *
 * Controls (UART / serial):
 *   w/a/s/d or i/j/k/l  - move cursor
 *   Enter/Space          - click
 *   q                    - close window
 *   1..5                 - open app
 *   t                    - text shell
 *   h                    - help
 */

#define MMIO_BASE 0x3F000000UL

/* PL011 UART0 */
#define UART0_DR   ((volatile uint32_t*)(MMIO_BASE + 0x201000))
#define UART0_FR   ((volatile uint32_t*)(MMIO_BASE + 0x201018))
#define UART0_IBRD ((volatile uint32_t*)(MMIO_BASE + 0x201024))
#define UART0_FBRD ((volatile uint32_t*)(MMIO_BASE + 0x201028))
#define UART0_LCRH ((volatile uint32_t*)(MMIO_BASE + 0x20102C))
#define UART0_CR   ((volatile uint32_t*)(MMIO_BASE + 0x201030))
#define UART0_IMSC ((volatile uint32_t*)(MMIO_BASE + 0x201038))
#define UART0_ICR  ((volatile uint32_t*)(MMIO_BASE + 0x201044))
/* GPIO */
#define GPFSEL1   ((volatile uint32_t*)(MMIO_BASE + 0x200004))
#define GPPUD     ((volatile uint32_t*)(MMIO_BASE + 0x200094))
#define GPPUDCLK0 ((volatile uint32_t*)(MMIO_BASE + 0x200098))
/* mailbox */
#define MBOX_BASE   (MMIO_BASE + 0xB880)
#define MBOX_READ   ((volatile uint32_t*)(MBOX_BASE + 0x00))
#define MBOX_STATUS ((volatile uint32_t*)(MBOX_BASE + 0x18))
#define MBOX_WRITE  ((volatile uint32_t*)(MBOX_BASE + 0x20))
#define MBOX_FULL   0x80000000
#define MBOX_EMPTY  0x40000000

static void delay(int32_t count) { while(count-- > 0) __asm__ volatile("nop"); }
static void uart_init(void){
    *UART0_CR = 0;
    uint32_t ra = *GPFSEL1;
    ra &= ~((7<<12)|(7<<15)); ra |= (4<<12)|(4<<15); *GPFSEL1 = ra;
    *GPPUD = 0; delay(150); *GPPUDCLK0 = (1<<14)|(1<<15); delay(150); *GPPUDCLK0 = 0;
    *UART0_ICR = 0x7FF; *UART0_IBRD = 1; *UART0_FBRD = 40;
    *UART0_LCRH = (3<<5); *UART0_IMSC = 0; *UART0_CR = (1<<0)|(1<<8)|(1<<9);
}
static void uart_putc(char c){ while(*UART0_FR & (1<<5)){} *UART0_DR = (uint32_t)c; }
static int uart_can_get(void){ return !(*UART0_FR & (1<<4)); }
static char uart_getc(void){ while(*UART0_FR & (1<<4)){} return (char)(*UART0_DR & 0xFF); }
static void uart_puts(const char* s){ while(*s){ if(*s=='\n') uart_putc('\r'); uart_putc(*s++); } }

static size_t slen(const char* s){ size_t n=0; while(s[n]) n++; return n; }
static int streq(const char* a,const char* b){ while(*a && *b){ if(*a!=*b) return 0; a++; b++; } return *a==*b; }
static int sstarts(const char* s,const char* p){ while(*p){ if(*s++!=*p++) return 0; } return 1; }
static void scpy(char* d,const char* s){ while(*s) *d++=*s++; *d=0; }
static void print_dec(uint32_t v){ char b[16]; int i=0; if(v==0){ uart_putc('0'); return; } while(v>0&&i<15){ b[i++]='0'+(v%10); v/=10; } while(i--) uart_putc(b[i]); }

/* framebuffer */
static volatile uint32_t __attribute__((aligned(16))) mbox[36];
static uint32_t fb_w=0, fb_h=0, fb_pitch=0; static uint8_t* fb=0; static int fb_ready=0;
static int mbox_call(uint8_t ch){
    uint32_t r = ((uint32_t)(uintptr_t)&mbox) | (ch & 0xF);
    while(*MBOX_STATUS & MBOX_FULL) {}
    *MBOX_WRITE = r;
    for(;;){ while(*MBOX_STATUS & MBOX_EMPTY) {} if(*MBOX_READ == r) return mbox[1] == 0x80000000; }
}
static int fb_init(void){
    mbox[0]=35*4; mbox[1]=0;
    mbox[2]=0x48003; mbox[3]=8; mbox[4]=8; mbox[5]=800; mbox[6]=480;
    mbox[7]=0x48004; mbox[8]=8; mbox[9]=8; mbox[10]=800; mbox[11]=480;
    mbox[12]=0x48009; mbox[13]=8; mbox[14]=8; mbox[15]=0; mbox[16]=0;
    mbox[17]=0x48005; mbox[18]=4; mbox[19]=4; mbox[20]=32;
    mbox[21]=0x48006; mbox[22]=4; mbox[23]=4; mbox[24]=1;
    mbox[25]=0x40001; mbox[26]=8; mbox[27]=8; mbox[28]=4096; mbox[29]=0;
    mbox[30]=0x40008; mbox[31]=4; mbox[32]=4; mbox[33]=0;
    mbox[34]=0;
    if(!mbox_call(8)) return 0;
    if(mbox[20]!=32 || mbox[28]==0) return 0;
    fb_w=mbox[5]; fb_h=mbox[6]; fb_pitch=mbox[33];
    fb = (uint8_t*)(uintptr_t)(mbox[28] & 0x3FFFFFFF);
    fb_ready=1; return 1;
}
static inline void px(int x,int y,uint32_t c){ if(fb_ready && x>=0&&y>=0&&(uint32_t)x<fb_w&&(uint32_t)y<fb_h) ((volatile uint32_t*)(fb + y*fb_pitch))[x]=c; }
/* wallpaper embedded binary (400x240 RGB565) */
extern unsigned char _binary_wallpaper_rgb565_start[];
extern unsigned char _binary_wallpaper_rgb565_end[];

static void draw_wallpaper(void){
    if(!fb_ready) return;
    const uint16_t* src = (const uint16_t*)_binary_wallpaper_rgb565_start;
    /* scale 400x240 -> 800x480 (2x) */
    for(int y=0;y<240;y++){
        for(int x=0;x<400;x++){
            uint16_t v = src[y*400 + x];
            uint32_t r = (uint32_t)(((v >> 11) & 0x1F) << 3);
            uint32_t gch = (uint32_t)(((v >> 5) & 0x3F) << 2);
            uint32_t b = (uint32_t)((v & 0x1F) << 3);
            uint32_t c = (r<<16) | (gch<<8) | b;
            int dx=x*2, dy=y*2;
            volatile uint32_t* row0=(volatile uint32_t*)(fb + dy*fb_pitch);
            volatile uint32_t* row1=(volatile uint32_t*)(fb + (dy+1)*fb_pitch);
            row0[dx]=c; row0[dx+1]=c;
            row1[dx]=c; row1[dx+1]=c;
        }
    }
}

static void fillrect(int x,int y,int w,int h,uint32_t c){
    if(!fb_ready) return;
    int x2=x+w, y2=y+h; if(x<0) x=0; if(y<0) y=0; if((uint32_t)x2>fb_w) x2=fb_w; if((uint32_t)y2>fb_h) y2=fb_h;
    for(int yy=y; yy<y2; yy++){ volatile uint32_t* row=(volatile uint32_t*)(fb+yy*fb_pitch); for(int xx=x; xx<x2; xx++) row[xx]=c; }
}
static void rect(int x,int y,int w,int h,uint32_t c){
    for(int xx=x;xx<x+w;xx++){ px(xx,y,c); px(xx,y+h-1,c); }
    for(int yy=y;yy<y+h;yy++){ px(x,yy,c); px(x+w-1,yy,c); }
}

/* 8x8 font */
static const uint8_t font8[96][8] = {{0,0,0,0,0,0,0,0},{0x18,0x3C,0x3C,0x18,0x18,0,0x18,0},{0x36,0x36,0,0,0,0,0,0},{0x36,0x7F,0x36,0x36,0x7F,0x36,0,0},{0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0},{0,0x63,0x33,0x18,0x0C,0x66,0x63,0},{0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0},{0x06,0x06,0x03,0,0,0,0,0},{0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0},{0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0},{0,0x66,0x3C,0xFF,0x3C,0x66,0,0},{0,0x0C,0x0C,0x3F,0x0C,0x0C,0,0},{0,0,0,0,0,0x0C,0x0C,0x06},{0,0,0,0x3F,0,0,0,0},{0,0,0,0,0,0x0C,0x0C,0},{0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0},
{0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0},{0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0},{0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0},{0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0},{0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0},{0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0},{0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0},{0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0},{0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0},{0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0},{0,0x0C,0x0C,0,0,0x0C,0x0C,0},{0,0x0C,0x0C,0,0,0x0C,0x0C,0x06},{0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0},{0,0,0x3F,0,0,0x3F,0,0},{0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0},{0x1E,0x33,0x30,0x18,0x0C,0,0x0C,0},{0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0},
{0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0},{0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0},{0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0},{0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0},{0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0},{0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0},{0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0},{0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0},{0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0},{0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0},{0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0},{0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0},{0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0},{0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0},{0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0},
{0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0},{0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0},{0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0},{0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0},{0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0},{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0},{0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0},{0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0},{0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0},{0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0},{0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0},{0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0},{0x08,0x1C,0x36,0x63,0,0,0,0},{0,0,0,0,0,0,0,0xFF},{0x0C,0x0C,0x18,0,0,0,0,0},
{0,0,0x1E,0x30,0x3E,0x33,0x6E,0},{0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0},{0,0,0x1E,0x33,0x03,0x33,0x1E,0},{0x38,0x30,0x30,0x3e,0x33,0x33,0x6E,0},{0,0,0x1E,0x33,0x3f,0x03,0x1E,0},{0x1C,0x36,0x06,0x0f,0x06,0x06,0x0F,0},{0,0,0x6E,0x33,0x33,0x3E,0x30,0x1F},{0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0},{0x0C,0,0x0E,0x0C,0x0C,0x0C,0x1E,0},{0x30,0,0x30,0x30,0x30,0x33,0x33,0x1E},{0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0},{0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0,0,0x33,0x7F,0x7F,0x6B,0x63,0},{0,0,0x1F,0x33,0x33,0x33,0x33,0},{0,0,0x1E,0x33,0x33,0x33,0x1E,0},{0,0,0x3B,0x66,0x66,0x3E,0x06,0x0F},
{0,0,0x6E,0x33,0x33,0x3E,0x30,0x78},{0,0,0x3B,0x6E,0x66,0x06,0x0F,0},{0,0,0x3E,0x03,0x1E,0x30,0x1F,0},{0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0},{0,0,0x33,0x33,0x33,0x33,0x6E,0},{0,0,0x33,0x33,0x33,0x1E,0x0C,0},{0,0,0x63,0x6B,0x7F,0x7F,0x36,0},{0,0,0x63,0x36,0x1C,0x36,0x63,0},{0,0,0x33,0x33,0x33,0x3E,0x30,0x1F},{0,0,0x3F,0x19,0x0C,0x26,0x3F,0},{0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0},{0x18,0x18,0x18,0,0x18,0x18,0x18},{0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0},{0x6E,0x3B,0,0,0,0,0,0},{0,0,0,0,0,0,0,0}};
static void draw_char(int x,int y,char c,uint32_t fg,int scale){
    if(c<32||c>127) c='?';
    const uint8_t* g=font8[c-32];
    for(int r=0;r<8;r++) for(int col=0;col<8;col++) if(g[r]&(1<<col))
        for(int sy=0;sy<scale;sy++) for(int sx=0;sx<scale;sx++) px(x+col*scale+sx, y+r*scale+sy, fg);
}
static void draw_text(int x,int y,const char* s,uint32_t fg,int scale){ while(*s){ draw_char(x,y,*s,fg,scale); x+=8*scale; s++; } }

/* UI state */
static int cursor_x=400, cursor_y=240;
static int cur_app=0; /* 0 desktop */
static uint32_t ticks=0;
static int setup_stage=0; /* 0 welcome,1 user,2 installing,3 done */
static char setup_user[24]="user";
static int setup_len=4;
static int setup_progress=0;

static void draw_window(int x,int y,int w,int h,const char* title){
    fillrect(x+6,y+6,w,h,0x1a1a1a);
    fillrect(x,y,w,h,0xf2f2f2);
    rect(x,y,w,h,0x202020);
    fillrect(x+1,y+1,w-2,36,0x2f6f55);
    draw_text(x+12,y+10,title,0xffffff,2);
    /* close button */
    fillrect(x+w-44,y+6,32,24,0xcc4444);
    rect(x+w-44,y+6,32,24,0x202020);
    draw_text(x+w-34,y+10,"X",0xffffff,2);
}
static int in_close(int mx,int my,int x,int y,int w,int h){ (void)h; return mx>=x+w-44 && mx<x+w-12 && my>=y+6 && my<y+30; }

static void draw_icon(int x,int y,uint32_t col,const char* label){
    fillrect(x,y,64,48,col);
    rect(x,y,64,48,0x202020);
    fillrect(x+20,y+12,24,20,0xffffff);
    draw_text(x-4,y+56,label,0xffffff,2);
}

static void draw_setup(void){
    if(!fb_ready) return;
    draw_wallpaper();
    /* center card */
    int cw=520, ch=300, cx=(int)fb_w/2-cw/2, cy=(int)fb_h/2-ch/2;
    fillrect(cx+6,cy+6,cw,ch,0x202020);
    fillrect(cx,cy,cw,ch,0xF5F1FA);
    rect(cx,cy,cw,ch,0x404040);
    fillrect(cx,cy,cw,54,0x6750A4);
    draw_text(cx+20,cy+18,"RanD OS Setup",0xFFFFFF,2);
    draw_text(cx+20,cy+74,"Установка RanD OS (Raspberry Pi)",0x1D1B20,2);
    if(setup_stage==0){
        draw_text(cx+20,cy+120,"Добро пожаловать!",0x1D1B20,2);
        draw_text(cx+20,cy+160,"Это наша from-scratch система для Raspberry Pi.",0x49454F,1);
        draw_text(cx+20,cy+180,"Нажмите Enter, чтобы начать установку.",0x49454F,1);
        fillrect(cx+cw-180,cy+ch-50,150,34,0x6750A4);
        draw_text(cx+cw-150,cy+ch-40,"Enter: далее",0xFFFFFF,2);
    } else if(setup_stage==1){
        draw_text(cx+20,cy+120,"Создание пользователя",0x1D1B20,2);
        draw_text(cx+20,cy+155,"Имя (ввод с UART клавиатуры):",0x49454F,1);
        fillrect(cx+20,cy+185,300,34,0xFFFFFF);
        rect(cx+20,cy+185,300,34,0x79747E);
        draw_text(cx+28,cy+194,setup_user,0x1D1B20,2);
        draw_text(cx+20,cy+235,"Enter - продолжить, Backspace - стереть",0x49454F,1);
    } else if(setup_stage==2){
        draw_text(cx+20,cy+130,"Установка системы...",0x1D1B20,2);
        fillrect(cx+20,cy+170,cw-40,24,0xE7E0EC);
        rect(cx+20,cy+170,cw-40,24,0x79747E);
        int pw=(cw-44)*setup_progress/100;
        if(pw<0) pw=0; if(pw>cw-44) pw=cw-44;
        fillrect(cx+22,cy+172,pw,20,0x6750A4);
        char buf[16]; int i=0; int v=setup_progress; if(v==0){buf[i++]='0';} else {char t[8];int j=0; while(v){t[j++]='0'+(v%10); v/=10;} while(j--) buf[i++]=t[j];} buf[i++]='%'; buf[i]=0;
        draw_text(cx+20,cy+210,buf,0x49454F,2);
        draw_text(cx+80,cy+210,"Копирование файлов и настройка...",0x49454F,1);
    } else {
        draw_text(cx+20,cy+130,"Готово!",0x1D1B20,2);
        draw_text(cx+20,cy+170,"Система установлена. Нажмите Enter.",0x49454F,1);
    }
}

static void draw_ui(void){
    if(!fb_ready) return;
    /* background wallpaper */
    draw_wallpaper();
    /* subtle top overlay for readability */
    fillrect(0,0,fb_w,70,0x203040);
    /* desktop title */
    draw_text(24,18,"RanD OS - Raspberry Pi",0xffffff,2);
    draw_text(24,44,"С нуля (AArch64)  |  GUI + приложения",0xe8f0ff,1);

    /* icons */
    draw_icon(40,90,0x4a90e2,"About");
    draw_icon(160,90,0x50a060,"Apps");
    draw_icon(280,90,0xe0a040,"Notes");
    draw_icon(400,90,0x8a6ad8,"Sys");
    draw_icon(520,90,0xd06060,"Clock");

    /* windows */
    if(cur_app==1){
        draw_window(120,100,560,280,"About RanD OS");
        draw_text(150,160,"RanD OS Raspberry Pi Edition",0x202020,2);
        draw_text(150,200,"From scratch, no Linux.",0x202020,2);
        draw_text(150,240,"AArch64 bare-metal kernel.",0x202020,2);
        draw_text(150,280,"Made for our RanD OS project.",0x202020,2);
    } else if(cur_app==2){
        draw_window(100,90,600,320,"Apps (.rapp catalog)");
        draw_text(130,150,"Available packages:",0x202020,2);
        draw_text(130,190,"hello   notes   calc   weather",0x1f5f3a,2);
        draw_text(130,220,"music   clock   sysinfo",0x1f5f3a,2);
        draw_text(130,250,"firefox chromium git python",0x1f5f3a,2);
        draw_text(130,290,"Install via shell: install <name>",0x555555,2);
        draw_text(130,330,"(ports are placeholders for now)",0x555555,1);
    } else if(cur_app==3){
        draw_window(140,110,520,260,"Notes");
        draw_text(170,170,"- RanD OS now has RPi GUI",0x202020,2);
        draw_text(170,210,"- Control by UART keys",0x202020,2);
        draw_text(170,250,"- WASD/arrows move cursor",0x202020,2);
        draw_text(170,290,"- Enter = click, Q = close",0x202020,2);
    } else if(cur_app==4){
        draw_window(160,120,480,240,"System");
        draw_text(190,180,"CPU: AArch64 (Raspberry Pi 3)",0x202020,2);
        draw_text(190,220,"Display:",0x202020,2);
        char b[32]; /* width */
        int i=0; uint32_t v=fb_w; if(v==0){b[i++]='0';} else { char t[16]; int j=0; while(v){t[j++]='0'+(v%10); v/=10;} while(j--) b[i++]=t[j]; } b[i++]='x';
        v=fb_h; if(v==0){b[i++]='0';} else { char t[16]; int j=0; while(v){t[j++]='0'+(v%10); v/=10;} while(j--) b[i++]=t[j]; } b[i]=0;
        draw_text(330,220,b,0x1f5f3a,2);
        draw_text(190,260,"Kernel: RanD OS RPi 0.2",0x202020,2);
    } else if(cur_app==5){
        draw_window(220,140,360,200,"Clock");
        draw_text(250,200,"Ticks:",0x202020,2);
        char b[16]; int i=0; uint32_t v=ticks; if(v==0)b[i++]='0'; else { char t[16]; int j=0; while(v){t[j++]='0'+(v%10); v/=10;} while(j--) b[i++]=t[j]; } b[i]=0;
        draw_text(360,200,b,0x1f5f3a,2);
        draw_text(250,250,"UART-controlled clock",0x555555,2);
    }

    /* taskbar */
    fillrect(0,fb_h-48,fb_w,48,0x1f1f1f);
    fillrect(8,fb_h-40,90,32,0x3a8a5a);
    rect(8,fb_h-40,90,32,0x000000);
    draw_text(20,fb_h-32,"RanD",0xffffff,2);
    draw_text(120,fb_h-30,"[1]About [2]Apps [3]Notes [4]Sys [5]Clock  Q close",0xe0e0e0,1);

    /* cursor */
    for(int i=0;i<14;i++){ px(cursor_x+i,cursor_y+i,0xffffff); px(cursor_x+1+i,cursor_y+i,0x000000); }
    for(int i=0;i<14;i++){ px(cursor_x,cursor_y+i,0xffffff); px(cursor_x+1,cursor_y+i,0x000000); }
    for(int i=0;i<8;i++){ px(cursor_x+i,cursor_y+10,0xffffff); }
}

static void open_app(int a){ cur_app=a; }

static void do_click(void){
    int x=cursor_x, y=cursor_y;
    /* close button of active window */
    if(cur_app==1 && in_close(x,y,120,100,560,280)){ cur_app=0; return; }
    if(cur_app==2 && in_close(x,y,100,90,600,320)){ cur_app=0; return; }
    if(cur_app==3 && in_close(x,y,140,110,520,260)){ cur_app=0; return; }
    if(cur_app==4 && in_close(x,y,160,120,480,240)){ cur_app=0; return; }
    if(cur_app==5 && in_close(x,y,220,140,360,200)){ cur_app=0; return; }
    /* icons */
    if(y>=90 && y<=140){
        if(x>=40 && x<104) { open_app(1); return; }
        if(x>=160 && x<224){ open_app(2); return; }
        if(x>=280 && x<344){ open_app(3); return; }
        if(x>=400 && x<464){ open_app(4); return; }
        if(x>=520 && x<584){ open_app(5); return; }
    }
}

static void shell_mode(void){
    char line[128]; int n=0;
    uart_puts("\nRanD OS RPi shell. type 'gui' to return.\n");
    for(;;){
        uart_puts("rand@rpi$ ");
        n=0; line[0]=0;
        for(;;){
            char c=uart_getc();
            if(c=='\r'||c=='\n'){ uart_puts("\n"); line[n]=0; break; }
            if((c==127||c==8) && n>0){ n--; line[n]=0; uart_puts("\b \b"); continue; }
            if((unsigned char)c>=32 && n<127){ line[n++]=c; line[n]=0; uart_putc(c); }
        }
        if(n==0) continue;
        if(streq(line,"gui")) return;
        else if(streq(line,"help")) uart_puts("help about uname whoami echo ls clear neofetch gui install run apps store reboot\n");
        else if(streq(line,"about")) uart_puts("RanD OS Raspberry Pi edition (from scratch, AArch64).\n");
        else if(streq(line,"uname")) uart_puts("RanD-OS rpi 0.2 aarch64 RaspberryPi3\n");
        else if(streq(line,"whoami")) uart_puts("rand\n");
        else if(streq(line,"ls")) uart_puts("readme.txt  hello.rapp  notes.rapp\n");
        else if(sstarts(line,"echo ")) { uart_puts(line+5); uart_puts("\n"); }
        else if(streq(line,"apps")||streq(line,"store")) uart_puts("Apps: hello notes calc weather music clock sysinfo firefox chromium git python badapple\nInstall: install <name>\n");
        else if(sstarts(line,"install ")) { uart_puts("Installed "); uart_puts(line+8); uart_puts(".rapp\n"); }
        else if(sstarts(line,"run ")) { uart_puts("Running "); uart_puts(line+4); uart_puts(" (package stub)\n"); }
        else if(streq(line,"neofetch")){
            uart_puts("RanD OS RPi 0.2\nOS: from scratch\nCPU: AArch64\nShell: randsh\nGUI: framebuffer\n");
        }
        else if(streq(line,"clear")) uart_puts("\x1b[2J\x1b[H");
        else if(streq(line,"reboot")) uart_puts("Reboot: power cycle / restart QEMU.\n");
        else { uart_puts("Unknown: "); uart_puts(line); uart_puts("\n"); }
    }
}

void kernel_main(void){
    uart_init();
    uart_puts("\nRanD OS RPi booting...\n");
    if(fb_init()) { uart_puts("Framebuffer OK\n"); }
    else { uart_puts("Framebuffer not available (UART only).\n"); }
    uart_puts("Controls: WASD move, Enter click, Q close, 1-5 open app, T shell\n");

    if(fb_ready) draw_setup();

    for(;;){
        ticks++;
        if(setup_stage==2){
            setup_progress += 2;
            if(setup_progress >= 100){ setup_progress=100; setup_stage=3; }
            if(fb_ready) draw_setup();
            delay(80000);
            continue;
        }
        if(uart_can_get()){
            char c = uart_getc();
            if(setup_stage < 4){
                if(setup_stage==0){
                    if(c=='\n' || c=='\r' || c==' ') { setup_stage=1; }
                } else if(setup_stage==1){
                    if(c=='\n' || c=='\r'){ setup_stage=2; setup_progress=0; }
                    else if((c==127||c==8) && setup_len>0){ setup_len--; setup_user[setup_len]=0; }
                    else if((unsigned char)c>=32 && c!=' ' && setup_len < 20){ setup_user[setup_len++]=c; setup_user[setup_len]=0; }
                } else if(setup_stage==3){
                    if(c=='\n' || c=='\r' || c==' '){ setup_stage=4; if(fb_ready) draw_ui(); continue; }
                }
                if(fb_ready) { if(setup_stage<4) draw_setup(); else draw_ui(); }
                continue;
            }
            if(c=='w' || c=='W' || c=='i' || c=='I') { cursor_y -= 12; if(cursor_y<0) cursor_y=0; }
            else if(c=='s' || c=='S' || c=='k' || c=='K') { cursor_y += 12; if((uint32_t)cursor_y>=fb_h) cursor_y=fb_h-1; }
            else if(c=='a' || c=='A' || c=='j' || c=='J') { cursor_x -= 12; if(cursor_x<0) cursor_x=0; }
            else if(c=='d' || c=='D' || c=='l' || c=='L') { cursor_x += 12; if((uint32_t)cursor_x>=fb_w) cursor_x=fb_w-1; }
            else if(c=='\n' || c=='\r' || c==' ') { do_click(); }
            else if(c=='q' || c=='Q' || c==27) { cur_app=0; }
            else if(c=='1') cur_app=1;
            else if(c=='2') cur_app=2;
            else if(c=='3') cur_app=3;
            else if(c=='4') cur_app=4;
            else if(c=='5') cur_app=5;
            else if(c=='t' || c=='T') { shell_mode(); }
            else if(c=='h' || c=='H') { uart_puts("WASD/move Enter/click Q close 1-5 apps T shell\n"); }
            if(fb_ready) draw_ui();
        }
        /* small delay to avoid burning CPU */
        delay(20000);
        /* periodic redraw for clock */
        if(fb_ready && (ticks % 2000 == 0)) { if(setup_stage>=4) draw_ui(); else draw_setup(); }
    }
}
