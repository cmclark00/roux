#pragma once
#include <SLES/OpenSLES.h>
#ifdef __cplusplus
extern "C" {
#endif
void dijon_audio_connect(int socket);
SLresult dijon_audio_format(const SLDataFormat_PCM* format);
SLresult dijon_audio_state(SLuint32 state);
SLresult dijon_audio_enqueue(SLBufferQueueItf queue, const void* data, SLuint32 bytes);
SLresult dijon_audio_clear(void);
void dijon_audio_callback(SLBufferQueueItf queue, slBufferQueueCallback callback, void* context);
void dijon_audio_query(SLBufferQueueState* state);
#ifdef __cplusplus
}
#endif
