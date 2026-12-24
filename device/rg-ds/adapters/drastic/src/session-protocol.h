#pragma once
#include <cstdint>

namespace dijon {
constexpr int dsWidth = 256;
constexpr int dsHeight = 192;
constexpr int panelPixels = dsWidth * dsHeight;
struct Screens {
    std::uint32_t upper[panelPixels];
    std::uint32_t lower[panelPixels];
};
// The child owns Screens until it sends Ready. The viewer owns the same
// mapping until it replies. One outstanding frame bounds latency and memory.
constexpr std::uint32_t ready = 0x44534631;
constexpr std::uint32_t paused = 0x44534d31;
struct MenuInfo { std::uint32_t tag = paused, usedSlots = 0; };
enum class Action : std::uint32_t { advance, quit, openMenu, save, load, nanoInit, nanoMenu };
struct Reply {
    Action action = Action::advance;
    std::int32_t buttons = 0;
    std::int32_t touch = 0; // x in the high half, y in the low half
    std::int32_t slot = 0;
};
static_assert(sizeof(Reply) == 16);
static_assert(sizeof(Screens) == 393216);
}
