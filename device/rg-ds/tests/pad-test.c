/* Run with the packaged SDL, an isolated virtual RG DS and a launcher map. */
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
    assert(argc==3);
    assert(SDL_Init(SDL_INIT_GAMECONTROLLER)==0);
    SDL_JoystickGUID real=SDL_JoystickGetGUIDFromString(argv[1]);
    assert(SDL_GameControllerAddMapping(argv[1])>=0);
    char *realmap=SDL_GameControllerMappingForGUID(real);
    assert(realmap && strstr(realmap,"start:b9,"));
    SDL_free(realmap);
    int idx=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,2,13,1);
    assert(idx>=0);
    char row[512];
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(idx),row,33);
    SDL_strlcat(row,argv[1]+32,sizeof row);
    assert(SDL_GameControllerAddMapping(row)>=0);
    SDL_GameController *gc=SDL_GameControllerOpen(idx);
    assert(gc);
    SDL_Joystick *pad=SDL_GameControllerGetJoystick(gc);
    const char *btn[]={"a","b","x","y","leftshoulder","rightshoulder",NULL,NULL,
                       "back","start","guide","leftstick","rightstick"};
    for (int i=0;i<13;i++){
        SDL_JoystickSetVirtualButton(pad,i,1);
        SDL_GameControllerUpdate();
        int j=i<4 && atoi(argv[2]) ? (i^1) : i;
        if(btn[j]){
            int id=SDL_GameControllerGetButtonFromString(btn[j]);
            assert(SDL_GameControllerGetButton(gc,id));
        }else assert(SDL_GameControllerGetAxis(gc,i==6?SDL_CONTROLLER_AXIS_TRIGGERLEFT:SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>0);
        assert(SDL_GameControllerGetButton(gc,SDL_CONTROLLER_BUTTON_START)==(i==9));
        SDL_JoystickSetVirtualButton(pad,i,0);
        SDL_GameControllerUpdate();
    }
    puts("PASS all 13 buttons including both stick clicks");
    SDL_GameControllerClose(gc);
    SDL_Quit();
}
