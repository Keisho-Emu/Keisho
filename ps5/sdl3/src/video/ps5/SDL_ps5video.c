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
   (https://github.com/ps5-payload-dev/SDL, branch release-2.30.x-ps5).

   Framebuffer-only video driver: the window always covers the display, its
   surface is copied into the tiled video-out buffer and flipped. There is no
   GPU access, so no OpenGL, Vulkan or SDL_Renderer acceleration. */

#include "SDL_internal.h"

#ifdef SDL_VIDEO_DRIVER_PS5

#include <errno.h>
#include <string.h>

#include "../../SDL_properties_c.h"
#include "../../events/SDL_keyboard_c.h"
#include "../../events/SDL_windowevents_c.h"
#include "SDL_ps5video.h"
#include "SDL_ps5vulkan.h"

#define PS5_SURFACE "SDL.internal.window.surface"

/* The video-out buffers hold this layout: R in the low byte, A in the high. */
#define PS5_PIXEL_FORMAT SDL_PIXELFORMAT_ABGR8888

static bool PS5_OpenVideoOut(SDL_VideoData *data);

static void PS5_WaitFlip(SDL_VideoData *data)
{
    struct kevent evt;
    int count = 0;
    while (data->flips_pending > 0) {
        /* Bounded, so a flip event that never arrives costs a frame rather
           than hanging the program. */
        unsigned int timeout_us = 100000;
        const int err = sceKernelWaitEqueue(data->evt_queue, &evt, 1, &count, &timeout_us);
        if (err != 0 || count == 0) {
            data->flip_timeouts++;
            SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO, "ps5: no flip event (0x%08x), %d pending",
                        (unsigned)err, data->flips_pending);
            data->flips_pending = 0;
            break;
        }
        data->flips_pending--;
    }
}

static bool PS5_CreateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window,
                                        SDL_PixelFormat *format, void **pixels, int *pitch)
{
    SDL_VideoData *data = _this->internal;
    if (!PS5_OpenVideoOut(data)) {
        return false;
    }
    SDL_Surface *surface = SDL_CreateSurface(data->width, data->height, PS5_PIXEL_FORMAT);
    if (!surface) {
        return false;
    }
    SDL_SetSurfaceProperty(SDL_GetWindowProperties(window), PS5_SURFACE, surface);
    *format = PS5_PIXEL_FORMAT;
    *pixels = surface->pixels;
    *pitch = surface->pitch;
    return true;
}

static bool PS5_UpdateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window,
                                        const SDL_Rect *rects, int numrects)
{
    SDL_VideoData *data = _this->internal;
    SDL_Surface *surface = (SDL_Surface *)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                                PS5_SURFACE, NULL);
    if (!surface) {
        return SDL_SetError("Couldn't find the PS5 surface for the window");
    }

    /* The buffer about to be drawn was on screen until the last flip landed. */
    PS5_WaitFlip(data);

    const int idx = (int)(data->frame_id % PS5_VIDEO_BUFFERS);
    PS5_Tilemap_Blit(data->tmap, surface->pixels, surface->pitch / 4,
                     data->vbuf[idx].data, idx, rects, numrects, 0, 0);

    if (sceVideoOutSubmitFlip(data->handle, idx, 1, (int64_t)data->frame_id) != 0) {
        return SDL_SetError("sceVideoOutSubmitFlip: %s", strerror(errno));
    }
    data->flips_pending++;
    data->frame_id++;
    return true;
}

static void PS5_DestroyWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window)
{
    PS5_WaitFlip(_this->internal);
    SDL_ClearProperty(SDL_GetWindowProperties(window), PS5_SURFACE);
}

static bool PS5_CreateWindow(SDL_VideoDevice *_this, SDL_Window *window, SDL_PropertiesID props)
{
    SDL_VideoData *data = _this->internal;
    /* One window, the size of the display. */
    SDL_SetKeyboardFocus(window);
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, data->width, data->height);
    return true;
}

static void PS5_PumpEvents(SDL_VideoDevice *_this)
{
    /* Input comes through the joystick driver (scePad). */
}

/* VideoOut for the framebuffer path, opened on first use: with Vulkan, RADV's
   swapchain owns VideoOut and this must stay closed. */
