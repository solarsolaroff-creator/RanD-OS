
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
extern void idt_load(uint32_t); extern void irq0_stub(void); extern void irq1_stub(void); extern void irq12_stub(void); extern void isr_default_stub(void);
static void idt_set(uint8_t n,uint32_t base,uint16_t sel,uint8_t flags){ idt[n].base_lo=base&0xFFFF; idt[n].base_hi=(base>>16)&0xFFFF; idt[n].sel=sel; idt[n].zero=0; idt[n].flags=flags; }
static void pic_remap(){ outb(0x20,0x11); outb(0xA0,0x11); outb(0x21,0x20); outb(0xA1,0x28); outb(0x21,0x04); outb(0xA1,0x02); outb(0x21,0x01); outb(0xA1,0x01); outb(0x21,0x00); outb(0xA1,0x00); }
static void idt_init(){ idtp.limit=sizeof(idt)-1; idtp.base=(uint32_t)&idt; for(int i=0;i<256;i++) idt_set(i,(uint32_t)isr_default_stub,0x08,0x8E); idt_set(32,(uint32_t)irq0_stub,0x08,0x8E); idt_set(33,(uint32_t)irq1_stub,0x08,0x8E); idt_set(44,(uint32_t)irq12_stub,0x08,0x8E); idt_load((uint32_t)&idtp); }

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

/* =========================
   Graphics: VGA mode 13h (320x200x256) + simple GUI
   ========================= */
static uint8_t* const FB = (uint8_t*)0xA0000;
static const int SW=320, SH=200;
static int gfx_mode = 0;
static int mouse_x=160, mouse_y=100;
static int mouse_btn=0;
static int gui_need_redraw=1;
static int gui_app=0; /* 0 desktop 1 settings 2 browser 3 about */
static int locked=0;
static void beep(uint32_t freq, uint32_t dur){
    if(freq==0) return;
    uint32_t div=1193180/freq;
    outb(0x43,0xB6);
    outb(0x42,(uint8_t)(div&0xFF));
    outb(0x42,(uint8_t)((div>>8)&0xFF));
    uint8_t tmp=inb(0x61);
    if((tmp&3)!=3) outb(0x61,tmp|3);
    uint32_t start=ticks; while((ticks-start) < dur){ __asm__ volatile("hlt"); }
    outb(0x61,inb(0x61)&0xFC);
}

static void vga_set_mode3(void){
    /* minimal return to text mode 3 via BIOS is impossible here; use VGA regs */
    /* For simplicity: trigger reboot-like soft reset of text by setting mode 3 regs */
    outb(0x3C2,0x67);
    /* sequencer */
    outb(0x3C4,0x00); outb(0x3C5,0x03);
    outb(0x3C4,0x01); outb(0x3C5,0x00);
    outb(0x3C4,0x02); outb(0x3C5,0x03);
    outb(0x3C4,0x03); outb(0x3C5,0x00);
    outb(0x3C4,0x04); outb(0x3C5,0x02);
    /* crtc unlock */
    outb(0x3D4,0x11); outb(0x3D5,0x0E);
    static const uint8_t crtc[] = {0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0x00,0x4F,0x0D,0x0E,0x00,0x00,0x00,0x00,0x9C,0x0E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF};
    for(int i=0;i<25;i++){ outb(0x3D4,(uint8_t)i); outb(0x3D5,crtc[i]); }
    /* graphics controller */
    static const uint8_t gc[]={0x00,0x00,0x00,0x00,0x00,0x10,0x0E,0x00,0xFF};
    for(int i=0;i<9;i++){ outb(0x3CE,(uint8_t)i); outb(0x3CF,gc[i]); }
    inb(0x3DA);
    for(int i=0;i<16;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)i); }
    outb(0x3C0,0x30); outb(0x3C0,0x08);
    outb(0x3C0,0x20);
    gfx_mode=0;
}

