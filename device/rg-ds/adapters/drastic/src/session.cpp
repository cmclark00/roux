#include "session.h"
#include "session-audio.h"
#include "panels.h"
#include "session-protocol.h"
#include "frame-report.h"
#include "ui-text.h"
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <memory>
#include <poll.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef DIJON_NANO
#include "nano-network.h"
#include "nano-menu.h"
#include "nano-popups.h"
#endif
extern char** environ;
namespace {
using Clock = std::chrono::steady_clock;
constexpr int logicalWidth = 640, panelHeight = 480, lowerY = 488;

void systemError(const char* what, int error = errno) {
    throw std::runtime_error(std::string(what) + ": " + std::strerror(error));
}

struct Connection {
#ifdef DIJON_NANO
    NanoNetwork network;
#endif
    int channel[2]{-1,-1};
    int audio[2]{-1,-1};
    int memory = -1;
    dijon::Screens* screens = nullptr;
    pid_t child = -1;

    void start(const std::filesystem::path& program, const std::filesystem::path& rom) {
        if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, channel)) systemError("socketpair");
        if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, audio)) systemError("audio socketpair");
        memory = memfd_create("dijon-screens", MFD_CLOEXEC);
        if (memory < 0 || ftruncate(memory, sizeof(dijon::Screens))) systemError("screen storage");
        auto mapping = mmap(nullptr,sizeof(dijon::Screens),PROT_READ,MAP_SHARED,memory,0);
        if (mapping == MAP_FAILED) systemError("screen mapping");
        screens = static_cast<dijon::Screens*>(mapping);

        const auto socketArg = std::to_string(channel[1]);
        const auto memoryArg = std::to_string(memory);
        const auto audioArg = std::to_string(audio[1]);
        const char* args[]{program.c_str(),rom.c_str(),socketArg.c_str(),memoryArg.c_str(),audioArg.c_str(),nullptr};
        posix_spawn_file_actions_t actions;
        int err = posix_spawn_file_actions_init(&actions);
        if (err) systemError("spawn setup",err);
        // dup2 to the same descriptor clears CLOEXEC in the child file actions.
        err = posix_spawn_file_actions_adddup2(&actions,channel[1],channel[1]);
        if (!err) err = posix_spawn_file_actions_adddup2(&actions,memory,memory);
        if (!err) err = posix_spawn_file_actions_adddup2(&actions,audio[1],audio[1]);
#ifdef DIJON_NANO
        network.prepare(actions);
#endif
        pid_t started = -1;
        if (!err) err = posix_spawn(&started,program.c_str(),&actions,nullptr,
                                    const_cast<char* const*>(args),environ);
        posix_spawn_file_actions_destroy(&actions);
        if (err) systemError("start player",err);
        child = started;
#ifdef DIJON_NANO
        network.start();
#endif
        close(channel[1]);
        channel[1] = -1;
        close(audio[1]); audio[1]=-1;
    }

    std::string stop() {
        if (channel[0] >= 0) {
            // EOF also wakes a worker waiting for its next input packet.
            shutdown(channel[0],SHUT_WR);
        }
        if (child <= 0) return {};
        const auto deadline = Clock::now() + std::chrono::seconds(3);
        int status = 0;
        while (Clock::now() < deadline) {
            pid_t result = waitpid(child,&status,WNOHANG);
            if (result == child) {
                child = -1;
                if (WIFSIGNALED(status)) return "Player stopped by signal "+std::to_string(WTERMSIG(status));
                if (WIFEXITED(status) && WEXITSTATUS(status)) return "Player exit code "+std::to_string(WEXITSTATUS(status));
                return {};
            }
            if (result < 0 && errno != EINTR) { child = -1; return std::string("Wait for player: ")+std::strerror(errno); }
            SDL_Delay(10);
        }
        kill(child,SIGKILL);
        while (waitpid(child,&status,0) < 0 && errno == EINTR) {}
        child = -1;
        return "Player timed out during exit.";
    }
    ~Connection() {
        if (child > 0) stop();
        for (int fd : channel) if (fd >= 0) close(fd);
        for (int fd : audio) if (fd >= 0) close(fd);
        if (screens) munmap(screens,sizeof(dijon::Screens));
        if (memory >= 0) close(memory);
    }
};

