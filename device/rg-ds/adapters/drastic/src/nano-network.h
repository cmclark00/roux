#pragma once
#include "nano-settings.h"
#include <atomic>
#include <thread>
#include <curl/curl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include <cerrno>
// A dedicated connection keeps credentials off the command line, out of logs and
// off the removable ROM volume. Only the official HTTPS API can receive a request.
class NanoNetwork {
    int fd[2]{-1,-1};
    std::atomic<bool> done{false};
    std::thread worker;
    bool transfer(void* data,size_t size,bool out=false) {
        char* p=(char*)data;
        while(size) {
            ssize_t n=out?send(fd[0],p,size,MSG_NOSIGNAL):recv(fd[0],p,size,0);
            if(n<0 && errno==EINTR) continue;
            if(n<=0) return false;
            p+=n; size-=n;
        }
        return true;
    }
    static size_t collect(char* data,size_t a,size_t b,void* ctx) {
        auto& s=*static_cast<std::string*>(ctx);
        if(a*b>nano::maxBody-s.size()) return 0;
        s.append(data,a*b); return a*b;
    }
    static int cancel(void* ctx,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
        return static_cast<NanoNetwork*>(ctx)->done.load();
    }
    void run() {
        nano::Wire msg;
        while(transfer(&msg,sizeof(msg)) && msg.url<=8192 && msg.post<=65536) {
            std::string url(msg.url,0),body(msg.post,0),response;
            if(!transfer(url.data(),msg.url)||!transfer(body.data(),msg.post)) break;
            long status=-2;
            if(url.rfind("https://retroachievements.org/",0)==0) {
                if(auto* c=curl_easy_init()) {
                    curl_easy_setopt(c,CURLOPT_URL,url.c_str());
                    // Keep our own product identity. Version follows the pinned build-nano-probe.sh.
                    curl_easy_setopt(c,CURLOPT_USERAGENT,"dijonDS/0.8.0 (Linux; RG DS; DraStic Nano) rcheevos/12.5");
                    curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
                    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,8L);
                    curl_easy_setopt(c,CURLOPT_TIMEOUT,22L);
                    curl_easy_setopt(c,CURLOPT_CAINFO,"/etc/ssl/certs/ca-certificates.crt");
                    curl_easy_setopt(c,CURLOPT_ACCEPT_ENCODING,"");
                    curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
                    curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,cancel);
                    curl_easy_setopt(c,CURLOPT_XFERINFODATA,this);
                    if(msg.post) curl_easy_setopt(c,CURLOPT_POSTFIELDS,body.c_str());
                    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,collect);
                    curl_easy_setopt(c,CURLOPT_WRITEDATA,&response);
                    if(curl_easy_perform(c)==CURLE_OK) curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
                    else response.clear();
                    curl_easy_cleanup(c);
                }
            }
            nano::Result result{(int)status,(uint32_t)response.size()};
            if(!transfer(&result,sizeof(result),true)||!transfer(response.data(),response.size(),true)) break;
        }
    }
public:
    void prepare(posix_spawn_file_actions_t& a) {
        if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fd) ||
           posix_spawn_file_actions_adddup2(&a,fd[1],fd[1])) throw std::runtime_error("RA socket");
        setenv("DIJON_RA_FD",std::to_string(fd[1]).c_str(),1);
    }
    void start() {
        unsetenv("DIJON_RA_FD"); close(fd[1]); fd[1]=-1;
        worker=std::thread([this]{run();});
    }
    ~NanoNetwork() {
        done=true;
        if(fd[0]>=0) shutdown(fd[0],SHUT_RDWR);
        if(worker.joinable()) worker.join();
        for(int f:fd) if(f>=0) close(f);
    }
};
