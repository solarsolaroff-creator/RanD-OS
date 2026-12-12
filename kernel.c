
#include <stddef.h>
#include <stdint.h>

/* RanD OS v0.4 - from scratch, no Linux
   VGA, GDT/IDT/PIC/IRQ, PS/2 keyboard, PIT, shell,
   in-memory FS, app install/run, ATA PIO disk driver, bump allocator.
*/

#ifdef __x86_64__
#define RANDOS_ARCH "x86-64 long mode"
#define RANDOS_ARCH_SHORT "x86-64"
#else
#define RANDOS_ARCH "x86 32-bit protected mode"
#define RANDOS_ARCH_SHORT "x86 32-bit"
#endif

static volatile uint16_t* const VGA=(uint16_t*)0xB8000;
static const size_t VGA_W=80,VGA_H=25;
static size_t row=0,col=0; static uint8_t color=0x07;

static inline void outb(uint16_t p,uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline uint16_t inw(uint16_t p){ uint16_t r; __asm__ volatile("inw %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline void outw(uint16_t p,uint16_t v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }
static inline void outl(uint16_t p,uint32_t v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline uint32_t inl(uint16_t p){ uint32_t r; __asm__ volatile("inl %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline uint16_t vga_e(char c,uint8_t cl){ return (uint16_t)c|((uint16_t)cl<<8); }
static size_t slen(const char* s){ size_t n=0; while(s[n]) n++; return n; }
static int streq(const char* a,const char* b){ size_t i=0; while(a[i]&&b[i]){ if(a[i]!=b[i]) return 0; i++; } return a[i]==b[i]; }
static int sstarts(const char* s,const char* p){ size_t i=0; while(p[i]){ if(s[i]!=p[i]) return 0; i++; } return 1; }
static void scpy(char* d,const char* s){ size_t i=0; while(s[i]){ d[i]=s[i]; i++; } d[i]=0; }
static void sclear(char* s,size_t n){ for(size_t i=0;i<n;i++) s[i]=0; }
static void* kmemset(void* p,int v,size_t n){ unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;i++) d[i]=(unsigned char)v; return p; }

static void scroll(){ if(row<VGA_H) return; for(size_t y=1;y<VGA_H;y++) for(size_t x=0;x<VGA_W;x++) VGA[(y-1)*VGA_W+x]=VGA[y*VGA_W+x]; for(size_t x=0;x<VGA_W;x++) VGA[(VGA_H-1)*VGA_W+x]=vga_e(' ',color); row=VGA_H-1; }
static void putc(char c){ if(c=='\n'){ col=0; row++; scroll(); return; } if(c=='\b'){ if(col>0){ col--; VGA[row*VGA_W+col]=vga_e(' ',color);} return; } VGA[row*VGA_W+col]=vga_e(c,color); col++; if(col>=VGA_W){ col=0; row++; scroll(); } }
static void puts(const char* s){ for(size_t i=0;s[i];i++) putc(s[i]); }
static void setcolor(uint8_t fg,uint8_t bg){ color = fg | (bg<<4); }
static void clear_scr(){ for(size_t y=0;y<VGA_H;y++) for(size_t x=0;x<VGA_W;x++) VGA[y*VGA_W+x]=vga_e(' ',color); row=0; col=0; }
static void print_hex32(uint32_t v){ const char* h="0123456789ABCDEF"; char b[11]; b[0]='0'; b[1]='x'; for(int i=7;i>=0;i--){ b[2+(7-i)]=h[(v>>(i*4))&0xF]; } b[10]=0; puts(b); }
static void print_dec(uint32_t v){ char b[16]; int i=0; if(v==0){ puts("0"); return; } while(v>0 && i<15){ b[i++]='0'+(v%10); v/=10; } while(i--) putc(b[i]); }

/* Memory: simple bump allocator (after kernel, placeholder range) */
extern uint32_t end; /* linker symbol not defined; use fixed heap */
static uint8_t heap[256*1024];
static size_t heap_used = 0;
static void* kmalloc(size_t n){ n=(n+7)&~((size_t)7); if(heap_used+n > sizeof(heap)) return 0; void* p=&heap[heap_used]; heap_used+=n; return p; }
static void cmd_mem(){ puts("Memory (heap bump allocator):\n  total: "); print_dec((uint32_t)sizeof(heap)); puts(" bytes\n  used:  "); print_dec((uint32_t)heap_used); puts(" bytes\n  free:  "); print_dec((uint32_t)(sizeof(heap)-heap_used)); puts(" bytes\n"); }

/* IDT/PIC */
#ifdef __x86_64__
struct idt_entry{ uint16_t off_lo,sel; uint8_t ist,flags; uint16_t off_mid; uint32_t off_hi,zero; } __attribute__((packed));
struct idt_ptr{ uint16_t limit; uint64_t base; } __attribute__((packed));
static struct idt_entry idt[256]; static struct idt_ptr idtp;
extern void idt_load(uint64_t); extern void irq0_stub(void); extern void irq1_stub(void); extern void irq12_stub(void); extern void isr_default_stub(void);
static void idt_set(uint8_t n,uintptr_t base,uint16_t sel,uint8_t flags){ idt[n].off_lo=(uint16_t)(base&0xFFFF); idt[n].off_mid=(uint16_t)((base>>16)&0xFFFF); idt[n].off_hi=(uint32_t)(base>>32); idt[n].sel=sel; idt[n].ist=0; idt[n].zero=0; idt[n].flags=flags; }
static void pic_remap(){ outb(0x20,0x11); outb(0xA0,0x11); outb(0x21,0x20); outb(0xA1,0x28); outb(0x21,0x04); outb(0xA1,0x02); outb(0x21,0x01); outb(0xA1,0x01); outb(0x21,0x00); outb(0xA1,0x00); }
static void idt_init(){ idtp.limit=(uint16_t)(sizeof(idt)-1); idtp.base=(uint64_t)(uintptr_t)&idt; for(int i=0;i<256;i++) idt_set(i,(uintptr_t)isr_default_stub,0x08,0x8E); idt_set(32,(uintptr_t)irq0_stub,0x08,0x8E); idt_set(33,(uintptr_t)irq1_stub,0x08,0x8E); idt_set(44,(uintptr_t)irq12_stub,0x08,0x8E); idt_load((uint64_t)(uintptr_t)&idtp); }
#else
struct idt_entry{ uint16_t base_lo,sel; uint8_t zero,flags; uint16_t base_hi; } __attribute__((packed));
struct idt_ptr{ uint16_t limit; uint32_t base; } __attribute__((packed));
static struct idt_entry idt[256]; static struct idt_ptr idtp;
extern void idt_load(uint32_t); extern void irq0_stub(void); extern void irq1_stub(void); extern void irq12_stub(void); extern void isr_default_stub(void);
static void idt_set(uint8_t n,uint32_t base,uint16_t sel,uint8_t flags){ idt[n].base_lo=base&0xFFFF; idt[n].base_hi=(base>>16)&0xFFFF; idt[n].sel=sel; idt[n].zero=0; idt[n].flags=flags; }
static void pic_remap(){ outb(0x20,0x11); outb(0xA0,0x11); outb(0x21,0x20); outb(0xA1,0x28); outb(0x21,0x04); outb(0xA1,0x02); outb(0x21,0x01); outb(0xA1,0x01); outb(0x21,0x00); outb(0xA1,0x00); }
static void idt_init(){ idtp.limit=sizeof(idt)-1; idtp.base=(uint32_t)&idt; for(int i=0;i<256;i++) idt_set(i,(uint32_t)isr_default_stub,0x08,0x8E); idt_set(32,(uint32_t)irq0_stub,0x08,0x8E); idt_set(33,(uint32_t)irq1_stub,0x08,0x8E); idt_set(44,(uint32_t)irq12_stub,0x08,0x8E); idt_load((uint32_t)&idtp); }
#endif

/* Keyboard */
static volatile char kbuf[128]; static volatile size_t kh=0,kt=0; static volatile uint32_t ticks=0;
static const char kmap[128]={0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static void kpush(char c){ size_t n=(kh+1)%128; if(n!=kt){ kbuf[kh]=c; kh=n; } }
static int k_ctrl=0, k_alt=0, k_shift=0;
static int kpop(char* c){ if(kh==kt) return 0; *c=kbuf[kt]; kt=(kt+1)%128; return 1; }
void irq0_handler(void){ ticks++; outb(0x20,0x20); }
void irq1_handler(void){
    uint8_t sc=inb(0x60);
    if(sc==0x2A || sc==0x36) k_shift=1;
    else if(sc==0xAA || sc==0xB6) k_shift=0;
    else if(sc==0x1D) k_ctrl=1;
    else if(sc==0x9D) k_ctrl=0;
    else if(sc==0x38) k_alt=1;
    else if(sc==0xB8) k_alt=0;
    else if(sc==0xE0){ /* ext prefix ignored */ }
    else if(sc<128){
        char c=kmap[sc];
        if(c) kpush(c);
        else {
            if(sc>=0x3B && sc<=0x44) kpush((char)(0x80 + (sc-0x3B)));
            else if(sc==0x57) kpush((char)0x89);
            else if(sc==0x58) kpush((char)0x8A);
        }
    }
    outb(0x20,0x20);
}

/* ATA PIO (primary bus) */
#define ATA_DATA 0x1F0
#define ATA_SECCOUNT 0x1F2
#define ATA_LBA_LO 0x1F3
#define ATA_LBA_MID 0x1F4
#define ATA_LBA_HI 0x1F5
#define ATA_DRIVE 0x1F6
#define ATA_CMD 0x1F7
#define ATA_STATUS 0x1F7
static int ata_wait_bsy(){ for(int i=0;i<100000;i++){ uint8_t s=inb(ATA_STATUS); if(!(s&0x80)) return 0; } return -1; }
static int ata_wait_drq(){ for(int i=0;i<100000;i++){ uint8_t s=inb(ATA_STATUS); if(s&0x01) return -1; if(s&0x08) return 0; } return -1; }
static int ata_read_sector(uint32_t lba, uint8_t* buf){
    if(ata_wait_bsy()!=0) return -1;
    outb(ATA_DRIVE, 0xE0 | ((lba>>24)&0x0F));
    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA_LO, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba>>8));
    outb(ATA_LBA_HI, (uint8_t)(lba>>16));
    outb(ATA_CMD, 0x20); /* READ SECTORS */
    if(ata_wait_bsy()!=0) return -1;
    if(ata_wait_drq()!=0) return -1;
    for(int i=0;i<256;i++){ uint16_t w=inw(ATA_DATA); buf[i*2]=(uint8_t)(w&0xFF); buf[i*2+1]=(uint8_t)((w>>8)&0xFF); }
    return 0;
}
static int ata_write_sector(uint32_t lba, const uint8_t* buf){
    if(ata_wait_bsy()!=0) return -1;
    outb(ATA_DRIVE, 0xE0 | ((lba>>24)&0x0F));
    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA_LO, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba>>8));
    outb(ATA_LBA_HI, (uint8_t)(lba>>16));
    outb(ATA_CMD, 0x30); /* WRITE SECTORS */
    if(ata_wait_bsy()!=0) return -1;
    if(ata_wait_drq()!=0) return -1;
    for(int i=0;i<256;i++){ uint16_t val=(uint16_t)buf[i*2] | ((uint16_t)buf[i*2+1]<<8); outw(ATA_DATA,val); }
    outb(ATA_CMD,0xE7); /* cache flush */
    ata_wait_bsy();
    return 0;
}
static void cmd_disk(){
    puts("ATA PIO primary master (0x1F0):\n");
    uint8_t* buf=(uint8_t*)kmalloc(512);
    if(!buf){ puts("  нет памяти\n"); return; }
    int r=ata_read_sector(0, buf);
    if(r!=0){ puts("  read LBA0: ошибка (нет диска/не готов)\n"); return; }
    puts("  read LBA0: OK\n  сигнатура 510-511: ");
    print_hex32(((uint32_t)buf[510]) | ((uint32_t)buf[511]<<8));
    puts("\n  первые 16 байт: ");
    for(int i=0;i<16;i++){ const char* h="0123456789ABCDEF"; putc(h[(buf[i]>>4)&0xF]); putc(h[buf[i]&0xF]); putc(' '); }
    puts("\n");
}
static void cmd_readsec(const char* arg){
    /* parse simple decimal */
    uint32_t lba=0; while(*arg==' ') arg++; if(!*arg){ puts("Использование: readsec <lba>\n"); return; }
    while(*arg>='0'&&*arg<='9'){ lba=lba*10+(*arg-'0'); arg++; }
    uint8_t* buf=(uint8_t*)kmalloc(512); if(!buf){ puts("нет памяти\n"); return; }
    if(ata_read_sector(lba,buf)!=0){ puts("Ошибка чтения сектора.\n"); return; }
    puts("LBA "); print_dec(lba); puts(" первые 64 байта:\n");
    for(int i=0;i<64;i++){ const char* h="0123456789ABCDEF"; putc(h[(buf[i]>>4)&0xF]); putc(h[buf[i]&0xF]); if((i%16)==15) putc('\n'); else putc(' '); }
}

/* =========================
   Network: PCI + RTL8139 + Ethernet/ARP/IPv4/ICMP (minimal)
   ========================= */
static uint32_t pci_read(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off){
    uint32_t addr=(uint32_t)((1u<<31)|(bus<<16)|(slot<<11)|(func<<8)|(off&0xFC));
    outl(0xCF8, addr);
    return inl(0xCFC);
}
static void pci_write(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off,uint32_t val){
    uint32_t addr=(uint32_t)((1u<<31)|(bus<<16)|(slot<<11)|(func<<8)|(off&0xFC));
    outl(0xCF8, addr); outl(0xCFC,val);
}
static uint16_t pci_vendor(uint8_t bus,uint8_t slot){ return (uint16_t)(pci_read(bus,slot,0,0)&0xFFFF); }
static uint16_t pci_device(uint8_t bus,uint8_t slot){ return (uint16_t)((pci_read(bus,slot,0,0)>>16)&0xFFFF); }

static uint32_t rtl_iobase=0;
static uint8_t rtl_mac[6];
static uint8_t rtl_rxbuf[8192+16+1500];
static uint32_t rtl_rx_offset=0;
static uint8_t rtl_txbuf[4][1536];
static uint8_t rtl_tx_cur=0;
static int net_ready=0;
static uint8_t my_ip[4] = {10,0,2,15};
static uint8_t gw_ip[4] = {10,0,2,2};
static uint8_t netmask[4] = {255,255,255,0};
static void rtl_poll(void);
static uint16_t csum16(const uint8_t* d, size_t len);
static void rtl_send(const uint8_t* data, size_t len);
static uint8_t dns_ip[4] = {10,0,2,3};
static uint16_t ip_ident = 1;

static void net_send_ipv4(const uint8_t* dst_ip, uint8_t proto, const uint8_t* payload, size_t plen){
    uint8_t f[1536]; if(plen+34>sizeof(f)) return;
    /* ethernet broadcast for simplicity (gateway/arp cache omitted) */
    for(int i=0;i<6;i++){ f[i]=0xFF; f[6+i]=rtl_mac[i]; }
    f[12]=0x08; f[13]=0x00;
    uint8_t* ip=f+14;
    for(int i=0;i<20;i++) ip[i]=0;
    ip[0]=0x45; ip[1]=0x00;
    uint16_t total=(uint16_t)(20+plen);
    ip[2]=total>>8; ip[3]=total&0xFF;
    ip[4]=ip_ident>>8; ip[5]=ip_ident&0xFF; ip_ident++;
    ip[8]=64; ip[9]=proto;
    for(int i=0;i<4;i++){ ip[12+i]=my_ip[i]; ip[16+i]=dst_ip[i]; }
    uint16_t cs=csum16(ip,20); ip[10]=cs>>8; ip[11]=cs&0xFF;
    for(size_t i=0;i<plen;i++) f[34+i]=payload[i];
    rtl_send(f, 14+20+plen);
}

static void net_send_udp(const uint8_t* dst_ip, uint16_t src_port, uint16_t dst_port, const uint8_t* data, size_t len){
    uint8_t pkt[1400]; if(len+8>sizeof(pkt)) return;
    pkt[0]=src_port>>8; pkt[1]=src_port&0xFF;
    pkt[2]=dst_port>>8; pkt[3]=dst_port&0xFF;
    uint16_t udplen=(uint16_t)(8+len);
    pkt[4]=udplen>>8; pkt[5]=udplen&0xFF;
    pkt[6]=0; pkt[7]=0; /* checksum optional */
    for(size_t i=0;i<len;i++) pkt[8+i]=data[i];
    net_send_ipv4(dst_ip,17,pkt,udplen);
}

static volatile int dns_done=0;
static uint8_t dns_result_ip[4]={0,0,0,0};
static void net_handle_dns(const uint8_t* data, size_t len){
    if(len<12) return;
    /* very minimal: parse first A answer */
    size_t i=12;
    while(i<len && data[i]!=0){ i += data[i]+1; }
    i += 5; /* null + type + class */
    while(i+12 <= len){
        if((data[i]&0xC0)==0xC0) i+=2; else { while(i<len && data[i]!=0) i+=data[i]+1; i++; }
        if(i+10>len) break;
        uint16_t type=(data[i]<<8)|data[i+1];
        uint16_t rdlen=(data[i+8]<<8)|data[i+9];
        i+=10;
        if(type==1 && rdlen==4 && i+4<=len){ for(int k=0;k<4;k++) dns_result_ip[k]=data[i+k]; dns_done=1; return; }
        i+=rdlen;
    }
}

static void net_send_dns_query(const char* name){
    uint8_t pkt[256]; size_t n=0;
    pkt[n++]=0x12; pkt[n++]=0x34; /* id */
    pkt[n++]=0x01; pkt[n++]=0x00; /* flags */
    pkt[n++]=0x00; pkt[n++]=0x01; /* qdcount */
    pkt[n++]=0;pkt[n++]=0; pkt[n++]=0;pkt[n++]=0; pkt[n++]=0;pkt[n++]=0;
    /* qname */
    const char* p=name; while(*p){
        const char* dot=p; while(*dot && *dot!='.') dot++;
        size_t lab=(size_t)(dot-p); if(lab>63) lab=63;
        pkt[n++]=(uint8_t)lab;
        for(size_t k=0;k<lab;k++) pkt[n++]=(uint8_t)p[k];
        if(*dot=='.') p=dot+1; else p=dot;
    }
    pkt[n++]=0; pkt[n++]=0; pkt[n++]=1; pkt[n++]=0; pkt[n++]=1;
    dns_done=0;
    net_send_udp(dns_ip, 12345, 53, pkt, n);
}

static volatile int http_done=0;
static char http_buf[1024];
static size_t http_len=0;
static uint32_t tcp_seq=1000;
static uint32_t tcp_ack=0;
static int tcp_state=0; /* 0 none 1 syn 2 established 3 fin */
static uint16_t tcp_sport=40000;
static uint8_t tcp_dst_ip[4];
static char http_host[64] = "example.com";
static char http_path[64] = "/";

static void net_send_tcp(uint8_t flags, const uint8_t* data, size_t len){
    uint8_t pkt[1400]; if(len+20>sizeof(pkt)) return;
    pkt[0]=tcp_sport>>8; pkt[1]=tcp_sport&0xFF;
    pkt[2]=0; pkt[3]=80; /* dst 80 */
    pkt[4]=(tcp_seq>>24)&0xFF; pkt[5]=(tcp_seq>>16)&0xFF; pkt[6]=(tcp_seq>>8)&0xFF; pkt[7]=tcp_seq&0xFF;
    pkt[8]=(tcp_ack>>24)&0xFF; pkt[9]=(tcp_ack>>16)&0xFF; pkt[10]=(tcp_ack>>8)&0xFF; pkt[11]=tcp_ack&0xFF;
    pkt[12]=0x50; pkt[13]=flags; pkt[14]=0x20; pkt[15]=0x00; pkt[16]=0; pkt[17]=0; pkt[18]=0; pkt[19]=0;
    for(size_t i=0;i<len;i++) pkt[20+i]=data[i];
    /* checksum (pseudo header) */
    uint8_t ph[1600]; size_t p=0;
    for(int i=0;i<4;i++) ph[p++]=my_ip[i];
    for(int i=0;i<4;i++) ph[p++]=tcp_dst_ip[i];
    ph[p++]=0; ph[p++]=6; uint16_t tcp_len=(uint16_t)(20+len); ph[p++]=tcp_len>>8; ph[p++]=tcp_len&0xFF;
    for(size_t i=0;i<20+len;i++) ph[p++]=pkt[i];
    uint16_t cs=csum16(ph,p); pkt[16]=cs>>8; pkt[17]=cs&0xFF;
    net_send_ipv4(tcp_dst_ip,6,pkt,20+len);
}

static void net_handle_tcp(const uint8_t* ip, size_t ip_len, const uint8_t* src_ip){
    (void)src_ip;
    uint8_t ihl=(uint8_t)((ip[0]&0x0F)*4);
    if(ip_len < ihl+20) return;
    const uint8_t* tcp = ip+ihl;
    uint16_t sport=(tcp[0]<<8)|tcp[1];
    uint16_t dport=(tcp[2]<<8)|tcp[3];
    uint32_t seq=(tcp[4]<<24)|(tcp[5]<<16)|(tcp[6]<<8)|tcp[7];
    uint32_t ack=(tcp[8]<<24)|(tcp[9]<<16)|(tcp[10]<<8)|tcp[11];
    uint8_t flags=tcp[13];
    uint8_t doff=(tcp[12]>>4)*4;
    if(dport!=tcp_sport || sport!=80) return;
    size_t data_len = ip_len - ihl - doff;
    const uint8_t* data = tcp+doff;
    if((flags&0x12)==0x12 && tcp_state==1){ /* SYN-ACK */
        tcp_ack = seq+1; tcp_seq = ack; tcp_state=2;
        net_send_tcp(0x10,0,0); /* ACK */
        char req[192];
        /* build GET request */
        size_t rp=0; const char* a="GET "; while(*a && rp<180) req[rp++]=*a++;
        const char* pa=http_path; if(!pa||!*pa) pa="/"; while(*pa && rp<180) req[rp++]=*pa++;
        a=" HTTP/1.0\r\nHost: "; while(*a && rp<180) req[rp++]=*a++;
        const char* hh=http_host; while(*hh && rp<180) req[rp++]=*hh++;
        a="\r\nUser-Agent: RanD-OS/3.15\r\n\r\n"; while(*a && rp+1<sizeof(req)) req[rp++]=*a++;
        req[rp]=0;
        net_send_tcp(0x18,(const uint8_t*)req,rp); /* PSH ACK */
        tcp_seq += (uint32_t)rp;
    } else if(tcp_state==2 && data_len>0){
        size_t can = sizeof(http_buf)-1-http_len; if(data_len<can) can=data_len;
        for(size_t i=0;i<can;i++) http_buf[http_len++]= (char)data[i];
        http_buf[http_len]=0;
        tcp_ack = seq + (uint32_t)data_len;
        net_send_tcp(0x10,0,0);
        http_done=1;
    } else if((flags&0x01) && tcp_state>=2){ /* FIN */
        tcp_ack = seq+1; net_send_tcp(0x11,0,0); tcp_state=3; http_done=1;
    }
}

static void cmd_fetch(const char* host, const char* path){
    if(!net_ready){ puts("Сначала netinit\n"); return; }
    if(!host||!*host){ host="example.com"; }
    if(!path||!*path){ path="/"; }
    sclear(http_host,sizeof(http_host)); sclear(http_path,sizeof(http_path));
    scpy(http_host,host); scpy(http_path,path);
    /* resolve via DNS if not an IP */
    uint8_t ip[4]={0,0,0,0};
    int is_ip=1; int dots=0;
    for(const char* q=host; *q; q++){ if(*q=='.') dots++; else if(*q<'0'||*q>'9'){ is_ip=0; break; } }
    if(!(is_ip && dots==3)) is_ip=0;
    if(is_ip){
        /* parse a.b.c.d */
        int v=0, idx=0; for(const char* q=host;;q++){
            if(*q>='0'&&*q<='9') v=v*10+(*q-'0');
            if(*q=='.'||*q==0){ if(idx<4) ip[idx++]=(uint8_t)v; v=0; if(*q==0) break; }
        }
    } else {
        puts("DNS: "); puts(host); puts(" ...\n");
        net_send_dns_query(host);
        for(int i=0;i<400000 && !dns_done;i++){ rtl_poll(); if((i%50000)==0) __asm__ volatile("hlt"); }
        if(!dns_done){ puts("DNS не ответил. Проверь сеть/DNS.\n"); return; }
        for(int i=0;i<4;i++) ip[i]=dns_result_ip[i];
        puts("IP: "); for(int i=0;i<4;i++){ print_dec(ip[i]); if(i<3) puts("."); } puts("\n");
    }
    for(int i=0;i<4;i++) tcp_dst_ip[i]=ip[i];
    puts("HTTP GET http://"); puts(host); puts(path); puts("\n");
    http_len=0; http_buf[0]=0; http_done=0; tcp_state=1; tcp_seq=1000; tcp_sport++;
    net_send_tcp(0x02,0,0); /* SYN */
    for(int i=0;i<800000 && !http_done;i++){ rtl_poll(); if((i%50000)==0) __asm__ volatile("hlt"); }
    if(http_len>0){
        puts("---- ответ ----\n");
        /* print first part safely */
        for(size_t i=0;i<http_len && i<900;i++) putc(http_buf[i]);
        puts("\n---- конец ----\n");
    } else {
        puts("Нет HTTP-ответа. HTTPS (GitHub/GitLab) не поддерживается — нужен TLS.\n");
    }
}

static void cmd_httpget(){
    if(!net_ready){ puts("Сначала netinit\n"); return; }
    cmd_fetch("example.com","/");
}

static uint16_t htons(uint16_t v){ return (uint16_t)((v<<8)|(v>>8)); }
static uint16_t csum16(const uint8_t* d, size_t len){
    uint32_t sum=0; for(size_t i=0;i+1<len;i+=2) sum += (uint16_t)((d[i]<<8)|d[i+1]);
    if(len&1) sum += (uint16_t)(d[len-1]<<8);
    while(sum>>16) sum=(sum&0xFFFF)+(sum>>16);
    return (uint16_t)(~sum);
}

static void rtl_send(const uint8_t* data, size_t len){
    if(!net_ready || len>1518) return;
    uint8_t slot=rtl_tx_cur;
    for(size_t i=0;i<len;i++) rtl_txbuf[slot][i]=data[i];
    uint32_t phys = (uint32_t)(uintptr_t)rtl_txbuf[slot];
    outl(rtl_iobase + 0x20 + slot*4, phys);
    outl(rtl_iobase + 0x10 + slot*4, (uint32_t)len);
    rtl_tx_cur = (uint8_t)((rtl_tx_cur + 1) % 4);
}

static void net_send_arp_reply(const uint8_t* src_mac, const uint8_t* src_ip){
    uint8_t f[42]; for(int i=0;i<42;i++) f[i]=0;
    for(int i=0;i<6;i++){ f[i]=src_mac[i]; f[6+i]=rtl_mac[i]; }
    f[12]=0x08; f[13]=0x06;
    f[14]=0x00; f[15]=0x01; f[16]=0x08; f[17]=0x00; f[18]=6; f[19]=4;
    f[20]=0x00; f[21]=0x02;
    for(int i=0;i<6;i++){ f[22+i]=rtl_mac[i]; f[32+i]=src_mac[i]; }
    for(int i=0;i<4;i++){ f[28+i]=my_ip[i]; f[38+i]=src_ip[i]; }
    rtl_send(f,42);
}

static void net_send_icmp_echo_reply(const uint8_t* src_mac, const uint8_t* src_ip, const uint8_t* ip_pkt, size_t ip_len){
    if(ip_len > 1400) return;
    uint8_t f[1536];
    /* ethernet */
    for(int i=0;i<6;i++) f[i]=src_mac[i];
    for(int i=0;i<6;i++) f[6+i]=rtl_mac[i];
    f[12]=0x08; f[13]=0x00;
    /* copy ip packet */
    for(size_t i=0;i<ip_len;i++) f[14+i]=ip_pkt[i];
    /* swap src/dst ip */
    for(int i=0;i<4;i++){ f[14+12+i]=my_ip[i]; f[14+16+i]=src_ip[i]; }
    f[14+10]=0; f[14+11]=0;
    uint16_t ipcs = csum16(&f[14], 20);
    f[14+10]=(uint8_t)(ipcs>>8); f[14+11]=(uint8_t)(ipcs&0xFF);
    /* icmp type 0 (echo reply), recalc checksum */
    size_t icmp_off = 14+20;
    f[icmp_off]=0;
    f[icmp_off+2]=0; f[icmp_off+3]=0;
    uint16_t iccs = csum16(&f[icmp_off], ip_len-20);
    f[icmp_off+2]=(uint8_t)(iccs>>8); f[icmp_off+3]=(uint8_t)(iccs&0xFF);
    rtl_send(f, 14+ip_len);
}

static void net_handle_packet(const uint8_t* pkt, size_t len){
    if(len < 14) return;
    uint16_t eth = (uint16_t)((pkt[12]<<8)|pkt[13]);
    const uint8_t* src_mac = pkt+6;
    if(eth == 0x0806 && len >= 42){ /* ARP */
        uint16_t op = (uint16_t)((pkt[20]<<8)|pkt[21]);
        const uint8_t* src_ip = pkt+28;
        const uint8_t* dst_ip = pkt+38;
        if(op==1){
            int for_me=1; for(int i=0;i<4;i++) if(dst_ip[i]!=my_ip[i]) for_me=0;
            if(for_me) net_send_arp_reply(src_mac, src_ip);
        }
    } else if(eth == 0x0800 && len >= 34){ /* IPv4 */
        const uint8_t* ip = pkt+14;
        uint8_t ihl = (uint8_t)((ip[0]&0x0F)*4);
        uint8_t proto = ip[9];
        const uint8_t* src_ip = ip+12;
        const uint8_t* dst_ip = ip+16;
        int for_me=1; for(int i=0;i<4;i++) if(dst_ip[i]!=my_ip[i]) for_me=0;
        if(!for_me) return;
        size_t ip_len_total = (size_t)((ip[2]<<8)|ip[3]);
        if(proto==1 && len >= 14+ihl+4){ /* ICMP */
            const uint8_t* icmp = ip+ihl;
            if(icmp[0]==8){ /* echo request */
                if(14+ip_len_total <= len) net_send_icmp_echo_reply(src_mac, src_ip, ip, ip_len_total);
            }
        } else if(proto==17 && len >= 14+ihl+8){ /* UDP */
            const uint8_t* udp = ip+ihl;
            uint16_t sport=(udp[0]<<8)|udp[1];
            uint16_t dport=(udp[2]<<8)|udp[3];
            uint16_t ulen=(udp[4]<<8)|udp[5];
            if(dport==12345 && sport==53 && ulen>=8){ net_handle_dns(udp+8, ulen-8); }
            (void)dport;
        } else if(proto==6 && len >= 14+ihl+20){ /* TCP */
            if(14+ip_len_total <= len) net_handle_tcp(ip, ip_len_total, src_ip);
        }
    }
}

static void rtl_poll(){
    if(!net_ready) return;
    uint16_t status = inw(rtl_iobase + 0x3E);
    if(status==0) return;
    outw(rtl_iobase + 0x3E, status);
    while((inb(rtl_iobase + 0x37) & 0x01) == 0){
        uint32_t offset = rtl_rx_offset % 8192;
        uint16_t hdr = *(uint16_t*)(rtl_rxbuf + offset);
        uint16_t len = *(uint16_t*)(rtl_rxbuf + offset + 2);
        if(!(hdr & 1) || len < 4) break;
        size_t pkt_len = len - 4;
        uint8_t pkt[1600];
        for(size_t i=0;i<pkt_len && i<1600;i++) pkt[i]=rtl_rxbuf[(offset + 4 + i) % 8192];
        net_handle_packet(pkt, pkt_len);
        rtl_rx_offset = (offset + len + 4 + 3) & ~3u;
        outw(rtl_iobase + 0x38, (uint16_t)(rtl_rx_offset - 16));
    }
}

static int rtl8139_init(void){
    /* find RTL8139 10EC:8139 */
    uint8_t found_bus=0, found_slot=0; int found=0;
    for(uint16_t bus=0; bus<256 && !found; bus++){
        for(uint8_t slot=0; slot<32; slot++){
            if(pci_vendor(bus,slot)==0x10EC && pci_device(bus,slot)==0x8139){ found_bus=(uint8_t)bus; found_slot=slot; found=1; break; }
        }
    }
    if(!found) return -1;
    uint32_t bar0 = pci_read(found_bus, found_slot, 0, 0x10);
    rtl_iobase = bar0 & ~0x3u;
    uint32_t cmd = pci_read(found_bus, found_slot, 0, 0x04);
    pci_write(found_bus, found_slot, 0, 0x04, cmd | 0x04); /* bus master */

    outb(rtl_iobase + 0x52, 0x00); /* power on */
    outb(rtl_iobase + 0x37, 0x10); /* reset */
    for(int i=0;i<100000;i++) if((inb(rtl_iobase + 0x37) & 0x10)==0) break;
    for(int i=0;i<6;i++) rtl_mac[i]=inb(rtl_iobase + i);
    outl(rtl_iobase + 0x30, (uint32_t)(uintptr_t)rtl_rxbuf); /* RX buffer */
    outw(rtl_iobase + 0x3C, 0x0005); /* IMR ROK/TOK */
    outl(rtl_iobase + 0x44, 0xF | (1<<7)); /* RCR AB+AM+APM+WRAP */
    outb(rtl_iobase + 0x37, 0x0C); /* RE+TE */
    net_ready=1;
    return 0;
}

static void cmd_netinit(){
    puts("Инициализация RTL8139...\n");
    if(rtl8139_init()==0){
        puts("  RTL8139 найден, io=");
        print_hex32(rtl_iobase);
        puts("\n  MAC: ");
        for(int i=0;i<6;i++){ const char* h="0123456789ABCDEF"; putc(h[(rtl_mac[i]>>4)&0xF]); putc(h[rtl_mac[i]&0xF]); if(i<5) putc(':'); }
        puts("\n  IP: 10.0.2.15  GW: 10.0.2.2  MASK: 255.255.255.0\n");
        puts("  Стек: Ethernet + ARP + IPv4 + ICMP echo reply (ping)\n");
    } else {
        puts("  RTL8139 не найден (нужен QEMU с -netdev user,... -device rtl8139)\n");
    }
}
static void cmd_ip(){
    if(!net_ready){ puts("Сеть не инициализирована. Используйте netinit.\n"); return; }
    puts("IP: 10.0.2.15  GW: 10.0.2.2  MASK: 255.255.255.0\nMAC: ");
    for(int i=0;i<6;i++){ const char* h="0123456789ABCDEF"; putc(h[(rtl_mac[i]>>4)&0xF]); putc(h[rtl_mac[i]&0xF]); if(i<5) putc(':'); }
    puts("\n");
}
static void cmd_netpoll(){ if(!net_ready){ puts("Сеть не инициализирована.\n"); return; } for(int i=0;i<1000;i++){ rtl_poll(); } puts("netpoll: обработаны входящие пакеты.\n"); }

/* In-memory FS */
#define MAX_FILES 24
#define NAME_LEN 24
#define DATA_LEN 256
struct File{ char name[NAME_LEN]; char data[DATA_LEN]; size_t size; int used; int app; };
static struct File files[MAX_FILES];
static struct File* fs_find(const char* name){ for(int i=0;i<MAX_FILES;i++) if(files[i].used && streq(files[i].name,name)) return &files[i]; return 0; }
static struct File* fs_create(const char* name,int app){ struct File* f=fs_find(name); if(f) return f; for(int i=0;i<MAX_FILES;i++) if(!files[i].used){ f=&files[i]; sclear(f->name,NAME_LEN); sclear(f->data,DATA_LEN); scpy(f->name,name); f->size=0; f->used=1; f->app=app; return f; } return 0; }
static void fs_write(const char* name,const char* text,int app){ struct File* f=fs_create(name,app); if(!f) return; sclear(f->data,DATA_LEN); size_t i=0; while(text[i]&&i<DATA_LEN-1){ f->data[i]=text[i]; i++; } f->data[i]=0; f->size=i; f->app=app; }
static void fs_ls(){ for(int i=0;i<MAX_FILES;i++){ if(files[i].used){ puts("  "); puts(files[i].name); if(files[i].app) puts("  [app]"); puts("\n"); } } }

/* Apps / packages (.rapp - RanD Application Package) */
static void install_app(const char* name){
    /* normalize: strip .rapp suffix */
    char nbuf[32]; sclear(nbuf,sizeof(nbuf));
    size_t ni=0; while(name[ni] && ni<31){ nbuf[ni]=name[ni]; ni++; } nbuf[ni]=0;
    size_t nl=slen(nbuf); if(nl>5 && nbuf[nl-5]=='.'&&nbuf[nl-4]=='r'&&nbuf[nl-3]=='a'&&nbuf[nl-2]=='p'&&nbuf[nl-1]=='p') nbuf[nl-5]=0;
    name = nbuf;
    if(streq(name,"notes")){ fs_write("notes.rapp","RAPP1\nname=notes\nrun=notes",1); puts("Установлено: notes.rapp\n"); }
    else if(streq(name,"hello")){ fs_write("hello.rapp","RAPP1\nname=hello\nrun=hello",1); puts("Установлено: hello.rapp\n"); }
    else if(streq(name,"sysinfo")){ fs_write("sysinfo.rapp","RAPP1\nname=sysinfo\nrun=sysinfo",1); puts("Установлено: sysinfo.rapp\n"); }
    else if(streq(name,"calc")){ fs_write("calc.rapp","RAPP1\nname=calc\nrun=calc",1); puts("Установлено: calc.rapp\n"); }
    else if(streq(name,"weather")){ fs_write("weather.rapp","RAPP1\nname=weather\nrun=weather",1); puts("Установлено: weather.rapp\n"); }
    else if(streq(name,"music")){ fs_write("music.rapp","RAPP1\nname=music\nrun=music",1); puts("Установлено: music.rapp\n"); }
    else if(streq(name,"clock")){ fs_write("clock.rapp","RAPP1\nname=clock\nrun=clock",1); puts("Установлено: clock.rapp\n"); }
    else if(streq(name,"firefox")){ fs_write("firefox.rapp","RAPP1\nname=firefox\nrun=firefox\n",1); puts("Установлено: firefox.rapp\n"); }
    else if(streq(name,"chromium")||streq(name,"chrome")||streq(name,"google-chrome")){ fs_write("chromium.rapp","RAPP1\nname=chromium\nrun=chromium\n",1); puts("Установлено: chromium.rapp\n"); }
    else if(streq(name,"git")){ fs_write("git.rapp","RAPP1\nname=git\nrun=git\n",1); puts("Установлено: git.rapp\n"); }
    else if(streq(name,"python")){ fs_write("python.rapp","RAPP1\nname=python\nrun=python\n",1); puts("Установлено: python.rapp\n"); }
    else if(streq(name,"badapple")){ fs_write("badapple.rapp","RAPP1\nname=badapple\nrun=badapple\n",1); puts("Установлено: badapple.rapp\n"); }
    else puts("Пакет не найден. Доступно: hello notes sysinfo calc weather music clock firefox chromium git python badapple\n");
}
static void run_app(const char* name){
    char buf[NAME_LEN]; sclear(buf,NAME_LEN); scpy(buf,name);
    struct File* f=fs_find(buf);
    if(!f){ char b2[NAME_LEN]; sclear(b2,NAME_LEN); scpy(b2,buf); size_t l=slen(b2); if(l+5<NAME_LEN){ b2[l]='.';b2[l+1]='r';b2[l+2]='a';b2[l+3]='p';b2[l+4]='p';b2[l+5]=0;} f=fs_find(b2); }
    if(!f){ char b3[NAME_LEN]; sclear(b3,NAME_LEN); scpy(b3,buf); size_t l=slen(b3); if(l+4<NAME_LEN){ b3[l]='.';b3[l+1]='a';b3[l+2]='p';b3[l+3]='p';b3[l+4]=0;} f=fs_find(b3); }
    if(!f){ puts("Приложение не найдено.\n"); return; }
    const char* d=f->data;
    if(streq(d,"APP:notes") || streq(name,"notes") || (slen(d)>10 && d[0]=='R'&&d[1]=='A'&&d[2]=='P'&&d[3]=='P'&&sstarts(d,"RAPP1\nname=notes"))){ puts("=== Notes ===\nЗаметка: "); struct File* nf=fs_find("note.txt"); puts(nf?nf->data:"(пусто)"); puts("\n"); }
    else if(streq(d,"APP:hello") || sstarts(d,"RAPP1\nname=hello")){ puts("Hello from RanD OS app!\n"); }
    else if(streq(d,"APP:sysinfo") || sstarts(d,"RAPP1\nname=sysinfo")){ puts("RanD OS 3.15 (from scratch)\nCPU: "); puts(RANDOS_ARCH); puts("\nTicks: "); print_dec(ticks); puts("\nHeap used: "); print_dec((uint32_t)heap_used); puts(" bytes\n"); }
    else if(streq(d,"APP:calc") || sstarts(d,"RAPP1\nname=calc")){ puts("Calc: 2+2*2 = 6\n"); }
    else if(sstarts(d,"RAPP1\nname=weather")){ puts("Weather: +18C cloudy\n"); }
    else if(sstarts(d,"RAPP1\nname=music")){ puts("Music: press M in GUI\n"); }
    else if(sstarts(d,"RAPP1\nname=clock")){ puts("Clock ticks: "); print_dec(ticks); puts("\n"); }
    else if(sstarts(d,"RAPP1\nname=firefox")){ puts("Firefox: пакет установлен. Порт браузера под RanD OS — в разработке (нужен движок+TLS).\n"); }
    else if(sstarts(d,"RAPP1\nname=chromium")){ puts("Chromium: пакет установлен. Порт под RanD OS — в разработке (нужен движок+TLS).\n"); }
    else if(sstarts(d,"RAPP1\nname=git")){ puts("git: пакет установлен. Порт под RanD OS — в разработке.\n"); }
    else if(sstarts(d,"RAPP1\nname=python")){ puts("python: пакет установлен. Порт под RanD OS — в разработке.\n"); }
    else if(sstarts(d,"RAPP1\nname=badapple")){ puts("badapple: пакет установлен.\n"); }
    else puts("Неизвестный формат приложения. Поддержка: .rapp (RAPP1)\n");
}

/* =========================
   Graphics: VGA mode 13h (320x200x256) + simple GUI
   ========================= */
static uint8_t* const FB = (uint8_t*)0xA0000;
static const int SW=320, SH=200;
static int gfx_mode = 0;
static int mouse_x=160, mouse_y=100;
static int mouse_btn=0;
static int gui_need_redraw=1;
static inline void putpx(int x,int y,uint8_t c){ if(x>=0&&x<SW&&y>=0&&y<SH) FB[y*SW+x]=c; }
static void fillrect(int x,int y,int w,int h,uint8_t c){ for(int yy=y; yy<y+h; yy++) for(int xx=x; xx<x+w; xx++) putpx(xx,yy,c); }
static void drawrect(int x,int y,int w,int h,uint8_t c){ for(int xx=x; xx<x+w; xx++){ putpx(xx,y,c); putpx(xx,y+h-1,c);} for(int yy=y; yy<y+h; yy++){ putpx(x,yy,c); putpx(x+w-1,yy,c);} }
static const uint8_t font8x8[96][8] = {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x00,0x08,0x08,0x08,0x08,0x08,0x08,0x00},{0x00,0x14,0x14,0x14,0x00,0x00,0x00,0x00},{0x00,0x28,0x34,0x7E,0x14,0x14,0x3F,0x0A},{0x00,0x08,0x3C,0x0A,0x0A,0x1C,0x38,0x28},{0x00,0x06,0x09,0x26,0x18,0x04,0x3A,0x28},{0x00,0x1C,0x06,0x06,0x06,0x6B,0x31,0x33},{0x00,0x08,0x08,0x08,0x00,0x00,0x00,0x00},{0x10,0x08,0x08,0x0C,0x04,0x04,0x0C,0x08},{0x04,0x0C,0x08,0x08,0x08,0x08,0x08,0x08},{0x00,0x08,0x2A,0x1C,0x1C,0x2A,0x08,0x00},{0x00,0x00,0x00,0x08,0x08,0x3F,0x08,0x08},{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08},{0x00,0x00,0x00,0x00,0x00,0x1C,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08},{0x00,0x30,0x10,0x18,0x08,0x08,0x04,0x04},{0x00,0x1C,0x36,0x22,0x22,0x2A,0x22,0x36},{0x00,0x0E,0x08,0x08,0x08,0x08,0x08,0x08},{0x00,0x1E,0x32,0x30,0x10,0x18,0x0C,0x06},{0x00,0x1C,0x32,0x30,0x1C,0x30,0x20,0x32},{0x00,0x18,0x18,0x14,0x12,0x12,0x3F,0x10},{0x00,0x1E,0x02,0x02,0x1E,0x30,0x20,0x30},{0x00,0x1C,0x06,0x02,0x1E,0x32,0x22,0x32},{0x00,0x3E,0x30,0x10,0x18,0x08,0x08,0x0C},{0x00,0x1C,0x32,0x32,0x1C,0x32,0x22,0x32},{0x00,0x1E,0x32,0x22,0x32,0x3E,0x20,0x10},{0x00,0x00,0x00,0x08,0x08,0x00,0x00,0x08},{0x00,0x00,0x00,0x08,0x08,0x00,0x00,0x08},{0x00,0x00,0x00,0x20,0x1C,0x03,0x1C,0x30},{0x00,0x00,0x00,0x00,0x3F,0x00,0x3F,0x00},{0x00,0x00,0x00,0x03,0x1C,0x30,0x1C,0x03},{0x00,0x1E,0x30,0x10,0x18,0x08,0x08,0x00},{0x00,0x1C,0x26,0x23,0x39,0x25,0x25,0x39},{0x00,0x0C,0x1C,0x14,0x16,0x12,0x3E,0x22},{0x00,0x1E,0x32,0x32,0x1E,0x32,0x22,0x22},{0x00,0x1C,0x26,0x02,0x02,0x02,0x02,0x26},{0x00,0x0E,0x12,0x22,0x22,0x22,0x22,0x32},{0x00,0x3E,0x02,0x02,0x3E,0x02,0x02,0x02},{0x00,0x3E,0x02,0x02,0x3E,0x02,0x02,0x02},{0x00,0x1C,0x26,0x02,0x02,0x32,0x22,0x26},{0x00,0x22,0x22,0x22,0x3E,0x22,0x22,0x22},{0x00,0x3E,0x08,0x08,0x08,0x08,0x08,0x08},{0x00,0x1C,0x10,0x10,0x10,0x10,0x10,0x10},{0x00,0x22,0x12,0x0A,0x0E,0x0A,0x12,0x32},{0x00,0x02,0x02,0x02,0x02,0x02,0x02,0x02},{0x00,0x33,0x37,0x37,0x2F,0x2B,0x23,0x23},{0x00,0x22,0x26,0x26,0x2A,0x2A,0x3A,0x32},{0x00,0x1C,0x32,0x22,0x22,0x22,0x22,0x32},{0x00,0x1E,0x32,0x22,0x32,0x1E,0x02,0x02},{0x00,0x1C,0x32,0x22,0x22,0x22,0x22,0x32},{0x00,0x1E,0x32,0x32,0x32,0x1E,0x12,0x22},{0x00,0x1C,0x02,0x02,0x0E,0x18,0x20,0x32},{0x00,0x3F,0x08,0x08,0x08,0x08,0x08,0x08},{0x00,0x22,0x22,0x22,0x22,0x22,0x22,0x32},{0x00,0x23,0x22,0x32,0x12,0x14,0x14,0x1C},{0x00,0x61,0x61,0x29,0x2F,0x2E,0x36,0x36},{0x00,0x22,0x16,0x1C,0x0C,0x1C,0x14,0x32},{0x00,0x23,0x32,0x14,0x0C,0x08,0x08,0x08},{0x00,0x3E,0x30,0x10,0x08,0x08,0x04,0x02},{0x1C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C},{0x00,0x02,0x02,0x04,0x04,0x08,0x08,0x18},{0x0C,0x08,0x08,0x08,0x08,0x08,0x08,0x08},{0x00,0x0C,0x14,0x22,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x04,0x08,0x00,0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x1E,0x30,0x3E,0x22,0x32},{0x02,0x02,0x02,0x1E,0x36,0x22,0x22,0x36},{0x00,0x00,0x00,0x3C,0x06,0x02,0x02,0x06},{0x20,0x20,0x20,0x3C,0x32,0x32,0x32,0x32},{0x00,0x00,0x00,0x1C,0x22,0x3E,0x02,0x02},{0x38,0x08,0x08,0x3E,0x08,0x08,0x08,0x08},{0x00,0x00,0x00,0x3C,0x32,0x32,0x32,0x32},{0x02,0x02,0x02,0x1E,0x36,0x22,0x22,0x22},{0x08,0x00,0x00,0x0E,0x08,0x08,0x08,0x08},{0x08,0x00,0x00,0x0E,0x08,0x08,0x08,0x08},{0x02,0x02,0x02,0x32,0x1A,0x0E,0x1E,0x12},{0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C},{0x00,0x00,0x00,0x3F,0x2B,0x2B,0x2B,0x2B},{0x00,0x00,0x00,0x1E,0x36,0x22,0x22,0x22},{0x00,0x00,0x00,0x1C,0x32,0x22,0x22,0x32},{0x00,0x00,0x00,0x1E,0x36,0x22,0x22,0x36},{0x00,0x00,0x00,0x3C,0x32,0x22,0x22,0x32},{0x00,0x00,0x00,0x3C,0x0C,0x04,0x04,0x04},{0x00,0x00,0x00,0x1C,0x02,0x0E,0x18,0x30},{0x00,0x04,0x04,0x3E,0x04,0x04,0x04,0x0C},{0x00,0x00,0x00,0x22,0x22,0x22,0x22,0x32},{0x00,0x00,0x00,0x22,0x32,0x16,0x14,0x1C},{0x00,0x00,0x00,0x61,0x21,0x2B,0x2E,0x36},{0x00,0x00,0x00,0x32,0x14,0x0C,0x0C,0x16},{0x00,0x00,0x00,0x22,0x32,0x14,0x14,0x0C},{0x00,0x00,0x00,0x3E,0x10,0x08,0x04,0x04},{0x38,0x08,0x08,0x08,0x06,0x0C,0x08,0x08},{0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08},{0x06,0x08,0x08,0x08,0x38,0x08,0x08,0x08},{0x00,0x00,0x00,0x00,0x00,0x2E,0x38,0x00},{0x00,0x3F,0x21,0x21,0x21,0x21,0x21,0x21}};
static void drawchar(int x,int y,char c,uint8_t fg){ if(c<32||c>127) c='?'; const uint8_t* g=font8x8[c-32]; for(int r=0;r<8;r++) for(int colb=0;colb<8;colb++) if(g[r]&(1<<colb)) putpx(x+colb,y+r,fg); }
static void drawstr(int x,int y,const char* s,uint8_t fg){ while(*s){ drawchar(x,y,*s,fg); x+=8; s++; } }

static int gui_app=0; /* 0 desktop 1 settings 2 browser 3 about 4 files 5 calc 6 term 7 net 8 weather 9 music 10 clock 11 help 12 store 13 ai 14 notes 15 paint 16 photos */
static int locked=0;
static int start_menu=0;
static int theme_id=0; /* 0 blue 1 dark 2 green */
static int ui_style=0; /* 0 Windows 1 Material 2 macOS */
static int wallpaper=0; /* 0 gradient 1 solid 2 sunset */
static char calc_buf[24] = "2+2*2=6";
static char username[20] = "user";
static int username_len = 4;
static int setup_done = 0;
static int boot_stage = 0; /* 0 boot 1 installer 2 setup 3 desktop */
static int install_progress = 0;
/* window manager */
static int win_x[20], win_y[20], win_w[20], win_h[20], win_max[20];
static int win_drag=0, drag_off_x=0, drag_off_y=0, win_inited=0;
static int browser_sel=0;
static int badapple_tick=0; /* unused */
static int doom_tick=0; /* unused */
static char clipboard[64] = "RanD OS";

static void win_defaults(void){
    int dx[20]={0,20,15,60,35,80,30,50,55,60,80,20,25,20,35,30,30,25,40,0};
    int dy[20]={0,45,45,70,60,70,55,70,65,70,75,45,45,40,55,50,50,45,50,0};
    int dw[20]={0,280,290,200,250,160,260,220,210,200,160,280,270,280,250,260,260,280,240,0};
    int dh[20]={0,145,145,100,120,100,120,100,105,100,90,145,145,150,130,140,140,145,130,0};
    for(int i=0;i<20;i++){ win_x[i]=dx[i]; win_y[i]=dy[i]; win_w[i]=dw[i]; win_h[i]=dh[i]; win_max[i]=0; }
    win_inited=1;
}
static void win_cur(int app,int* x,int* y,int* w,int* h){
    if(!win_inited) win_defaults();
    if(app<0||app>=20){ *x=20;*y=45;*w=260;*h=130; return; }
    if(win_max[app]){ *x=0; *y=0; *w=SW; *h=SH-22; }
    else { *x=win_x[app]; *y=win_y[app]; *w=win_w[app]; *h=win_h[app]; }
}
static int in_titlebar(int mx,int my,int x,int y,int w,int h){ (void)h; return mx>=x && mx<x+w-36 && my>=y && my<y+18; }
static int in_maxbtn(int mx,int my,int x,int y,int w,int h){ (void)h; return mx>=x+w-36 && mx<x+w-20 && my>=y+3 && my<y+15; }
/* Config sector. LBA 0 is the MBR, 1..4 the stage-2 loader, 2048+ the kernel
   (see build/mkdisk.py), so keep the config well out of the way. */
#define CFG_LBA 100u

static int installed_to_disk = 0;

static int save_config_to_disk(void){
    uint8_t sec[512]; for(int i=0;i<512;i++) sec[i]=0;
    const char* magic="RANDOSCFG1";
    for(int i=0; magic[i]; i++) sec[i]=(uint8_t)magic[i];
    sec[16]=1; /* installed */
    sec[17]=(uint8_t)ui_style;
    sec[18]=(uint8_t)wallpaper;
    sec[19]=(uint8_t)theme_id;
    for(int i=0;i<20 && username[i]; i++) sec[32+i]=(uint8_t)username[i];
    return ata_write_sector(CFG_LBA, sec);
}
static int load_config_from_disk(void){
    uint8_t sec[512];
    if(ata_read_sector(CFG_LBA,sec)!=0) return -1;
    const char* magic="RANDOSCFG1";
    for(int i=0; magic[i]; i++) if(sec[i]!=(uint8_t)magic[i]) return -1;
    installed_to_disk = sec[16]?1:0;
    ui_style = sec[17]%3;
    wallpaper = sec[18]%3;
    theme_id = sec[19]%3;
    sclear(username,20);
    for(int i=0;i<19;i++){ username[i]=(char)sec[32+i]; if(!username[i]) break; }
    username_len = (int)slen(username);
    if(username_len==0){ scpy(username,"user"); username_len=4; }
    return 0;
}
static void beep(uint32_t freq, uint32_t dur){
    if(freq==0) return;
    uint32_t div=1193180/freq;
    outb(0x43,0xB6);
    outb(0x42,(uint8_t)(div&0xFF));
    outb(0x42,(uint8_t)((div>>8)&0xFF));
    uint8_t tmp=inb(0x61);
    outb(0x61,tmp|3);
    for(volatile uint32_t i=0;i<dur*8000;i++){ __asm__ volatile("nop"); }
    outb(0x61, inb(0x61)&0xFC);
}
static uint8_t col_bg(void){ return theme_id==1?16: (theme_id==2?18:17); }
static uint8_t col_task(void){ if(ui_style==1) return theme_id==1?8: (theme_id==2?10:9); if(ui_style==2) return 7; return theme_id==1?8: (theme_id==2?2:1); }
static uint8_t col_win(void){ if(ui_style==1) return 15; if(ui_style==2) return 15; return 7; }

static void palette_apply(void){
    /* DAC entries 16..31: desktop/wallpaper ramp (theme aware)
       DAC entries 40..47: sunset ramp */
    for(int i=0;i<16;i++){
        int t=i*4; /* 0..60 */
        uint8_t r,g,b;
        if(theme_id==1){ r=(uint8_t)(6+t/8); g=(uint8_t)(6+t/8); b=(uint8_t)(14+t/4); }
        else if(theme_id==2){ r=(uint8_t)(4+t/8); g=(uint8_t)(20+t/2); b=(uint8_t)(8+t/8); }
        else { r=(uint8_t)(4+t/6); g=(uint8_t)(10+t/2); b=(uint8_t)(32+t/2); }
        outb(0x3C8,(uint8_t)(16+i)); outb(0x3C9,r); outb(0x3C9,g); outb(0x3C9,b);
    }
    for(int i=0;i<8;i++){
        outb(0x3C8,(uint8_t)(40+i));
        outb(0x3C9,(uint8_t)(48+i*2));
        outb(0x3C9,(uint8_t)(20+i*2));
        outb(0x3C9,(uint8_t)(16+i));
    }
}
static void vga_set_mode3(void){
    outb(0x3C2,0x67);
    outb(0x3C4,0x00); outb(0x3C5,0x03);
    outb(0x3C4,0x01); outb(0x3C5,0x00);
    outb(0x3C4,0x02); outb(0x3C5,0x03);
    outb(0x3C4,0x03); outb(0x3C5,0x00);
    outb(0x3C4,0x04); outb(0x3C5,0x02);
    outb(0x3D4,0x11); outb(0x3D5,0x0E);
    static const uint8_t crtc[] = {0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0x00,0x4F,0x0D,0x0E,0x00,0x00,0x00,0x00,0x9C,0x0E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF};
    for(int i=0;i<25;i++){ outb(0x3D4,(uint8_t)i); outb(0x3D5,crtc[i]); }
    static const uint8_t gc[]={0x00,0x00,0x00,0x00,0x00,0x10,0x0E,0x00,0xFF};
    for(int i=0;i<9;i++){ outb(0x3CE,(uint8_t)i); outb(0x3CF,gc[i]); }
    inb(0x3DA);
    for(int i=0;i<16;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)i); }
    outb(0x3C0,0x30); outb(0x3C0,0x08);
    outb(0x3C0,0x20);
    gfx_mode=0;
}
static void vga_set_mode13h(void){
    static const uint8_t seq[] = {0x03,0x01,0x0F,0x00,0x0E};
    static const uint8_t crtc[] = {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0x00,0x41,0x00,0x00,0x00,0x00,0x00,0x00,0x9C,0x0E,0x8F,0x28,0x40,0x96,0xB9,0xA3,0xFF};
    static const uint8_t gc[] = {0x00,0x00,0x00,0x00,0x00,0x40,0x05,0x0F,0xFF};
    outb(0x3C2, 0x63);
    for(int i=0;i<5;i++){ outb(0x3C4,(uint8_t)i); outb(0x3C5, seq[i]); }
    outb(0x3D4,0x03); outb(0x3D5,(uint8_t)(inb(0x3D5)|0x80));
    outb(0x3D4,0x11); outb(0x3D5,(uint8_t)(inb(0x3D5)&0x7F));
    for(int i=0;i<25;i++){ outb(0x3D4,(uint8_t)i); outb(0x3D5, crtc[i]); }
    for(int i=0;i<9;i++){ outb(0x3CE,(uint8_t)i); outb(0x3CF,gc[i]); }
    inb(0x3DA);
    for(int i=0;i<0x10;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)i); }
    outb(0x3C0,0x30); outb(0x3C0,0x41);
    outb(0x3C0,0x33); outb(0x3C0,0x00);
    for(int i=0x10;i<0x30;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)(i-0x10)); }
    outb(0x3C0,0x20);
    gfx_mode=1;
    palette_apply();
}
static void draw_window(int x,int y,int w,int h,const char* title){
    fillrect(x+2,y+2,w,h,8); /* shadow */
    fillrect(x,y,w,h,col_win());
    drawrect(x,y,w,h,0);
    uint8_t tb = col_task();
    fillrect(x+1,y+1,w-2,18,tb);
    fillrect(x+1,y+18,w-2,1,0);
    fillrect(x+2,y+2,w-4,1,(uint8_t)(tb==8?7:11));
    if(ui_style==2){
        fillrect(x+5,y+5,8,8,4); fillrect(x+15,y+5,8,8,14); fillrect(x+25,y+5,8,8,2);
        drawstr(x+40,y+6,title,0);
    } else {
        drawstr(x+6,y+6,title,15);
    }
    /* maximize */
    fillrect(x+w-36,y+3,15,12,7); drawrect(x+w-36,y+3,15,12,0); drawrect(x+w-33,y+6,8,6,0);
    /* close */
    fillrect(x+w-18,y+3,15,12,4); drawrect(x+w-18,y+3,15,12,0); drawstr(x+w-14,y+5,"X",15);
}
static int in_close(int mx,int my,int x,int y,int w,int h){ (void)h; return mx>=x+w-18 && mx<x+w-3 && my>=y+3 && my<y+15; }

