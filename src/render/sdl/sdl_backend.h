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
// Presentation through an SDL_Renderer, for targets with no GPU API: the
// software renderer draws the native frame, this scales it onto the window
// with the same letterbox as the GPU backends and draws the ImGui overlay.
// Nothing here renders polygons or tilemaps, so main.cpp always pairs it with
// the software renderer.

#pragma once

#include "render/backend.h"

#include <unordered_map>

struct SDL_Renderer;
struct SDL_Texture;

namespace sm2::render::sdl {

class SdlBackend final : public Backend {
public:
    SdlBackend() = default;
    ~SdlBackend() override;

    SdlBackend(const SdlBackend&)            = delete;
    SdlBackend& operator=(const SdlBackend&) = delete;

    [[nodiscard]] bool init(osd::Window& window, const BackendConfig& config) override;
    void               shutdown() override;

    [[nodiscard]] bool init_overlay(osd::Gui& gui) override;
    void               shutdown_overlay() override;

    [[nodiscard]] Capabilities capabilities() const override;

    [[nodiscard]] TextureHandle create_texture(u32 w, u32 h, const u8* rgba) override;
    void                        destroy_texture(TextureHandle handle) override;
    [[nodiscard]] void*         texture_imgui_id(TextureHandle handle) const override;

    [[nodiscard]] bool begin_frame() override;
    void compute_tilemap(const hw::Model2MachineBase&, const hw::Model2Video&) override {}
    void upload_tilemap(std::span<const u32>, std::span<const u32>) override {}
    void submit_polygons(const hw::Model2MachineBase*, const hw::Model2Video&) override {}
    void render_polygons() override {}
    void composite_native_frame(u32, bool) override {}
    void submit_native_frame(std::span<const u32> pixels) override;
    [[nodiscard]] bool request_capture() override;
    [[nodiscard]] bool save_capture(const std::string& path) const override;
    void set_present_options(const PresentOptions& options) override;
    void set_enhancement_options(const EnhancementOptions&) override {}
    void set_texture_replacements(TextureReplacements*) override {}
    void set_widescreen(u32 columns, u32 wide_background) override;
    void blit_to_swapchain() override;
    void begin_overlay_frame() override;
    void draw_overlay(bool active) override;
    [[nodiscard]] bool end_frame() override;
    void wait_idle() override {}

    [[nodiscard]] bool          supports_gpu_timing() const override { return false; }
    [[nodiscard]] GpuStageTimes read_stage_times() override { return GpuStageTimes{}; }

    [[nodiscard]] u32         drawn_polygons() const override { return 0; }
    [[nodiscard]] u32         triangles() const override { return 0; }
    [[nodiscard]] u32         blank_polygons() const override { return 0; }
    [[nodiscard]] const char* device_name() const override { return m_device_name.c_str(); }

    [[nodiscard]] u32          native_width() const override { return frame_width(m_columns); }
    [[nodiscard]] u32          native_height() const override { return kNativeHeight; }
    [[nodiscard]] NativeFormat native_format() const override { return NativeFormat::Rgba8Unorm; }

    void overlay_framebuffer_size(u32* width, u32* height) const override;

private:
    [[nodiscard]] bool ensure_native_texture();

    osd::Window*   m_window   = nullptr;
    SDL_Renderer*  m_renderer = nullptr;
    SDL_Texture*   m_native   = nullptr;  ///< the software renderer's frame
    u32            m_native_texture_width = 0;
    u32            m_columns  = 0;
    bool           m_have_frame    = false;
    bool           m_overlay_ready = false;
    std::vector<u32> m_last_frame;         ///< the last submitted frame
    std::vector<u32> m_capture;            ///< what save_capture() writes
    PresentOptions m_present;
    std::string    m_device_name = "SDL renderer";

    std::unordered_map<TextureHandle, SDL_Texture*> m_textures;
    TextureHandle  m_next_handle = 1;
};

}  // namespace sm2::render::sdl
