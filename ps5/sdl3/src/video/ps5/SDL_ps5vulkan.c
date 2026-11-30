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
/* Written for SDL3 by the Keisho project.

   Vulkan on a PS5 native title: RADV (mihawk-99/PS5_Vulkan) is linked into the
   title, so there is no loader to open. vkGetInstanceProcAddr is RADV's ICD
   entry point, and the surface is VK_KHR_display on the console's VideoOut,
   which RADV's swapchain owns (the framebuffer path then stays closed). */

#include "SDL_internal.h"

#if defined(SDL_VIDEO_DRIVER_PS5) && defined(SDL_VIDEO_VULKAN)

#include "../SDL_vulkan_internal.h"
#include "SDL_ps5video.h"
#include "SDL_ps5vulkan.h"

/* RADV's ICD entry point, from libvulkan_radeon.ps5.a. */
extern PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance instance, const char *name);

bool PS5_Vulkan_LoadLibrary(SDL_VideoDevice *_this, const char *path)
{
    if (_this->vulkan_config.vkGetInstanceProcAddr) {
        return true; /* linked in: nothing to load twice */
    }
    PFN_vkGetInstanceProcAddr get_instance_proc = (PFN_vkGetInstanceProcAddr)vk_icdGetInstanceProcAddr;
    PFN_vkEnumerateInstanceExtensionProperties enumerate =
        (PFN_vkEnumerateInstanceExtensionProperties)get_instance_proc(VK_NULL_HANDLE,
                                                                      "vkEnumerateInstanceExtensionProperties");
    if (!enumerate) {
        return SDL_SetError("RADV has no vkEnumerateInstanceExtensionProperties");
    }

    Uint32 count = 0;
    VkExtensionProperties *extensions = SDL_Vulkan_CreateInstanceExtensionsList(enumerate, &count);
    if (!extensions) {
        return false;
    }
    bool has_surface = false, has_display = false;
    for (Uint32 i = 0; i < count; i++) {
        if (SDL_strcmp(VK_KHR_SURFACE_EXTENSION_NAME, extensions[i].extensionName) == 0) {
            has_surface = true;
        } else if (SDL_strcmp(VK_KHR_DISPLAY_EXTENSION_NAME, extensions[i].extensionName) == 0) {
            has_display = true;
        }
    }
    SDL_free(extensions);
    if (!has_surface || !has_display) {
        return SDL_SetError("RADV lacks %s", !has_surface ? VK_KHR_SURFACE_EXTENSION_NAME
                                                         : VK_KHR_DISPLAY_EXTENSION_NAME);
    }

    _this->vulkan_config.vkGetInstanceProcAddr = (SDL_FunctionPointer)get_instance_proc;
    _this->vulkan_config.vkEnumerateInstanceExtensionProperties = (SDL_FunctionPointer)enumerate;
    SDL_strlcpy(_this->vulkan_config.loader_path, "RADV (linked into the title)",
                SDL_arraysize(_this->vulkan_config.loader_path));
    return true;
}

void PS5_Vulkan_UnloadLibrary(SDL_VideoDevice *_this)
{
    /* Linked in: keep the entry points for a later SDL_Vulkan_LoadLibrary. */
}

char const * const *PS5_Vulkan_GetInstanceExtensions(SDL_VideoDevice *_this, Uint32 *count)
{
    static const char *const extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_DISPLAY_EXTENSION_NAME,
    };
    if (count) {
        *count = SDL_arraysize(extensions);
    }
    return extensions;
}

bool PS5_Vulkan_CreateSurface(SDL_VideoDevice *_this, SDL_Window *window, VkInstance instance,
                              const struct VkAllocationCallbacks *allocator, VkSurfaceKHR *surface)
{
    if (!_this->vulkan_config.vkGetInstanceProcAddr) {
        return SDL_SetError("Vulkan is not loaded");
    }
    /* RADV owns VideoOut from here: the framebuffer path must not open it. */
    _this->internal->vulkan_owns_display = true;
    return SDL_Vulkan_Display_CreateSurface((void *)_this->vulkan_config.vkGetInstanceProcAddr,
                                            instance, allocator, surface);
}

void PS5_Vulkan_DestroySurface(SDL_VideoDevice *_this, VkInstance instance, VkSurfaceKHR surface,
                               const struct VkAllocationCallbacks *allocator)
{
    if (_this->vulkan_config.vkGetInstanceProcAddr) {
        SDL_Vulkan_DestroySurface_Internal((void *)_this->vulkan_config.vkGetInstanceProcAddr,
                                           instance, surface, allocator);
    }
}

#endif /* SDL_VIDEO_DRIVER_PS5 && SDL_VIDEO_VULKAN */
