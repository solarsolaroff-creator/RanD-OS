#include <stdint.h>
#include <stddef.h>

/*
 * RanD OS - Raspberry Pi (AArch64) from-scratch base
 * Target: Raspberry Pi 3 (BCM2837, peripheral base 0x3F000000)
 * Output: UART0 (PL011) + simple shell
 *
 * Build: see Makefile
 * Run (QEMU): qemu-system-aarch64 -M raspi3b -kernel kernel8.img -serial stdio -nographic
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

/* GPIO for UART0 */
#define GPFSEL1 ((volatile uint32_t*)(MMIO_BASE + 0x200004))
#define GPPUD   ((volatile uint32_t*)(MMIO_BASE + 0x200094))
#define GPPUDCLK0 ((volatile uint32_t*)(MMIO_BASE + 0x200098))

/* Mailbox (property channel) for framebuffer info */
#define MBOX_BASE   (MMIO_BASE + 0xB880)
#define MBOX_READ   ((volatile uint32_t*)(MBOX_BASE + 0x00))
#define MBOX_STATUS ((volatile uint32_t*)(MBOX_BASE + 0x18))
#define MBOX_WRITE  ((volatile uint32_t*)(MBOX_BASE + 0x20))
#define MBOX_FULL   0x80000000
#define MBOX_EMPTY  0x40000000

static void delay(int32_t count) { while(count-- > 0) __asm__ volatile("nop"); }

static void uart_init(void){
    *UART0_CR = 0; /* disable */
    /* GPIO 14/15 -> ALT0 (UART0) */
    uint32_t ra = *GPFSEL1;
    ra &= ~((7<<12)|(7<<15));
    ra |=  (4<<12)|(4<<15);
    *GPFSEL1 = ra;
    *GPPUD = 0; delay(150);
    *GPPUDCLK0 = (1<<14)|(1<<15); delay(150);
    *GPPUDCLK0 = 0;

    *UART0_ICR = 0x7FF;
    *UART0_IBRD = 1;      /* 115200 baud for 48MHz uart clock (QEMU) */
    *UART0_FBRD = 40;
    *UART0_LCRH = (3<<5); /* 8n1, no FIFO */
    *UART0_IMSC = 0;
    *UART0_CR = (1<<0)|(1<<8)|(1<<9); /* UARTEN, TXE, RXE */
}

static void uart_putc(char c){ while(*UART0_FR & (1<<5)){} *UART0_DR = (uint32_t)c; }
static char uart_getc(void){ while(*UART0_FR & (1<<4)){} return (char)(*UART0_DR & 0xFF); }
static void uart_puts(const char* s){ while(*s){ if(*s=='\n') uart_putc('\r'); uart_putc(*s++); } }

static size_t slen(const char* s){ size_t n=0; while(s[n]) n++; return n; }
static int streq(const char* a,const char* b){ while(*a && *b){ if(*a!=*b) return 0; a++; b++; } return *a==*b; }
static int sstarts(const char* s,const char* p){ while(*p){ if(*s++!=*p++) return 0; } return 1; }

static void print_dec(uint32_t v){ char b[16]; int i=0; if(v==0){ uart_putc('0'); return; } while(v>0&&i<15){ b[i++]='0'+(v%10); v/=10; } while(i--) uart_putc(b[i]); }
static void print_hex(uint32_t v){ const char* h="0123456789ABCDEF"; uart_puts("0x"); for(int i=7;i>=0;i--) uart_putc(h[(v>>(i*4))&0xF]); }

/* ---------------- framebuffer (mailbox property) ---------------- */
static volatile uint32_t __attribute__((aligned(16))) mbox[36];
static uint32_t fb_width=0, fb_height=0, fb_pitch=0;
static uint8_t* fb_ptr=0;
static int fb_ready=0;

static int mbox_call(uint8_t ch){
    uint32_t r = ((uint32_t)(uintptr_t)&mbox) | (ch & 0xF);
    while(*MBOX_STATUS & MBOX_FULL) {}
    *MBOX_WRITE = r;
    for(;;){
        while(*MBOX_STATUS & MBOX_EMPTY) {}
        if(*MBOX_READ == r) return mbox[1] == 0x80000000;
    }
}

static int fb_init(void){
    mbox[0] = 35*4;
    mbox[1] = 0;
    mbox[2] = 0x48003; mbox[3] = 8; mbox[4] = 8; mbox[5] = 640; mbox[6] = 480; /* phys */
    mbox[7] = 0x48004; mbox[8] = 8; mbox[9] = 8; mbox[10] = 640; mbox[11] = 480; /* virt */
    mbox[12]= 0x48009; mbox[13]= 8; mbox[14]= 8; mbox[15]= 0; mbox[16]= 0; /* virt offset */
    mbox[17]= 0x48005; mbox[18]= 4; mbox[19]= 4; mbox[20]= 32; /* depth */
    mbox[21]= 0x48006; mbox[22]= 4; mbox[23]= 4; mbox[24]= 1; /* RGB */
    mbox[25]= 0x40001; mbox[26]= 8; mbox[27]= 8; mbox[28]= 4096; mbox[29]= 0; /* allocate */
    mbox[30]= 0x40008; mbox[31]= 4; mbox[32]= 4; mbox[33]= 0; /* pitch */
    mbox[34]= 0;
    if(!mbox_call(8)) return 0;
    if(mbox[20]!=32 || mbox[28]==0) return 0;
    fb_width = mbox[5]; fb_height = mbox[6];
    fb_pitch = mbox[33];
    fb_ptr = (uint8_t*)(uintptr_t)(mbox[28] & 0x3FFFFFFF);
    fb_ready = 1;
    return 1;
}

