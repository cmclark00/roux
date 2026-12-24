#include <stdio.h>
#include <stdarg.h>
int __android_log_vprint(int level, const char *tag,const char *fmt,va_list ap){
    if(level<3)return 0;
    fprintf(stderr,"%s: ",tag);
    int n=vfprintf(stderr,fmt,ap);
    fputc('\n',stderr);
    return n;
}
int __android_log_print(int level,const char *tag,const char *fmt,...){
    va_list ap;va_start(ap,fmt);int n=__android_log_vprint(level,tag,fmt,ap);va_end(ap);return n;
}
int __android_log_write(int level,const char *tag,const char *msg){return __android_log_print(level,tag,"%s",msg);}