static bool PS5_OpenVideoOut(SDL_VideoData *data)
{
    PS5_VideoAttr attr;
    void *vaddr = NULL;

    if (data->videoout_open) {
        return true;
    }
    if (data->vulkan_owns_display) {
        return SDL_SetError("ps5: Vulkan owns the display; no framebuffer");
    }

    data->handle = sceVideoOutOpen(0xff, 0, 0, NULL);
    if (data->handle < 0) {
        return SDL_SetError("sceVideoOutOpen: %s", strerror(errno));
    }

    data->memsize = 0x4000000;
    if (PS5_Tilemap_BufferSize(data->width, data->height) > data->memsize / PS5_VIDEO_BUFFERS) {
        return SDL_SetError("%dx%d does not fit in the video buffers", data->width, data->height);
    }
    if (sceKernelAllocateMainDirectMemory(data->memsize, 0x20000, 3, &data->paddr) != 0) {
        return SDL_SetError("sceKernelAllocateMainDirectMemory: %s", strerror(errno));
    }
    if (sceKernelMapDirectMemory(&vaddr, data->memsize, 0x33, 0, data->paddr, 0x20000) != 0) {
        return SDL_SetError("sceKernelMapDirectMemory: %s", strerror(errno));
    }
    SDL_memset(vaddr, 0, data->memsize);
    for (int i = 0; i < PS5_VIDEO_BUFFERS; i++) {
        data->vbuf[i].data = (Uint8 *)vaddr + i * (data->memsize / PS5_VIDEO_BUFFERS);
    }

    if (sceKernelCreateEqueue(&data->evt_queue, "flip queue") != 0) {
        return SDL_SetError("sceKernelCreateEqueue: %s", strerror(errno));
    }
    if (sceVideoOutAddFlipEvent(data->evt_queue, data->handle, NULL) != 0) {
        return SDL_SetError("sceVideoOutAddFlipEvent: %s", strerror(errno));
    }
    if (sceVideoOutSetFlipRate(data->handle, 0) != 0) {
        return SDL_SetError("sceVideoOutSetFlipRate: %s", strerror(errno));
    }

    SDL_zero(attr);
    sceVideoOutSetBufferAttribute2(&attr, 0x8000000022000000UL, 0, data->width, data->height, 0, 0, 0);
    if (sceVideoOutRegisterBuffers2(data->handle, 0, 0, data->vbuf, PS5_VIDEO_BUFFERS, &attr, 0, NULL) != 0) {
        return SDL_SetError("sceVideoOutRegisterBuffers2: %s", strerror(errno));
    }

    data->tmap = PS5_Tilemap_Create(data->width, data->height);
    if (!data->tmap) {
        return false;
    }
    data->videoout_open = true;
    return true;
}

static bool PS5_VideoInit(SDL_VideoDevice *_this)
{
    SDL_VideoData *data = _this->internal;
    SDL_DisplayMode mode;

    data->width = 1920;
    data->height = 1080;

    sceSystemServiceHideSplashScreen();

    SDL_zero(mode);
    mode.format = PS5_PIXEL_FORMAT;
    mode.w = data->width;
    mode.h = data->height;
    mode.refresh_rate = 60.0f;
    if (SDL_AddBasicVideoDisplay(&mode) == 0) {
        return false;
    }
    return true;
}

static void PS5_VideoQuit(SDL_VideoDevice *_this)
{
    SDL_VideoData *data = _this->internal;
    PS5_WaitFlip(data);
    if (data->evt_queue) {
        sceVideoOutDeleteFlipEvent(data->evt_queue, data->handle);
        sceKernelDeleteEqueue(data->evt_queue);
        data->evt_queue = NULL;
    }
    if (data->handle >= 0) {
        sceVideoOutClose(data->handle);
        data->handle = -1;
    }
    if (data->paddr) {
        sceKernelReleaseDirectMemory(data->paddr, data->memsize);
        data->paddr = 0;
    }
    PS5_Tilemap_Destroy(data->tmap);
    data->tmap = NULL;
    data->videoout_open = false;
}

static void PS5_DeleteDevice(SDL_VideoDevice *device)
{
    SDL_free(device->internal);
    SDL_free(device);
}

static SDL_VideoDevice *PS5_CreateDevice(void)
{
    SDL_VideoDevice *device = (SDL_VideoDevice *)SDL_calloc(1, sizeof(SDL_VideoDevice));
    if (!device) {
        return NULL;
    }
    SDL_VideoData *data = (SDL_VideoData *)SDL_calloc(1, sizeof(SDL_VideoData));
    if (!data) {
        SDL_free(device);
        return NULL;
    }
    data->handle = -1;
    device->internal = data;

    device->VideoInit = PS5_VideoInit;
    device->VideoQuit = PS5_VideoQuit;
    device->CreateSDLWindow = PS5_CreateWindow;
    device->PumpEvents = PS5_PumpEvents;
    device->CreateWindowFramebuffer = PS5_CreateWindowFramebuffer;
    device->UpdateWindowFramebuffer = PS5_UpdateWindowFramebuffer;
    device->DestroyWindowFramebuffer = PS5_DestroyWindowFramebuffer;
#ifdef SDL_VIDEO_VULKAN
    device->Vulkan_LoadLibrary = PS5_Vulkan_LoadLibrary;
    device->Vulkan_UnloadLibrary = PS5_Vulkan_UnloadLibrary;
    device->Vulkan_GetInstanceExtensions = PS5_Vulkan_GetInstanceExtensions;
    device->Vulkan_CreateSurface = PS5_Vulkan_CreateSurface;
    device->Vulkan_DestroySurface = PS5_Vulkan_DestroySurface;
#endif
    device->device_caps = VIDEO_DEVICE_CAPS_FULLSCREEN_ONLY;
    device->free = PS5_DeleteDevice;
    return device;
}

VideoBootStrap PS5_bootstrap = {
    "ps5", "PS5 video-out framebuffer", PS5_CreateDevice, NULL, false
};

#endif /* SDL_VIDEO_DRIVER_PS5 */
