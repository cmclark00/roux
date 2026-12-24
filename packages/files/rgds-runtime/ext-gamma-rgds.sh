#!/bin/sh
. /opt/muos/script/var/launch.sh
export DIJON_PLAYER_BUNDLE=/usr/lib/dijonds
export DIJON_GAME_DATA=/mnt/mmc/MUOS/save/gamma-rgds
SDL_GAMECONTROLLERCONFIG='060000006d750000043500006f730000,muOS-Keys,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,guide:b10,leftstick:b11,rightstick:b12,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,platform:Linux,'
export SDL_GAMECONTROLLERCONFIG
SET_VAR system foreground_process gamma-rgds
exec /usr/bin/gamma-rgds "$FILE"