constexpr std::array<SDL_Keycode,12> keys{SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,
    SDLK_z,SDLK_x,SDLK_a,SDLK_s,SDLK_q,SDLK_w,SDLK_RETURN,SDLK_BACKSPACE};
constexpr std::array<SDL_GameControllerButton,12> buttons{
    SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_BACK};

struct Controls {
    bool fast=false;
    unsigned keyMask = 0, padMask = 0, pressed = 0;
    bool pen = false, tapped = false, menu = false;
    int touch = 0;
    template<class T>
    void button(const std::array<T,12>& mapping, T code, bool down, unsigned& mask) {
        for (unsigned i = 0; i < mapping.size(); ++i) {
            if (mapping[i] != code) continue;
            const unsigned bit = 1u << i;
            if (down) { mask |= bit; pressed |= bit; }
            else mask &= ~bit;
            break;
        }
    }
    void pointer(int x, int y, bool down) {
        pen = down && x >= 0 && x < logicalWidth && y >= lowerY && y < lowerY + panelHeight;
        if (pen) touch = ((x * dijon::dsWidth / logicalWidth) << 16) |
                          ((y - lowerY) * dijon::dsHeight / panelHeight);
    }
    dijon::Reply next() {
        const auto mask = keyMask | padMask | pressed | ((pen || tapped) ? 0x80000000u : 0);
        pressed = 0;
        tapped = false;
        auto action=menu ? dijon::Action::openMenu : dijon::Action::advance;
        menu=false;
        return {action,static_cast<std::int32_t>(mask),touch};
    }
};

bool eventInput(const SDL_Event& e, Controls& input, SDL_GameController*& controller, SessionResult& result) {
    switch (e.type) {
#ifdef DIJON_NANO
    case SDL_CONTROLLERAXISMOTION:
        if(controller && e.caxis.axis==SDL_CONTROLLER_AXIS_TRIGGERRIGHT &&
           e.caxis.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)))
            input.fast=e.caxis.value>16000;
        break;
#endif
    case SDL_QUIT: result.closeHome = true; return false;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) input = {};
        break;
    case SDL_KEYDOWN: case SDL_KEYUP:
        if (e.key.repeat) break;
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) return false;
        if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_TAB || e.key.keysym.sym == SDLK_MENU))
            input.menu=true;
        input.button(keys,e.key.keysym.sym,e.type == SDL_KEYDOWN,input.keyMask);
        break;
    case SDL_CONTROLLERDEVICEADDED:
        if (!controller) controller = SDL_GameControllerOpen(e.cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        if (controller && !SDL_GameControllerGetAttached(controller)) {
            SDL_GameControllerClose(controller); controller = nullptr;
            input.padMask = 0; input.pressed = 0;
            input.fast=false;
        }
        break;
    case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP:
        if (!controller || e.cbutton.which != SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller))) break;
        if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) input.menu=true;
        input.button(buttons,static_cast<SDL_GameControllerButton>(e.cbutton.button),
                     e.type == SDL_CONTROLLERBUTTONDOWN,input.padMask);
#ifdef DIJON_NANO
        if((input.padMask&0xc00)==0xc00) input.menu=true;
#endif
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT) {
            if (e.button.y>=0 && e.button.y<panelHeight && e.button.clicks==2) input.menu=true;
            input.pointer(e.button.x,e.button.y,true);
            input.tapped |= input.pen;
        }
        break;
    case SDL_MOUSEMOTION:
        if (e.motion.state & SDL_BUTTON_LMASK) input.pointer(e.motion.x,e.motion.y,true);
        break;
    case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) input.pen = false;
        break;
    }
    return true;
}