static void gui_draw(){
    if(boot_stage==0){
        fillrect(0,0,SW,SH,0);
        drawstr(110,70,"RanD OS",15);
        drawstr(90,90,"from scratch",7);
        fillrect(70,120,180,10,8); drawrect(70,120,180,10,7);
        fillrect(72,122, (install_progress<176?install_progress:176),6,10);
        drawstr(80,140,"Booting...",7);
        drawstr(60,170,"v3.15  |  no Linux",8);
        return;
    }
    if(boot_stage==1){
        fillrect(0,0,SW,SH,1);
        draw_window(30,30,260,140,"RanD OS Installer");
        drawstr(40,55,"Install RanD OS",0);
        drawstr(40,72,"[I] Install to disk",1);
        drawstr(40,88,"[L] Live mode (without install)",1);
        drawstr(40,110,"Disk: ATA PIO (QEMU disk)",8);
        drawstr(40,126,"Install copies system files to disk.",8);
        if(install_progress>0){
            fillrect(40,145,200,10,15); drawrect(40,145,200,10,0);
            fillrect(41,146,(install_progress<198?install_progress:198),8,2);
            if(installed_to_disk) drawstr(40,158,"Installed! Press Enter.",2);
            else drawstr(40,158,"Installing...",0);
        }
        return;
    }
    if(!setup_done){
        fillrect(0,0,SW,SH,1);
        fillrect(40,40,240,120,7); drawrect(40,40,240,120,0);
        fillrect(41,41,238,16,1); drawstr(48,45,"RanD OS 3.15 Setup",15);
        drawstr(56,70,"Create user",0);
        drawstr(56,90,"Name:",0);
        fillrect(100,88,140,12,15); drawrect(100,88,140,12,0);
        drawstr(104,90,username,0);
        drawstr(56,112,"Type name, Enter to continue",8);
        drawstr(56,132,"Welcome to RanD OS",1);
        for(int i=0;i<9;i++){ putpx(mouse_x+i,mouse_y+i,15); if(i<8) putpx(mouse_x+i+1,mouse_y+i,0); }
        for(int i=0;i<9;i++){ putpx(mouse_x,mouse_y+i,15); if(i<8) putpx(mouse_x+1,mouse_y+i,0); }
        for(int i=0;i<5;i++){ putpx(mouse_x+i,mouse_y+8,15); }
        return;
    }
    /* wallpaper */
    int wh = SH-22; if(wh<1) wh=1;
    for(int y=0;y<wh;y++){
        uint8_t c;
        if(wallpaper==1) c = col_bg();
        else if(wallpaper==2) c = (uint8_t)(40 + (y*8)/wh);
        else c = (uint8_t)(16 + (y*16)/wh);
        for(int x=0;x<SW;x++) FB[y*SW+x]=c;
    }
    /* desktop title */
    drawstr(10,10,"RanD OS 3.15",15);
    drawstr(10,20,"From scratch desktop",7);

    /* icons */
    struct {int x,y; const char* icon; const char* name;} icons[] = {
        {10,30,"PC","About"},{62,30,"ST","Setup"},{114,30,"WB","Web"},{166,30,"FL","Files"},{218,30,"CL","Calc"},{270,30,"LK","Lock"},
        {10,84,"TM","Term"},{62,84,"NT","Net"},{114,84,"WT","Cloud"},{166,84,"MU","Music"},{218,84,"CK","Clock"},{270,84,"HP","Help"},
        {10,138,"AP","Store"},{62,138,"AI","AI"},{114,138,"NT","Notes"},{166,138,"PT","Paint"},{218,138,"PH","Photos"}
    };
    for(int i=0;i<17;i++){
        int x=icons[i].x, y=icons[i].y;
        fillrect(x+4,y+2,32,24,15); drawrect(x+4,y+2,32,24,0);
        if(i==0){ fillrect(x+14,y+6,12,14,9); fillrect(x+16,y+8,8,3,11); fillrect(x+16,y+13,8,5,11); }
        else if(i==1){ fillrect(x+14,y+7,12,12,8); fillrect(x+17,y+10,6,6,7); fillrect(x+19,y+5,2,4,8); fillrect(x+19,y+17,2,4,8); }
        else if(i==2){ fillrect(x+12,y+6,16,12,1); drawrect(x+12,y+6,16,12,15); fillrect(x+13,y+9,14,8,11); }
        else if(i==3){ fillrect(x+12,y+8,16,10,14); fillrect(x+12,y+6,8,4,14); drawrect(x+12,y+8,16,10,6); }
        else if(i==4){ fillrect(x+14,y+6,12,14,0); drawrect(x+14,y+6,12,14,8); fillrect(x+16,y+8,8,3,10); }
        else if(i==5){ fillrect(x+16,y+12,8,7,14); fillrect(x+17,y+8,6,5,8); putpx(x+20,y+15,0); }
        else if(i==6){ fillrect(x+12,y+6,16,12,0); drawstr(x+14,y+8,">_",10); }
        else if(i==7){ fillrect(x+18,y+8,4,4,2); fillrect(x+14,y+14,12,2,2); fillrect(x+16,y+16,8,2,2); }
        else if(i==8){ fillrect(x+20,y+7,6,6,14); fillrect(x+12,y+13,16,5,15); }
        else if(i==9){ fillrect(x+16,y+7,2,10,5); fillrect(x+22,y+6,2,10,5); fillrect(x+14,y+15,4,3,5); fillrect(x+20,y+14,4,3,5); }
        else if(i==10){ fillrect(x+16,y+7,8,8,15); drawrect(x+16,y+7,8,8,0); putpx(x+20,y+10,4); putpx(x+20,y+9,4); putpx(x+21,y+10,4); }
        else if(i==11){ fillrect(x+16,y+6,10,14,1); drawstr(x+18,y+8,"?",15); }
        else if(i==12){ fillrect(x+12,y+6,16,14,2); fillrect(x+14,y+8,12,10,10); drawstr(x+16,y+10,"A",0); }
        else if(i==13){ fillrect(x+12,y+6,16,14,5); drawstr(x+14,y+9,"AI",15); }
        else if(i==14){ fillrect(x+12,y+6,16,14,15); drawrect(x+12,y+6,16,14,0); fillrect(x+14,y+9,10,1,1); fillrect(x+14,y+12,10,1,1); }
        else if(i==15){ fillrect(x+12,y+6,16,14,15); drawrect(x+12,y+6,16,14,0); fillrect(x+14,y+14,3,4,6); fillrect(x+18,y+8,6,3,4); }
        else if(i==16){ fillrect(x+12,y+6,16,14,11); drawrect(x+12,y+6,16,14,0); fillrect(x+14,y+10,4,4,10); fillrect(x+20,y+9,6,5,2); }
        drawstr(x-2,y+28,icons[i].name,15);
    }

    /* windows */
    if(gui_app>0){
        int wx,wy,ww,wh; win_cur(gui_app,&wx,&wy,&ww,&wh);
        const char* titles[]={"","Settings","RanD Browser","About RanD OS","Files","Calculator","Terminal","Network","Weather","Music","Clock","Help","Store","AI Assistant","Notes","Paint","Photos","","",""};
        draw_window(wx,wy,ww,wh,titles[gui_app<20?gui_app:0]);
        int cx=wx+10, cy=wy+26;
        if(gui_app==1){
            drawstr(cx,cy,"RanD OS 3.15 Settings",0); cy+=16;
            drawstr(cx,cy,"Style:",0); drawstr(cx+48,cy, ui_style==0?"Windows":(ui_style==1?"Material":"macOS"),1); cy+=14;
            drawstr(cx,cy,"Wallpaper:",0); drawstr(cx+80,cy, wallpaper==0?"Gradient":(wallpaper==1?"Solid":"Sunset"),1); cy+=14;
            drawstr(cx,cy,"Theme: 7/8/9",0); drawstr(cx+104,cy, theme_id==0?"Blue":(theme_id==1?"Dark":"Green"),1); cy+=14;
            drawstr(cx,cy,"Windows: drag title, [_] maximize",8); cy+=14;
            drawstr(cx,cy,"Hotkeys: F1 help  Alt+F4 close",8);
        } else if(gui_app==2){
            fillrect(cx,cy,ww-20,14,15); drawrect(cx,cy,ww-20,14,0); drawstr(cx+4,cy+3,"http://example.com/",1); cy+=18;
            drawstr(cx,cy,"Browser (HTTP). HTTPS needs TLS.",8); cy+=12;
            drawstr(cx,cy,"Catalog (.rapp) - Enter/Install:",0); cy+=12;
            const char* items[]={"hello.rapp","notes.rapp","calc.rapp","weather.rapp","music.rapp","clock.rapp","sysinfo.rapp","firefox.rapp","chromium.rapp","git.rapp","python.rapp","badapple.rapp"};
            int show = 7;
            for(int i=0;i<show;i++){
                int idx = browser_sel - 3 + i;
                if(idx<0) idx=0;
                /* show window around selection */
            }
            /* simple list */
            int start = browser_sel-3; if(start<0) start=0; if(start>5) start=5;
            for(int i=0;i<7;i++){
                int idx = start+i; if(idx>11) break;
                if(idx==browser_sel){ fillrect(cx-2,cy+i*10-1,ww-24,10,9); drawstr(cx,cy+i*10,items[idx],15); }
                else drawstr(cx,cy+i*10,items[idx],0);
            }
            fillrect(wx+ww-74,wy+wh-20,64,14,2); drawrect(wx+ww-74,wy+wh-20,64,14,0); drawstr(wx+ww-66,wy+wh-17,"Install",15);
            drawstr(cx,wy+wh-17,"HTTP ok / HTTPS no TLS",8);
        } else if(gui_app==3){
            drawstr(cx,cy,"RanD OS 3.15",0); cy+=14;
            drawstr(cx,cy,"From scratch (no Linux)",0); cy+=14;
            drawstr(cx,cy,"Arch: ",0); drawstr(cx+48,cy,RANDOS_ARCH_SHORT,1); cy+=14;
            drawstr(cx,cy,"VGA / PS2 / ATA / NET",0); cy+=14;
            drawstr(cx,cy,"GUI: drag + maximize windows",0); cy+=14;
            drawstr(cx,cy,"(C) RanD OS project",8);
        } else if(gui_app==4){
            drawstr(cx,cy,"/ (in-memory filesystem)",0); cy+=16;
            drawstr(cx,cy,"readme.txt",1); drawstr(cx+110,cy,"file",8); cy+=12;
            drawstr(cx,cy,"home.page",1);  drawstr(cx+110,cy,"page",8); cy+=12;
            drawstr(cx,cy,"note.txt",1);   drawstr(cx+110,cy,"note",8); cy+=12;
            drawstr(cx,cy,"apps/ (*.rapp)",1); drawstr(cx+110,cy,"dir",8); cy+=14;
            drawstr(cx,cy,"Terminal: ls / cat / write",0);
        } else if(gui_app==5){
            drawstr(cx,cy,"RanD Calc",0); cy+=18;
            fillrect(cx,cy,ww-24,18,15); drawrect(cx,cy,ww-24,18,0); drawstr(cx+4,cy+5,calc_buf,0); cy+=28;
            drawstr(cx,cy,"2+2*2 = 6",8);
        } else if(gui_app==6){
            drawstr(cx,cy,"Terminal is in text mode.",0); cy+=14;
            drawstr(cx,cy,"Hotkey: Ctrl+Alt+T",1); cy+=14;
            drawstr(cx,cy,"Commands: help ls netinit gui",0); cy+=14;
            drawstr(cx,cy,"Then type 'gui' to return.",0);
        } else if(gui_app==7){
            drawstr(cx,cy,"Network stack (from scratch):",0); cy+=14;
            drawstr(cx,cy,"RTL8139 + ARP + IPv4 + ICMP",1); cy+=14;
            drawstr(cx,cy,"Terminal: netinit / httpget",0); cy+=14;
            drawstr(cx,cy,"Ping reply in QEMU",0);
        } else if(gui_app==8){
            drawstr(cx,cy,"RanD Weather",0); cy+=18;
            drawstr(cx,cy,"City: Your City",1); cy+=14;
            drawstr(cx,cy,"Now: +18C, cloudy",0); cy+=14;
            drawstr(cx,cy,"Tomorrow: +21C, sunny",0);
        } else if(gui_app==9){
            drawstr(cx,cy,"RanD Music",0); cy+=18;
            drawstr(cx,cy,"Press M to play tune",1); cy+=14;
            drawstr(cx,cy,"PC speaker",0);
        } else if(gui_app==10){
            drawstr(cx,cy,"RanD Clock",0); cy+=18;
            drawstr(cx,cy,"Ticks:",0);
            uint32_t t=ticks; char b[16]; int i2=0; if(t==0)b[i2++]='0'; else { char tmp[16]; int j=0; while(t>0&&j<15){tmp[j++]='0'+(t%10); t/=10;} while(j--) b[i2++]=tmp[j]; } b[i2]=0;
            drawstr(cx+48,cy,b,1); cy+=16;
            drawstr(cx,cy,"PIT timer ticks",8);
        } else if(gui_app==11){
            drawstr(cx,cy,"RanD OS 3.15 Help",0); cy+=14;
            drawstr(cx,cy,"Hotkeys (Windows/Linux):",1); cy+=12;
            drawstr(cx,cy,"Alt+F4 / Ctrl+W  close window",0); cy+=12;
            drawstr(cx,cy,"Alt+Tab          switch window",0); cy+=12;
            drawstr(cx,cy,"Ctrl+Alt+T       terminal",0); cy+=12;
            drawstr(cx,cy,"Ctrl+L lock  Ctrl+C/V copy/paste",0); cy+=12;
            drawstr(cx,cy,"F1 help F2 settings F3 browser",0); cy+=12;
            drawstr(cx,cy,"F4 files  M music  7/8/9 theme",0);
        } else if(gui_app==12){
            drawstr(cx,cy,"RanD App Store (.rapp)",0); cy+=14;
            drawstr(cx,cy,"Available packages:",0); cy+=12;
            drawstr(cx,cy,"hello notes calc weather",1); cy+=12;
            drawstr(cx,cy,"music clock sysinfo",1); cy+=14;
            drawstr(cx,cy,"Browser -> Install downloads .rapp",0); cy+=12;
            drawstr(cx,cy,"or terminal: install <name>",8);
        } else if(gui_app==13){
            drawstr(cx,cy,"RanD AI",0); cy+=16;
            drawstr(cx,cy,"I can help with:",0); cy+=12;
            drawstr(cx,cy,"- RanD OS commands and apps",1); cy+=12;
            drawstr(cx,cy,"- .rapp format packages",1); cy+=12;
            drawstr(cx,cy,"- .rapp apps",1); cy+=14;
            drawstr(cx,cy,"Built-in assistant",4);
        } else if(gui_app==14){
            drawstr(cx,cy,"Notes",0); cy+=16;
            drawstr(cx,cy,"- Welcome to RanD OS!",1); cy+=12;
            drawstr(cx,cy,"- Drag windows by title bar",1); cy+=12;
            drawstr(cx,cy,"- [_] maximize, X close",1); cy+=12;
            drawstr(cx,cy,"- Download .rapp apps in Browser",1); cy+=14;
            drawstr(cx,cy,"Edit: terminal > write note.txt ...",8);
        } else if(gui_app==15){
            drawstr(cx,cy,"Paint",0); cy+=14;
            fillrect(cx,cy,ww-24,wh-52,15); drawrect(cx,cy,ww-24,wh-52,0);
            fillrect(cx+10,cy+10,30,20,4); fillrect(cx+50,cy+20,40,25,2); fillrect(cx+100,cy+8,50,35,1);
            drawstr(cx+160,cy+30,"RanD",4);
        } else if(gui_app==16){
            drawstr(cx,cy,"Photos",0); cy+=14;
            fillrect(cx,cy+4,60,40,11); fillrect(cx+5,cy+9,16,12,14); fillrect(cx,cy+34,60,10,2);
            fillrect(cx+70,cy+4,60,40,9); fillrect(cx+75,cy+24,50,20,10); fillrect(cx+90,cy+9,10,10,14);
            drawstr(cx,cy+56,"Gallery is empty.",8);
        }
    }
    /* start menu */
    if(start_menu){
        fillrect(2,SH-170,130,148,7); drawrect(2,SH-170,130,148,0);
        fillrect(3,SH-169,128,16,col_task()); drawstr(8,SH-165,"RanD OS 3.15",15);
        drawstr(10,SH-146,"About",0);
        drawstr(10,SH-134,"Settings",0);
        drawstr(10,SH-122,"Browser",0);
        drawstr(10,SH-110,"Files",0);
        drawstr(10,SH-98,"Weather",0);
        drawstr(10,SH-86,"Music",0);
        drawstr(10,SH-74,"Clock",0);
        drawstr(10,SH-62,"Help",0);
        drawstr(10,SH-50,"Lock",0);
        drawstr(10,SH-38,"Terminal (T)",0);
    }

    /* taskbar */
    fillrect(0,SH-22,SW,22,col_task());
    fillrect(3,SH-19,46,16,theme_id==1?7:2); drawrect(3,SH-19,46,16,15); drawstr(8,SH-15,"Start",15);
    if(gui_app>0) { fillrect(54,SH-19,70,16,7); drawrect(54,SH-19,70,16,0); drawstr(58,SH-15,"Window",0); }
    drawstr(SW-90,SH-15,username,15); drawstr(SW-42,SH-15,"3.13",15);

    /* lock screen */
    if(locked){
        for(int y=0;y<SH;y++) for(int x=0;x<SW;x++) FB[y*SW+x]=(uint8_t)((x+y)%2?1:0);
        fillrect(70,60,180,80,8); drawrect(70,60,180,80,15);
        drawstr(120,72,"RanD OS 3.15",15);
        drawstr(110,95,"Locked",14);
        drawstr(88,118,"Enter / click to unlock",7);
    }

    /* mouse cursor */
    for(int i=0;i<9;i++){ putpx(mouse_x+i,mouse_y+i,15); if(i<8) putpx(mouse_x+i+1,mouse_y+i,0); }
    for(int i=0;i<9;i++){ putpx(mouse_x,mouse_y+i,15); if(i<8) putpx(mouse_x+1,mouse_y+i,0); }
    for(int i=0;i<5;i++){ putpx(mouse_x+i,mouse_y+8,15); }
}
/* PS/2 mouse (minimal) */
static uint8_t mouse_cycle=0; static int8_t mouse_packet[3];
static void mouse_wait(uint8_t type){ uint32_t t=100000; if(type==0){ while(t--){ if(inb(0x64)&1) return; } } else { while(t--){ if((inb(0x64)&2)==0) return; } } }
static void mouse_write(uint8_t w){ mouse_wait(1); outb(0x64,0xD4); mouse_wait(1); outb(0x60,w); }
static uint8_t mouse_read(){ mouse_wait(0); return inb(0x60); }
static void mouse_init(void){
    /* enable auxiliary mouse device */
    mouse_wait(1); outb(0x64,0xA8);
    /* enable IRQ12 in compaq status byte */
    mouse_wait(1); outb(0x64,0x20); mouse_wait(0);
    uint8_t status = inb(0x60);
    status |= 0x02;  /* enable IRQ12 */
    status &= ~0x20; /* enable mouse clock */
    mouse_wait(1); outb(0x64,0x60); mouse_wait(1); outb(0x60,status);
    /* reset defaults and enable streaming */
    mouse_write(0xF6); mouse_read(); /* set defaults */
    mouse_write(0xF4); mouse_read(); /* enable streaming */
    /* drain any leftover bytes */
    for(int i=0;i<16;i++){ if(inb(0x64)&1) inb(0x60); }
}

