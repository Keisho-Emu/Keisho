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

#include "render/model3/model3_frame.h"

#include "core/log.h"
#include "render/model3/texture_dump.h"
#include "render/texture_replace.h"

#include <algorithm>
#include <chrono>
#include <vector>

namespace sm2::render::model3 {

FrameBuilder::~FrameBuilder()
{
    if (m_thread.joinable()) {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_quit = true;
        }
        m_cv.notify_all();
        m_thread.join();
    }
}

void FrameBuilder::submit_async(const hw::model3::VideoFrame& frame, bool encode_depth)
{
    wait();
    m_last = &frame;
    run_async([this, &frame, encode_depth] { build(frame, encode_depth); });
}

u64 FrameBuilder::run_async(std::function<void()> job)
{
    if (!m_thread.joinable()) {
        m_thread = std::thread([this] { worker(); });
    }
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push_back(std::move(job));
    }
    m_cv.notify_all();
    return ++m_queued;
}

void FrameBuilder::wait(u64 ticket)
{
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [this, ticket] { return m_done >= ticket; });
}

void FrameBuilder::wait()
{
    if (m_queued != 0) {
        wait(m_queued);
    }
}

void FrameBuilder::release(const hw::model3::VideoFrame* keep)
{
    if (keep != nullptr && m_last == keep) {
        return;
    }
    wait();
    m_last = nullptr;
}

void FrameBuilder::match_geometry(const SceneGeometry& geometry, bool encode_depth)
{
    wait();
    if (m_last != nullptr && !(m_scene.geometry() == geometry)) {
        m_scene.set_geometry(geometry);
        build(*m_last, encode_depth);
    }
}

void FrameBuilder::worker()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
        m_cv.wait(lock, [this] { return m_quit || !m_jobs.empty(); });
        if (m_jobs.empty()) {
            return;
        }
        std::function<void()> job = std::move(m_jobs.front());
        m_jobs.pop_front();
        lock.unlock();
        job();
        lock.lock();
        ++m_done;
        m_cv.notify_all();
    }
}

void FrameBuilder::reset()
{
    wait();
    m_last = nullptr;
    m_scene.reset();
    m_textures.invalidate();
    m_tilegen.reset_scroll();
    forget_mode();
    m_has_frame = false;
}

void FrameBuilder::submit(const hw::model3::VideoFrame& frame, bool encode_depth)
{
    wait();
    m_last = &frame;
    build(frame, encode_depth);
}