dijon::Reply quickMenu(SDL_Renderer* r, TTF_Font* font, SDL_Texture* frame, unsigned used,
                       int& slot, int socket, SDL_GameController*& pad, SessionResult& result, TwoPanels* panels) {
    constexpr std::array<const char*,4> labels{"Resume","Save state","Load state","Return to library"};
    int selection=0;
    bool dirty=true;
    for (;;) {
        bool occupied=(used & (1u<<slot))!=0;
        if (dirty) {
            SDL_SetRenderDrawColor(r,20,22,20,255);
            SDL_RenderClear(r);
            SDL_Rect source{0,0,dijon::dsWidth,dijon::dsHeight}, upper{0,0,logicalWidth,panelHeight};
            SDL_RenderCopy(r,frame,&source,&upper);
            SDL_Rect bottom{0,lowerY,logicalWidth,panelHeight};
            SDL_SetRenderDrawColor(r,248,248,239,255); SDL_RenderFillRect(r,&bottom);
            const SDL_Color ink{40,43,39,255}, muted{100,105,97,255};
            drawText(r,font,"Paused",34,lowerY+28,ink);
            drawText(r,font,"<   Slot "+std::to_string(slot+1)+"   >",400,lowerY+28,ink);
            for (int i=0;i<4;++i) {
                int y=lowerY+101+70*i;
                if (i==selection) {
                    SDL_Rect bar{32,y,576,58};
                    SDL_SetRenderDrawColor(r,240,191,64,255); SDL_RenderFillRect(r,&bar);
                }
                drawText(r,font,labels[i],52,y+13,i==2 && !occupied ? muted : ink);
            }
            drawText(r,font,occupied ? "State stored in this slot" : "Empty slot",32,lowerY+418,muted);
            SDL_RenderPresent(r);
            if (panels) panels->presentUi();
            dirty=false;
        }
        SDL_Event e{};
        if (!SDL_WaitEventTimeout(&e,500)) {
            pollfd item{socket,0,0};
            if (poll(&item,1,0)>0) throw std::runtime_error("Player closed while paused");
            continue;
        }
        SDL_Keycode key=0;
        if (panels) panels->translate(e);
        if (e.type==SDL_QUIT) { result.closeHome=true; return {dijon::Action::quit}; }
        if (e.type==SDL_WINDOWEVENT) { dirty=true; continue; }
        if (e.type==SDL_CONTROLLERDEVICEADDED && !pad) pad=SDL_GameControllerOpen(e.cdevice.which);
        if (e.type==SDL_CONTROLLERDEVICEREMOVED && pad && !SDL_GameControllerGetAttached(pad)) {
            SDL_GameControllerClose(pad); pad=nullptr;
        }
        if (e.type==SDL_KEYDOWN && !e.key.repeat) key=e.key.keysym.sym;
        if (e.type==SDL_CONTROLLERBUTTONDOWN && pad &&
            e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
            switch(e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_A: key=SDLK_RETURN; break;
            case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_GUIDE: key=SDLK_ESCAPE; break;
            case SDL_CONTROLLER_BUTTON_DPAD_UP: key=SDLK_UP; break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: key=SDLK_DOWN; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: key=SDLK_LEFT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: key=SDLK_RIGHT; break;
            }
        }
        if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
            int y=e.button.y-lowerY;
            if (y>=20 && y<75 && e.button.x>=395 && e.button.x<=600)
                key=e.button.x<488 ? SDLK_LEFT : SDLK_RIGHT;
            if (e.button.x>=32 && e.button.x<608 && y>=101 && y<381 && (y-101)%70<58) {
                selection=(y-101)/70; key=SDLK_RETURN;
            }
        }
        dirty=key!=0;
        if (key==SDLK_TAB || key==SDLK_ESCAPE) return {};
        if (key==SDLK_UP) selection=std::max(0,selection-1);
        if (key==SDLK_DOWN) selection=std::min(3,selection+1);
        if (key==SDLK_LEFT) slot=(slot+8)%9;
        if (key==SDLK_RIGHT) slot=(slot+1)%9;
        if (key==SDLK_RETURN) {
            if (selection==0) return {};
            if (selection==1) return {dijon::Action::save,0,0,slot};
            if (selection==2 && occupied) return {dijon::Action::load,0,0,slot};
            if (selection==3) return {dijon::Action::quit};
        }
    }
}
}

