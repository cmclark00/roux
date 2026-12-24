#pragma once
// Linux dual-panel adaptation of GammaOS DraStic Nano's OverlayMenu navigation,
// row groups and controls. See third_party/gamma/NOTICE and LICENSE.
#include "nano-settings.h"
#include "ui-text.h"
#include "session.h"
#include "panels.h"
#include <cctype>
#include <poll.h>
#include <array>
#include <vector>
#include <functional>
#include <cmath>
#include <cstdio>
#include <sys/socket.h>
#include <stdexcept>
namespace nano {
struct OverlayMenu {
    SDL_Renderer* r;
    TTF_Font* font;
    SDL_Texture* frame;
    TwoPanels* panels;
    SDL_GameController*& pad;
    int channel;
    Settings& s;
    bool& restart;
    Response state{};
    int section=0,cursor[8]{},slot=0,award=0,code=0,capture=-1,offset=0;
    bool dirty=true,finished=false,closing=false,preview=false;
    std::string hint,game,question,keyboard,buffer,user;
    std::function<void()> confirmed;
    int keyIndex=0,keyPage=0;
    Uint32 nextRefresh=0,repeatAt=0;
    int held=0,repeats=0;
    struct Row {std::string label,value; std::function<void(int)> action;};
    std::vector<Row> rows;
    const SDL_Color ink{244,246,249,255},muted{167,184,207,255},gold{255,204,77,255},dark{16,24,39,255};
    const char* tabs[8]={"General","States","Video","Audio","Controls","System","Cheats","Achievements"};
    const char* names[12]={"Up","Down","Left","Right","A","B","X","Y","L","R","Start","Select"};
    OverlayMenu(SDL_Renderer* renderer,TTF_Font* f,SDL_Texture* tex,TwoPanels* p,SDL_GameController*& controller,
                int fd,Settings& settings,bool& again,std::string title):
        r(renderer),font(f),frame(tex),panels(p),pad(controller),channel(fd),s(settings),restart(again),game(std::move(title)) {}
    bool ask(Command op,int index=0,const std::string& name={},const std::string& secret={}) {
        Request q;
        q.op=op; q.index=index; q.settings=s;
        snprintf(q.text,sizeof(q.text),"%s",name.c_str());
        snprintf(q.secret,sizeof(q.secret),"%s",secret.c_str());
        if(send(channel,&q,sizeof(q),MSG_NOSIGNAL)!=sizeof(q)) throw std::runtime_error("Nano command failed");
        if(op>=resume) {closing=op==exitGame;finished=true;return true;}
        if(recv(channel,&state,sizeof(state),MSG_TRUNC)!=sizeof(state)) throw std::runtime_error("Nano player closed");
        return state.ok;
    }
    void refresh() {
        if(section==7) ask(achievement,award);
        else if(section==6) ask(cheat,code);
        else ask(query);
        nextRefresh=SDL_GetTicks()+650;
    }
    void finish(Command what=resume,int i=0) {
        if(!ask(commit)) {hint="Could not write game settings";restart=false;return;}
        ask(what,i);
    }
    void confirm(std::string text,std::function<void()> action) {
        question=std::move(text);confirmed=std::move(action);held=0;
    }
    void store(int i) {
        if(state.slots&(1<<i)) confirm("Replace state "+std::to_string(i)+"?",[this,i]{finish(save,i);});
        else finish(save,i);
    }
    void restore(int i) {
        if(!(state.slots&(1<<i))) {hint="This slot is empty";return;}
        confirm("Load state "+std::to_string(i)+"?",[this,i]{finish(load,i);});
    }
    static int cycle(int v,int dir,int n) {return (v+(dir<0?-1:1)+n)%n;}
    void row(std::string label,std::string value,std::function<void(int)> act={}) {
        rows.push_back({std::move(label),std::move(value),std::move(act)});
    }
    void action(std::string label,std::function<void()> fn,std::string value={}) {
        row(label,value,[fn](int dir){if(!dir) fn();});
    }
    void change(std::string label,uint8_t& val,int first,int last,std::string value={},bool boot=false) {
        row(label,value.empty()?std::to_string(val):value,[this,&val,first,last,boot](int dir){
            val=first+cycle(val-first,dir,last-first+1);
            s.day=std::min<int>(s.day,s.days());
            if(boot) hint="Applies on game restart";
        });
    }
    void toggleRow(std::string name,uint8_t& flag,bool boot=false) {
        change(name,flag,0,1,flag?"On":"Off",boot);
    }
    void edit(std::string field,std::string value="") {
        keyboard=field;buffer=value;keyIndex=keyPage=held=0;
    }
    void build() {
        rows.clear();
        switch(section) {
        case 0:
            action("Resume",[this]{finish();},"B");
            action("Quick save",[this]{store(0);},"Slot 0");
            action("Quick load",[this]{restore(0);},(state.slots&1)?"Slot 0":"Empty");
            action("Save states",[this]{section=1;refresh();},"9 slots");
            action("RetroAchievements",[this]{section=7;refresh();},state.logged>0?"Softcore":"Account");
            action("Restart game",[this]{confirm("Restart without saving progress?",[this]{restart=true;finish(exitGame);});});
            action("Return to mustardOS",[this]{confirm("Close this game?",[this]{finish(exitGame);});});
            break;
        case 1:
            row("State slot",std::to_string(slot)+" / 8",[this](int d){slot=cycle(slot,d,9);});
            action("Save state",[this]{store(slot);},state.slots&(1<<slot)?"Replace":"Empty");
            action("Load state",[this]{restore(slot);},state.slots&(1<<slot)?"Ready":"Empty");
            if(state.undoable&(1<<slot)) action("Undo last overwrite",[this]{confirm("Restore previous slot contents?",[this]{
                hint=ask(undo,slot)?"Previous state restored":"Restore failed";});});
            for(int i=0;i<9;i++) action("Slot "+std::to_string(i),[this,i]{slot=i;cursor[1]=1;},state.slots&(1<<i)?"Saved":"Empty");
            break;
        case 2: {
            const char* scales[]={"Full","Integer 2×","Native"};
            toggleRow("Swap screens",s.swap);
            change("Screen scaling",s.scale,0,2,scales[s.scale]);
            const char* filters[]={"Nearest","Linear","Sharp 2×","Scale2x"};
            if(s.scale==2) row("Upscaling","Native size");
            else change("Upscaling",s.filter,0,3,filters[s.filter]);
            change("3D resolution",s.hires,0,1,s.hires?"2× internal":"Native",true);
            toggleRow("FPS counter",s.showFps);
            toggleRow("Hold R2 to fast forward",s.boost);
            change("Frame skip mode",s.frameskipType,0,1,s.frameskipType?"Auto":"Fixed");
            change("Frames to skip",s.frameskipValue,0,9);
            toggleRow("Safe frame skip",s.frameskipSafe);
            toggleRow("Threaded 3D",s.threaded3d);
            toggleRow("Disable edge marking",s.disableEdge);
            change("3D workers",s.workers,1,4,"",true);
            break;
        }
        case 3:
            toggleRow("Mute game audio",s.mute);
            row("Game volume",std::to_string(s.volume)+"%",[this](int d){s.volume=std::clamp(s.volume+(d<0?-5:5),0,100);});
            action("Restore audio defaults",[this]{s.volume=100;s.mute=0;});
            break;
        case 4:
            action("Restore button mapping",[this]{for(int i=0;i<12;i++) s.mapping[i]=i;});
            for(int i=0;i<12;i++) action(std::string("DS  ")+names[i],[this,i]{capture=i;held=0;},names[s.mapping[i]]);
            break;
        case 5: {
            const char* langs[]={"Japanese","English","French","German","Italian","Spanish"};
            const char* carts[]={"None","GBA cart","SRAM cart","Rumble","Motion","Homebrew motion"};
            const char* colours[]={"Grey","Brown","Red","Pink","Orange","Yellow","Lime","Green","Dark green","Turquoise","Cyan","Blue","Indigo","Violet","Purple","Magenta"};
            action("Nickname",[this]{edit("Nickname",s.nick);},s.nick);
            change("DS language",s.language,0,5,langs[s.language],true);
            change("Favourite colour",s.colour,0,15,colours[s.colour],true);
            change("Birthday month",s.month,1,12,"",true);
            change("Birthday day",s.day,1,s.days(),"",true);
            change("Slot-2 cartridge",s.slot2Type,0,5,carts[s.slot2Type],true);
            toggleRow("Use system time for RTC",s.rtcSystemTime,true);
            action("Reset game settings",[this]{confirm("Reset this game's settings?",[this]{s=Settings{};hint="Restart for all defaults";});});
            break;
        }
        case 6:
            if(state.cheats) {
                row("Cheat",std::to_string(code+1)+" / "+std::to_string(state.cheats),[this](int d){code=cycle(code,d,state.cheats);refresh();});
                action(state.title,[this]{ask(toggle,code);},state.enabled?"On":"Off");
            } else row("No codes loaded","");
            action("Add Action Replay code",[this]{edit("Cheat name");});
            break;
        case 7: {
            const char* modes[]={"Off","Unlocks only","All"};
            row("RetroAchievements",state.busy?"Connecting…":state.logged>0?"Softcore":"Offline",
                [this](int d){if(!d && !state.busy && !state.logged) edit("Username");});
            change("Popups",s.popups,0,2,modes[s.popups]);
            action("Preview popup",[this]{finish();preview=finished;},"Resume");
            if(state.logged==0 && !state.busy) action("Sign in",[this]{edit("Username");},"A");
            if(state.logged>0) {
                if(state.awards) {
                    row("Progress",std::to_string(state.earned)+" / "+std::to_string(state.awards));
                    row("Browse achievements",std::to_string(award+1)+" / "+std::to_string(state.awards),
                        [this](int d){award=cycle(award,d,state.awards);refresh();});
                    row(state.title,state.enabled==2?"Unavailable":state.enabled?"Earned":"Locked",[this](int d){award=cycle(award,d,state.awards);refresh();});
                } else if(!state.busy) row("Game achievements","None loaded");
                if(*state.issue) row(state.issue,"ROM / set");
                if(*state.warning) row(state.warning,"RA notice");
                if(*state.hash) action("Game hash",[this]{hint=state.hash;},"A  Show");
                action("Sign out",[this]{confirm("Remove the saved login?",[this]{ask(logout);award=0;});},state.user);
            }
            break;
        }
        }
        cursor[section]=std::min(cursor[section],(int)rows.size()-1);
    }
    void box(int x,int y,int w,int h,SDL_Color c) {
        SDL_SetRenderDrawColor(r,c.r,c.g,c.b,255);
        SDL_Rect rect{x,y,w,h};SDL_RenderFillRect(r,&rect);
    }
    void label(const std::string& str,int x,int y,SDL_Color c,int max=596) {
        drawText(r,font,str,x,y,c,max);
    }
    std::string alphabet() const {
        if(keyboard=="Hex code") return "0123456789ABCDEF";
        if(keyPage==2) return "!@#$%^&*()-_=+[]{};:'\".,<>/?\\|`~ ";
        return std::string(keyPage?"ABCDEFGHIJKLMNOPQRSTUVWXYZ":"abcdefghijklmnopqrstuvwxyz")+"0123456789 ._-";
    }
    void type(char c) {
        size_t cap=keyboard=="Nickname"?10:keyboard=="Hex code"?496:keyboard=="Password"?127:63;
        if(c<32 || c>126 || buffer.size()>=cap) return;
        if(keyboard=="Hex code") {
            if(!std::isxdigit((unsigned char)c)) return;
            c=std::toupper((unsigned char)c);
        }
        buffer+=c;
    }
    void submit() {
        if(buffer.empty()) return;
        if(keyboard=="Username" || keyboard=="Cheat name") {
            user=buffer;edit(keyboard=="Username"?"Password":"Hex code");return;
        }
        if(keyboard=="Password") {ask(login,0,user,buffer);user.clear();}
        if(keyboard=="Nickname") {snprintf(s.nick,sizeof(s.nick),"%s",buffer.c_str());hint="Applies on game restart";}
        if(keyboard=="Hex code") {
            if(buffer.size()%16) {hint="Enter complete 16-digit lines";return;}
            bool ok=ask(addCode,0,user,buffer);
            hint=ok?"Added disabled code":"Code rejected";
            if(ok) {code=state.cheats-1;refresh();}
        }
        std::fill(buffer.begin(),buffer.end(),0);buffer.clear();keyboard.clear();
    }
    void draw() {
        build();
        box(0,0,640,968,dark);
        SDL_Rect src{0,(s.swap?192:0),256,192},dst{64,0,512,384};
        SDL_RenderCopy(r,frame,&src,&dst);
        box(0,384,640,96,{25,37,58,255});
        label(section==7?state.status:game,22,395,gold,494);
        auto reading=[](const char* path){
            FILE* f=fopen(path,"r");int v=-1;
            if(f) {if(fscanf(f,"%d",&v)!=1) v=-1;fclose(f);}
            return v;
        };
        int pct=reading("/run/muos/battery/capacity");
        if(pct>=0 && pct<=100) label((reading("/run/muos/battery/charging")==1?"+ ":"")+std::to_string(pct)+"%",530,395,ink);
        std::string help=section==7?(state.awards?state.detail:state.logged>0?
            "Check supported game files on RetroAchievements":"Softcore • Sign in on the handheld"):section==5?
            "Firmware changes apply on restart":section==4?"A  Remap     Guide  Cancel":section==6?
            "Custom codes start disabled":"Settings are saved for this game";
        if(section==2 && cursor[2]==2) {
            const char* tips[]={"Crisp pixels • Lowest cost","Smooth the whole image",
                "Keep sharp pixels with softer edges","Smooth diagonal pixel-art edges"};
            help=s.scale==2?"Choose Full or Integer 2× to upscale":tips[s.filter];
        }
        if(section==2 && cursor[2]==3) help="2× costs more CPU • Restart game to apply";
        if(section==7 && cursor[7]==1) help="All includes game status, progress and unlocks";
        if(section==7 && cursor[7]==2) help="Test on the upper screen • No points awarded";
        if(section==7 && rows[cursor[7]].value=="RA notice") help="Nano supports Softcore only";
        label(hint.empty()?help:hint,22,435,ink);
        int base=488;
        label("DraStic Nano",22,base+15,gold);
        label(std::string("L    ‹   ")+tabs[section]+"   ›    R",262,base+15,ink,362);
        for(int i=0;i<8;i++) box(22+i*75,base+58,70,4,i==section?gold:SDL_Color{53,72,100,255});
        int cur=cursor[section];
        offset=std::clamp(cur-3,0,std::max(0,(int)rows.size()-7));
        for(int i=offset;i<(int)rows.size() && i<offset+7;i++) {
            int y=base+76+(i-offset)*49;
            if(i==cur) box(16,y,608,45,gold);
            auto& row=rows[i];
            int w=0;TTF_SizeUTF8(font,row.value.c_str(),&w,nullptr);
            int split=std::max(365,602-w);
            label(row.label,30,y+9,i==cur?dark:ink,split-45);
            label(row.value,split,y+9,i==cur?dark:muted,608-split);
        }
        label("A  Select     ← →  Adjust     B  Resume",22,base+434,muted);
        label(std::to_string(cur+1)+" / "+std::to_string(rows.size()),536,base+434,muted);
        if(!question.empty() || capture>=0) {
            box(16,base+135,608,158,{38,54,79,255});
            label(capture>=0?"Press a gamepad button":question,36,base+165,gold);
            label(capture>=0?"Guide cancels":"A  Confirm        B  Cancel",36,base+228,ink);
        }
        if(!keyboard.empty()) {
            box(0,base,640,480,dark);
            label(keyboard,24,base+12,gold);
            auto visible=keyboard=="Password"?std::string(buffer.size(),'*'):buffer;
            if(visible.size()>37) visible="…"+visible.substr(visible.size()-36);
            label(visible+"_",24,base+51,ink);
            auto chars=alphabet();
            for(int i=0;i<(int)chars.size();i++) {
                int x=20+i%10*60,y=base+106+i/10*60;
                box(x,y,55,54,i==keyIndex?gold:SDL_Color{38,54,79,255});
                label(chars[i]==' '?"_":chars.substr(i,1),x+19,y+13,i==keyIndex?dark:ink);
            }
            label("L  Case     R  Symbols     X  Delete     B  Cancel",22,base+370,muted);
            label("Start  Submit",22,base+420,gold);
        }
        SDL_RenderPresent(r);if(panels) panels->presentUi();
        dirty=false;
    }
    void press(int k) {
        dirty=true;hint.clear();
        if(!question.empty()) {
            if(k==4 || k==5 || k==12) {
                question.clear();
                if(k==4) confirmed();
                confirmed={};
            }
            return;
        }
        if(capture>=0) {
            if(k>=0 && k<12) {
                auto it=std::find(s.mapping,s.mapping+12,k);
                if(it!=s.mapping+12) std::swap(*it,s.mapping[capture]);
            }
            capture=-1;
            return;
        }
        if(!keyboard.empty()) {
            int n=alphabet().size();
            if(k<4) {
                int delta[]={-10,10,-1,1};
                keyIndex=(keyIndex+delta[k]+n)%n;
            } else if(k==4) type(alphabet()[keyIndex]);
            else if(k==5 || k==12) {std::fill(buffer.begin(),buffer.end(),0);keyboard.clear();buffer.clear();}
            else if(k==6 && !buffer.empty()) buffer.pop_back();
            else if(k==8 || k==9) {keyPage=k==8?(keyPage==1?0:1):(keyPage==2?0:2);keyIndex=0;}
            else if(k==10) submit();
            return;
        }
        if(k==5 || k==12) {finish();return;}
        if(k==8 || k==9) {
            section=cycle(section,k==8?-1:1,8);refresh();return;
        }
        int& cur=cursor[section];
        if(k<=1) cur=cycle(cur,k==0?-1:1,rows.size());
        if(k>=2 && k<=4 && rows[cur].action) rows[cur].action(k==4?0:k==2?-1:1);
    }
    void run() {
        refresh();
        constexpr SDL_Keycode keys[]={SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_RETURN,SDLK_ESCAPE,
            SDLK_BACKSPACE,SDLK_y,SDLK_q,SDLK_w,SDLK_F1,SDLK_SPACE,SDLK_TAB};
        constexpr int buttons[]={11,12,13,14,0,1,2,3,9,10,6,4,5};
        while(!finished) {
            if(dirty) draw();
            SDL_Event e{};
            if(!SDL_WaitEventTimeout(&e,held?16:150)) {
                if(held && SDL_TICKS_PASSED(SDL_GetTicks(),repeatAt)) {
                    press(held-1);
                    repeatAt=SDL_GetTicks()+std::max(50,(int)(200/std::pow(1.4,std::min(6,repeats++))));
                }
                if(state.busy && SDL_TICKS_PASSED(SDL_GetTicks(),nextRefresh)) {refresh();dirty=true;}
                pollfd f{channel,0,0};
                if(poll(&f,1,0)>0) throw std::runtime_error("Game stopped while paused");
                continue;
            }
            if(panels) panels->translate(e);
            if(e.type==SDL_QUIT) {finish(exitGame);continue;}
            if(e.type==SDL_CONTROLLERDEVICEADDED && !pad) pad=SDL_GameControllerOpen(e.cdevice.which);
            if(e.type==SDL_CONTROLLERDEVICEREMOVED && pad && !SDL_GameControllerGetAttached(pad)) {
                SDL_GameControllerClose(pad);pad=nullptr;held=0;
            }
            if(e.type==SDL_WINDOWEVENT) {dirty=true;held=0;}
            if(e.type==SDL_CONTROLLERBUTTONUP || e.type==SDL_KEYUP) {held=0;continue;}
            if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
                int x=e.button.x,y=e.button.y-488;
                if(y<0 || x<0 || x>=640) continue;
                if(!keyboard.empty()) {
                    if(y>=106 && y<346 && x>=20 && x<620) {
                        int i=(y-106)/60*10+(x-20)/60;
                        if(i<(int)alphabet().size()) {keyIndex=i;press(4);}
                    } else if(y>=410) press(10);
                } else if(question.empty() && capture<0) {
                    if(y<65) press(x<320?8:9);
                    else if(y>=76 && y<419) {
                        int i=offset+(y-76)/49;
                        if(i<(int)rows.size()) {cursor[section]=i;press(4);}
                    }
                }
                continue;
            }
            for(int k=0;k<13;k++) {
                if((e.type==SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym==keys[k]) ||
                   (e.type==SDL_CONTROLLERBUTTONDOWN && pad &&
                    e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) &&
                    e.cbutton.button==buttons[k])) {
                    held=k<4?1+k:0;repeatAt=SDL_GetTicks()+300;repeats=0;
                    press(k);break;
                }
            }
        }
    }
};
}
