# Keisho on a jailbroken PS5

Keisho runs on a jailbroken PS5 as a **native title**: a `PPSA99640` folder
that ShadowMountPlus installs with an icon on the home screen, drawing through
the console's GPU with Vulkan on RADV. It was brought up on a PS5 Pro on
firmware 13.60, where Model 1 and Model 2 sets play with sound, the
DualSense, save states, render scale and 16:9.

Nothing here is official Sony software, and nothing in it comes from a
console: the GPU driver, the title runtime and the signing tool are the
community's open source projects listed below.

## What is in this folder

| Path | What it is |
| --- | --- |
| `sdl3/` | PS5 drivers for SDL3 (video-out framebuffer and Vulkan on `VK_KHR_display`, audio-out, scePad, filesystem), adapted from the ps5-payload-dev SDL2 port, and `SDL3PS5.cmake`, which builds a copy of the vendored SDL with them. `3rdparty/SDL` stays upstream's. |
| `pkg/` | `make-pkg.sh` and a small .NET tool that turn the title folder into a fake package with LibProsperoPkg (experimental, see below). |
| `title/` | `link-title.sh`, the link rule of a title build: RADV, the title CRT, the platform layer's libc replacements, signing, and the title folder; `sce_sys/` holds `param.json` and the icon. |
| `vulkan/volk/` | volk (MIT): a title has no Vulkan loader, so every command goes through it. |

The console side of the code is `src/osd/ps5_platform.*` (paths under
`/data/keisho`, `/app0`, the title's exit through the shell) and `__PROSPERO__`
blocks elsewhere.

## Builds

**The native title** (what to install), with Vulkan:

```sh
cmake -S . -B build-ps5-title -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=<PS5_VulkanTemplate>/.deps/native/ps5-payload-sdk/toolchain/prospero.cmake \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
    -DSM2_PS5_TITLE=ON -DSM2_BUILD_VULKAN=ON -DSM2_BUILD_OPENGL_DESKTOP=OFF \
    -DSM2_BUILD_TESTS=OFF \
    -DSM2_PS5_VULKAN_DIR=<PS5_Vulkan> \
    -DSM2_PS5_RADV_DIR=<PS5_Vulkan>/.deps/native/radv-release
cmake --build build-ps5-title      # -> build-ps5-title/dist/PPSA99640/
```

It needs, built beside each other as mihawk-99/PS5_VulkanTemplate's
`ps5/tools/bootstrap.sh` lays them out: [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)
(its RADV release, built from [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa)
with `tools/build-radv.sh release`; its native tool and `runtime/libc.prx`, from
`make`), and the payload SDK fork the template pins (`ps5/tools/setup-sdk.sh`),
whose toolchain file is used above. Clang 18 links them; `link-title.sh`
handles what LLD 18 does differently from the newer LLD those projects use.

**A homebrew** for the websrv homebrew loader, with no GPU access: the
software renderer through the SDL_Renderer presenter, built with the plain
ps5-payload-dev SDK v0.50 toolchain, `-DSM2_BUILD_OPENGL_DESKTOP=OFF
-DSM2_BUILD_VULKAN=OFF -DSM2_BUILD_SDL_RENDERER=ON`. Its `bin/keisho` goes to
`/data/homebrew/Keisho/eboot.elf`, with `games.xml` and `lang/` beside it.

**The core benchmark**, `-DSM2_CORE_ONLY=ON` with the same SDK, builds
`keisho-bench`: the emulated machine and the software renderer timed headless,
to see whether a new target holds full speed before anything else is ported.

## Installing the title

1. Copy `dist/PPSA99640/` to `/data/homebrew/PPSA99640/` on the console (FTP).
2. Run ShadowMountPlus (1.7beta4 or later). It registers the folder, the
   **Keisho** icon appears on the home screen, and it gives the title `/data`.
3. ROMs can stay on a USB drive (the first one, `/mnt/usb0`) or go in
   `/data/keisho/roms/`: "Find my ROMs" (Square on the system wheel, or
   Settings > Paths) searches both and sets each system's folder. Settings,
   saves and `keisho.log` are in `/data/keisho/`.

## Packaging as an fPKG (experimental)

The title folder can also be made into one `.pkg` for kstuff's fake package
support (13.60 has it). **It does not run yet:** the package installs, but
launching it on its own fails with CE-100096-6, and the ShadowMountPlus folder
remains the way to install. ShadowMountPlus also mounts `/data` and
`/mnt/usb0` into the title's sandbox, which is how Keisho reads its settings,
saves and ROMs; a package run without it would need another way to see them.

```sh
ps5/pkg/make-pkg.sh build-ps5-title/dist/PPSA99640 build-ps5-title/pkg
# -> build-ps5-title/pkg/UP9000-PPSA99640_00-KEISHOEMULATOR00-A0100-V0100.pkg
```

It packs the whole folder (the already signed `eboot.bin` and `sce_module`,
`sce_sys`, `games.xml`, `lang`, `systems`) with
[LibProsperoPkg](https://github.com/drakmor/LibProsperoPkg) (GPL-3.0), as a
license-free debug image whose mount key derives from the content id. It runs
in the official .NET 10 SDK container; `LIBPROSPEROPKG_DIR` points at a
checkout of the library (default `~/Applications/ps5-dev/LibProsperoPkg`).
Run it where Docker is, not inside the toolchain container.

The package and a ShadowMountPlus folder share the title id `PPSA99640`: keep
one of the two installed, not both. With both, the folder's mount wins and the
package's build is not the one that runs.

## Controls

The PS and Create buttons belong to the system, so the touchpad click stands
in for them: its **left half is Back** (coin) and its **right half is Guide**.
Guide's shortcuts then work as everywhere: right half + Cross opens the
settings, + Options goes back to the game list or quits, + Square and
+ Triangle quick-save and quick-load. Options is Start.

## Credits

- [mihawk-99](https://github.com/mihawk-99): PS5_Vulkan (RADV for the PS5),
  PS5_Mesa, the payload SDK fork and its platform layer, PS5_VulkanTemplate.
- [ps5-payload-dev](https://github.com/ps5-payload-dev) (John Törnblom): the
  payload SDK, its SDL2 port the SDL3 drivers start from, elfldr, websrv,
  ftpsrv, klogsrv.
- BlackBearReloaded: the title runtime (`libc.prx`) and the native app
  boilerplate PS5_Vulkan builds on.
- drakmor: ShadowMountPlus.
