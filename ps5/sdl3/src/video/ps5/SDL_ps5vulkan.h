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
/* Written for SDL3 by the Keisho project. See SDL_ps5vulkan.c. */

#ifndef SDL_ps5vulkan_h_
#define SDL_ps5vulkan_h_

#include "SDL_internal.h"

#if defined(SDL_VIDEO_DRIVER_PS5) && defined(SDL_VIDEO_VULKAN)

#include "../SDL_sysvideo.h"

bool PS5_Vulkan_LoadLibrary(SDL_VideoDevice *_this, const char *path);
void PS5_Vulkan_UnloadLibrary(SDL_VideoDevice *_this);
char const * const *PS5_Vulkan_GetInstanceExtensions(SDL_VideoDevice *_this, Uint32 *count);
bool PS5_Vulkan_CreateSurface(SDL_VideoDevice *_this, SDL_Window *window, VkInstance instance,
                              const struct VkAllocationCallbacks *allocator, VkSurfaceKHR *surface);
void PS5_Vulkan_DestroySurface(SDL_VideoDevice *_this, VkInstance instance, VkSurfaceKHR surface,
                               const struct VkAllocationCallbacks *allocator);

#endif

#endif /* SDL_ps5vulkan_h_ */