static void vga_set_mode13h(void){
    /* set mode 13h using BIOS? not available in protected mode. Use VGA registers. */
    /* We'll use a common register set */
    static const uint8_t seq[] = {0x03,0x01,0x0F,0x00,0x0E};
    static const uint8_t crtc[] = {
        0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,
        0x00,0x41,0x00,0x00,0x00,0x00,0x00,0x00,
        0x9C,0x0E,0x8F,0x28,0x40,0x96,0xB9,0xA3,
        0xFF
    };
    static const uint8_t gc[] = {0x00,0x00,0x00,0x00,0x00,0x40,0x05,0x0F,0xFF};
    /* misc */
    outb(0x3C2, 0x63);
    /* sequencer */
    for(int i=0;i<5;i++){ outb(0x3C4, (uint8_t)i); outb(0x3C5, seq[i]); }
    /* unlock crtc */
    outb(0x3D4,0x03); outb(0x3D5, (uint8_t)(inb(0x3D5)|0x80));
    outb(0x3D4,0x11); outb(0x3D5, (uint8_t)(inb(0x3D5)&0x7F));
    for(int i=0;i<25;i++){ outb(0x3D4,(uint8_t)i); outb(0x3D5, crtc[i]); }
    /* graphics controller */
    for(int i=0;i<9;i++){ outb(0x3CE,(uint8_t)i); outb(0x3CF,gc[i]); }
    /* attribute controller */
    inb(0x3DA);
    for(int i=0;i<0x10;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)i); }
    outb(0x3C0,0x30); outb(0x3C0,0x41);
    outb(0x3C0,0x33); outb(0x3C0,0x00);
    for(int i=0x10;i<0x30;i++){ outb(0x3C0,(uint8_t)i); outb(0x3C0,(uint8_t)(i-0x10)); } /* identity-ish */
    outb(0x3C0,0x20);
    gfx_mode=1;
}