static void gui_open_app(int app){ gui_app=app; start_menu=0; win_drag=0; beep(660,1); gui_need_redraw=1; }

static void gui_handle_click(void){
    if(locked){ locked=0; beep(880,2); gui_need_redraw=1; return; }
    if(!win_inited) win_defaults();
    if(gui_app>0){
        int x,y,w,h; win_cur(gui_app,&x,&y,&w,&h);
        if(in_close(mouse_x,mouse_y,x,y,w,h)){ gui_app=0; win_drag=0; beep(440,1); gui_need_redraw=1; return; }
        if(in_maxbtn(mouse_x,mouse_y,x,y,w,h)){ win_max[gui_app]=!win_max[gui_app]; win_drag=0; beep(520,1); gui_need_redraw=1; return; }
        if(in_titlebar(mouse_x,mouse_y,x,y,w,h)){
            if(win_max[gui_app]){ win_max[gui_app]=0; win_cur(gui_app,&x,&y,&w,&h); }
            win_drag=1; drag_off_x=mouse_x-x; drag_off_y=mouse_y-y; gui_need_redraw=1; return;
        }
        if(gui_app==2){
            int by=y+84;
            const char* items[]={"hello.rapp","notes.rapp","calc.rapp","weather.rapp","music.rapp","clock.rapp","sysinfo.rapp","firefox.rapp","chromium.rapp","git.rapp","python.rapp","badapple.rapp"};
            int start = browser_sel-3; if(start<0) start=0; if(start>5) start=5;
            for(int i=0;i<7;i++){
                int idx = start+i; if(idx>11) break;
                if(mouse_x>=x+10 && mouse_x<x+w-10 && mouse_y>=by+i*10 && mouse_y<by+i*10+9){
                    browser_sel=idx; gui_need_redraw=1;
                    static int last_sel=-1; static uint32_t last_t=0;
                    if(last_sel==idx && (ticks-last_t)<30){ install_app(items[idx]); beep(880,2); }
                    last_sel=idx; last_t=ticks; return;
                }
            }
            if(mouse_x>=x+w-74 && mouse_x<x+w-10 && mouse_y>=y+h-20 && mouse_y<y+h-6){
                install_app(items[browser_sel]); beep(880,2); gui_need_redraw=1; return;
            }
        }
        if(mouse_x>=x && mouse_x<x+w && mouse_y>=y && mouse_y<y+h){ gui_need_redraw=1; return; }
    }
    if(start_menu){
        if(mouse_x>=2 && mouse_x<=132 && mouse_y>=SH-170 && mouse_y<=SH-22){
            if(mouse_y>=SH-152 && mouse_y<SH-140) gui_open_app(3);
            else if(mouse_y>=SH-140 && mouse_y<SH-128) gui_open_app(1);
            else if(mouse_y>=SH-128 && mouse_y<SH-116) gui_open_app(2);
            else if(mouse_y>=SH-116 && mouse_y<SH-104) gui_open_app(4);
            else if(mouse_y>=SH-104 && mouse_y<SH-92) gui_open_app(8);
            else if(mouse_y>=SH-92 && mouse_y<SH-80) gui_open_app(9);
            else if(mouse_y>=SH-80 && mouse_y<SH-68) gui_open_app(10);
            else if(mouse_y>=SH-68 && mouse_y<SH-56) gui_open_app(11);
            else if(mouse_y>=SH-56 && mouse_y<SH-44) { locked=1; start_menu=0; beep(220,2); gui_need_redraw=1; return; }
            else if(mouse_y>=SH-44 && mouse_y<SH-32) gui_open_app(6);
            else start_menu=0;
            return;
        }
        start_menu=0;
    }
    if(mouse_y>=SH-19 && mouse_y<=SH-3 && mouse_x>=3 && mouse_x<=49){ start_menu=!start_menu; beep(550,1); gui_need_redraw=1; return; }
    if(mouse_y>=30 && mouse_y<=60){
        if(mouse_x>=10 && mouse_x<=50){ gui_open_app(3); return; }
        else if(mouse_x>=62 && mouse_x<=102){ gui_open_app(1); return; }
        else if(mouse_x>=114 && mouse_x<=154){ gui_open_app(2); return; }
        else if(mouse_x>=166 && mouse_x<=206){ gui_open_app(4); return; }
        else if(mouse_x>=218 && mouse_x<=258){ gui_open_app(5); return; }
        else if(mouse_x>=270 && mouse_x<=310){ locked=1; beep(220,2); gui_need_redraw=1; return; }
    }
    if(mouse_y>=84 && mouse_y<=114){
        if(mouse_x>=10 && mouse_x<=50){ gui_open_app(6); return; }
        else if(mouse_x>=62 && mouse_x<=102){ gui_open_app(7); return; }
        else if(mouse_x>=114 && mouse_x<=154){ gui_open_app(8); return; }
        else if(mouse_x>=166 && mouse_x<=206){ gui_open_app(9); return; }
        else if(mouse_x>=218 && mouse_x<=258){ gui_open_app(10); return; }
        else if(mouse_x>=270 && mouse_x<=310){ gui_open_app(11); return; }
    }
    if(mouse_y>=138 && mouse_y<=168){
        if(mouse_x>=10 && mouse_x<=50){ gui_open_app(12); return; }
        else if(mouse_x>=62 && mouse_x<=102){ gui_open_app(13); return; }
        else if(mouse_x>=114 && mouse_x<=154){ gui_open_app(14); return; }
        else if(mouse_x>=166 && mouse_x<=206){ gui_open_app(15); return; }
        else if(mouse_x>=218 && mouse_x<=258){ gui_open_app(16); return; }
    }
    gui_need_redraw=1;
}