void FrameBuilder::build(const hw::model3::VideoFrame& frame, bool encode_depth)
{
    using Clock      = std::chrono::steady_clock;
    const auto since = [](Clock::time_point& t) {
        const Clock::time_point now = Clock::now();
        const double            ms  = std::chrono::duration<double, std::milli>(now - t).count();
        t                           = now;
        return ms;
    };
    const Clock::time_point start = Clock::now();
    Clock::time_point       mark  = start;
    m_textures.submit(frame);
    m_times.textures = since(mark);
    const SceneGeometry& g = m_scene.geometry();
    m_tilegen.set_side_columns(g.columns);
    m_tilegen.set_extend(g.wide_2d && g.widen);
    m_tilegen.set_stretch(g.stretch_2d && g.widen);
    m_tilegen.draw_frame(frame.tilegen_vram, frame.tilegen_regs, frame.tilegen_lines, frame.tilegen_writes);
    m_tilegen.finish_wide();
    m_times.tilegen = since(mark);

    if (frame.centre_letterbox) {
        const auto blank = [](std::span<const u32> layer) {
            return std::all_of(layer.begin(), layer.end(), [](u32 p) { return p == 0; });
        };
        m_scene.set_layers_empty(blank(m_tilegen.layer(0)) && blank(m_tilegen.layer(1)));
    } else {
        m_scene.set_layers_empty(false);
    }

    m_scene.build(frame);
    m_times.scene = since(mark);
    build_frame_plan(m_scene, encode_depth, {m_textures.page_blank(0), m_textures.page_blank(1)}, m_plan);

    // An opaque top layer hides the 3D (Le Mans 24's boot screen draws a full
    // scene under it, Scud Race's a white flash); skip it unless line-of-sight
    // still needs the depth.
    const bool covered = top_layer_hides_3d();
    if (covered && !m_plan.los_active()) {
        m_plan.passes.clear();
        m_plan.fogs.clear();
        m_plan.white_flash = false;
    }
    // 2D screens stay 4:3, even with a small 3D cursor blinking on them.
    constexpr u32 kSettle = 8;
    const bool    seen_3d = !covered && !m_plan.passes.empty() && !m_plan.draws.empty();
    if (g.wide_screen() != m_mode_wide_screen) {
        m_mode_wide_screen = g.wide_screen();
        forget_mode();
    }
    const bool fills = seen_3d && fills_wide_screen();
    m_frames_unlike  = fills != m_mode_3d ? m_frames_unlike + 1 : 0;
    m_unlike_blank   = m_frames_unlike != 0 && (m_unlike_blank || !seen_3d);
    if (m_frames_unlike >= kSettle && (!m_mode_3d || m_unlike_blank)) {
        const bool mode_3d = !m_mode_3d;
        forget_mode();
        m_mode_3d = mode_3d;
    }
    const bool screen_2d = !seen_3d || !m_mode_3d || m_unlike_blank;
    if (screen_2d) {
        m_plan.widened = false;
    }
    if (screen_2d && g.wide_screen()) {
        PixelRect& d = m_plan.display;
        d.x          = static_cast<s32>(g.x_offset()) + d.y;
        d.width      = static_cast<s32>(g.x_res()) - 2 * d.y;
        for (ViewportRect& vp : m_plan.viewports) {
            const s32 left   = std::max(vp.scissor.x, d.x);
            const s32 right  = std::min(vp.scissor.x + vp.scissor.width, d.x + d.width);
            vp.scissor.x     = left;
            vp.scissor.width = std::max(right - left, 0);
        }
    }
    plan_layers(screen_2d);
    if (m_replacements != nullptr && !m_replacements->empty()) {
        apply_replacements();
    }
    if (m_dumper != nullptr) {
        m_dumper->scan(m_plan, m_textures, m_hasher);
    }
    m_times.plan = since(mark);

    m_frame_number = frame.frame_number;
    m_has_frame    = true;
    ++m_builds;
    m_times.total = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void FrameBuilder::apply_replacements()
{
    bool any = false;
    for (R3DUniforms& u : m_plan.uniforms) {
        if (u.textureEnabled == 0) {
            continue;
        }
        TextureReplacements::Placement p;
        if (!m_replacements->find(m_hasher.lookup(m_textures, texture_ref(u)), &p)) {
            continue;
        }
        u.replaceInfo = (p.layer + 1) | (std::min(p.max_lod, 15u) << 8);
        u.replaceXY   = p.x | (p.y << 16);
        u.replaceWH   = p.width | (p.height << 16);
        any           = true;
    }
    if (any) {
        for (R3DDraw& d : m_plan.draws) {
            d.variant = r3d_variant(m_plan.uniforms[d.uniforms]);
        }
    }
}

bool FrameBuilder::top_layer_hides_3d() const
{
    const PixelRect& l = m_plan.layer_2d;
    PixelRect        d = m_plan.display;
    if (m_scene.geometry().wide_screen()) {
        // The 4:3 screen: the side columns of a hidden scene go black too.
        d.x     = l.x + 2 * d.y;
        d.width = l.width - 2 * d.y;
    }
    if (l.x > d.x || l.y > d.y || l.x + l.width < d.x + d.width || l.y + l.height < d.y + d.height) {
        return false;
    }
    const std::span<const u32> top = m_tilegen.layer(1);
    for (u32 y = 0; y < TileGen::kHeight; y++) {
        const u32* row = top.data() + static_cast<usize>(y) * TileGen::kWidth;
        for (u32 x = 0; x < TileGen::kVisibleWidth; x++) {
            if ((row[x] >> 24) != 0xFFu) {
                return false;
            }
        }
    }
    return true;
}

void FrameBuilder::forget_mode()
{
    m_mode_3d       = false;
    m_unlike_blank  = false;
    m_frames_unlike = 0;
}

bool FrameBuilder::fills_wide_screen() const
{
    const SceneGeometry& g = m_scene.geometry();
    if (!g.wide_screen()) {
        return true;
    }
    // A cursor may stick out of the 4:3 screen a little.
    const float slack = static_cast<float>(g.x_offset()) / 2.0f;
    const float left  = static_cast<float>(g.x_offset()) - slack;
    const float right = static_cast<float>(g.x_offset() + g.x_res()) + slack;
    const auto reaches = [&](const PixelRect& r) {
        return r.width > 0 && r.height > 0 && (static_cast<float>(r.x) < left || static_cast<float>(r.x + r.width) > right);
    };
    // A menu cursor is a handful of polygons; more than this is a scene.
    constexpr u32 kSmallVertices = 3000;
    u32           vertices       = 0;
    for (const R3DDraw& d : m_plan.draws) {
        vertices += reaches(m_plan.viewports[d.viewport].scissor) ? d.vertex_count : 0;
    }
    if (vertices > kSmallVertices) {
        return true;
    }
    for (const R3DDraw& d : m_plan.draws) {
        const PixelRect& scissor = m_plan.viewports[d.viewport].scissor;
        if (!reaches(scissor)) {
            continue;
        }
        const float                    clip_left  = static_cast<float>(scissor.x);
        const float                    clip_right = static_cast<float>(scissor.x + scissor.width);
        const std::span<const FVertex> region = d.dynamic ? m_scene.ram_vertices() : m_scene.rom_vertices();
        const PixelRect&               vp     = m_plan.viewports[d.viewport].viewport;
        const float*                   P      = m_plan.uniforms[d.uniforms].projMat;
        const float*                   M      = m_plan.models[d.model].modelMat;
        const usize end = std::min<usize>(static_cast<usize>(d.first_vertex) + d.vertex_count, region.size());
        for (usize first = d.first_vertex; first + 3 <= end; first += 3) {
            float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
            bool  behind = false;
            for (usize i = first; i < first + 3; i++) {
                const float* v = region[i].base.pos;
                float        view[4];
                for (int r = 0; r < 4; r++) {
                    view[r] = M[r] * v[0] + M[4 + r] * v[1] + M[8 + r] * v[2] + M[12 + r] * v[3];
                }
                float clip[4];
                for (int r = 0; r < 4; r++) {
                    clip[r] = P[r] * view[0] + P[4 + r] * view[1] + P[8 + r] * view[2] + P[12 + r] * view[3];
                }
                if (!(clip[3] > 0.0f)) {
                    behind = true;
                    break;
                }
                const float x = static_cast<float>(vp.x) + (clip[0] / clip[3] + 1.0f) * 0.5f * static_cast<float>(vp.width);
                const float y = clip[1] / clip[3];
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
            if (behind || y1 < -1.0f || y0 > 1.0f || x1 < clip_left || x0 > clip_right) {
                continue;
            }
            if (std::max(x0, clip_left) < left || std::min(x1, clip_right) > right) {
                return true;
            }
        }
    }
    return false;
}

std::span<const u32> FrameBuilder::layer(int index) const
{
    return m_tilegen.side_columns() != 0 ? m_tilegen.wide_layer(index) : m_tilegen.layer(index);
}

void FrameBuilder::plan_layers(bool screen_2d)
{
    const SceneGeometry& g = m_scene.geometry();
    for (int i = 0; i < 2; i++) {
        LayerDraw& d = m_plan.layers[i];
        d.rect       = m_plan.layer_2d;
        d.uv_scale   = static_cast<float>(TileGen::kVisibleWidth) / static_cast<float>(TileGen::kWidth);
        d.clip_lo    = 0.0f;
        d.clip_hi    = 1.0f;
    }
    const u32 side = m_tilegen.side_columns();
    if (side == 0) {
        return;
    }
    // 2D-only frames are pillarboxed.
    if (screen_2d) {
        m_tilegen.clear_sides();
    } else if (!m_plan.widened) {
        m_tilegen.keep_scrolled_sides();
    }
    const u32 width = m_tilegen.wide_width();
    for (LayerDraw& d : m_plan.layers) {
        d.rect.x -= static_cast<s32>(side * g.render_scale);
        d.rect.width = static_cast<s32>(width * g.render_scale);
        d.uv_scale   = 1.0f;
    }
}

}  // namespace sm2::render::model3
