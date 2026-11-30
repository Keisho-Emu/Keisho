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

#ifndef SDL_ps5video_h_
#define SDL_ps5video_h_

#include "SDL_internal.h"

#include <sys/event.h>

#include "../SDL_sysvideo.h"
#include "SDL_ps5tilemap.h"

/* The video-out buffers the console scans out: two, tiled, 32-bit. */
#define PS5_VIDEO_BUFFERS 2

typedef struct PS5_VideoBuf
{
    void *data;
    uint64_t junk0[3];
} PS5_VideoBuf;

typedef struct PS5_VideoAttr
{
    uint8_t junk0[80];
} PS5_VideoAttr;

typedef struct SDL_VideoData
{
    int handle;
    PS5_VideoBuf vbuf[PS5_VIDEO_BUFFERS];
    struct kevent *evt_queue;
    intptr_t paddr;
    size_t memsize;
    int width;
    int height;
    PS5_Tilemap *tmap;
    Uint64 frame_id;
    int flips_pending;
    int flip_timeouts;
    bool videoout_open;       /* the framebuffer path's VideoOut is set up */
    bool vulkan_owns_display; /* a Vulkan surface exists: RADV drives VideoOut */
} SDL_VideoData;

int sceSystemServiceHideSplashScreen(void);

int sceKernelAllocateMainDirectMemory(size_t, size_t, int, intptr_t *);
int sceKernelMapDirectMemory(void **, size_t, int, int, intptr_t, size_t);
int sceKernelReleaseDirectMemory(intptr_t, size_t);

int sceKernelCreateEqueue(struct kevent **, const char *);
int sceKernelWaitEqueue(struct kevent *, struct kevent *, int, int *, unsigned int *);
int sceKernelDeleteEqueue(struct kevent *);

int sceVideoOutOpen(int, int, int, const void *);
void sceVideoOutClose(int);
int sceVideoOutAddFlipEvent(struct kevent *, int, void *);
int sceVideoOutSetFlipRate(int, int);
int sceVideoOutSubmitFlip(int, int, uint32_t, int64_t);
int sceVideoOutDeleteFlipEvent(struct kevent *, int);
void sceVideoOutSetBufferAttribute2(PS5_VideoAttr *, uint64_t, uint32_t, uint32_t,
                                    uint32_t, uint64_t, uint32_t, uint64_t);
int sceVideoOutRegisterBuffers2(int, int, int, PS5_VideoBuf *, int, PS5_VideoAttr *,
                                int, void *);

#endif /* SDL_ps5video_h_ */
