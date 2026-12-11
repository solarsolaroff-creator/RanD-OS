
#include <stddef.h>
#include <stdint.h>

/* RanD OS v0.4 - from scratch, no Linux
   VGA, GDT/IDT/PIC/IRQ, PS/2 keyboard, PIT, shell,
   in-memory FS, app install/run, ATA PIO disk driver, bump allocator.
*/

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
struct idt_entry{ uint16_t base_lo,sel; uint8_t zero,flags; uint16_t base_hi; } __attribute__((packed));
struct idt_ptr{ uint16_t limit; uint32_t base; } __attribute__((packed));
static struct idt_entry idt[256]; static struct idt_ptr idtp;
extern void idt_load(uint32_t); extern void irq0_stub(void); extern void irq1_stub(void); extern void isr_default_stub(void);
static void idt_set(uint8_t n,uint32_t base,uint16_t sel,uint8_t flags){ idt[n].base_lo=base&0xFFFF; idt[n].base_hi=(base>>16)&0xFFFF; idt[n].sel=sel; idt[n].zero=0; idt[n].flags=flags; }
static void pic_remap(){ outb(0x20,0x11); outb(0xA0,0x11); outb(0x21,0x20); outb(0xA1,0x28); outb(0x21,0x04); outb(0xA1,0x02); outb(0x21,0x01); outb(0xA1,0x01); outb(0x21,0x00); outb(0xA1,0x00); }
static void idt_init(){ idtp.limit=sizeof(idt)-1; idtp.base=(uint32_t)&idt; for(int i=0;i<256;i++) idt_set(i,(uint32_t)isr_default_stub,0x08,0x8E); idt_set(32,(uint32_t)irq0_stub,0x08,0x8E); idt_set(33,(uint32_t)irq1_stub,0x08,0x8E); idt_load((uint32_t)&idtp); }