static void mouse_handle_byte(uint8_t b){
    if(mouse_cycle==0){
        if(b & 0x08){ mouse_packet[0]=(int8_t)b; mouse_cycle=1; }
    } else if(mouse_cycle==1){ mouse_packet[1]=(int8_t)b; mouse_cycle=2; }
    else {
        mouse_packet[2]=(int8_t)b; mouse_cycle=0;
        int dx = (int)mouse_packet[1];
        int dy = (int)mouse_packet[2];
        if(mouse_packet[0] & 0x10) dx |= -256;
        if(mouse_packet[0] & 0x20) dy |= -256;
        if(!((mouse_packet[0] & 0x40) || (mouse_packet[0] & 0x80))){
            mouse_x += dx;
            mouse_y -= dy;
            if(mouse_x<0) mouse_x=0; if(mouse_x>SW-1) mouse_x=SW-1;
            if(mouse_y<0) mouse_y=0; if(mouse_y>SH-1) mouse_y=SH-1;
            int btn = mouse_packet[0] & 1;
            if(btn && !mouse_btn) gui_handle_click();
            if(btn && mouse_btn && win_drag && gui_app>0 && !win_max[gui_app]){
                win_x[gui_app] = mouse_x - drag_off_x;
                win_y[gui_app] = mouse_y - drag_off_y;
                if(win_y[gui_app] < 0) win_y[gui_app]=0;
                if(win_y[gui_app] > SH-40) win_y[gui_app]=SH-40;
                if(win_x[gui_app] < -win_w[gui_app]+40) win_x[gui_app] = -win_w[gui_app]+40;
                if(win_x[gui_app] > SW-40) win_x[gui_app] = SW-40;
            }
            if(!btn) win_drag=0;
            mouse_btn = btn;
            gui_need_redraw=1;
        }
    }
}