SessionResult playSession(SDL_Renderer* renderer, TTF_Font* font, SDL_GameController*& controller,
                          const std::filesystem::path& program, const std::filesystem::path& rom, TwoPanels* panels) try {
    SessionResult result;
    FrameReport timings;
    Connection link;
    link.start(program,rom);
    if (!(SDL_WasInit(SDL_INIT_AUDIO)&SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO)<0)
        std::fprintf(stderr,"dijon: audio initialization: %s\n",SDL_GetError());
    SessionAudio audio(link.audio[0]);
    using Texture = std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    Texture tex(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,
                                  dijon::dsWidth,2*dijon::dsHeight),SDL_DestroyTexture);
    if (!tex) throw std::runtime_error(SDL_GetError());
    SDL_SetTextureBlendMode(tex.get(),SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer,20,22,20,255);
    SDL_RenderClear(renderer); SDL_RenderPresent(renderer);
    if (panels) panels->presentUi();
    bool playing = true;
    int slot=0;
    Controls controls;
#ifdef DIJON_NANO
    nano::Settings prefs;
    bool first=true;
    Uint32 fpsStart=SDL_GetTicks(),fpsFrames=0;
    std::string fps;
    nano::Popups popups;
#endif
    auto deadline = Clock::now() + std::chrono::seconds(30);
    while (playing) {
        SDL_Event e;
        while (playing && SDL_PollEvent(&e)) {
            if (panels) panels->translate(e);
#ifdef DIJON_NANO
            if(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP || e.type==SDL_MOUSEMOTION) {
                auto& x=e.type==SDL_MOUSEMOTION?e.motion.x:e.button.x;
                auto& y=e.type==SDL_MOUSEMOTION?e.motion.y:e.button.y;
                if(prefs.swap) y+=y<panelHeight?lowerY:-lowerY;
                if(y>=lowerY && prefs.scale) {
                    int w=prefs.scale==1?512:256,h=w*3/4;
                    x-=(640-w)/2;y-=lowerY+(480-h)/2;
                    if(x<0 || x>=w || y<0 || y>=h) {x=-1;y=-1;}
                    else {x=x*640/w;y=lowerY+y*480/h;}
                }
            }
#endif
            playing = eventInput(e,controls,controller,result);
        }
        if (!playing) break;
        pollfd item{link.channel[0],POLLIN,0};
        int n = poll(&item,1,12);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) systemError("poll player");
        if (!n) {
            if (Clock::now() >= deadline) throw std::runtime_error("Player timed out waiting for a frame");
            continue;
        }
        dijon::MenuInfo message{};
#ifdef DIJON_NANO
        nano::Notice notification;
        auto bytes=recv(item.fd,&notification,sizeof(notification),MSG_TRUNC);
        if(bytes==sizeof(notification) && notification.tag==nano::toast) {
            notification.text[sizeof(notification.text)-1]=0;
            popups.push(notification,prefs.popups);
            continue;
        }
        message.tag=notification.tag;
        if(bytes==sizeof(message)) std::memcpy(&message.usedSlots,notification.text,4);
#else
        auto bytes=recv(item.fd,&message,sizeof(message),MSG_TRUNC);
#endif
        if (bytes==sizeof(message) && message.tag==dijon::paused) {
            timings.pause();
            controls={};
            if (panels && SDL_UpdateTexture(tex.get(),nullptr,link.screens,dijon::dsWidth*4)<0)
                throw std::runtime_error(SDL_GetError());
            auto reply=quickMenu(renderer,font,tex.get(),message.usedSlots,slot,item.fd,controller,result,panels);
            if (send(item.fd,&reply,sizeof(reply),MSG_NOSIGNAL)!=sizeof(reply)) systemError("resume player");
            playing=reply.action!=dijon::Action::quit;
            deadline=Clock::now()+std::chrono::seconds(10);
            continue;
        }
        if (bytes!=sizeof(dijon::ready) || message.tag!=dijon::ready) {
            if (bytes<0) systemError("Receive player frame");
            const auto why=link.stop();
            throw std::runtime_error(why.empty() ? "Player closed its frame connection" : why);
        }
        if (!result.played) std::fprintf(stderr,"dijon: received first DS frame\n");
        result.played=true;
