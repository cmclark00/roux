#pragma once
#include <algorithm>
#include <SDL.h>
#include <SDL_ttf.h>
#include <string>

inline void drawText(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                     int x, int y, SDL_Color color, int limit = 600) {
    if (text.empty()) return;
    SDL_Surface* surface=TTF_RenderUTF8_Blended(font,text.c_str(),color);
    if (!surface) return;
    SDL_Texture* texture=SDL_CreateTextureFromSurface(renderer,surface);
    SDL_Rect area{0,0,std::min(limit,surface->w),surface->h}, dst{x,y,area.w,area.h};
    if (texture) SDL_RenderCopy(renderer,texture,&area,&dst);
    SDL_DestroyTexture(texture);
    SDL_FreeSurface(surface);
}
