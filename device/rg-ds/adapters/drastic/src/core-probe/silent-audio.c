// OpenSL endpoint for one emulation session. A live player consumes output
// buffers through SDL. The headless probe and microphone endpoint stay silent.
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include "output-audio.h"
#include <stddef.h>

static SLresult realize(SLObjectItf self, SLboolean async) {
    return async ? SL_RESULT_FEATURE_UNSUPPORTED : SL_RESULT_SUCCESS;
}
static void destroy(SLObjectItf self) {}
static SLresult play(SLPlayItf self, SLuint32 state) { return dijon_audio_state(state); }
static SLresult record(SLRecordItf self, SLuint32 state) { return SL_RESULT_SUCCESS; }
static SLresult volume(SLVolumeItf self, SLmillibel level) { return SL_RESULT_SUCCESS; }
static const struct SLBufferQueueItf_ *queue_ptr, *recorder_queue_ptr;
static SLresult enqueue(SLBufferQueueItf self, const void *buffer, SLuint32 bytes) {
    return self==&queue_ptr ? dijon_audio_enqueue(self,buffer,bytes) : SL_RESULT_SUCCESS;
}
static SLresult clear(SLBufferQueueItf self) {
    return self==&queue_ptr ? dijon_audio_clear() : SL_RESULT_SUCCESS;
}
static SLresult queue_state(SLBufferQueueItf self, SLBufferQueueState *out) {
    *out = (SLBufferQueueState){0};
    if (self==&queue_ptr) dijon_audio_query(out);
    return SL_RESULT_SUCCESS;
}
static SLresult register_callback(SLBufferQueueItf self, slBufferQueueCallback fn, void *context) {
    if (self==&queue_ptr) dijon_audio_callback(self,fn,context);
    return SL_RESULT_SUCCESS;
}
static SLresult interface(SLObjectItf self, SLInterfaceID id, void *out);
static const struct SLObjectItf_ objects = {.Realize=realize,.GetInterface=interface,.Destroy=destroy};
static const struct SLObjectItf_ *engine = &objects, *player = &objects, *recorder = &objects, *mix = &objects;
static SLresult create_player(SLEngineItf self, SLObjectItf *out, SLDataSource *source,
        SLDataSink *sink, SLuint32 n, const SLInterfaceID *ids, const SLboolean *required) {
    SLresult result=dijon_audio_format(source->pFormat);
    if (result==SL_RESULT_SUCCESS) *out=&player;
    return result;
}
static SLresult create_recorder(SLEngineItf self, SLObjectItf *out, SLDataSource *source,
        SLDataSink *sink, SLuint32 n, const SLInterfaceID *ids, const SLboolean *required) {
    *out = &recorder; return SL_RESULT_SUCCESS;
}
static SLresult create_mix(SLEngineItf self, SLObjectItf *out, SLuint32 n,
        const SLInterfaceID *ids, const SLboolean *required) {
    *out = &mix; return SL_RESULT_SUCCESS;
}
static const struct SLEngineItf_ engine_api = {
    .CreateAudioPlayer=create_player,.CreateAudioRecorder=create_recorder,.CreateOutputMix=create_mix};
static const struct SLPlayItf_ play_api = {.SetPlayState=play};
static const struct SLRecordItf_ record_api = {.SetRecordState=record};
static const struct SLVolumeItf_ volume_api = {.SetVolumeLevel=volume};
static const struct SLBufferQueueItf_ queue_api = {
    .Enqueue=enqueue,.Clear=clear,.GetState=queue_state,.RegisterCallback=register_callback};
static const struct SLEngineItf_ *engine_ptr = &engine_api;
static const struct SLPlayItf_ *play_ptr = &play_api;
static const struct SLRecordItf_ *record_ptr = &record_api;
static const struct SLVolumeItf_ *volume_ptr = &volume_api;
static const struct SLBufferQueueItf_ *queue_ptr = &queue_api;
static const struct SLBufferQueueItf_ *recorder_queue_ptr = &queue_api;

static SLresult interface(SLObjectItf self, SLInterfaceID id, void *out) {
    if (self == &engine && id == SL_IID_ENGINE) *(SLEngineItf*)out = &engine_ptr;
    else if (self == &player && id == SL_IID_PLAY) *(SLPlayItf*)out = &play_ptr;
    else if (self == &player && id == SL_IID_VOLUME) *(SLVolumeItf*)out = &volume_ptr;
    else if (self == &recorder && id == SL_IID_RECORD) *(SLRecordItf*)out = &record_ptr;
    else if ((self == &player || self == &recorder) &&
             (id == SL_IID_BUFFERQUEUE || id == SL_IID_ANDROIDSIMPLEBUFFERQUEUE))
        *(SLBufferQueueItf*)out = self==&player ? &queue_ptr : &recorder_queue_ptr;
    else return SL_RESULT_FEATURE_UNSUPPORTED;
    return SL_RESULT_SUCCESS;
}
SLresult slCreateEngine(SLObjectItf *out, SLuint32 count, const SLEngineOption *options,
                        SLuint32 n, const SLInterfaceID *ids, const SLboolean *required) {
    *out = &engine; return SL_RESULT_SUCCESS;
}
