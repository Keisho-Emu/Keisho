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

#ifdef SDL_FILESYSTEM_PS5

#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../SDL_sysfilesystem.h"

static void PS5_MakeDirs(char *path)
{
    for (char *p = path + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(path, 0777);
            *p = '/';
        }
    }
    mkdir(path, 0777);
}

char *SDL_SYS_GetBasePath(void)
{
    /* The homebrew loader starts the program in its own folder. */
    char dir[PATH_MAX];
    if (!getcwd(dir, sizeof(dir) - 1) || dir[0] != '/') {
        return SDL_strdup("/data/");
    }
    const size_t len = SDL_strlen(dir);
    if (dir[len - 1] != '/') {
        dir[len] = '/';
        dir[len + 1] = '\0';
    }
    return SDL_strdup(dir);
}

char *SDL_SYS_GetExeName(void)
{
    return NULL;
}

char *SDL_SYS_GetPrefPath(const char *org, const char *app)
{
    if (!app) {
        SDL_InvalidParamError("app");
        return NULL;
    }
    if (!org) {
        org = "";
    }
    const size_t len = SDL_strlen("/data/") + SDL_strlen(org) + SDL_strlen(app) + 3;
    char *path = (char *)SDL_malloc(len);
    if (!path) {
        return NULL;
    }
    if (*org) {
        SDL_snprintf(path, len, "/data/%s/%s/", org, app);
    } else {
        SDL_snprintf(path, len, "/data/%s/", app);
    }
    PS5_MakeDirs(path);
    return path;
}

char *SDL_SYS_GetUserFolder(SDL_Folder folder)
{
    SDL_Unsupported();
    return NULL;
}

#endif /* SDL_FILESYSTEM_PS5 */