static inline void putpx(int x,int y,uint8_t c){ if(x>=0&&x<SW&&y>=0&&y<SH) FB[y*SW+x]=c; }
static void fillrect(int x,int y,int w,int h,uint8_t c){
    for(int yy=y; yy<y+h; yy++) for(int xx=x; xx<x+w; xx++) putpx(xx,yy,c);
}
static void drawrect(int x,int y,int w,int h,uint8_t c){
    for(int xx=x; xx<x+w; xx++){ putpx(xx,y,c); putpx(xx,y+h-1,c); }
    for(int yy=y; yy<y+h; yy++){ putpx(x,yy,c); putpx(x+w-1,yy,c); }
}
/* 8x8 font for 32-127 (basic) */
static const uint8_t font8x8[96][8] = {
{0,0,0,0,0,0,0,0},{0x18,0x3C,0x3C,0x18,0x18,0,0x18,0},{0x36,0x36,0x00,0x00,0x00,0x00,0x00,0x00},
{0x36,0x7F,0x36,0x36,0x7F,0x36,0x00,0x00},{0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00},
{0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00},{0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00},
{0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00},{0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00},
{0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00},{0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00},
{0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06},
{0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00},
{0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00},{0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00},
{0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00},{0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00},
{0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00},{0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00},
{0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00},{0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00},
{0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00},{0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00},
{0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00},{0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00},
{0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06},{0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00},
{0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00},{0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00},
{0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00},{0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00},
{0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00},{0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00},
{0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00},{0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00},
{0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00},{0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00},
{0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00},{0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00},
{0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00},
{0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00},{0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00},
{0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00},{0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00},
{0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00},{0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00},
{0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00},{0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00},
{0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00},{0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
{0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00},{0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00},
{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},{0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00},
{0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00},{0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00},
{0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00},{0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00},
{0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00},{0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00},
{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},{0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00},
{0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00},{0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00},
{0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00},{0x38,0x30,0x30,0x3e,0x33,0x33,0x6E,0x00},
{0x00,0x00,0x1E,0x33,0x3f,0x03,0x1E,0x00},{0x1C,0x36,0x06,0x0f,0x06,0x06,0x0F,0x00},
{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F},{0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00},
{0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00},{0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E},
{0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00},{0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
{0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00},{0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00},
{0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00},{0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F},
{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78},{0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00},
{0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00},{0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00},
{0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00},{0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00},
{0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00},{0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00},
{0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F},{0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00},
{0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00},{0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00},
{0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00},{0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00},{0,0,0,0,0,0,0,0}
};
static void drawchar(int x,int y,char c,uint8_t fg){
    if(c<32||c>127) c='?';
    const uint8_t* g=font8x8[c-32];
    for(int r=0;r<8;r++) for(int colb=0;colb<8;colb++) if(g[r]&(0x80>>colb)) putpx(x+colb,y+r,fg);
}
static void drawstr(int x,int y,const char* s,uint8_t fg){ while(*s){ drawchar(x,y,*s,fg); x+=8; s++; } }

static void draw_window(int x,int y,int w,int h,const char* title){
    fillrect(x,y,w,h,7); drawrect(x,y,w,h,0);
    fillrect(x+1,y+1,w-2,14,1); /* title bar */
    drawstr(x+4,y+4,title,15);
    /* close button */
    fillrect(x+w-16,y+2,14,12,4);
    drawstr(x+w-13,y+4,"X",15);
}
static int in_close(int mx,int my,int x,int y,int w,int h){
    return mx>=x+w-16 && mx<x+w-2 && my>=y+2 && my<y+14;
}

static void gui_draw(){
    /* wallpaper */
    for(int y=0;y<SH-20;y++) for(int x=0;x<SW;x++) FB[y*SW+x]=(uint8_t)(17 + (y/40)); /* simple gradient */
    /* desktop icons */
    fillrect(20,30,44,34,7); drawrect(20,30,44,34,0); fillrect(24,34,36,16,1); drawstr(28,38,"PC",15); drawstr(18,68,"About",15);
    fillrect(90,30,44,34,7); drawrect(90,30,44,34,0); fillrect(94,34,36,16,2); drawstr(96,38,"SET",15); drawstr(84,68,"Settings",15);
    fillrect(160,30,44,34,7); drawrect(160,30,44,34,0); fillrect(164,34,36,16,3); drawstr(166,38,"WEB",15); drawstr(154,68,"Browser",15);
    fillrect(230,30,44,34,7); drawrect(230,30,44,34,0); fillrect(234,34,36,16,5); drawstr(236,38,"LCK",15); drawstr(232,68,"Lock",15);

    /* windows */
    if(gui_app==1){
        draw_window(40,70,240,110,"Settings");
        drawstr(50,92,"RanD OS Settings",0);
        drawstr(50,108,"Theme: Windows-like (v0.6)",0);
        drawstr(50,124,"Sound: PC speaker ON",0);
        drawstr(50,140,"Network: netinit in terminal (T)",0);
        drawstr(50,156,"ESC - close window",0);
    } else if(gui_app==2){
        draw_window(30,65,260,120,"Browser");
        drawstr(40,86,"RanD Browser (local pages)",0);
        drawstr(40,102,"Home: Welcome to RanD OS",1);
        drawstr(40,118,"News: v0.6 desktop + sounds",1);
        drawstr(40,134,"Lock screen: icon or key L",1);
        drawstr(40,150,"Network stack: RTL8139 + ICMP",1);
        drawstr(40,166,"ESC - close window",0);
    } else if(gui_app==3){
        draw_window(60,80,200,90,"About RanD OS");
        drawstr(70,102,"RanD OS v0.6",0);
        drawstr(70,118,"From scratch, no Linux",0);
        drawstr(70,134,"GUI + shell + net stack",0);
        drawstr(70,150,"ESC - close window",0);
    }

    /* taskbar */
    fillrect(0,SH-20,SW,20,8);
    fillrect(2,SH-18,40,16,2); drawrect(2,SH-18,40,16,0); drawstr(6,SH-14,"Start",15);
    drawstr(50,SH-14,"RanD OS desktop",7);
    /* clock-ish */
    fillrect(SW-52,SH-18,50,16,7); drawrect(SW-52,SH-18,50,16,0);
    drawstr(SW-48,SH-14,"v0.6",0);

    /* lock screen */
    if(locked){
        fillrect(0,0,SW,SH,1);
        fillrect(60,60,200,80,0); drawrect(60,60,200,80,15);
        drawstr(110,75,"RanD OS",15);
        drawstr(90,95,"Screen locked",7);
        drawstr(78,115,"Press Enter or click",10);
    }

    /* mouse cursor */
    for(int i=0;i<8;i++){ putpx(mouse_x+i,mouse_y+i,15); putpx(mouse_x+i+1,mouse_y+i,0); }
    for(int i=0;i<8;i++){ putpx(mouse_x,mouse_y+i,15); putpx(mouse_x+1,mouse_y+i,0); }
    for(int i=0;i<5;i++){ putpx(mouse_x+i,mouse_y+7,15); }
}

/* PS/2 mouse (minimal) */
static uint8_t mouse_cycle=0; static int8_t mouse_packet[3];
static void mouse_wait(uint8_t type){ uint32_t t=100000; if(type==0){ while(t--){ if(inb(0x64)&1) return; } } else { while(t--){ if((inb(0x64)&2)==0) return; } } }
static void mouse_write(uint8_t w){ mouse_wait(1); outb(0x64,0xD4); mouse_wait(1); outb(0x60,w); }
static uint8_t mouse_read(){ mouse_wait(0); return inb(0x60); }
static void mouse_init(void){
    mouse_wait(1); outb(0x64,0xA8); /* enable aux */
    mouse_wait(1); outb(0x64,0x20); mouse_wait(0); uint8_t status=inb(0x60) | 2;
    mouse_wait(1); outb(0x64,0x60); mouse_wait(1); outb(0x60,status);
    mouse_write(0xF6); mouse_read();
    mouse_write(0xF4); mouse_read();
}

static void gui_handle_click(void){
    if(locked){ locked=0; beep(880,2); gui_need_redraw=1; return; }
    /* close buttons */
    if(gui_app==1 && in_close(mouse_x,mouse_y,40,70,240,110)){ gui_app=0; beep(440,1); gui_need_redraw=1; return; }
    if(gui_app==2 && in_close(mouse_x,mouse_y,30,65,260,120)){ gui_app=0; beep(440,1); gui_need_redraw=1; return; }
    if(gui_app==3 && in_close(mouse_x,mouse_y,60,80,200,90)){ gui_app=0; beep(440,1); gui_need_redraw=1; return; }
    /* icons */
    if(mouse_y>=30 && mouse_y<=64){
        if(mouse_x>=20 && mouse_x<=64){ gui_app=3; beep(660,1); }
        else if(mouse_x>=90 && mouse_x<=134){ gui_app=1; beep(660,1); }
        else if(mouse_x>=160 && mouse_x<=204){ gui_app=2; beep(660,1); }
        else if(mouse_x>=230 && mouse_x<=274){ locked=1; beep(220,2); }
    }
    /* start button */
    if(mouse_y>=SH-18 && mouse_y<=SH-2 && mouse_x>=2 && mouse_x<=42){ gui_app=3; beep(550,1); }
    gui_need_redraw=1;
}

void irq12_handler(void){
    uint8_t b = inb(0x60);
    if(mouse_cycle==0){ if(b&0x08){ mouse_packet[0]=b; mouse_cycle=1; } }
    else if(mouse_cycle==1){ mouse_packet[1]=b; mouse_cycle=2; }
    else { mouse_packet[2]=b; mouse_cycle=0;
        int dx = mouse_packet[1]; int dy = mouse_packet[2];
        if(mouse_packet[0]&0x10) dx |= 0xFFFFFF00;
        if(mouse_packet[0]&0x20) dy |= 0xFFFFFF00;
        mouse_x += dx; mouse_y -= dy;
        if(mouse_x<0) mouse_x=0; if(mouse_x>SW-1) mouse_x=SW-1;
        if(mouse_y<0) mouse_y=0; if(mouse_y>SH-1) mouse_y=SH-1;
        int btn = mouse_packet[0]&1;
        if(btn && !mouse_btn) gui_handle_click();
        mouse_btn = btn;
        gui_need_redraw=1;
    }
    outb(0xA0,0x20); outb(0x20,0x20);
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
    puts("  net        - статус сетевого стека\n  netinit    - инициализация RTL8139\n  ip         - IP/MAC\n  netpoll    - обработать пакеты\n  gui        - графический рабочий стол\n");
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
    else if(streq(cmd,"gui")) { /* handled in main loop by returning special flag */ puts("Запуск GUI...\n"); }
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
    mouse_init();
    /* boot into GUI by default */
    vga_set_mode13h();
    gui_need_redraw=1;
    __asm__ volatile("sti");
    for(;;){
        if(gfx_mode){
            char c;
            while(kpop(&c)){
                if(locked){ if(c=='\n' || c==' '){ locked=0; beep(880,2); gui_need_redraw=1; } continue; }
                if(c==27){ gui_app=0; gui_need_redraw=1; } /* ESC */
                else if(c=='1'){ gui_app=3; beep(660,1); gui_need_redraw=1; }
                else if(c=='2'){ gui_app=1; beep(660,1); gui_need_redraw=1; }
                else if(c=='3'){ gui_app=2; beep(660,1); gui_need_redraw=1; }
                else if(c=='l' || c=='L'){ locked=1; beep(220,2); gui_need_redraw=1; }
                else if(c=='t' || c=='T'){ vga_set_mode3(); setcolor(7,0); clear_scr(); puts("RanD OS shell. 'gui' чтобы вернуться в рабочий стол.\n"); prompt(); }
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
        if(net_ready) rtl_poll();
        __asm__ volatile("hlt");
    }
}
