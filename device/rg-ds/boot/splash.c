/* Paint BOOT/bootlogo.bmp once. No modeset, no resident process. */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
static uint32_t word(const unsigned char *p) {
    uint32_t v;
    memcpy(&v,p,4);
    return v;
}
static unsigned channel(unsigned value, struct fb_bitfield c) {
    return (value >> (8-c.length)) << c.offset;
}
int main(int argc, char **argv) {
    if (argc!=2) return 1;
    FILE *f=fopen(argv[1],"rb");
    unsigned char h[54], row[640*3];
    if (!f || fread(h,1,54,f)!=54 || memcmp(h,"BM",2) ||
        word(h+14)<40 || word(h+18)!=640 ||
        (word(h+22)!=480 && word(h+22)!=(uint32_t)-480) ||
        word(h+26)!=0x00180001 || word(h+30)!=0 || word(h+10)>4096 ||
        fseek(f,word(h+10),SEEK_SET)) return 2;
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo v;
    int fd=-1;
    for (int i=0;i<20;i++) {
        fd=open("/dev/fb0",O_RDWR);
        if (fd>=0) break;
        usleep(25000);
    }
    if (fd<0 || ioctl(fd,FBIOGET_FSCREENINFO,&fix) ||
        ioctl(fd,FBIOGET_VSCREENINFO,&v)) return 3;
    unsigned bytes=v.bits_per_pixel/8;
    if (v.xres!=640 || v.yres!=480 || (bytes!=2 && bytes!=4) ||
        (640ULL+v.xoffset)*bytes>fix.line_length ||
        (480ULL+v.yoffset)*fix.line_length>fix.smem_len) return 4;
    unsigned char *fb=mmap(NULL,fix.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if (fb==MAP_FAILED) return 5;
    for (unsigned y=0;y<480;y++) {
        if (fread(row,1,sizeof(row),f)!=sizeof(row)) return 6;
        unsigned line=v.yoffset+(word(h+22)==480 ? 479-y : y);
        unsigned char *dst=fb+line*fix.line_length+v.xoffset*bytes;
        for(unsigned x=0;x<640;x++) {
            unsigned val=channel(row[3*x],v.blue)|channel(row[3*x+1],v.green)|
                         channel(row[3*x+2],v.red)|channel(255,v.transp);
            memcpy(dst+x*bytes,&val,bytes);
        }
    }
    munmap(fb,fix.smem_len);
    return 0;
}
