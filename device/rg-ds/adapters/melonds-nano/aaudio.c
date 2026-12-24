/* Nano requests an Android callback stream. Feed Linux aplay through a private
 * FIFO. The reader supplies backpressure and the existing PipeWire route. */
#include <aaudio/AAudio.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
enum { BURST=240, RATE=48000 };
struct AAudioStreamBuilderStruct {
    int rate,channels,format,dir;
    AAudioStream_dataCallback cb;
    void *ctx;
};
struct AAudioStreamStruct {
    AAudioStreamBuilder b;
    int fd,size,active;
    atomic_int state;
    pthread_t thread;
};
aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **b) {
    *b=calloc(1,sizeof(**b));
    return *b ? AAUDIO_OK : AAUDIO_ERROR_NO_MEMORY;
}
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder *b){free(b);return AAUDIO_OK;}
#define OPTION(name,body) void AAudioStreamBuilder_set##name(AAudioStreamBuilder *b,int32_t v){body;}
OPTION(ChannelCount,b->channels=v)
OPTION(SampleRate,b->rate=v)
OPTION(Direction,b->dir=v)
OPTION(Format,b->format=v)
OPTION(Usage,)
OPTION(InputPreset,)
OPTION(SharingMode,)
OPTION(ContentType,)
OPTION(PerformanceMode,)
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder *b,AAudioStream_errorCallback cb,void *ctx){}
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *b,AAudioStream_dataCallback cb,void *ctx){
    b->cb=cb;b->ctx=ctx;
}
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *b,AAudioStream **out){
    *out=NULL;
    if (b->dir!=AAUDIO_DIRECTION_OUTPUT || !b->cb || b->channels>2 || b->channels<0 ||
        (b->format && b->format!=AAUDIO_FORMAT_PCM_I16 && b->format!=AAUDIO_FORMAT_PCM_FLOAT))
        return AAUDIO_ERROR_UNAVAILABLE;
    if(!b->rate)b->rate=RATE;
    if(!b->channels)b->channels=2;
    if(!b->format)b->format=AAUDIO_FORMAT_PCM_I16;
    if(b->rate<8000||b->rate>192000)return AAUDIO_ERROR_INVALID_RATE;
    const char *name=getenv("RGDS_PCM");
    if(!name)return AAUDIO_ERROR_UNAVAILABLE;
    int fd=-1;
    for(int i=0;i<50;i++){
        fd=open(name,O_WRONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd>=0||errno!=ENXIO)break;
        usleep(10000);
    }
    if(fd<0)return AAUDIO_ERROR_UNAVAILABLE;
    fcntl(fd,F_SETPIPE_SZ,4096);
    AAudioStream *s=calloc(1,sizeof(*s));
    if(!s){close(fd);return AAUDIO_ERROR_NO_MEMORY;}
    s->b=*b;s->fd=fd;s->size=2*BURST;
    atomic_init(&s->state,AAUDIO_STREAM_STATE_OPEN);
    fprintf(stderr,"rgds: PCM %d Hz %d channels format %d\n",b->rate,b->channels,b->format);
    *out=s;
    return AAUDIO_OK;
}
static void *deliver(void *p){
    AAudioStream *s=p;
    AAudioStreamBuilder *b=&s->b;
    sigset_t sig;sigemptyset(&sig);sigaddset(&sig,SIGPIPE);pthread_sigmask(SIG_BLOCK,&sig,NULL);
    union { float f[2*BURST]; int16_t i[2*BURST]; } raw;
    int16_t pcm[12*BURST];
    int phase=0;
    while(atomic_load(&s->state)==AAUDIO_STREAM_STATE_STARTED){
        if(b->cb(s,b->ctx,&raw,BURST)!=AAUDIO_CALLBACK_RESULT_CONTINUE)break;
        int n=0;
        for(;phase<BURST*RATE;phase+=b->rate){
            for(int ch=0;ch<2;ch++){
                int j=(phase/RATE)*b->channels+(ch%b->channels);
                pcm[n++]=b->format==AAUDIO_FORMAT_PCM_I16 ? raw.i[j] :
                    (int16_t)(32767.f*fminf(1.f,fmaxf(-1.f,raw.f[j])));
            }
        }
        phase-=BURST*RATE;
        for(int i=0;i<n*2 && atomic_load(&s->state)==AAUDIO_STREAM_STATE_STARTED;){
            ssize_t k=write(s->fd,((char *)pcm)+i,n*2-i);
            if(k>0)i+=k;
            else if(k<0 && (errno==EAGAIN || errno==EINTR)){
                struct pollfd fd={s->fd,POLLOUT,0};
                poll(&fd,1,20);
            } else goto done;
        }
    }
done:
    atomic_store(&s->state,AAUDIO_STREAM_STATE_STOPPED);
    return NULL;
}
aaudio_result_t AAudioStream_requestStop(AAudioStream *s){
    if(s->active){
        atomic_store(&s->state,AAUDIO_STREAM_STATE_STOPPING);
        pthread_join(s->thread,NULL);
        s->active=0;
    }
    atomic_store(&s->state,AAUDIO_STREAM_STATE_STOPPED);
    return AAUDIO_OK;
}
aaudio_result_t AAudioStream_requestStart(AAudioStream *s){
    if(s->active)AAudioStream_requestStop(s);
    atomic_store(&s->state,AAUDIO_STREAM_STATE_STARTED);
    if(pthread_create(&s->thread,NULL,deliver,s)){
        atomic_store(&s->state,AAUDIO_STREAM_STATE_STOPPED);
        return AAUDIO_ERROR_UNAVAILABLE;
    }
    s->active=1;
    return AAUDIO_OK;
}
aaudio_result_t AAudioStream_close(AAudioStream *s){
    AAudioStream_requestStop(s);close(s->fd);free(s);return AAUDIO_OK;
}
#define GET(name,result) int32_t AAudioStream_get##name(AAudioStream *s){return result;}
GET(SampleRate,s->b.rate)
GET(ChannelCount,s->b.channels)
GET(Format,s->b.format)
GET(FramesPerBurst,BURST)
GET(PerformanceMode,AAUDIO_PERFORMANCE_MODE_NONE)
GET(SharingMode,AAUDIO_SHARING_MODE_SHARED)
GET(BufferSizeInFrames,s->size)
GET(BufferCapacityInFrames,4*BURST)
GET(XRunCount,0)
aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *s,int32_t n){
    return s->size=n<BURST?BURST:(n>4*BURST?4*BURST:n);
}
aaudio_result_t AAudioStream_waitForStateChange(AAudioStream *s,aaudio_stream_state_t in,aaudio_stream_state_t *next,int64_t timeout){
    *next=atomic_load(&s->state);
    return in==*next ? AAUDIO_ERROR_TIMEOUT : AAUDIO_OK;
}
aaudio_result_t AAudioStream_getTimestamp(AAudioStream *s,clockid_t clk,int64_t *frame,int64_t *ns){
    return AAUDIO_ERROR_UNIMPLEMENTED;
}
const char *AAudio_convertResultToText(aaudio_result_t r){return r?"RG DS audio unavailable":"OK";}
