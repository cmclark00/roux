#pragma once
#include "nano-ra.h"
namespace nano {
static Settings prefs;
static std::string file;
static void readSettings(const char* dir) {
    file=std::string(dir)+"/nano-v2.bin";
    FILE* f=fopen(file.c_str(),"rb");
    bool legacy=!f && errno==ENOENT;
    if(legacy) f=fopen((std::string(dir)+"/nano-v1.bin").c_str(),"rb");
    if(!f) return;
    Settings tmp;
    if(fread(&tmp,sizeof(tmp),1,f)==1 && fgetc(f)==EOF && !ferror(f)) {
        // The final two bytes of v1 were uninitialized alignment padding.
        if(legacy && tmp.version==0x4e414e31 && tmp.filter<2) {
            tmp.version=Settings{}.version;
            tmp.hires=0; tmp.popups=2;
        }
        if(tmp.valid()) prefs=tmp;
    }
    fclose(f);
}
static bool writeSettings(const Settings& conf) {
    if(!conf.valid()) return false;
    if(!memcmp(&prefs,&conf,sizeof(prefs))) return true;
    auto tmp=file+".new";
    FILE* f=fopen(tmp.c_str(),"wb");
    if(!f) return false;
    bool ok=fwrite(&conf,sizeof(conf),1,f)==1 && !fflush(f) && !fsync(fileno(f));
    if(fclose(f) || !ok || rename(tmp.c_str(),file.c_str())) {unlink(tmp.c_str());return false;}
    prefs=conf;
    return true;
}
#define JNI_FN(name,ret,...) symbol<ret(*)(JNIEnv*,jclass,##__VA_ARGS__)>(core,"Java_com_dsemu_drastic_DraSticJNI_" #name)
static int cheatCount(void* core,JNIEnv* env,jclass cls,bool custom) {
    int n=custom?JNI_FN(getCustomCheatCount,int)(env,cls):JNI_FN(getCheatCount,int)(env,cls);
    return n>=0 && n<65536?n:0;
}
static void cheats(void* core,JNIEnv* env,jclass cls,const Request& q,Response& out) {
    int count=cheatCount(core,env,cls,false);
    out.cheats=count+cheatCount(core,env,cls,true);
    if(q.op==addCode) {
        size_t n=strlen(q.secret);
        if(!n || n%16 || strspn(q.secret,"0123456789abcdefABCDEF")!=n || !*q.text) { out.ok=0;return; }
        std::vector<jint> words;
        for(size_t i=0;i<n;i+=8) words.push_back(strtoul(std::string(q.secret+i,8).c_str(),nullptr,16));
        jintArray a=jni::allocIntArray(words.size());
        env->SetIntArrayRegion(a,0,words.size(),words.data());
        JNI_FN(addCustomCheat,int,jstring,jintArray,int,jboolean)(env,cls,env->NewStringUTF(q.text),a,words.size(),0);
        JNI_FN(updateCheats,void,jboolean)(env,cls,1);
        int after=count+cheatCount(core,env,cls,true);
        out.ok=after>out.cheats; out.cheats=after;
    }
    if((q.op!=cheat && q.op!=toggle) || q.index<0 || q.index>=out.cheats) return;
    bool custom=q.index>=count;
    int i=custom?q.index-count:q.index;
    jbyteArray a=custom?JNI_FN(getCustomCheatName,jbyteArray,int)(env,cls,i):JNI_FN(getCheatName,jbyteArray,int)(env,cls,i);
    if(a) {
        auto* data=jni::getByteArrayData(a);
        int len=jni::getByteArrayLength(a);
        if(data && len>0) snprintf(out.title,sizeof(out.title),"%.*s",len,(const char*)data);
    }
    out.enabled=custom?JNI_FN(getCustomCheatEnabled,jboolean,int)(env,cls,i):JNI_FN(getCheatEnabled,jboolean,int)(env,cls,i);
    if(q.op==toggle) {
        if(custom) JNI_FN(setCustomCheatEnabled,void,int,jboolean)(env,cls,i,!out.enabled);
        else JNI_FN(setCheatEnabled,void,int,jboolean)(env,cls,i,!out.enabled);
        JNI_FN(updateCheats,void,jboolean)(env,cls,1);
        out.enabled=!out.enabled;
    }
}
static bool menu(void* core,JNIEnv* env,jclass cls,int channel,const std::string& prefix,dijon::Reply& reply,jlong boot) {
    auto exists=[](const std::string& path){struct stat s{};return !stat(path.c_str(),&s) && s.st_size>0;};
    auto slot=[&](int i){return prefix+std::to_string(i)+".dss";};
    const auto original=prefs;
    for(;;) {
        pollfd item{channel,POLLIN,0};
        int n=poll(&item,1,busy || !queue.empty()?20:500);
        if(n<0 && errno==EINTR) continue;
        tick(false);
        if(!n) continue;
        Request q;
        if(n<0 || recv(channel,&q,sizeof(q),MSG_TRUNC)!=sizeof(q)) return false;
        q.text[sizeof(q.text)-1]=q.secret[sizeof(q.secret)-1]=0;
        Response out;
        if(q.op==resume || q.op==save || q.op==load || q.op==exitGame) {
            reply={};
            if(q.op==exitGame) reply.action=dijon::Action::quit;
            else if(q.index>=0 && q.index<9) {
                reply.slot=q.index;
                if(q.op==save) {
                    if(exists(slot(q.index)) && rename(slot(q.index).c_str(),(slot(q.index)+".bak").c_str())) {
                        out.ok=0;
                    } else reply.action=dijon::Action::save;
                }
                if(q.op==load && exists(slot(q.index))) reply.action=dijon::Action::load;
            }
            if(out.ok) {
                if(original.config()!=prefs.config()) {
                    JNI_FN(applyConfig,void,jlong)(env,cls,(prefs.config()&~bootMask)|(boot&bootMask));
                }
                JNI_FN(setAudioVolume,void,int)(env,cls,prefs.mute?0:prefs.volume);
                return true;
            }
            return false;
        }
        if(q.op==commit) out.ok=writeSettings(q.settings);
        if(q.op==login) signIn(q.text,q.secret,false);
        if(q.op==logout) signOut();
        if(q.op==undo && q.index>=0 && q.index<9) {
            auto path=slot(q.index);
            out.ok=!rename((path+".bak").c_str(),path.c_str());
        }
        out.settings=prefs;
        for(int i=0;i<9;i++) {
            if(exists(slot(i))) out.slots|=1<<i;
            if(exists(slot(i)+".bak")) out.undoable|=1<<i;
        }
        summary(out,q.op==achievement?q.index:-1);
        cheats(core,env,cls,q,out);
        if(send(channel,&out,sizeof(out),MSG_NOSIGNAL)!=sizeof(out)) return false;
    }
}
#undef JNI_FN
}
