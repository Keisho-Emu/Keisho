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
// See sdl_backend.h.

#include "render/sdl/sdl_backend.h"

#include "core/log.h"
#include "osd/window.h"
#include "render/geometry.h"
#include "render/image_write.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>

namespace sm2::render::sdl {

SdlBackend::~SdlBackend()
{
    shutdown();
}

bool SdlBackend::init(osd::Window& window, const BackendConfig& config)
{
    m_window  = &window;
    m_present = config.present;

    m_renderer = SDL_CreateRenderer(window.handle(), nullptr);
    if (m_renderer == nullptr) {
        SM2_ERROR("sdl: SDL_CreateRenderer failed: %s", SDL_GetError());
        return false;
    }
    // The emulator paces itself to the arcade's 57.52 Hz; vsync here would add
    // a second, fighting clock.
    static_cast<void>(SDL_SetRenderVSync(m_renderer, 0));

    if (const char* name = SDL_GetRendererName(m_renderer)) {
        m_device_name = std::string("SDL ") + name;
    }
    SM2_INFO("sdl: presenting through the '%s' SDL renderer", SDL_GetRendererName(m_renderer));
    return ensure_native_texture();
}

void SdlBackend::shutdown()
{
    shutdown_overlay();
    for (auto& [handle, texture] : m_textures) {
        SDL_DestroyTexture(texture);
    }
    m_textures.clear();
    if (m_native != nullptr) {
        SDL_DestroyTexture(m_native);
        m_native = nullptr;
    }
    if (m_renderer != nullptr) {
        SDL_DestroyRenderer(m_renderer);
        m_renderer = nullptr;
    }
    m_window = nullptr;
}

bool SdlBackend::ensure_native_texture()
{
    const u32 width = frame_width(m_columns);
    if (m_native != nullptr && m_native_texture_width == width) {
        return true;
    }
    if (m_native != nullptr) {
        SDL_DestroyTexture(m_native);
    }
    // The software renderer writes RGBA8 bytes in memory order.
    m_native = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                 static_cast<int>(width), static_cast<int>(kNativeHeight));
    if (m_native == nullptr) {
        SM2_ERROR("sdl: native frame texture failed: %s", SDL_GetError());
        return false;
    }
    m_native_texture_width = width;
    m_have_frame           = false;
    set_present_options(m_present);
    return true;
}

Capabilities SdlBackend::capabilities() const
{
    Capabilities caps;
    caps.compute_shaders      = false;
    caps.gpu_timing           = false;
    caps.anisotropy           = false;
    caps.blended_translucency = false;
    caps.widescreen           = true;  // the software renderer draws the columns
    return caps;
}

Backend::TextureHandle SdlBackend::create_texture(u32 w, u32 h, const u8* rgba)
{
    if (m_renderer == nullptr || w == 0 || h == 0 || rgba == nullptr) {
        return 0;
    }
    SDL_Texture* texture = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC,
                                             static_cast<int>(w), static_cast<int>(h));
    if (texture == nullptr) {
        return 0;
    }
    SDL_UpdateTexture(texture, nullptr, rgba, static_cast<int>(w * 4));
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    const TextureHandle handle = m_next_handle++;
    m_textures.emplace(handle, texture);
    return handle;
}

void SdlBackend::destroy_texture(TextureHandle handle)
{
    if (const auto it = m_textures.find(handle); it != m_textures.end()) {
        SDL_DestroyTexture(it->second);
        m_textures.erase(it);
    }
}

void* SdlBackend::texture_imgui_id(TextureHandle handle) const
{
    // imgui_impl_sdlrenderer3 takes the SDL_Texture itself as the ImTextureID.
    const auto it = m_textures.find(handle);
    return it != m_textures.end() ? it->second : nullptr;
}

bool SdlBackend::begin_frame()
{
    if (m_renderer == nullptr || (m_window != nullptr && m_window->minimised())) {
        return false;
    }
    SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_renderer);
    return true;
}

void SdlBackend::submit_native_frame(std::span<const u32> pixels)
{
    if (!ensure_native_texture()) {
        return;
    }
    const usize expected = static_cast<usize>(m_native_texture_width) * kNativeHeight;
    if (pixels.size() < expected) {
        return;
    }
    SDL_UpdateTexture(m_native, nullptr, pixels.data(), static_cast<int>(m_native_texture_width * 4));
    m_have_frame = true;
    // main.cpp asks for a capture after submitting the frame it wants, and the
    // caller reuses `pixels`, so the last frame is kept.
    m_last_frame.assign(pixels.begin(), pixels.begin() + static_cast<std::ptrdiff_t>(expected));
}

