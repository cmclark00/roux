/* Emergency exit independent of the Android menu. No grab, no hot loop. */
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char **argv) {
    int pid=argc==2 ? atoi(argv[1]) : 0;
    if(pid<2)return 1;
    char path[64],name[128];
    for(int i=0;i<64;i++){
        snprintf(path,sizeof(path),"/dev/input/event%d",i);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd<0)continue;
        if(ioctl(fd,EVIOCGNAME(sizeof(name)),name)<0||strcmp(name,"muOS-Keys")){
            close(fd);continue;
        }
        int held=0;
        struct pollfd p={fd,POLLIN,0};
        struct input_event e;
        while(1){
            int r=poll(&p,1,held==3 ? 1800 : -1);
            if(!r){
                fprintf(stderr,"rgds: emergency exit\n");
                kill(pid,SIGTERM);
                sleep(2);
                if(getppid()!=1)kill(pid,SIGKILL);
                return 0;
            }
            if(r<0 || !(p.revents&POLLIN))return 1;
            while(read(fd,&e,sizeof e)==sizeof e){
                if(e.type!=EV_KEY)continue;
                int mask=e.code==BTN_SELECT?1:e.code==BTN_START?2:0;
                if(e.value)held|=mask;else held&=~mask;
            }
        }
    }
    return 1;
}
