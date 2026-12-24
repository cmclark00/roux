#include "FakeJNI.h"
#include "../session-protocol.h"
#include "output-audio.h"
#include <algorithm>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace jni = android::fakejni;
constexpr int width = 256, height = 192, pixels = width * height;

template<class Function>
Function symbol(void* handle, const char* name) {
    auto fn = reinterpret_cast<Function>(dlsym(handle, name));
    if (!fn) { std::fprintf(stderr, "%s\n", dlerror()); std::exit(1); }
    return fn;
}

void* library(const std::string& path) {
    void* handle = dlopen(path.c_str(), RTLD_NOW);
    if (!handle) { std::fprintf(stderr, "%s\n", dlerror()); std::exit(1); }
    return handle;
}

void saveFrame(const char* path, const jint* data) {
    FILE* out = std::fopen(path, "wb");
    if (!out) { std::perror(path); std::exit(1); }
    std::fprintf(out, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < pixels; ++i) {
        unsigned color = data[i];
        unsigned char rgb[] = {static_cast<unsigned char>(color >> 16),
            static_cast<unsigned char>(color >> 8), static_cast<unsigned char>(color)};
        if (std::fwrite(rgb, 1, 3, out) != 3) { std::perror(path); std::exit(1); }
    }
    if (std::fclose(out)) { std::perror(path); std::exit(1); }
}

#ifdef DIJON_NANO
#include "nano-bridge.h"
#endif

