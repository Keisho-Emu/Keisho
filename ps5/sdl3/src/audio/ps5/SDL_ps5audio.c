/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2024 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/
/* Altered for SDL3 by the Keisho project, from the ps5-payload-dev SDL2 port
   (https://github.com/ps5-payload-dev/SDL, branch release-2.30.x-ps5). */

#include "SDL_internal.h"

#ifdef SDL_AUDIO_DRIVER_PS5

#include "../SDL_sysaudio.h"

#define PS5_AUDIO_OUT_PORT_TYPE_MAIN          0
#define PS5_AUDIO_OUT_PARAM_FORMAT_S16_MONO   0
#define PS5_AUDIO_OUT_PARAM_FORMAT_S16_STEREO 1
#define PS5_AUDIO_OUT_PARAM_FORMAT_F32_MONO   3
#define PS5_AUDIO_OUT_PARAM_FORMAT_F32_STEREO 4
#define PS5_USER_ID_SYSTEM                    0xFF

int32_t sceAudioOutInit(void);
int32_t sceAudioOutOpen(int32_t user_id, int32_t type, int32_t index,
                        uint32_t len, uint32_t freq, uint32_t param);
int32_t sceAudioOutOutput(int32_t handle, const void *p);
int32_t sceAudioOutClose(int32_t handle);

/* sceAudioOutOutput blocks until the previous buffer has been consumed, and
   SDL3 calls PlayDevice with the device lock held ("PlayDevice SHOULD NOT
   BLOCK"). So PlayDevice only notes the buffer and WaitDevice, called without
   the lock, hands it over. Two buffers alternate: one queued in the hardware,
   one being mixed. */
#define PS5_AUDIO_BUFFERS 2

struct SDL_PrivateAudioData
{
    int32_t handle;
    Uint8 *rawbuf;
    Uint8 *mixbufs[PS5_AUDIO_BUFFERS];
    int next_buffer;
    const Uint8 *pending;
};

/* sceAudioOutOpen takes 256 to 2048 frames, in steps of 256. */
static int PS5AUDIO_FrameCount(int frames)
{
    if (frames >= 2048) {
        return 2048;
    }
    if (frames <= 256) {
        return 256;
    }
    return frames & ~255;
}

static bool PS5AUDIO_OpenDevice(SDL_AudioDevice *device)
{
    device->hidden = (struct SDL_PrivateAudioData *)SDL_calloc(1, sizeof(*device->hidden));
    if (!device->hidden) {
        return false;
    }

    const bool mono = device->spec.channels == 1;
    int param;
    if (SDL_AUDIO_ISFLOAT(device->spec.format)) {
        device->spec.format = SDL_AUDIO_F32LE;
        param = mono ? PS5_AUDIO_OUT_PARAM_FORMAT_F32_MONO : PS5_AUDIO_OUT_PARAM_FORMAT_F32_STEREO;
    } else {
        device->spec.format = SDL_AUDIO_S16LE;
        param = mono ? PS5_AUDIO_OUT_PARAM_FORMAT_S16_MONO : PS5_AUDIO_OUT_PARAM_FORMAT_S16_STEREO;
    }
    device->spec.channels = mono ? 1 : 2;
    device->spec.freq = 48000;
    device->sample_frames = PS5AUDIO_FrameCount(device->sample_frames);
    SDL_UpdatedAudioDeviceFormat(device);

    device->hidden->handle = sceAudioOutOpen(PS5_USER_ID_SYSTEM, PS5_AUDIO_OUT_PORT_TYPE_MAIN, 0,
                                             (uint32_t)device->sample_frames, 48000, (uint32_t)param);
    if (device->hidden->handle < 1) {
        return SDL_SetError("sceAudioOutOpen: 0x%08x", (unsigned)device->hidden->handle);
    }

    device->hidden->rawbuf = (Uint8 *)SDL_aligned_alloc(64, (size_t)device->buffer_size * PS5_AUDIO_BUFFERS);
    if (!device->hidden->rawbuf) {
        return false;
    }
    SDL_memset(device->hidden->rawbuf, device->silence_value, (size_t)device->buffer_size * PS5_AUDIO_BUFFERS);
    for (int i = 0; i < PS5_AUDIO_BUFFERS; i++) {
        device->hidden->mixbufs[i] = device->hidden->rawbuf + (size_t)i * (size_t)device->buffer_size;
    }
    return true;
}

static bool PS5AUDIO_PlayDevice(SDL_AudioDevice *device, const Uint8 *buffer, int buflen)
{
    device->hidden->pending = buffer; /* handed over in WaitDevice */
    return true;
}

static bool PS5AUDIO_WaitDevice(SDL_AudioDevice *device)
{
    const Uint8 *buffer = device->hidden->pending;
    device->hidden->pending = NULL;
    if (!buffer || SDL_GetAtomicInt(&device->shutdown)) {
        return true;
    }
    /* Returns once the previously queued buffer has been consumed. */
    return sceAudioOutOutput(device->hidden->handle, buffer) >= 0;
}

static Uint8 *PS5AUDIO_GetDeviceBuf(SDL_AudioDevice *device, int *buffer_size)
{
    Uint8 *buffer = device->hidden->mixbufs[device->hidden->next_buffer];
    device->hidden->next_buffer = (device->hidden->next_buffer + 1) % PS5_AUDIO_BUFFERS;
    return buffer;
}

static void PS5AUDIO_CloseDevice(SDL_AudioDevice *device)
{
    if (!device->hidden) {
        return;
    }
    if (device->hidden->handle > 0) {
        sceAudioOutOutput(device->hidden->handle, NULL); /* drain */
        sceAudioOutClose(device->hidden->handle);
        device->hidden->handle = -1;
    }
    SDL_aligned_free(device->hidden->rawbuf);
    SDL_free(device->hidden);
    device->hidden = NULL;
}

static bool PS5AUDIO_Init(SDL_AudioDriverImpl *impl)
{
    static bool initialized = false;
    if (!initialized && sceAudioOutInit() != 0) {
        return false;
    }
    initialized = true;

    impl->OpenDevice = PS5AUDIO_OpenDevice;
    impl->PlayDevice = PS5AUDIO_PlayDevice;
    impl->WaitDevice = PS5AUDIO_WaitDevice;
    impl->GetDeviceBuf = PS5AUDIO_GetDeviceBuf;
    impl->CloseDevice = PS5AUDIO_CloseDevice;
    impl->OnlyHasDefaultPlaybackDevice = true;
    return true;
}

AudioBootStrap PS5AUDIO_bootstrap = {
    "ps5", "PS5 audio-out", PS5AUDIO_Init, false, false
};

#endif /* SDL_AUDIO_DRIVER_PS5 */
