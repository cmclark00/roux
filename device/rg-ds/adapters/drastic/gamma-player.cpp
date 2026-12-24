#include "panels.h"
#include "session.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <stdexcept>

int main(int argc, char **argv) try {
    if (argc != 2 || !std::filesystem::is_regular_file(argv[1])) {
        std::fprintf(stderr, "Usage: gamma-rgds GAME.nds\n");
        return 2;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
        throw std::runtime_error(SDL_GetError());
    std::atexit(SDL_Quit);
    if (TTF_Init() != 0) throw std::runtime_error(TTF_GetError());
    std::atexit(TTF_Quit);

    TwoPanels panels;
    panels.open();
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> menu(
        SDL_CreateSoftwareRenderer(panels.canvas()), SDL_DestroyRenderer);
    if (!menu) throw std::runtime_error(SDL_GetError());
    const char *fontPath = std::getenv("DIJON_FONT");
    if (!fontPath) fontPath = "/usr/share/fonts/liberation/LiberationSans-Regular.ttf";
    std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)> font(TTF_OpenFont(fontPath, 22), TTF_CloseFont);
    if (!font) throw std::runtime_error(TTF_GetError());

    SDL_GameController *pad = nullptr;
    const char *adapter = std::getenv("DIJON_SESSION");
    SessionResult result;
    do {
        result = playSession(menu.get(), font.get(), pad,
                              adapter ? adapter : "/usr/libexec/dijonds-session",
                              std::filesystem::absolute(argv[1]), &panels);
    } while (result.restart && result.notice.empty());
    if (pad) SDL_GameControllerClose(pad);
    if (!result.notice.empty()) std::fprintf(stderr, "%s\n", result.notice.c_str());
    return result.played && result.notice.empty() ? EXIT_SUCCESS : EXIT_FAILURE;
} catch (const std::exception &error) {
    std::fprintf(stderr, "gamma-rgds: %s\n", error.what());
    return EXIT_FAILURE;
}