#ifdef DIJON_NANO
        if(first) {
            dijon::Reply init{dijon::Action::nanoInit};
            if(send(item.fd,&init,sizeof(init),MSG_NOSIGNAL)!=sizeof(init) ||
                recv(item.fd,&prefs,sizeof(prefs),MSG_TRUNC)!=sizeof(prefs) || !prefs.valid())
                throw std::runtime_error("Nano settings handshake failed");
            first=false;
            if(panels) panels->configure(prefs.swap,prefs.filter,prefs.scale);
        }
#endif
        if (panels) panels->uploadGame(*link.screens);
        else if (SDL_UpdateTexture(tex.get(),nullptr,link.screens,dijon::dsWidth*4) < 0)
            throw std::runtime_error(SDL_GetError());
        auto input = controls.next();
#ifdef DIJON_NANO
        unsigned mask=static_cast<unsigned>(input.buttons)&0x80000000u;
        for(int bit=0;bit<12;bit++) if(input.buttons&(1<<prefs.mapping[bit])) mask|=1u<<bit;
        input.buttons=static_cast<int32_t>(mask);
        input.slot=controls.fast && prefs.boost;
        if(input.action==dijon::Action::openMenu) {
            input.action=dijon::Action::nanoMenu;
            timings.pause();
            if(SDL_UpdateTexture(tex.get(),nullptr,link.screens,dijon::dsWidth*4)<0) throw std::runtime_error(SDL_GetError());
            if(send(item.fd,&input,sizeof(input),MSG_NOSIGNAL)!=sizeof(input)) systemError("Pause Nano");
            nano::OverlayMenu menu(renderer,font,tex.get(),panels,controller,item.fd,prefs,result.restart,rom.stem().string());
            menu.run();
            popups.changeMode(prefs.popups);
            if(menu.preview) popups.preview();
            controls={};
            if(menu.finished && menu.closing) {playing=false;continue;}
            if(panels) panels->configure(prefs.swap,prefs.filter,prefs.scale);
            fpsStart=SDL_GetTicks();fpsFrames=0;
            deadline=Clock::now()+std::chrono::seconds(10);
            continue;
        }
        if(panels) {
            Uint32 now=SDL_GetTicks();
            ++fpsFrames;
            if(now-fpsStart>=1000) {
                fps=std::to_string(1000*fpsFrames/(now-fpsStart))+" FPS";
                fpsStart=now;fpsFrames=0;
            }
            const auto& toast=popups.current(now);
            panels->setNotice(font,toast.empty()?(input.slot?"Fast forward":prefs.showFps?fps:""):toast);
        }
#endif
        if (send(item.fd,&input,sizeof(input),MSG_NOSIGNAL) != sizeof(input)) systemError("send input");
        deadline = Clock::now() + std::chrono::seconds(10);
        if (panels) { panels->presentGame(); timings.presented(); continue; }
        SDL_SetRenderDrawColor(renderer,20,22,20,255);
        SDL_RenderClear(renderer);
        for (int panel=0; panel<2; ++panel) {
            SDL_Rect src{0,panel*dijon::dsHeight,dijon::dsWidth,dijon::dsHeight};
            SDL_Rect dest{0,panel*lowerY,logicalWidth,panelHeight};
            if (SDL_RenderCopy(renderer,tex.get(),&src,&dest) < 0) throw std::runtime_error(SDL_GetError());
        }
        SDL_RenderPresent(renderer);
        timings.presented();
    }
    result.notice=link.stop();
    if (result.notice.empty() && !result.played) result.notice="Session closed before the first frame.";
    return result;
} catch (const std::exception& e) {
    return {false,e.what()};
}