int main(int argc, char** argv) {
    const bool live = argc == 8 && std::strcmp(argv[4], "--live") == 0;
    if (argc != 4 && !live) {
        std::fprintf(stderr, "usage: probe CORE_DIRECTORY DATA_DIRECTORY ROM [--live SOCKET_FD SCREENS_FD AUDIO_FD]\n");
        return 2;
    }
    int channel = -1;
    dijon::Screens* screens = nullptr;
    if (live) {
        channel = std::atoi(argv[5]);
        int fd = std::atoi(argv[6]);
        struct stat info{};
        if (fstat(fd, &info) || info.st_size != sizeof(dijon::Screens)) return 2;
        void* addr = mmap(nullptr, sizeof(dijon::Screens), PROT_WRITE | PROT_READ, MAP_SHARED, fd, 0);
        if (addr == MAP_FAILED) { std::perror("mmap screens"); return 1; }
        screens = static_cast<dijon::Screens*>(addr);
        close(fd);
        dijon_audio_connect(std::atoi(argv[7]));
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string directory = argv[1];
    library(directory + "/libdrastic_cpu.so");
    void* core = library(directory + "/libdrastic_arm64.so");
    std::puts("Loaded both ARM64 libraries");
    jni::setCacheRoot(argv[2]);
    jni::setDirectUserMode(true);
    JavaVM* vm = jni::init();
    jint version = symbol<jint(*)(JavaVM*,void*)>(core, "JNI_OnLoad")(vm, nullptr);
    std::printf("JNI_OnLoad returned %#x\n", version);
    JNIEnv* env = nullptr;
    if (version != JNI_VERSION_1_6 || vm->GetEnv(reinterpret_cast<void**>(&env), version) != JNI_OK)
        return 1;
    jclass cls = env->FindClass("com/dsemu/drastic/filesystem/NativePathHandle");
    if (!cls) return 1;
    // DraStic packs the threads.cfg worker count into bits 16..19. Zero
    // leaves the polygon layer empty even with native-resolution rendering.
    constexpr jlong rasterizerThreads = 3;
    jlong bits = (1LL << 50) | (1LL << 39) | (rasterizerThreads << 16);
    if (live) bits |= (1LL << 31);
    const char* nickname="dijonDS";
    int firmware=0x01010101, volume=100;
#ifdef DIJON_NANO
    if(live) {
        nano::readSettings(argv[2]);
        bits=nano::prefs.config();
        nickname=nano::prefs.nick;
        firmware=nano::prefs.firmware();
        volume=nano::prefs.mute?0:nano::prefs.volume;
    }
#endif
    #define DS_METHOD(name) "Java_com_dsemu_drastic_DraSticJNI_" name
    symbol<void(*)(JNIEnv*,jclass,jobject,jint,jint)>(core, DS_METHOD("onInit"))(env, cls, nullptr, 109, 27);
    std::puts("onInit returned");
    symbol<void(*)(JNIEnv*,jclass,jlong)>(core, DS_METHOD("applyConfig"))(env, cls, bits);
    if (live) symbol<void(*)(JNIEnv*,jclass,jint)>(core, DS_METHOD("setAudioVolume"))(env,cls,volume);
    symbol<void(*)(JNIEnv*,jclass,jstring,jint)>(core, DS_METHOD("setFirmwareUserdata"))(
        env, cls, env->NewStringUTF(nickname), firmware);
    symbol<void(*)(JNIEnv*,jclass,jint)>(core, DS_METHOD("setAutosaveInterval"))(env, cls, 0);
    symbol<void(*)(JNIEnv*,jclass,jint,jint,jint,jint,jint,jint)>(core, DS_METHOD("fxSetup"))(
        env, cls, width, height, 0, 0, 640, 480);
    auto start = symbol<jboolean(*)(JNIEnv*,jclass,jstring,jint,jlong,jint,jboolean,jlong)>(core, DS_METHOD("startGame"));
    auto wait = symbol<void(*)(JNIEnv*,jclass)>(core, DS_METHOD("waitScreen"));
    auto pull = symbol<void(*)(JNIEnv*,jclass,jintArray,jintArray)>(core, DS_METHOD("getScreenBuffers"));
    auto signal = symbol<void(*)(JNIEnv*,jclass)>(core, DS_METHOD("signalScreen"));
    auto input = symbol<void(*)(JNIEnv*,jclass,jint,jint,jint)>(core, DS_METHOD("updateInput"));
    auto quit = symbol<void(*)(JNIEnv*,jclass)>(core, DS_METHOD("quitSystem"));
    auto pause = symbol<void(*)(JNIEnv*,jclass,jint)>(core, DS_METHOD("pauseSystem"));
    auto save = symbol<jint(*)(JNIEnv*,jclass,jint,jint)>(core, DS_METHOD("saveState"));
    auto load = symbol<jint(*)(JNIEnv*,jclass,jint)>(core, DS_METHOD("loadState"));
    std::string name=argv[3];
    name.erase(0,name.find_last_of('/')+1);
    const auto ext=name.find_last_of('.');
    if (ext!=std::string::npos) name.resize(ext);
    const std::string statePrefix=std::string(argv[2])+"/savestates/"+name+"_";
    auto usedSlots = [&] {
        unsigned mask=0;
        for (int i=0;i<9;++i) {
            struct stat info{};
            if (!stat((statePrefix+std::to_string(i)+".dss").c_str(),&info) && info.st_size>0)
                mask |= 1u << i;
        }
        return mask;
    };
    // The screen handshake grants the producer sole ownership until Ready.
    auto top = jni::allocIntArray(pixels, live ? reinterpret_cast<jint*>(screens->upper) : nullptr);
    auto bottom = jni::allocIntArray(pixels, live ? reinterpret_cast<jint*>(screens->lower) : nullptr);
    auto rom = env->NewStringUTF(argv[3]);
    std::thread([=] {
        std::puts("Entering startGame");
        int result = start(env, cls, rom, -1, bits, 0, JNI_FALSE, -1);
        std::fprintf(stderr, "startGame returned %d\n", result);
    }).detach();
    std::vector<jint> previousTop(live ? 0 : pixels), previousBottom(live ? 0 : pixels);
    int changes = 0;
    for (;;) {
        wait(env, cls);
        pull(env, cls, top, bottom);
#ifdef DIJON_NANO
        static int frames=0;
        if(live && ++frames==1) nano::initRA(core,argv[3]);
        if(live) nano::tick(true);
#endif
        signal(env, cls);
        if (live) {
#ifdef DIJON_NANO
            if(!nano::notices.empty()) {
                const auto& toast=nano::notices.front();
                send(channel,&toast,sizeof(toast),MSG_NOSIGNAL);
                nano::notices.pop_front();
            }
#endif
            dijon::Reply reply;
            bool connected=send(channel, &dijon::ready, sizeof(dijon::ready), MSG_NOSIGNAL) == sizeof(dijon::ready) &&
                           recv(channel, &reply, sizeof(reply), MSG_TRUNC) == sizeof(reply);
#ifdef DIJON_NANO
            if(connected && reply.action==dijon::Action::nanoInit) {
                connected=send(channel,&nano::prefs,sizeof(nano::prefs),MSG_NOSIGNAL)==sizeof(nano::prefs) &&
                    recv(channel,&reply,sizeof(reply),MSG_TRUNC)==sizeof(reply);
            }
            static bool speeding=false;
            const bool fast=connected && reply.action==dijon::Action::advance && reply.slot && nano::prefs.boost;
            if(fast!=speeding) {
                speeding=fast;
                auto settings=nano::prefs;
                constexpr jlong bootMask=nano::bootMask;
                auto current=(settings.config()&~bootMask)|(bits&bootMask);
                if(fast) current|=(1LL<<29)|(5LL<<12);
                symbol<void(*)(JNIEnv*,jclass,jlong)>(core,DS_METHOD("applyConfig"))(env,cls,current);
                symbol<void(*)(JNIEnv*,jclass,jint)>(core,DS_METHOD("setAudioVolume"))(
                    env,cls,fast||settings.mute?0:settings.volume);
            }
            if(connected && reply.action==dijon::Action::nanoMenu) {
                input(env,cls,0,0,0);
                pause(env,cls,1);
                connected=nano::menu(core,env,cls,channel,statePrefix,reply,bits);
                pause(env,cls,0);
                if(connected && reply.action==dijon::Action::save) save(env,cls,reply.slot,1);
                if(connected && reply.action==dijon::Action::load) {
                    load(env,cls,reply.slot);
                    if(nano::client) rc_client_reset(nano::client);
                }
            }
#endif
            if (connected && reply.action==dijon::Action::openMenu) {
                input(env,cls,0,0,0);
                pause(env,cls,1);
                dijon::MenuInfo info{dijon::paused,usedSlots()};
                connected=send(channel,&info,sizeof(info),MSG_NOSIGNAL)==sizeof(info) &&
                          recv(channel,&reply,sizeof(reply),MSG_TRUNC)==sizeof(reply);
                pause(env,cls,0);
                if (connected && reply.slot>=0 && reply.slot<9) {
                    if (reply.action==dijon::Action::save) save(env,cls,reply.slot,1);
                    if (reply.action==dijon::Action::load && (info.usedSlots & (1u<<reply.slot)))
                        load(env,cls,reply.slot);
                }
            }
            if (!connected || reply.action==dijon::Action::quit) {
                input(env, cls, 0, 0, 0);
                quit(env, cls);
                _exit(0);
            }
            input(env, cls, reply.buttons, reply.touch, 0);
            continue;
        }
        const auto* a = jni::getIntArrayData(top);
        const auto* b = jni::getIntArrayData(bottom);
        auto varied = [](const jint* p) {
            return std::any_of(p+1, p+pixels, [p](jint v) { return (v & 0xffffff) != (*p & 0xffffff); });
        };
        if (!varied(a) || !varied(b)) continue;
        if (std::equal(a,a+pixels,previousTop.begin()) || std::equal(b,b+pixels,previousBottom.begin()))
            continue;
        ++changes;
        if (changes == 8) {
            saveFrame("baseline-upper.ppm", a);
            saveFrame("baseline-lower.ppm", b);
        }
        if (changes == 12) input(env, cls, 1 << 4, 0, 0); // A
        if (changes == 17 || changes == 28) input(env, cls, 0, 0, 0);
        if (changes == 22) input(env, cls, INT32_MIN, (96 << 16) | 64, 0);
        if (changes == 40) {
            saveFrame("upper.ppm", a);
            saveFrame("lower.ppm", b);
            std::puts("Captured baseline and post-input screen pairs");
            _exit(0);
        }
        std::copy(a,a+pixels,previousTop.begin());
        std::copy(b,b+pixels,previousBottom.begin());
    }
}
