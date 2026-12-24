#pragma once
#include "nano-settings.h"
#include <algorithm>
#include <deque>
#include <string>
namespace nano {
// One clock per visible popup. Never spend an unlock's display time waiting
// behind an earlier message, or let progress updates displace it.
class Popups {
    struct Item { NoticeKind kind; std::string text; };
    std::deque<Item> items;
    uint32_t started=0;
    bool showing=false;
    static bool allowed(NoticeKind kind,int mode) {
        return mode==2 || (mode==1 && kind==unlock);
    }
public:
    void changeMode(int mode) {
        if(!items.empty() && !allowed(items.front().kind,mode)) showing=false;
        items.erase(std::remove_if(items.begin(),items.end(),[mode](const Item& item){
            return !allowed(item.kind,mode);
        }),items.end());
    }
    void push(const Notice& n,int mode) {
        if(!allowed(n.kind,mode)) return;
        if(n.kind==progress) {
            if(!items.empty() && items.front().kind!=progress) return;
            items.clear();
        } else if(!items.empty() && items.front().kind==progress) {
            items.clear(); showing=false;
        }
        if(items.size()>=32 && n.kind!=unlock) return;
        items.push_back({n.kind,n.text});
    }
    void preview() {
        items.push_front({unlock,"Preview  •  5 pts\nAchievement unlocked!"});
        showing=false;
    }
    const std::string& current(uint32_t now) {
        static const std::string empty;
        if(showing && now-started >= (items.front().kind==unlock?4500u:2200u)) {
            items.pop_front();showing=false;
        }
        if(items.empty()) return empty;
        if(!showing) {started=now;showing=true;}
        return items.front().text;
    }
};
}
