// ██╗  ██╗███████╗██╗███████╗██╗  ██╗ ██████╗
// ██║ ██╔╝██╔════╝██║██╔════╝██║  ██║██╔═══██╗
// █████╔╝ █████╗  ██║███████╗███████║██║   ██║
// ██╔═██╗ ██╔══╝  ██║╚════██║██╔══██║██║   ██║
// ██║  ██╗███████╗██║███████║██║  ██║╚██████╔╝
// ╚═╝  ╚═╝╚══════╝╚═╝╚══════╝╚═╝  ╚═╝ ╚═════╝
//            継 承  ( k e i s h ō )
//
// A Sega Model 1, 2 & 3 arcade emulator.
// Copyright (c) 2025+ Daniel Martin (dmanlfc)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This header must not be removed. Keisho is licensed under the GNU General
// Public License, version 3 or later, with additional terms under section 7 of
// that licence. See LICENSE and NOTICE.
//
//
// See ps5_platform.h.

#include "osd/ps5_platform.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <cerrno>
#include <cstdio>
#include <sys/types.h>
#include <unistd.h>

namespace sm2::osd {
namespace {

std::string g_install_dir;
std::string g_report;

void note(const std::string& line)
{
    g_report += line;
    g_report += '\n';
}

[[nodiscard]] bool has_games_xml(const std::filesystem::path& dir)
{
    std::error_code error;
    return std::filesystem::is_regular_file(dir / "games.xml", error);
}

}  // namespace

void ps5_prepare_environment(const char* argv0)
{
    // config.cpp appends "keisho" to these: /data/keisho/keisho.ini and
    // /data/keisho/saves. Set unconditionally; the loader passes no environment
    // worth keeping.
    setenv("XDG_CONFIG_HOME", "/data", 1);
    setenv("XDG_DATA_HOME", "/data", 1);
    if (std::getenv("HOME") == nullptr) {
        setenv("HOME", "/data", 1);
    }
    std::error_code error;
    std::filesystem::create_directories(kPs5RomDir, error);

    // games.xml and lang/ sit beside eboot.elf. The loader's argv[0] is not
    // guaranteed, so also try the usual homebrew folders.
    char cwd[1024] = {};
    note(std::string("ps5: argv[0] '") + (argv0 != nullptr ? argv0 : "(null)") + "', cwd '"
         + (getcwd(cwd, sizeof(cwd) - 1) != nullptr ? cwd : "?") + "'");

    std::vector<std::filesystem::path> candidates;
    if (argv0 != nullptr && argv0[0] == '/') {
        candidates.emplace_back(std::filesystem::path(argv0).parent_path());
    }
#if defined(SM2_PS5_TITLE)
    // A native title: the folder it was installed from is mounted at /app0.
    candidates.emplace_back("/app0");
#endif
    candidates.emplace_back("/data/homebrew/Keisho");
    for (int usb = 0; usb < 8; ++usb) {
        candidates.emplace_back("/mnt/usb" + std::to_string(usb) + "/homebrew/Keisho");
    }
    candidates.emplace_back(kPs5DataDir);

    for (const std::filesystem::path& dir : candidates) {
        const bool found = has_games_xml(dir);
        note("ps5: games.xml in '" + dir.string() + "': " + (found ? "yes" : "no"));
        if (found) {
            if (chdir(dir.c_str()) != 0) {
                note("ps5: chdir failed, errno " + std::to_string(errno));
                continue;
            }
            g_install_dir = dir.string();
            note("ps5: working directory now '" + g_install_dir + "'");
            return;
        }
    }
    note("ps5: games.xml not found in any homebrew folder");
}

const std::string& ps5_install_dir()
{
    return g_install_dir;
}

const std::string& ps5_environment_report()
{
    return g_report;
}

}  // namespace sm2::osd

#if defined(SM2_PS5_TITLE)
extern "C" {
int sceSystemServiceLoadExec(const char* path, const char* const* argv);
int sceKernelUsleep(unsigned int microseconds);

// SDL's GTK probe (core/unix/SDL_gtk.c) asks for these. The payload SDK's
// headers declare them, but no module a native title loads exports them, so
// answer as SDL's own fallback does: not available.
int getresuid(uid_t* ruid, uid_t* euid, uid_t* suid)
{
    static_cast<void>(ruid);
    static_cast<void>(euid);
    static_cast<void>(suid);
    errno = ENOSYS;
    return -1;
}

int getresgid(gid_t* rgid, gid_t* egid, gid_t* sgid)
{
    static_cast<void>(rgid);
    static_cast<void>(egid);
    static_cast<void>(sgid);
    errno = ENOSYS;
    return -1;
}

// vfork and pathconf: imported by SDL's process API and libc++, exported only
// by libkernel_sys, which a title does not load, and absent from the platform
// layer (whose ps5_fork and ps5_setsid ps5/title/link-title.sh binds), so a
// call would jump to address 0. Neither has a meaning in a console title.
pid_t vfork(void)
{
    errno = ENOSYS;
    return -1;
}

long pathconf(const char* path, int name)
{
    static_cast<void>(path);
    static_cast<void>(name);
    errno = ENOSYS;
    return -1;
}

// The title CRT (PS5_Vulkan's app_crt.cpp) calls this when main returns.
// exit() and returning from _start both kill a title, and the console then
// reports a crash; a title ends by asking the shell to close it, which happens
// asynchronously, so this waits and never returns.
void catchReturnFromMain(int status)
{
    static_cast<void>(status);
    std::fflush(nullptr);
    static_cast<void>(sceSystemServiceLoadExec("exit", nullptr));
    for (;;) {
        sceKernelUsleep(100000);
    }
}
}
#endif