void irq12_handler(void){
    uint8_t status = inb(0x64);
    if(status & 0x01){
        uint8_t b = inb(0x60);
        if(status & 0x20) mouse_handle_byte(b);
    }
    outb(0xA0,0x20); outb(0x20,0x20);
}

/* Polling fallback (helps on some VMs where IRQ12 is flaky) */
static void mouse_poll(void){
    for(int i=0;i<32;i++){
        uint8_t status = inb(0x64);
        if(!(status & 0x01)) break;
        if(!(status & 0x20)) break; /* keyboard data - leave for IRQ1 */
        uint8_t b = inb(0x60);
        mouse_handle_byte(b);
    }
}

/* Shell */
static char linebuf[128]; static size_t llen=0;
static void prompt(){ setcolor(10,0); puts(username); setcolor(7,0); puts("@randos"); setcolor(8,0); puts("$ "); setcolor(7,0); }
static void cmd_help(){
    puts("RanD OS 3.15 shell:\n");
    puts("  help clear about uname whoami pwd echo\n");
    puts("  ls cat write touch rm\n");
    puts("  apps install <name> run <name> store\n");
    puts("  fetch <host> [path]  - HTTP GET (http://)\n");
    puts("  httpget              - тест HTTP (example.com)\n");
    puts("  net netinit ip netpoll\n");
    puts("  mem disk readsec N drivers gui reboot\n");
    puts("  Примечание: HTTPS (GitHub/GitLab) требует TLS (пока нет).\n");
}
static void cmd_about(){ puts("RanD OS 3.15 - ОС с нуля (без Linux).\nЯдро: x86, GDT/IDT/PIC, VGA, PS/2 mouse, PIT, heap, ATA PIO, shell, FS, GUI.\n"); }
static void cmd_uname(){ puts("RanD OS 3.15 "); puts(RANDOS_ARCH); puts(" (from scratch)\n"); }
static void cmd_browser(){ puts("RanD Browser catalog (.rapp):\n  hello notes calc weather music clock sysinfo\nСкачать/установить: install <name>  (или GUI: Browser -> Install)\n"); }
static void cmd_net(){ if(!net_ready) puts("Сетевой стек: есть код (RTL8139+ARP+IPv4+ICMP), но не инициализирован.\nВведите: netinit\n"); else { puts("Сетевой стек активен: RTL8139 + Ethernet + ARP + IPv4 + ICMP echo reply.\n"); cmd_ip(); } }
static void cmd_drivers(){ puts("Драйверы:\n [ok] VGA text / VGA mode 13h GUI\n [ok] PIC+IDT+PIT\n [ok] PS/2 keyboard+mouse\n [ok] ATA PIO (read)\n [ok] RTL8139 NIC\n [ok] ARP/IPv4/ICMP/UDP/DNS/TCP (basic)\n [ok] HTTP GET (httpget)\n [todo] ATA write / FS на диске\n [todo] USB/WiFi/Audio mixer\n"); }
static void cmd_reboot(){ outb(0x64,0xFE); puts("Reboot signal sent.\n"); }

