#pragma once
#include <SDL.h>
#include <SDL_ttf.h>
#include <string>
#include <array>
#include <memory>
#include "session-protocol.h"

// Two independent SDL outputs for dual-display Linux sessions. The home menu
// redraws into a software canvas on UI changes. Games stream native DS pixels.
class TwoPanels {
public:
    void open();
    SDL_Surface* canvas() const { return ui.get(); }
    void presentUi();
    void uploadGame(const dijon::Screens& screens);
    void presentGame();
    void configure(bool swap,int filter,int scale);
    void setNotice(TTF_Font* font,const std::string& text);
    void translate(SDL_Event& event) const;
private:
    struct Output {
        std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window{nullptr,SDL_DestroyWindow};
        std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer{nullptr,SDL_DestroyRenderer};
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> uiTexture{nullptr,SDL_DestroyTexture};
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> gameTexture{nullptr,SDL_DestroyTexture};
        Uint32 id=0;
    };
    std::array<Output,2> outputs;
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> ui{nullptr,SDL_FreeSurface};
    bool swapped=false;
    int scale=0,filter=0;
    std::string notice;
    SDL_Rect badge{};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> overlay{nullptr,SDL_DestroyTexture};
    void present(bool game);
};
