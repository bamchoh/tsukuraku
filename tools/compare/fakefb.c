// A framebuffer for the fbdev build of hml_runtime where there is none (the Linux machines of the CI).
//
// Loaded with LD_PRELOAD, it answers the framebuffer ioctls for one plain file - the one HML_FBDEV names - as a
// 32-bit framebuffer of HML_FAKEFB_SIZE (default 800x480). LVGL maps the file and draws into it; nothing else of the
// runtime changes. The release binaries are fbdev builds: this is how the comparison runs them without a display.
//
//   gcc -shared -fPIC -O2 -o fakefb.so fakefb.c -ldl
//   truncate -s $((800*480*4)) fb.raw
//   HML_FBDEV=$PWD/fb.raw HML_FAKEFB_SIZE=800x480 LD_PRELOAD=$PWD/fakefb.so ./hml_runtime project.json ...
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int is_fake(int fd)
{
    const char* path = getenv("HML_FBDEV");
    struct stat a, b;
    if(!path || !*path || fstat(fd, &a) != 0 || stat(path, &b) != 0) return 0;
    return S_ISREG(a.st_mode) && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

static void size(unsigned* w, unsigned* h)
{
    const char* s = getenv("HML_FAKEFB_SIZE");
    *w = 800;
    *h = 480;
    if(s) sscanf(s, "%ux%u", w, h);
}

int ioctl(int fd, unsigned long req, ...)
{
    va_list ap;
    va_start(ap, req);
    void* arg = va_arg(ap, void*);
    va_end(ap);
    if(is_fake(fd)) {
        unsigned w, h;
        size(&w, &h);
        if(req == FBIOGET_VSCREENINFO) {
            struct fb_var_screeninfo* v = arg;
            memset(v, 0, sizeof *v);
            v->xres = v->xres_virtual = w;
            v->yres = v->yres_virtual = h;
            v->bits_per_pixel = 32;
            v->red.offset = 16; v->red.length = 8;
            v->green.offset = 8; v->green.length = 8;
            v->blue.offset = 0; v->blue.length = 8;
            v->transp.offset = 24; v->transp.length = 8;
            return 0;
        }
        if(req == FBIOGET_FSCREENINFO) {
            struct fb_fix_screeninfo* f = arg;
            memset(f, 0, sizeof *f);
            strcpy(f->id, "hml-fakefb");
            f->smem_len = w * h * 4;
            f->line_length = w * 4;
            f->type = FB_TYPE_PACKED_PIXELS;
            f->visual = FB_VISUAL_TRUECOLOR;
            return 0;
        }
        return 0;   // pan, blank, put the screen info, wait for vsync: done
    }
    static int (*real)(int, unsigned long, ...);
    if(!real) real = (int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl");
    return real(fd, req, arg);
}