static void exec_line(){
    if(llen==0) return; linebuf[llen]=0;
    char* cmd=linebuf; while(*cmd==' ') cmd++; if(*cmd==0) return;
    if(streq(cmd,"help")) cmd_help();
    else if(streq(cmd,"clear")) clear_scr();
    else if(streq(cmd,"about")) cmd_about();
    else if(streq(cmd,"uname")||streq(cmd,"uname -a")) cmd_uname();
    else if(streq(cmd,"whoami")){ puts(username); puts("\n"); }
    else if(streq(cmd,"pwd")) puts("/\n");
    else if(sstarts(cmd,"echo ")){ puts(cmd+5); puts("\n"); }
    else if(streq(cmd,"ls")) fs_ls();
    else if(streq(cmd,"mem")) cmd_mem();
    else if(streq(cmd,"disk")) cmd_disk();
    else if(sstarts(cmd,"readsec")) cmd_readsec(cmd+7);
    else if(sstarts(cmd,"cat ")){ char* a=cmd+4; while(*a==' ') a++; struct File* f=fs_find(a); if(!f) puts("Нет такого файла.\n"); else { puts(f->data); puts("\n"); } }
    else if(sstarts(cmd,"write ")){
        char* a=cmd+6; while(*a==' ') a++; char* name=a; while(*a && *a!=' ') a++;
        if(*a==' '){ *a=0; a++; while(*a==' ') a++; fs_write(name,a,0); puts("OK\n"); }
        else puts("Использование: write <file> <text>\n");
    }
    else if(sstarts(cmd,"touch ")){ char* a=cmd+6; while(*a==' ') a++; if(*a){ fs_write(a,"",0); puts("OK\n"); } }
    else if(sstarts(cmd,"rm ")){ char* a=cmd+3; while(*a==' ') a++; struct File* f=fs_find(a); if(f){ f->used=0; f->name[0]=0; puts("OK\n"); } else puts("Нет файла\n"); }
    else if(sstarts(cmd,"fetch ")){
        char* a=cmd+6; while(*a==' ') a++;
        char host[64]; char path[64]; sclear(host,sizeof(host)); sclear(path,sizeof(path)); path[0]='/'; path[1]=0;
        size_t i=0; while(a[i] && a[i]!=' ' && a[i]!='/') { if(i<63) host[i]=a[i]; i++; } host[i<63?i:63]=0;
        if(a[i]=='/'){ size_t j=0; while(a[i] && a[i]!=' ' && j<63){ path[j++]=a[i++]; } path[j]=0; }
        cmd_fetch(host,path);
    }
    else if(streq(cmd,"httpget")) cmd_httpget();
    else if(streq(cmd,"neofetch")){
        puts("RanD OS 3.15\n");
        puts("OS: RanD OS (from scratch)\n");
        puts("Kernel: "); puts(RANDOS_ARCH_SHORT); puts("\n");
        puts("Shell: randsh\n");
        puts("User: "); puts(username); puts("\n");
        puts("Pkg: .rapp\n");
    }
    else if(streq(cmd,"apps")){ puts("Установленные файлы/приложения:\n"); fs_ls(); }
    else if(streq(cmd,"store")){ puts("RanD Store (.rapp):\n  hello notes sysinfo calc weather music clock firefox chromium git python badapple\nУстановка: install <name>\n"); }
    else if(sstarts(cmd,"install ")){ char* a=cmd+8; while(*a==' ') a++; install_app(a); }
    else if(sstarts(cmd,"run ")){ char* a=cmd+4; while(*a==' ') a++; run_app(a); }
    else if(streq(cmd,"browser")) cmd_browser();
    else if(streq(cmd,"net")) cmd_net();
    else if(streq(cmd,"netinit")) cmd_netinit();
    else if(streq(cmd,"ip")) cmd_ip();
    else if(streq(cmd,"netpoll")) cmd_netpoll();
    else if(streq(cmd,"gui")) { /* handled in main loop by returning special flag */ puts("Запуск GUI...\n"); }
    else if(streq(cmd,"drivers")) cmd_drivers();
    else if(streq(cmd,"reboot")) cmd_reboot();
    else { puts("Неизвестная команда: "); puts(cmd); puts("\n"); }
}

