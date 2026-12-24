#include "panels.h"
#include "nano-upscale.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {
constexpr int width=640,height=480,lower=488;
void check(bool success) {
    if (!success) throw std::runtime_error(std::string("Dual display: ")+SDL_GetError());
}
int displayIndex(const char* overrideValue,const char* connector,int fallback,int count) {
    if (!overrideValue) {
        for (int i=0;i<count;++i) {
            const char* name=SDL_GetDisplayName(i);
            if (name && std::string(name).find(connector)!=std::string::npos) return i;
        }
        return fallback;
    }
    for (int i=0;i<count;++i) {
        const char* name=SDL_GetDisplayName(i);
        if (std::to_string(i)==overrideValue || (name && std::strcmp(name,overrideValue)==0)) return i;
    }
    throw std::runtime_error(std::string("Missing requested display: ")+overrideValue);
}
}
void TwoPanels::open() {
    int count=SDL_GetNumVideoDisplays();
    if (count<2) throw std::runtime_error("Dual mode needs two active display outputs");
    int top=displayIndex(std::getenv("DIJON_TOP_DISPLAY"),"DSI-2",0,count);
    int bottom=displayIndex(std::getenv("DIJON_BOTTOM_DISPLAY"),"DSI-1",top==0 ? 1 : 0,count);
    if (top==bottom) throw std::runtime_error("Top and bottom must use separate display outputs");
    ui.reset(SDL_CreateRGBSurfaceWithFormat(0,width,lower+height,32,SDL_PIXELFORMAT_ARGB8888));
    check(ui!=nullptr);
    for (int i=0;i<2;++i) {
        int index=i==0 ? top : bottom;
        Output& out=outputs[i];
        out.window.reset(SDL_CreateWindow(i==0 ? "dijonDS Upper" : "dijonDS Touch",
            SDL_WINDOWPOS_CENTERED_DISPLAY(index),SDL_WINDOWPOS_CENTERED_DISPLAY(index),width,height,
            SDL_WINDOW_FULLSCREEN_DESKTOP));
        check(out.window!=nullptr);
        out.id=SDL_GetWindowID(out.window.get());
        out.renderer.reset(SDL_CreateRenderer(out.window.get(),-1,0)); check(out.renderer!=nullptr);
        check(SDL_RenderSetLogicalSize(out.renderer.get(),width,height)==0);
        out.uiTexture.reset(SDL_CreateTexture(out.renderer.get(),SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,width,height));
        out.gameTexture.reset(SDL_CreateTexture(out.renderer.get(),SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,dijon::dsWidth,dijon::dsHeight));
        check(out.uiTexture && out.gameTexture);
        SDL_SetTextureBlendMode(out.uiTexture.get(),SDL_BLENDMODE_NONE);
        SDL_SetTextureBlendMode(out.gameTexture.get(),SDL_BLENDMODE_NONE);
        std::fprintf(stderr,"dijon: %s panel requested display %d (%s)\n",i ? "lower" : "upper",
                     index,SDL_GetDisplayName(index));
    }
}

void TwoPanels::presentUi() {
    for (int i=0;i<2;++i) {
        const auto& out=outputs[i];
        const auto* pixels=static_cast<const Uint8*>(ui->pixels)+(i==0 ? 0 : lower)*ui->pitch;
        check(SDL_UpdateTexture(out.uiTexture.get(),nullptr,pixels,ui->pitch)==0);
    }
    present(false);
}
void TwoPanels::uploadGame(const dijon::Screens& screens) {
    for (int i=0;i<2;++i) {
        auto* texture=outputs[i].gameTexture.get();
        auto* pixels=(i==0)!=swapped ? screens.upper : screens.lower;
        if(filter<2) {
            check(SDL_UpdateTexture(texture,nullptr,pixels,dijon::dsWidth*4)==0);
        } else {
            void* dst=nullptr;
            int pitch=0;
            check(SDL_LockTexture(texture,nullptr,&dst,&pitch)==0);
            nano::upscale2x(pixels,static_cast<uint32_t*>(dst),pitch/4,filter==3);
            SDL_UnlockTexture(texture);
        }
    }
}
void TwoPanels::configure(bool swap,int mode,int sizing) {
    swapped=swap;scale=sizing;
    if(scale==2) mode=0;
    for(auto& out:outputs) {
        if((filter>=2)!=(mode>=2)) {
            int factor=mode>=2?2:1;
            out.gameTexture.reset(SDL_CreateTexture(out.renderer.get(),SDL_PIXELFORMAT_ARGB8888,
                SDL_TEXTUREACCESS_STREAMING,dijon::dsWidth*factor,dijon::dsHeight*factor));
            check(out.gameTexture!=nullptr);
            SDL_SetTextureBlendMode(out.gameTexture.get(),SDL_BLENDMODE_NONE);
        }
        SDL_SetTextureScaleMode(out.gameTexture.get(),mode?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
    }
    filter=mode;
}
void TwoPanels::setNotice(TTF_Font* font,const std::string& text) {
    if(notice==text) return;
    notice=text;overlay.reset();
    if(text.empty()) return;
    int w=0;
    TTF_SizeUTF8(font,text.c_str(),&w,nullptr);
    auto* s=TTF_RenderUTF8_Blended_Wrapped(font,text.c_str(),{255,207,76,255},w>606?606:0);
    if(!s) return;
    overlay.reset(SDL_CreateTextureFromSurface(outputs[0].renderer.get(),s));
    badge={16,12,std::min(606,s->w),s->h};
    SDL_FreeSurface(s);
}
void TwoPanels::presentGame() { present(true); }
void TwoPanels::present(bool game) {
    for (const auto& out : outputs) {
        auto* texture=game ? out.gameTexture.get() : out.uiTexture.get();
        auto* renderer=out.renderer.get();
        int w=scale==1?512:256,h=w*3/4;
        SDL_Rect area{(640-w)/2,(480-h)/2,w,h};
        if(game && scale) {SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);}
        check(SDL_RenderCopy(renderer,texture,nullptr,game && scale?&area:nullptr)==0);
        if(game && &out==&outputs[0] && overlay) {
            SDL_Rect bg{8,7,badge.w+16,badge.h+10};
            SDL_SetRenderDrawColor(renderer,16,24,39,255);
            SDL_RenderFillRect(renderer,&bg);
            SDL_Rect src{0,0,badge.w,badge.h};
            SDL_RenderCopy(renderer,overlay.get(),&src,&badge);
        }
        // Present while this renderer's EGL context is current. An immediate
        // renderer can flush the copy before SDL_RenderPresent is called.
        SDL_RenderPresent(out.renderer.get());
    }
}
void TwoPanels::translate(SDL_Event& event) const {
    if (event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEBUTTONUP) {
        if (event.button.windowID==outputs[1].id) event.button.y+=lower;
    } else if (event.type==SDL_MOUSEMOTION && event.motion.windowID==outputs[1].id) {
        event.motion.y+=lower;
    }
}
