// Two windowed SDL dummy displays for DSperate's packaged ARM64 executable.
#define _GNU_SOURCE
#include <SDL.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
static SDL_Window *panel[2];
static unsigned frames[2], count;
int SDL_GetNumVideoDisplays(void) { return 2; }
const char *SDL_GetDisplayName(int i) { return i ? "DSI-2" : "DSI-1"; }
int SDL_GetDisplayBounds(int i, SDL_Rect *r) {
    *r=(SDL_Rect){640*i,0,640,480};
    return 0;
}
int SDL_GetDisplayUsableBounds(int i, SDL_Rect *r) { return SDL_GetDisplayBounds(i,r); }
int SDL_GetDesktopDisplayMode(int i, SDL_DisplayMode *m) {
    (void)i;
    *m=(SDL_DisplayMode){SDL_PIXELFORMAT_ARGB8888,640,480,60,NULL};
    return 0;
}
int SDL_GetCurrentDisplayMode(int i, SDL_DisplayMode *m) { return SDL_GetDesktopDisplayMode(i,m); }
SDL_Window *SDL_CreateWindow(const char *title,int x,int y,int w,int h,Uint32 flags) {
    (void)x;(void)y;(void)w;(void)h;(void)flags;
    typeof(SDL_CreateWindow) *create=dlsym(RTLD_NEXT,"SDL_CreateWindow");
    SDL_Window *win=create(title,0,0,640,480,0);
    if(win && count<2) panel[count++]=win;
    return win;
}
void SDL_RenderPresent(SDL_Renderer *r) {
    typeof(SDL_RenderPresent) *present=dlsym(RTLD_NEXT,"SDL_RenderPresent");
    for(unsigned i=0;i<count;++i)
        if(SDL_GetRenderer(panel[i])==r && ++frames[i]==5)
            fprintf(stderr,"DSperate panel %u rendered five frames\n",i);
    present(r);
}