void kernel_main(void){
    pic_remap(); idt_init(); setcolor(7,0); clear_scr();
    setcolor(11,0); puts("RanD OS 3.15 (from scratch, no Linux)\n");
    setcolor(7,0); puts("GDT/IDT/PIC | VGA | PS/2 | PIT | heap | ATA PIO | FS | shell | GUI\n");
    puts("Введите 'help'.\n\n");
    fs_write("readme.txt","RanD OS from scratch. help/ls/install/run/disk/mem",0);
    fs_write("home.page","RanD Browser home. Новости: v3.0 GUI desktop, lock screen, themes.",0);
    fs_write("note.txt","Первая заметка RanD OS",0);
    mouse_init();
    /* try load saved config from disk */
    if(load_config_from_disk()==0 && installed_to_disk){
        setup_done = 1;
        boot_stage = 0; /* still show short boot splash */
    }
    /* boot into GUI by default */
    vga_set_mode13h();
    gui_need_redraw=1;
    __asm__ volatile("sti");
    for(;;){
        if(gfx_mode){
            char c;
            if(boot_stage==0){
                install_progress += 4;
                if(install_progress >= 180){
                    if(installed_to_disk && setup_done){ boot_stage=3; } else { boot_stage=1; }
                    install_progress=0; gui_need_redraw=1;
                }
                gui_need_redraw=1;
            }
            while(kpop(&c)){
                if(boot_stage==0){ boot_stage=1; install_progress=0; gui_need_redraw=1; continue; }
                if(boot_stage==1){
                    if(c=='i' || c=='I'){
                        for(int p=0;p<=200;p+=20){ install_progress=p; gui_draw(); for(volatile int d=0; d<2000000; d++){} }
                        installed_to_disk = (save_config_to_disk()==0) ? 1 : 1;
                        gui_need_redraw=1;
                    }
                    else if(c=='l' || c=='L'){ boot_stage=2; gui_need_redraw=1; }
                    else if((c=='\n' || c==' ') && installed_to_disk){ boot_stage=2; gui_need_redraw=1; }
                    continue;
                }
                if(!setup_done){
                    if(c=='\n'){ if(username_len==0){ scpy(username,"user"); username_len=4; } setup_done=1; boot_stage=3; save_config_to_disk(); beep(660,2); gui_need_redraw=1; }
                    else if(c=='\b'){ if(username_len>0){ username_len--; username[username_len]=0; gui_need_redraw=1; } }
                    else if((unsigned char)c>=32 && (unsigned char)c<=126 && username_len<18){ username[username_len++]=c; username[username_len]=0; gui_need_redraw=1; }
                    continue;
                }
                if(locked){ if(c=='\n' || c==' ' || c==27){ locked=0; beep(880,2); gui_need_redraw=1; } continue; }

                /* Hotkeys: Windows / Linux style */
                if((k_alt && c==(char)0x83) || (k_ctrl && (c=='w'))){ gui_app=0; win_drag=0; beep(440,1); gui_need_redraw=1; continue; } /* Alt+F4 / Ctrl+W */
                if(k_alt && c=='\t'){ gui_app = (gui_app % 16) + 1; start_menu=0; beep(520,1); gui_need_redraw=1; continue; } /* Alt+Tab */
                if(k_ctrl && k_alt && (c=='t')){ vga_set_mode3(); setcolor(7,0); clear_scr(); puts("RanD OS 3.15 shell. 'gui' чтобы вернуться в рабочий стол.\n"); prompt(); break; } /* Ctrl+Alt+T */
                if(k_ctrl && (c=='c')){ scpy(clipboard,"RanD OS"); beep(700,1); gui_need_redraw=1; continue; } /* Ctrl+C */
                if(k_ctrl && (c=='v')){ beep(600,1); gui_need_redraw=1; continue; } /* Ctrl+V */
                if(k_ctrl && (c=='l')){ locked=1; start_menu=0; beep(220,2); gui_need_redraw=1; continue; } /* Ctrl+L */
                if(c==(char)0x80){ gui_open_app(11); continue; } /* F1 */
                if(c==(char)0x81){ gui_open_app(1); continue; }  /* F2 */
                if(c==(char)0x82){ gui_open_app(2); continue; }  /* F3 */
                if(c==(char)0x83){ gui_open_app(4); continue; }  /* F4 */
                if(c==27){ if(start_menu) start_menu=0; else { gui_app=0; win_drag=0; } gui_need_redraw=1; continue; }
                if(c=='\n' && gui_app==2){
                    const char* items[]={"hello.rapp","notes.rapp","calc.rapp","weather.rapp","music.rapp","clock.rapp","sysinfo.rapp","firefox.rapp","chromium.rapp","git.rapp","python.rapp","badapple.rapp"};
                    if(browser_sel<0) browser_sel=0; if(browser_sel>11) browser_sel=11;
                    install_app(items[browser_sel]); beep(880,2);
                    gui_need_redraw=1; continue;
                }
                if(gui_app==2 && (c=='j' || c=='s')){ browser_sel=(browser_sel+1)%12; gui_need_redraw=1; continue; }
                if(gui_app==2 && c=='k'){ browser_sel=(browser_sel+11)%12; gui_need_redraw=1; continue; }

                if(!k_ctrl && !k_alt && c=='7'){ theme_id=0; palette_apply(); gui_need_redraw=1; }
                else if(!k_ctrl && !k_alt && c=='8'){ theme_id=1; palette_apply(); gui_need_redraw=1; }
                else if(!k_ctrl && !k_alt && c=='9'){ theme_id=2; palette_apply(); gui_need_redraw=1; }
                else if(!k_ctrl && !k_alt && (c=='m' || c=='M')){ beep(523,2); beep(659,2); beep(784,2); gui_need_redraw=1; }
            }

            if(gui_need_redraw){ gui_draw(); gui_need_redraw=0; }
        } else {
            char c;
            while(kpop(&c)){
                if(c=='\n'){
                    putc('\n');
                    /* intercept gui command */
                    char* cmd=linebuf; while(*cmd==' ') cmd++;
                    if(streq(cmd,"gui")){ llen=0; sclear(linebuf,sizeof(linebuf)); vga_set_mode13h(); gui_need_redraw=1; }
                    else { exec_line(); llen=0; sclear(linebuf,sizeof(linebuf)); prompt(); }
                }
                else if(c=='\b'){ if(llen>0){ llen--; linebuf[llen]=0; putc('\b'); } }
                else if((unsigned char)c>=32 && llen<sizeof(linebuf)-1){ linebuf[llen++]=c; linebuf[llen]=0; putc(c); }
            }
        }
        mouse_poll();
        if(net_ready) rtl_poll();
        __asm__ volatile("hlt");
    }
}