static void fb_putpixel(int x,int y,uint32_t c){
    if(!fb_ready || x<0||y<0||(uint32_t)x>=fb_width||(uint32_t)y>=fb_height) return;
    ((volatile uint32_t*)(fb_ptr + y*fb_pitch))[x]=c;
}
static void fb_fill(uint32_t c){
    if(!fb_ready) return;
    for(uint32_t y=0;y<fb_height;y++){
        volatile uint32_t* row=(volatile uint32_t*)(fb_ptr + y*fb_pitch);
        for(uint32_t x=0;x<fb_width;x++) row[x]=c;
    }
}
static void fb_rect(int x,int y,int w,int h,uint32_t c){
    for(int yy=y; yy<y+h; yy++) for(int xx=x; xx<x+w; xx++) fb_putpixel(xx,yy,c);
}

/* tiny 8x8 font for a few chars */
static const uint8_t font8[96][8] = {{0,0,0,0,0,0,0,0},{0x18,0x3C,0x3C,0x18,0x18,0,0x18,0},{0x36,0x36,0,0,0,0,0,0},{0x36,0x7F,0x36,0x36,0x7F,0x36,0,0},{0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0},{0,0x63,0x33,0x18,0x0C,0x66,0x63,0},{0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0},{0x06,0x06,0x03,0,0,0,0,0},{0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0},{0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0},{0,0x66,0x3C,0xFF,0x3C,0x66,0,0},{0,0x0C,0x0C,0x3F,0x0C,0x0C,0,0},{0,0,0,0,0,0x0C,0x0C,0x06},{0,0,0,0x3F,0,0,0,0},{0,0,0,0,0,0x0C,0x0C,0},{0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0},
{0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0},{0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0},{0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0},{0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0},{0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0},{0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0},{0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0},{0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0},{0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0},{0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0},{0,0x0C,0x0C,0,0,0x0C,0x0C,0},{0,0x0C,0x0C,0,0,0x0C,0x0C,0x06},{0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0},{0,0,0x3F,0,0,0x3F,0,0},{0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0},{0x1E,0x33,0x30,0x18,0x0C,0,0x0C,0},{0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0},
{0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0},{0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0},{0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0},{0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0},{0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0},{0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0},{0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0},{0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0},{0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0},{0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0},{0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0},{0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0},{0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0},{0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0},{0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0},
{0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0},{0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0},{0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0},{0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0},{0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0},{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0},{0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0},{0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0},{0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0},{0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0},{0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0},{0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0},{0x08,0x1C,0x36,0x63,0,0,0,0},{0,0,0,0,0,0,0,0xFF},{0x0C,0x0C,0x18,0,0,0,0,0},
{0,0,0x1E,0x30,0x3E,0x33,0x6E,0},{0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0},{0,0,0x1E,0x33,0x03,0x33,0x1E,0},{0x38,0x30,0x30,0x3e,0x33,0x33,0x6E,0},{0,0,0x1E,0x33,0x3f,0x03,0x1E,0},{0x1C,0x36,0x06,0x0f,0x06,0x06,0x0F,0},{0,0,0x6E,0x33,0x33,0x3E,0x30,0x1F},{0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0},{0x0C,0,0x0E,0x0C,0x0C,0x0C,0x1E,0},{0x30,0,0x30,0x30,0x30,0x33,0x33,0x1E},{0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0},{0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0},{0,0,0x33,0x7F,0x7F,0x6B,0x63,0},{0,0,0x1F,0x33,0x33,0x33,0x33,0},{0,0,0x1E,0x33,0x33,0x33,0x1E,0},{0,0,0x3B,0x66,0x66,0x3E,0x06,0x0F},
{0,0,0x6E,0x33,0x33,0x3E,0x30,0x78},{0,0,0x3B,0x6E,0x66,0x06,0x0F,0},{0,0,0x3E,0x03,0x1E,0x30,0x1F,0},{0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0},{0,0,0x33,0x33,0x33,0x33,0x6E,0},{0,0,0x33,0x33,0x33,0x1E,0x0C,0},{0,0,0x63,0x6B,0x7F,0x7F,0x36,0},{0,0,0x63,0x36,0x1C,0x36,0x63,0},{0,0,0x33,0x33,0x33,0x3E,0x30,0x1F},{0,0,0x3F,0x19,0x0C,0x26,0x3F,0},{0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0},{0x18,0x18,0x18,0,0x18,0x18,0x18},{0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0},{0x6E,0x3B,0,0,0,0,0,0},{0,0,0,0,0,0,0,0}};
static void fb_char(int x,int y,char c,uint32_t fg){
    if(c<32||c>127) c='?';
    const uint8_t* g=font8[c-32];
    for(int r=0;r<8;r++) for(int col=0;col<8;col++) if(g[r]&(1<<col)) fb_putpixel(x+col,y+r,fg);
}
static void fb_text(int x,int y,const char* s,uint32_t fg){ while(*s){ fb_char(x,y,*s,fg); x+=8; s++; } }

