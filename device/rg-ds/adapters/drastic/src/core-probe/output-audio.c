#include "output-audio.h"
#include "../audio-protocol.h"
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/socket.h>

static int channel = -1;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t epoch = 1, queued = 0, consumed = 0;
static SLBufferQueueItf player_queue;
static slBufferQueueCallback on_consumed;
static void* user_data;

static int packet(struct AudioPacket header, const void* bytes, size_t length) {
    if (channel < 0) return 1;
    struct iovec parts[] = {{&header,sizeof(header)},{(void*)bytes,length}};
    struct msghdr msg = {.msg_iov=parts,.msg_iovlen=length ? 2 : 1};
    ssize_t result;
    do { result=sendmsg(channel,&msg,MSG_NOSIGNAL|MSG_DONTWAIT); } while (result<0 && errno==EINTR);
    return result==(ssize_t)(sizeof(header)+length);
}

static void* completions(void* unused) {
    for (;;) {
        struct AudioPacket message;
        ssize_t length=recv(channel,&message,sizeof(message),MSG_TRUNC);
        if (length<0 && errno==EINTR) continue;
        if (length!=sizeof(message)) return NULL;
        pthread_mutex_lock(&lock);
        slBufferQueueCallback fn=NULL;
        SLBufferQueueItf queue=player_queue;
        void* context=user_data;
        if (message.kind==AUDIO_DONE && message.epoch==epoch && queued) {
            --queued; ++consumed;
            fn=on_consumed;
        }
        pthread_mutex_unlock(&lock);
        if (fn) fn(queue,context);
    }
}

void dijon_audio_connect(int socket) {
    channel=socket;
    pthread_t thread;
    if (pthread_create(&thread,NULL,completions,NULL)==0) pthread_detach(thread);
    else channel=-1;
}

SLresult dijon_audio_format(const SLDataFormat_PCM* f) {
    if (channel<0) return SL_RESULT_SUCCESS;
    if (!f || f->formatType!=SL_DATAFORMAT_PCM || f->bitsPerSample!=16 ||
        f->containerSize!=16 || f->endianness!=SL_BYTEORDER_LITTLEENDIAN ||
        (f->numChannels!=1 && f->numChannels!=2) ||
        f->samplesPerSec<8000000 || f->samplesPerSec>192000000) return SL_RESULT_CONTENT_UNSUPPORTED;
    struct AudioPacket format={AUDIO_FORMAT,epoch,f->samplesPerSec/1000,f->numChannels};
    return packet(format,NULL,0) ? SL_RESULT_SUCCESS : SL_RESULT_RESOURCE_ERROR;
}

SLresult dijon_audio_state(SLuint32 state) {
    struct AudioPacket command={state==SL_PLAYSTATE_PLAYING ? AUDIO_PLAY : AUDIO_PAUSE};
    return packet(command,NULL,0) ? SL_RESULT_SUCCESS : SL_RESULT_RESOURCE_ERROR;
}

SLresult dijon_audio_enqueue(SLBufferQueueItf queue, const void* data, SLuint32 bytes) {
    if (channel<0) return SL_RESULT_SUCCESS;
    if (!data || !bytes || bytes>AUDIO_MAX_BYTES) return SL_RESULT_PARAMETER_INVALID;
    pthread_mutex_lock(&lock);
    struct AudioPacket header={AUDIO_PCM,epoch};
    int ok=packet(header,data,bytes);
    if (ok) ++queued;
    pthread_mutex_unlock(&lock);
    return ok ? SL_RESULT_SUCCESS : SL_RESULT_BUFFER_INSUFFICIENT;
}

SLresult dijon_audio_clear(void) {
    pthread_mutex_lock(&lock);
    struct AudioPacket message={AUDIO_CLEAR,++epoch};
    queued=0; consumed=0;
    int ok=packet(message,NULL,0);
    pthread_mutex_unlock(&lock);
    return ok ? SL_RESULT_SUCCESS : SL_RESULT_RESOURCE_ERROR;
}

void dijon_audio_callback(SLBufferQueueItf queue, slBufferQueueCallback fn, void* context) {
    pthread_mutex_lock(&lock);
    player_queue=queue; on_consumed=fn; user_data=context;
    pthread_mutex_unlock(&lock);
}

void dijon_audio_query(SLBufferQueueState* state) {
    pthread_mutex_lock(&lock);
    state->count=queued; state->playIndex=consumed;
    pthread_mutex_unlock(&lock);
}
