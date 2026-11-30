# SDL3 for a jailbroken PS5 (ps5-payload-dev SDK).
#
# The vendored 3rdparty/SDL is upstream SDL and stays untouched. For a PS5
# build this makes a copy under the build tree, drops in the PS5 drivers from
# ps5/sdl3/src (video-out framebuffer, audio-out, scePad, filesystem) and
# registers them with a handful of anchored edits. Every edit checks its anchor,
# so a newer SDL that moves one fails the configure instead of building wrong.
#
# Sets SM2_SDL3_PS5_DIR to the patched source tree.

function(sm2_prepare_sdl3_ps5)
    # Located from this file, so a standalone test project can use it too.
    set(upstream "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../3rdparty/SDL")
    set(overlay  "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src")
    set(out      "${CMAKE_BINARY_DIR}/SDL3-ps5")

    # Rebuild the copy when this script or any overlay file changes.
    file(GLOB_RECURSE overlay_files "${overlay}/*")
    # Editing a driver re-runs the configure, which refreshes the copy.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 ${overlay_files} "${CMAKE_CURRENT_FUNCTION_LIST_FILE}")
    set(stamp_input "${CMAKE_CURRENT_FUNCTION_LIST_FILE}")
    foreach(f ${overlay_files})
        file(TIMESTAMP "${f}" t)
        string(APPEND stamp_input ";${f}=${t}")
    endforeach()
    file(TIMESTAMP "${CMAKE_CURRENT_FUNCTION_LIST_FILE}" t)
    string(APPEND stamp_input ";${t}")
    string(SHA1 stamp "${stamp_input}")
    set(stamp_file "${out}/.keisho-ps5-stamp")
    if(EXISTS "${stamp_file}")
        file(READ "${stamp_file}" old_stamp)
    endif()

    if(NOT old_stamp STREQUAL stamp)
        message(STATUS "  SDL3 (PS5)      : preparing ${out}")
        file(REMOVE_RECURSE "${out}")
        file(COPY "${upstream}/" DESTINATION "${out}" PATTERN ".git" EXCLUDE)
        file(COPY "${overlay}/" DESTINATION "${out}/src")

        # -- CMakeLists.txt -------------------------------------------------
        _sm2_sdl_edit("${out}/CMakeLists.txt"
            "if(VITA OR PSP OR PS2 OR N3DS OR RISCOS OR NGAGE)\n  set(SDL_SHARED_AVAILABLE OFF)"
            "if(VITA OR PSP OR PS2 OR N3DS OR RISCOS OR NGAGE OR PS5)\n  set(SDL_SHARED_AVAILABLE OFF)")
        _sm2_sdl_edit("${out}/CMakeLists.txt"
            "elseif(UNIX AND NOT APPLE AND NOT RISCOS AND NOT HAIKU)"
            "elseif(PS5)
  # Keisho: jailbroken PS5 through the ps5-payload-dev SDK (FreeBSD libc).
  if(SDL_AUDIO)
    set(SDL_AUDIO_DRIVER_PS5 1)
    sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/audio/ps5/*.c\")
    set(HAVE_SDL_AUDIO TRUE)
    sdl_link_dependency(ps5_audio LIBS SceAudioOut)
  endif()
  if(SDL_JOYSTICK)
    set(SDL_JOYSTICK_PS5 1)
    sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/joystick/ps5/*.c\")
    set(HAVE_SDL_JOYSTICK TRUE)
    sdl_link_dependency(ps5_pad LIBS ScePad SceUserService)
  endif()
  if(SDL_VIDEO)
    set(SDL_VIDEO_DRIVER_PS5 1)
    sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/video/ps5/*.c\")
    set(HAVE_SDL_VIDEO TRUE)
    sdl_link_dependency(ps5_video LIBS SceVideoOut SceSystemService)
    # A native title links RADV, whose vk_icdGetInstanceProcAddr the driver uses.
    if(SDL_VULKAN AND SM2_PS5_TITLE)
      set(SDL_VIDEO_VULKAN 1)
      set(HAVE_VULKAN TRUE)
    endif()
  endif()
  set(SDL_FILESYSTEM_PS5 1)
  sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/filesystem/ps5/*.c\")
  set(HAVE_SDL_FILESYSTEM TRUE)
  set(SDL_FSOPS_POSIX 1)
  sdl_sources(\"\${SDL3_SOURCE_DIR}/src/filesystem/posix/SDL_sysfsops.c\")
  set(HAVE_SDL_FSOPS TRUE)
  set(SDL_STORAGE_GENERIC 1)
  sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/storage/generic/*.c\")
  set(HAVE_SDL_STORAGE 1)
  # SDL.c calls into these on any Unix; GTK and the rest are only looked up
  # at run time and are simply absent here.
  sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/core/unix/*.c\" \"\${SDL3_SOURCE_DIR}/src/core/unix/*.h\")
  CheckPTHREAD()
  set(SDL_TIME_UNIX 1)
  sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/time/unix/*.c\")
  set(HAVE_SDL_TIME TRUE)
  set(SDL_TIMER_UNIX 1)
  sdl_glob_sources(\"\${SDL3_SOURCE_DIR}/src/timer/unix/*.c\")
  set(HAVE_SDL_TIMERS TRUE)
elseif(UNIX AND NOT APPLE AND NOT RISCOS AND NOT HAIKU)")

        # -- build config -----------------------------------------------------
        set(cfg "${out}/include/build_config/SDL_build_config.h.cmake")
        _sm2_sdl_edit("${cfg}" "#cmakedefine SDL_AUDIO_DRIVER_PS2 1"
            "#cmakedefine SDL_AUDIO_DRIVER_PS2 1\n#cmakedefine SDL_AUDIO_DRIVER_PS5 1")
        _sm2_sdl_edit("${cfg}" "#cmakedefine SDL_JOYSTICK_PS2 1"
            "#cmakedefine SDL_JOYSTICK_PS2 1\n#cmakedefine SDL_JOYSTICK_PS5 1")
        _sm2_sdl_edit("${cfg}" "#cmakedefine SDL_VIDEO_DRIVER_PS2 1"
            "#cmakedefine SDL_VIDEO_DRIVER_PS2 1\n#cmakedefine SDL_VIDEO_DRIVER_PS5 1")
        _sm2_sdl_edit("${cfg}" "#cmakedefine SDL_FILESYSTEM_PS2 1"
            "#cmakedefine SDL_FILESYSTEM_PS2 1\n#cmakedefine SDL_FILESYSTEM_PS5 1")

        # -- driver tables ----------------------------------------------------
        _sm2_sdl_edit("${out}/src/video/SDL_sysvideo.h" "extern VideoBootStrap PS2_bootstrap;"
            "extern VideoBootStrap PS2_bootstrap;\nextern VideoBootStrap PS5_bootstrap;")
        _sm2_sdl_edit("${out}/src/video/SDL_video.c" "#ifdef SDL_VIDEO_DRIVER_PS2\n    &PS2_bootstrap,"
            "#ifdef SDL_VIDEO_DRIVER_PS5\n    &PS5_bootstrap,\n#endif\n#ifdef SDL_VIDEO_DRIVER_PS2\n    &PS2_bootstrap,")
        _sm2_sdl_edit("${out}/src/audio/SDL_sysaudio.h" "extern AudioBootStrap PS2AUDIO_bootstrap;"
            "extern AudioBootStrap PS2AUDIO_bootstrap;\nextern AudioBootStrap PS5AUDIO_bootstrap;")
        _sm2_sdl_edit("${out}/src/audio/SDL_audio.c" "#ifdef SDL_AUDIO_DRIVER_PS2\n    &PS2AUDIO_bootstrap,"
            "#ifdef SDL_AUDIO_DRIVER_PS5\n    &PS5AUDIO_bootstrap,\n#endif\n#ifdef SDL_AUDIO_DRIVER_PS2\n    &PS2AUDIO_bootstrap,")
        _sm2_sdl_edit("${out}/src/joystick/SDL_sysjoystick.h" "extern SDL_JoystickDriver SDL_PS2_JoystickDriver;"
            "extern SDL_JoystickDriver SDL_PS2_JoystickDriver;\nextern SDL_JoystickDriver SDL_PS5_JoystickDriver;")
        _sm2_sdl_edit("${out}/src/joystick/SDL_joystick.c" "#ifdef SDL_JOYSTICK_PS2\n    &SDL_PS2_JoystickDriver,"
            "#ifdef SDL_JOYSTICK_PS5\n    &SDL_PS5_JoystickDriver,\n#endif\n#ifdef SDL_JOYSTICK_PS2\n    &SDL_PS2_JoystickDriver,")

        file(WRITE "${stamp_file}" "${stamp}")
    endif()

    # A console: no X11 or Wayland, and that is intended.
    set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
    set(SM2_SDL3_PS5_DIR "${out}" PARENT_SCOPE)
endfunction()

function(_sm2_sdl_edit file anchor replacement)
    file(READ "${file}" text)
    string(FIND "${text}" "${anchor}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "SDL3 (PS5): anchor not found in ${file}:\n${anchor}\n"
                            "The vendored SDL changed; update ps5/sdl3/SDL3PS5.cmake.")
    endif()
    string(REPLACE "${anchor}" "${replacement}" text "${text}")
    file(WRITE "${file}" "${text}")
endfunction()
