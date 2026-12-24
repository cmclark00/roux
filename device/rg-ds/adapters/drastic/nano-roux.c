// Drive the packaged AArch64 player on SDL dummy windows. Only the test
// process loads this library. The Nano host and its bridge are unmodified.
#define _GNU_SOURCE
#include <SDL.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

static int presents, stage, sampled;
static SDL_Renderer *upper;

int SDL_GetNumVideoDisplays(void) { return 2; }
const char *SDL_GetDisplayName(int i) { return i ? "DSI-1" : "DSI-2"; }
SDL_Window *SDL_CreateWindow(const char *name,int x,int y,int w,int h,Uint32 flags) {
    (void)x; (void)y; (void)flags;
    typeof(SDL_CreateWindow) *create=dlsym(RTLD_NEXT,"SDL_CreateWindow");
    // The adapter runs in a separate process with the Android linker.
    unsetenv("LD_PRELOAD");
    return create(name,0,0,w,h,0);
}
static void key(SDL_Keycode code) {
    SDL_Event e={0};
    e.key.keysym.sym=code;
    e.type=SDL_KEYDOWN; assert(SDL_PushEvent(&e)==1);
    e.type=SDL_KEYUP; assert(SDL_PushEvent(&e)==1);
}
void SDL_RenderPresent(SDL_Renderer *r) {
    typeof(SDL_RenderPresent) *present=dlsym(RTLD_NEXT,"SDL_RenderPresent");
    int w,h;
    assert(!SDL_GetRendererOutputSize(r,&w,&h));
    if(h==968) {
        if(stage==1) {
            // Video: Scale2x and internal 2x, then return to the game.
            key(SDLK_w);key(SDLK_w);key(SDLK_DOWN);key(SDLK_DOWN);key(SDLK_LEFT);
            key(SDLK_DOWN);key(SDLK_RIGHT);key(SDLK_ESCAPE);
            stage=2;
        } else if(stage==3) {
            // Achievements: unlocks only and preview.
            key(SDLK_q);key(SDLK_DOWN);key(SDLK_LEFT);key(SDLK_DOWN);key(SDLK_RETURN);
            stage=4;
        } else if(stage==5) {
            key(SDLK_UP);key(SDLK_RETURN);key(SDLK_RETURN);
            stage=6;
        }
    } else {
        if(!upper) upper=r;
        if(upper==r && stage%2==0 && stage<6) {
            if(stage==4 && presents==5) {
                SDL_Rect area={12,10,310,64};
                Uint32 pixels[310*64];
                assert(!SDL_RenderReadPixels(r,&area,SDL_PIXELFORMAT_ARGB8888,pixels,310*4));
                for(int i=0;i<310*64;++i) sampled+=(pixels[i]&0xffffff)==0xffcf4c;
                assert(sampled>50);
                fprintf(stderr,"Nano ARM64 preview passed (%d gold pixels)\n",sampled);
            }
            if(++presents==18) { ++stage; presents=0; key(SDLK_TAB); }
        }
    }
    present(r);
}
