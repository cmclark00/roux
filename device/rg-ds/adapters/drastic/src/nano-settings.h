#pragma once
#include <cstdint>
#include <cstring>
namespace nano {
// Fixed-width ABI shared between the Linux SDL host and the Bionic player.
// DraStic Nano port, based on GammaOS DrasticPrefs.cpp (Apache 2.0).
struct Settings {
    uint32_t version=0x4e414e32;
    uint8_t swap=0,filter=0,scale=0,showFps=0,frameskipType=0,frameskipValue=0,frameskipSafe=0;
    uint8_t threaded3d=0,disableEdge=0,workers=3,volume=100,mute=0;
    uint8_t language=1,colour=1,month=1,day=1,slot2Type=0,rtcSystemTime=1;
    uint8_t mapping[12]={0,1,2,3,4,5,6,7,8,9,10,11};
    char nick[11]="dijonDS";
    uint8_t boost=1,hires=0,popups=2;
    int days() const {
        static const int len[]={31,29,31,30,31,30,31,31,30,31,30,31};
        return month>=1 && month<=12 ? len[month-1] : 0;
    }
    bool valid() const {
        unsigned seen=0;
        for(auto m:mapping) {if(m>=12) return false; seen|=1u<<m;}
        return seen==4095 && version==0x4e414e32 && !nick[10] && *nick && language<6 && colour<16 && boost<2
            && day && day<=days() && slot2Type<6 && workers>=1 && workers<=4 && volume<=100
            && scale<3 && frameskipType<2 && frameskipValue<=9 && filter<4 && swap<2 && showFps<2
            && hires<2 && popups<3
            && threaded3d<2 && disableEdge<2 && rtcSystemTime<2 && frameskipSafe<2 && mute<2;
    }
    int firmware() const { return day<<24 | (month-1)<<16 | colour<<8 | language; }
    int64_t config() const {
        return (1LL<<50) | frameskipValue | (frameskipType<<5) | (workers<<16) |
            (int64_t(threaded3d)<<28) | (1LL<<31) | (int64_t(rtcSystemTime)<<39) |
            (int64_t(disableEdge)<<40) | (int64_t(hires)<<41) | (int64_t(slot2Type)<<43) | (int64_t(frameskipSafe)<<47);
    }
};
static_assert(sizeof(Settings)==48);
constexpr int64_t bootMask=(15LL<<16)|(15LL<<43)|(1LL<<39)|(1LL<<41);
enum Command : uint32_t { query, commit, login, logout, achievement, cheat, toggle, addCode, undo, resume, save, load, exitGame };
struct Request {
    Command op=query;
    int32_t index=0;
    Settings settings{};
    char text[128]{},secret[512]{};
};
struct Response {
    Settings settings{};
    int32_t ok=1,slots=0,undoable=0,logged=0,busy=0,awards=0,earned=0,cheats=0,enabled=0;
    char status[104]{},user[80]{},title[128]{},detail[320]{};
    char hash[36]{},warning[128]{},issue[128]{};
};
constexpr uint32_t toast=0x544f4153;
enum NoticeKind : uint32_t { info,unlock,progress };
struct Notice { uint32_t tag=toast; char text[128]{}; NoticeKind kind=info; };
struct Wire { uint32_t url=0,post=0; };
struct Result { int32_t status=0; uint32_t size=0; };
constexpr size_t maxBody=12*1024*1024;
}