/* Keyboard */
static volatile char kbuf[128]; static volatile size_t kh=0,kt=0; static volatile uint32_t ticks=0;
static const char kmap[128]={0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static void kpush(char c){ size_t n=(kh+1)%128; if(n!=kt){ kbuf[kh]=c; kh=n; } }
static int kpop(char* c){ if(kh==kt) return 0; *c=kbuf[kt]; kt=(kt+1)%128; return 1; }
void irq0_handler(void){ ticks++; outb(0x20,0x20); }
void irq1_handler(void){ uint8_t sc=inb(0x60); if(sc<128){ char c=kmap[sc]; if(c) kpush(c);} outb(0x20,0x20); }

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
        if(proto==1 && len >= 14+ihl+4){ /* ICMP */
            const uint8_t* icmp = ip+ihl;
            if(icmp[0]==8){ /* echo request */
                size_t ip_len = (size_t)((ip[2]<<8)|ip[3]);
                if(14+ip_len <= len) net_send_icmp_echo_reply(src_mac, src_ip, ip, ip_len);
            }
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

/* Apps */
static void install_app(const char* name){
    if(streq(name,"notes")){ fs_write("notes.app","APP:notes",1); puts("Установлено: notes.app\n"); }
    else if(streq(name,"hello")){ fs_write("hello.app","APP:hello",1); puts("Установлено: hello.app\n"); }
    else if(streq(name,"sysinfo")){ fs_write("sysinfo.app","APP:sysinfo",1); puts("Установлено: sysinfo.app\n"); }
    else if(streq(name,"calc")){ fs_write("calc.app","APP:calc",1); puts("Установлено: calc.app\n"); }
    else puts("Неизвестный пакет. Доступно: notes, hello, sysinfo, calc\n");
}
static void run_app(const char* name){
    char buf[NAME_LEN]; sclear(buf,NAME_LEN); scpy(buf,name);
    struct File* f=fs_find(buf);
    if(!f){ char b2[NAME_LEN]; sclear(b2,NAME_LEN); scpy(b2,buf); size_t l=slen(b2); if(l+4<NAME_LEN){ b2[l]='.';b2[l+1]='a';b2[l+2]='p';b2[l+3]='p';b2[l+4]=0;} f=fs_find(b2); }
    if(!f){ puts("Приложение не найдено.\n"); return; }
    if(streq(f->data,"APP:notes")){ puts("=== Notes ===\nЗаметка: "); struct File* nf=fs_find("note.txt"); puts(nf?nf->data:"(пусто)"); puts("\n"); }
    else if(streq(f->data,"APP:hello")){ puts("Hello from RanD OS app!\n"); }
    else if(streq(f->data,"APP:sysinfo")){ puts("RanD OS v0.4 (from scratch)\nCPU: x86 protected mode\nTicks: "); print_dec(ticks); puts("\nHeap used: "); print_dec((uint32_t)heap_used); puts(" bytes\n"); }
    else if(streq(f->data,"APP:calc")){ puts("Calc demo: 2+2=4, 10*7=70\n(полный парсер выражений - следующий шаг)\n"); }
    else puts("Неизвестный формат приложения.\n");
}

/* Shell */
static char linebuf[128]; static size_t llen=0;
static void prompt(){ setcolor(10,0); puts("randos"); setcolor(7,0); puts("> "); }
static void cmd_help(){
    puts("RanD OS v0.4 (from scratch) команды:\n");
    puts("  help clear about ls cat write\n");
    puts("  apps install <name> run <name>\n");
    puts("  mem        - память (heap)\n");
    puts("  disk       - ATA PIO диск (LBA0)\n");
    puts("  readsec N  - прочитать сектор N\n");
    puts("  browser    - локальные страницы\n");
    puts("  net        - статус сетевого стека\n  netinit    - инициализация RTL8139\n  ip         - IP/MAC\n  netpoll    - обработать пакеты\n");
    puts("  drivers    - драйверы\n");
    puts("  reboot     - перезагрузка\n");
}
static void cmd_about(){ puts("RanD OS v0.4 - ОС с нуля (без Linux).\nЯдро: x86, GDT/IDT/PIC, VGA, PS/2, PIT, heap, ATA PIO, shell, FS.\n"); }
static void cmd_browser(){ puts("RanD Browser (local pages):\n"); struct File* p=fs_find("home.page"); if(p) puts(p->data); else puts("home.page не найден"); puts("\n"); puts("Сетевой браузер: нужен драйвер NIC + TCP/IP/DNS/HTTP.\n"); }
static void cmd_net(){ if(!net_ready) puts("Сетевой стек: есть код (RTL8139+ARP+IPv4+ICMP), но не инициализирован.\nВведите: netinit\n"); else { puts("Сетевой стек активен: RTL8139 + Ethernet + ARP + IPv4 + ICMP echo reply.\n"); cmd_ip(); } }
static void cmd_drivers(){ puts("Драйверы:\n [ok] VGA text\n [ok] PIC+IDT\n [ok] PIT timer\n [ok] PS/2 keyboard\n [ok] ATA PIO (read)\n [ok] RTL8139 NIC (netinit)\n [ok] ARP/IPv4/ICMP stack (minimal)\n [todo] TCP/UDP/DNS/HTTP\n [todo] ATA write / FS на диске\n [todo] VBE graphics+mouse\n"); }
static void cmd_reboot(){ outb(0x64,0xFE); puts("Reboot signal sent.\n"); }

static void exec_line(){
    if(llen==0) return; linebuf[llen]=0;
    char* cmd=linebuf; while(*cmd==' ') cmd++; if(*cmd==0) return;
    if(streq(cmd,"help")) cmd_help();
    else if(streq(cmd,"clear")) clear_scr();
    else if(streq(cmd,"about")) cmd_about();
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
    else if(streq(cmd,"apps")){ puts("Доступно для установки: hello, notes, sysinfo, calc\nУстановленное/файлы:\n"); fs_ls(); }
    else if(sstarts(cmd,"install ")){ char* a=cmd+8; while(*a==' ') a++; install_app(a); }
    else if(sstarts(cmd,"run ")){ char* a=cmd+4; while(*a==' ') a++; run_app(a); }
    else if(streq(cmd,"browser")) cmd_browser();
    else if(streq(cmd,"net")) cmd_net();
    else if(streq(cmd,"netinit")) cmd_netinit();
    else if(streq(cmd,"ip")) cmd_ip();
    else if(streq(cmd,"netpoll")) cmd_netpoll();
    else if(streq(cmd,"drivers")) cmd_drivers();
    else if(streq(cmd,"reboot")) cmd_reboot();
    else { puts("Неизвестная команда: "); puts(cmd); puts("\n"); }
}

void kernel_main(void){
    pic_remap(); idt_init(); setcolor(7,0); clear_scr();
    setcolor(11,0); puts("RanD OS v0.4 (from scratch, no Linux)\n");
    setcolor(7,0); puts("GDT/IDT/PIC | VGA | PS/2 | PIT | heap | ATA PIO | FS | shell\n");
    puts("Введите 'help'.\n\n");
    fs_write("readme.txt","RanD OS from scratch. help/ls/install/run/disk/mem",0);
    fs_write("home.page","RanD Browser home. Новости: v0.4 драйвер ATA и память.",0);
    fs_write("note.txt","Первая заметка RanD OS",0);
    prompt();
    __asm__ volatile("sti");
    for(;;){
        char c;
        while(kpop(&c)){
            if(c=='\n'){ putc('\n'); exec_line(); llen=0; sclear(linebuf,sizeof(linebuf)); prompt(); }
            else if(c=='\b'){ if(llen>0){ llen--; linebuf[llen]=0; putc('\b'); } }
            else if((unsigned char)c>=32 && llen<sizeof(linebuf)-1){ linebuf[llen++]=c; linebuf[llen]=0; putc(c); }
        }
        if(net_ready) rtl_poll();
        __asm__ volatile("hlt");
    }
}