static void fb_banner(void){
    if(!fb_ready) return;
    fb_fill(0x0f1a2a);
    fb_rect(0,0,640,48,0x1f4d3a);
    fb_text(20,18,"RanD OS - Raspberry Pi (from scratch)", 0xf5f5f5);
    fb_rect(20,70,600,360,0x162230);
    fb_text(40,90,"Welcome to RanD OS RPi edition.", 0xa8ffb0);
    fb_text(40,110,"ARM64 bare-metal kernel + UART shell.", 0xd0d8e0);
    fb_text(40,140,"Type 'help' in serial console (UART).", 0xd0d8e0);
    fb_text(40,170,"Target: Raspberry Pi 3 (QEMU raspi3b / real Pi3)", 0xd0d8e0);
    fb_text(40,200,"This is a real from-scratch OS base for us.", 0xd0d8e0);
}

/* ---------------- shell ---------------- */
static char line[128];
static int llen=0;

static void prompt(void){ uart_puts("rand@rpi$ "); }

static void cmd_help(void){
    uart_puts("RanD OS RPi shell commands:\n");
    uart_puts("  help        - this help\n");
    uart_puts("  about       - about this OS\n");
    uart_puts("  uname       - system info\n");
    uart_puts("  whoami      - current user\n");
    uart_puts("  echo <t>    - print text\n");
    uart_puts("  clear       - clear screen\n");
    uart_puts("  ticks       - simple counter\n");
    uart_puts("  fb          - framebuffer info\n");
    uart_puts("  reboot      - reboot (watchdog)\n");
}

static void cmd_about(void){
    uart_puts("RanD OS - Raspberry Pi edition\n");
    uart_puts("From scratch, bare-metal AArch64 kernel.\n");
    uart_puts("No Linux. Made for our RanD OS project.\n");
}

static void cmd_uname(void){
    uart_puts("RanD-OS rpi 0.1 aarch64 RaspberryPi3 bare-metal\n");
}

static void cmd_fb(void){
    if(!fb_ready){ uart_puts("Framebuffer: not available\n"); return; }
    uart_puts("Framebuffer: "); print_dec(fb_width); uart_puts("x"); print_dec(fb_height);
    uart_puts(" pitch="); print_dec(fb_pitch); uart_puts(" ptr="); print_hex((uint32_t)(uintptr_t)fb_ptr); uart_puts("\n");
}

static void exec(void){
    if(llen==0) return;
    line[llen]=0;
    char* c=line; while(*c==' ') c++;
    if(*c==0) return;
    if(streq(c,"help")) cmd_help();
    else if(streq(c,"about")) cmd_about();
    else if(streq(c,"uname")) cmd_uname();
    else if(streq(c,"whoami")) uart_puts("rand\n");
    else if(streq(c,"clear")){ uart_puts("\x1b[2J\x1b[H"); if(fb_ready) fb_banner(); }
    else if(streq(c,"fb")) cmd_fb();
    else if(sstarts(c,"echo ")) uart_puts(c+5), uart_puts("\n");
    else if(streq(c,"ticks")){ static uint32_t t=0; t++; uart_puts("ticks="); print_dec(t); uart_puts("\n"); }
    else if(streq(c,"reboot")){
        uart_puts("Reboot: use power cycle / QEMU restart (watchdog not wired yet).\n");
    }
    else { uart_puts("Unknown command: "); uart_puts(c); uart_puts("\n"); }
}

void kernel_main(void){
    uart_init();
    uart_puts("\nRanD OS RPi booting...\n");
    if(fb_init()){
        fb_banner();
        uart_puts("Framebuffer ready.\n");
    } else {
        uart_puts("Framebuffer not available (UART only).\n");
    }
    cmd_about();
    uart_puts("\nType 'help'.\n\n");
    prompt();
    for(;;){
        char ch = uart_getc();
        if(ch=='\r' || ch=='\n'){
            uart_puts("\n");
            exec();
            llen=0; line[0]=0;
            prompt();
        } else if(ch==127 || ch==8){
            if(llen>0){ llen--; line[llen]=0; uart_puts("\b \b"); }
        } else if((unsigned char)ch>=32 && llen < (int)sizeof(line)-1){
            line[llen++]=ch; line[llen]=0; uart_putc(ch);
        }
    }
}