bool SdlBackend::request_capture()
{
    // The frame just submitted, at native resolution.
    if (m_last_frame.empty()) {
        return false;
    }
    m_capture = m_last_frame;
    return true;
}

bool SdlBackend::save_capture(const std::string& path) const
{
    if (m_capture.empty()) {
        return false;
    }
    const u32 width  = static_cast<u32>(m_capture.size() / kNativeHeight);
    std::vector<u8> rgb(static_cast<usize>(width) * kNativeHeight * 3);
    const u8* src = reinterpret_cast<const u8*>(m_capture.data());
    for (usize i = 0, n = m_capture.size(); i < n; ++i) {
        rgb[i * 3 + 0] = src[i * 4 + 0];
        rgb[i * 3 + 1] = src[i * 4 + 1];
        rgb[i * 3 + 2] = src[i * 4 + 2];
    }
    return write_png_rgb(path, width, kNativeHeight, rgb.data());
}

void SdlBackend::set_present_options(const PresentOptions& options)
{
    m_present = options;
    if (m_native == nullptr) {
        return;
    }
    // Nearest and Integer keep the pixels square-edged; SDL's pixel-art mode
    // is the nearest thing to the GPU backends' sharp bilinear.
    SDL_ScaleMode mode = SDL_SCALEMODE_NEAREST;
    switch (options.scaling_method) {
    case ScalingMethod::Bilinear:      mode = SDL_SCALEMODE_LINEAR; break;
    case ScalingMethod::SharpBilinear: mode = SDL_SCALEMODE_PIXELART; break;
    case ScalingMethod::Nearest:
    case ScalingMethod::Integer:       mode = SDL_SCALEMODE_NEAREST; break;
    }
    if (!SDL_SetTextureScaleMode(m_native, mode) && mode == SDL_SCALEMODE_PIXELART) {
        static_cast<void>(SDL_SetTextureScaleMode(m_native, SDL_SCALEMODE_LINEAR));
    }
}

void SdlBackend::set_widescreen(u32 columns, u32 /*wide_background*/)
{
    if (columns == m_columns) {
        return;
    }
    m_columns = columns;
    static_cast<void>(ensure_native_texture());
}

void SdlBackend::blit_to_swapchain()
{
    if (!m_have_frame || m_window == nullptr) {
        return;
    }
    u32 width  = 0;
    u32 height = 0;
    m_window->drawable_size(&width, &height);
    const Letterbox box = compute_letterbox(width, height, m_present.aspect_mode,
                                            m_present.scaling_method, m_present.picture_area);
    const SDL_FRect dst = {box.x, box.y, box.width, box.height};
    SDL_RenderTexture(m_renderer, m_native, nullptr, &dst);
}

void SdlBackend::overlay_framebuffer_size(u32* width, u32* height) const
{
    *width  = 0;
    *height = 0;
    if (m_window != nullptr) {
        m_window->drawable_size(width, height);
    }
}

bool SdlBackend::init_overlay(osd::Gui& /*gui*/)
{
    if (!ImGui_ImplSDLRenderer3_Init(m_renderer)) {
        SM2_ERROR("sdl: ImGui_ImplSDLRenderer3_Init failed");
        return false;
    }
    m_overlay_ready = true;
    return true;
}

void SdlBackend::shutdown_overlay()
{
    if (!m_overlay_ready) {
        return;
    }
    ImGui_ImplSDLRenderer3_Shutdown();
    m_overlay_ready = false;
}

void SdlBackend::begin_overlay_frame()
{
    if (m_overlay_ready) {
        ImGui_ImplSDLRenderer3_NewFrame();
    }
}

void SdlBackend::draw_overlay(bool active)
{
    if (!active || !m_overlay_ready) {
        return;
    }
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
}

bool SdlBackend::end_frame()
{
    return SDL_RenderPresent(m_renderer);
}

}  // namespace sm2::render::sdl

namespace sm2::render {

std::unique_ptr<Backend> create_sdl_backend()
{
    return std::make_unique<sdl::SdlBackend>();
}

}  // namespace sm2::render
