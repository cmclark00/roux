#pragma once
#include <SDL.h>
#include <SDL_ttf.h>
#include <filesystem>
#include <string>
class TwoPanels;

struct SessionResult {
    bool closeHome = false;
    std::string notice;
    bool played = false;
    bool restart = false;
};

SessionResult playSession(SDL_Renderer* renderer, TTF_Font* font, SDL_GameController*& controller,
                          const std::filesystem::path& program, const std::filesystem::path& rom, TwoPanels* panels);
