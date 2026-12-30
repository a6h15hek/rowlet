#pragma once
// The few functions of the echo remover that Rowlet uses. See echo_speex.c
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct SpeexEchoState_ SpeexEchoState;
SpeexEchoState *speex_echo_state_init(int frame_size, int filter_length);     // both in samples
void speex_echo_state_destroy(SpeexEchoState *st);
void speex_echo_cancellation(SpeexEchoState *st, const int16_t *rec, const int16_t *play, int16_t *out);   // microphone, what the speaker played, and what is left
int speex_echo_ctl(SpeexEchoState *st, int request, void *ptr);               // 24: set the sample rate, 27: length of the learned echo, 29: the learned echo itself (int32)
void speex_echo_state_reset(SpeexEchoState *st);
#ifdef __cplusplus
}
#endif
