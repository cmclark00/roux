#pragma once
// Linux port of GammaOS Nano's DS memory provider (Apache-2.0).
// The descriptor offsets only apply to the exact core checked at installation.
#include "../nano-settings.h"
#include <rc_api_request.h>
#include <rc_client.h>
#include <rc_consoles.h>
#include <rc_hash.h>
#include <rc_error.h>
#include <deque>
#include <fcntl.h>
#include <poll.h>
#include <ctime>
#include <cerrno>
namespace nano {
static uint8_t *ram=nullptr,*tcm=nullptr;
static uint32_t readDS(uint32_t a,uint8_t* out,uint32_t n,rc_client_t*) {
    if(ram && a<0x400000 && n<=0x400000-a) std::memcpy(out,ram+a,n);
    else if(tcm && a>=0x1000000 && a<0x1004000 && n<=0x1004000-a) std::memcpy(out,tcm+a-0x1000000,n);
    else return 0;
    return n;
}
static bool readyMemory(void* core) {
    Dl_info lib{};
    if(!dladdr(dlsym(core,"JNI_OnLoad"),&lib) || !lib.dli_fbase) return false;
    auto base=(uintptr_t)lib.dli_fbase;
    uintptr_t ctx=0;
    std::memcpy(&ctx,(void*)(base+0x14c000),sizeof(ctx));
    if(ctx!=base+0x14d000) return false;
    std::memcpy(&ram,(void*)(ctx+0x35d9930),sizeof(ram));
    std::memcpy(&tcm,(void*)(ctx+0x35d9948),sizeof(tcm));
    return ram!=nullptr;
}
struct Pending {
    std::string bytes;
    rc_client_server_callback_t callback;
    void* data;
};
static std::deque<Pending> queue;
static size_t written=0;
static std::string incoming;
static int fd=-1;
static rc_client_t* client=nullptr;
static std::string status="Signed out",romPath,warning,issue,syncError;
static char hash[33]{};
// rc_client_game.h reserves this range for server notices, including
// incompatible hashes, opted-out sets and emulator support warnings.
constexpr uint32_t firstWarning=101000001;
static unsigned gameAwards=0;
static std::deque<Notice> notices;
static void notify(const std::string& text,NoticeKind kind=info) {
    Notice n;
    n.kind=kind;
    size_t count=std::min(text.size(),sizeof(n.text)-1);
    while(count && (text[count]&0xc0)==0x80) --count;
    memcpy(n.text,text.data(),count);
    if(kind==progress && !notices.empty() && notices.back().kind==progress) notices.back()=n;
    else notices.push_back(n);
}
static bool busy=false,active=false;
static int generation=0;
static const char *tokenPath=getenv("DIJON_RA_VOLATILE") ? nullptr : "/var/lib/rgds-nano/session";
static void server(const rc_api_request_t* q,rc_client_server_callback_t cb,void* data,rc_client_t*) {
    Wire wire{(uint32_t)strlen(q->url),q->post_data?(uint32_t)strlen(q->post_data):0};
    std::string bytes((char*)&wire,sizeof(wire));
    bytes+=q->url;
    if(q->post_data) bytes+=q->post_data;
    queue.push_back({std::move(bytes),cb,data});
}
static void complete(int code,const char* body,size_t length) {
    auto p=std::move(queue.front());
    queue.pop_front();
    rc_api_server_response_t response{body,length,code};
    p.callback(&response,p.data);
    incoming.clear(); written=0;
}
// All client callbacks and memory reads are serialised on the frame thread.
// Nonblocking transfers keep DNS, TLS and server latency out of the frame loop.
static void pump() {
    if(queue.empty()) return;
    auto& req=queue.front().bytes;
    if(written<req.size()) {
        auto n=send(fd,req.data()+written,req.size()-written,MSG_DONTWAIT|MSG_NOSIGNAL);
        if(n>0) written+=n;
        else if(!n || (errno!=EAGAIN && errno!=EINTR)) complete(-2,"",0);
        return;
    }
    char buf[32768];
    auto n=recv(fd,buf,sizeof(buf),MSG_DONTWAIT);
    if(n<=0) {
        if(!n || (errno!=EAGAIN && errno!=EINTR)) complete(-2,"",0);
        return;
    }
    incoming.append(buf,n);
    if(incoming.size()<sizeof(Result)) return;
    Result result;
    memcpy(&result,incoming.data(),sizeof(result));
    if(result.size>maxBody) { complete(-1,"",0); return; }
    if(incoming.size()==sizeof(result)+result.size)
        complete(result.status,incoming.c_str()+sizeof(result),result.size);
}
static void event(const rc_client_event_t* e,rc_client_t*) {
    if(e->type==RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED ||
       e->type==RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW ||
       e->type==RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE) {
        auto* a=e->achievement;
        if(!a || a->id>=firstWarning) return; // Already shown when the set loads.
        if(e->type==RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED)
            notify("Unlocked  •  "+std::to_string(a->points)+" pts\n"+a->title,unlock);
        else if(*a->measured_progress)
            notify(std::string(a->measured_progress)+"  •  "+a->title,progress);
    }
    if(e->type==RC_CLIENT_EVENT_GAME_COMPLETED && gameAwards) notify("All achievements unlocked!",unlock);
    if(e->type==RC_CLIENT_EVENT_SERVER_ERROR) notify(syncError="RetroAchievements sync failed");
    if(e->type==RC_CLIENT_EVENT_DISCONNECTED) notify(syncError="Offline • Unlock pending");
    if(e->type==RC_CLIENT_EVENT_RECONNECTED) {syncError.clear();notify("RetroAchievements reconnected");}
}
static void loaded(int result,const char*,rc_client_t* c,void* id) {
    if((intptr_t)id!=generation) return;
    busy=false;
    auto* game=rc_client_get_game_info(c);
    active=result==RC_OK && game && game->id;
    status=active?game->title:result==RC_NO_GAME_LOADED || (game && !game->id)?"No matching game":"Game unavailable";
    if(active) {
        auto* list=rc_client_create_achievement_list(c,RC_CLIENT_ACHIEVEMENT_CATEGORY_PROMOTED,
            RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
        if(list) {
            for(unsigned b=0;b<list->num_buckets;b++) {
                const auto& bucket=list->buckets[b];
                for(unsigned i=0;i<bucket.num_achievements;i++) {
                    auto* a=bucket.achievements[i];
                    if(a->id<firstWarning) ++gameAwards;
                    else if(strncmp(a->title,"Warning: ",9)==0) warning=a->title+9;
                    else issue=a->title;
                }
            }
            rc_client_destroy_achievement_list(list);
        }
        if(!gameAwards) status=issue.empty()?"No game achievements returned":issue;
    }
    auto line=gameAwards?"Softcore  •  "+std::to_string(gameAwards)+" achievements":"RetroAchievements";
    notify(line+"\n"+status);
    if(!warning.empty()) notify("RetroAchievements  •  "+warning);
}
static bool storeToken(const rc_client_user_t* u) {
    if(!u || !u->username || !u->token || !*u->token) return false;
    if(!tokenPath) return true;
    mkdir("/var/lib/rgds-nano",0700);
    std::string tmp=std::string(tokenPath)+".new";
    int f=open(tmp.c_str(),O_CREAT|O_TRUNC|O_WRONLY|O_NOFOLLOW,0600);
    if(f<0) return false;
    std::string value=std::string(u->username)+"\n"+u->token+"\n";
    bool ok=write(f,value.data(),value.size())==(ssize_t)value.size() && !fsync(f);
    close(f);
    if(ok && !rename(tmp.c_str(),tokenPath)) return true;
    unlink(tmp.c_str()); return false;
}
static void logged(int result,const char*,rc_client_t* c,void* id) {
    if((intptr_t)id!=generation) return;
    busy=false;
    if(result!=RC_OK) { status="Login failed. Check Wi-Fi, clock or account."; notify(status);return; }
    auto* u=rc_client_get_user_info(c);
    if(!storeToken(u)) notify("Login active for this session only");
    if(!rc_hash_generate_from_file(hash,RC_CONSOLE_NINTENDO_DS,romPath.c_str())) {
        status="Could not identify this cartridge"; return;
    }
    status="Loading achievements…"; busy=true;
    rc_client_begin_load_game(c,hash,loaded,id);
}
static void signIn(const char* user,const char* value,bool token) {
    if(!client || busy || !*user || !*value) return;
    busy=true; status="Signing in…";
    auto id=(void*)(intptr_t)++generation;
    if(token) rc_client_begin_login_with_token(client,user,value,logged,id);
    else rc_client_begin_login_with_password(client,user,value,logged,id);
}
static void signOut() {
    ++generation;
    busy=active=false;
    if(client) rc_client_logout(client);
    if(tokenPath) unlink(tokenPath);
    status="Signed out"; notices.clear(); warning.clear(); issue.clear(); syncError.clear();
    gameAwards=0; *hash=0;
}
static void initRA(void* core,const char* rom) {
    auto* socket=getenv("DIJON_RA_FD");
    if(!socket) {status="Network bridge unavailable";return;}
    fd=atoi(socket);
    if(!readyMemory(core)) {status="DS memory unavailable";return;}
    romPath=rom;
    client=rc_client_create(readDS,server);
    if(!client) {status="Client unavailable";return;}
    rc_client_set_hardcore_enabled(client,0);
    rc_client_set_event_handler(client,event);
    FILE* f=tokenPath?fopen(tokenPath,"r"):nullptr;
    if(f) {
        char user[128]{},token[256]{};
        if(fgets(user,sizeof(user),f) && fgets(token,sizeof(token),f)) {
            user[strcspn(user,"\r\n")]=0;
            token[strcspn(token,"\r\n")]=0;
            signIn(user,token,true);
        }
        fclose(f);
    }
}
static void tick(bool playing) {
    if(!client) return;
    pump();
    if(active && playing) rc_client_do_frame(client);
    else if(busy || active || !queue.empty()) rc_client_idle(client);
}
static void summary(Response& out,int idx=-1) {
    snprintf(out.status,sizeof(out.status),"%s",syncError.empty()?status.c_str():syncError.c_str());
    snprintf(out.hash,sizeof(out.hash),"%s",hash);
    snprintf(out.warning,sizeof(out.warning),"%s",warning.c_str());
    snprintf(out.issue,sizeof(out.issue),"%s",issue.c_str());
    out.busy=busy;
    if(!client) {out.logged=-1;return;}
    if(auto* u=rc_client_get_user_info(client)) {
        out.logged=1;
        snprintf(out.user,sizeof(out.user),"%s",u->display_name?u->display_name:u->username);
    }
    if(!active) return;
    auto *list=rc_client_create_achievement_list(client,RC_CLIENT_ACHIEVEMENT_CATEGORY_PROMOTED,
        RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    if(!list) return;
    for(unsigned b=0;b<list->num_buckets;b++) {
        const auto& bucket=list->buckets[b];
        for(unsigned i=0;i<bucket.num_achievements;i++) {
            auto* a=bucket.achievements[i];
            if(a->id>=firstWarning) continue;
            if(a->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED) out.earned++;
            if(out.awards++==idx) {
                out.enabled=a->state==RC_CLIENT_ACHIEVEMENT_STATE_DISABLED?2:
                    a->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED;
                snprintf(out.title,sizeof(out.title),"%s",a->title);
                snprintf(out.detail,sizeof(out.detail),"%u pts  %s  %s",a->points,a->measured_progress,a->description);
            }
        }
    }
    rc_client_destroy_achievement_list(list);
}
}
