// Direct3D 9 backend: the way the original draws, and the only one that runs on Windows XP. The rules a backend keeps
// are checked by tests/test_render_backend.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "render/d3d9/d3d9_device.h"
#include "render/d3d9/d3d9_resources.h"
#include "render/d3d9/d3d9_states.h"
#include "render/device.h"

namespace nfsu::render::d3d9 {
namespace {

constexpr uint32_t kStreams = 8;
constexpr uint32_t kTextures = 16;  // pixel samplers of shader model 2
constexpr uint32_t kAllTextures = (1u << kTextures) - 1;
constexpr uint32_t kVertexConstants = 256;
constexpr uint32_t kPixelConstants = 32;
constexpr DWORD kUnknownState = 0xFFFFFFFFu;

// d3d9.dll is loaded at run time instead of linking d3d9.lib (re-playbook HANDBUCH.md section 3): without DirectX 9 the
// program still starts and can say what is missing. The DLL stays loaded until the process ends.
IDirect3D9* create_d3d9() {
    HMODULE dll = LoadLibraryA("d3d9.dll");
    if (!dll) throw std::runtime_error("d3d9.dll is missing: please install DirectX 9.0c");
    using Create = IDirect3D9*(WINAPI*)(UINT);
    // NOLINTNEXTLINE(bugprone-casting-through-void): through void* for GetProcAddress, otherwise C4191
    const auto create = reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "Direct3DCreate9")));
    if (!create) throw std::runtime_error("d3d9.dll has no Direct3DCreate9: please install DirectX 9.0c");
    return create(D3D_SDK_VERSION);
}

// Screen asleep or locked, or no graphics card. Every other error stays an error.
bool no_device(HRESULT hr) {
    return hr == D3DERR_NOTAVAILABLE || hr == D3DERR_DEVICELOST;
}

class D3d9Device final : public Device, private ResourceObserver {
public:
    explicit D3d9Device(const DeviceDesc& desc)
        : serial_(next_device_serial()),
          look_(desc.look),
          reflections_(desc.reflections),
          vsync_(desc.vsync),
          context_(std::make_shared<Context>()) {
        d3d_ = ComPtr<IDirect3D9>(create_d3d9());
        if (!d3d_) throw std::runtime_error("Direct3DCreate9 failed (is DirectX 9.0c installed?)");
        D3DADAPTER_IDENTIFIER9 id = {};
        if (SUCCEEDED(d3d_->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id)))
            log_line("Grafik: %s (%s)", id.Description, id.Driver);

        params_.Windowed = TRUE;
        params_.SwapEffect = D3DSWAPEFFECT_DISCARD;
        params_.BackBufferFormat = D3DFMT_UNKNOWN;
        params_.BackBufferWidth = UINT(desc.width);
        params_.BackBufferHeight = UINT(desc.height);
        params_.EnableAutoDepthStencil = TRUE;
        params_.AutoDepthStencilFormat = D3DFMT_D24S8;
        params_.PresentationInterval = desc.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
        params_.hDeviceWindow = static_cast<HWND>(desc.window);
        create_device(desc.allow_null);
        d_ = context_->device.get();
        log_line("D3D9-Gerät %dx%d", desc.width, desc.height);
        read_limits();

        back_target_ = std::make_unique<D3d9RenderTarget>(context_);
        context_->observer = this;
        start_state();
    }

    ~D3d9Device() override {
        context_->observer = nullptr;
        unbind_all();
    }
    D3d9Device(const D3d9Device&) = delete;
    D3d9Device& operator=(const D3d9Device&) = delete;
    D3d9Device(D3d9Device&&) = delete;
    D3d9Device& operator=(D3d9Device&&) = delete;
    uint64_t serial() const override { return serial_; }
    Backend backend() const override { return Backend::Direct3D9; }
    Look look() const override { return look_; }
    Reflections reflections() const override { return reflections_; }
    uint32_t max_samples(Format color) const override {
        return color == Format::RGBA16F ? max_float_samples_ : max_samples_;
    }
    // ---- frame ----
    bool begin_frame(uint32_t clear_argb) override {
        const HRESULT hr = restore();
        if (hr != std::exchange(restored_, hr))
            log_line("Direct3D 9: frames %s, HRESULT %ld", FAILED(hr) ? "refused" : "again", long(hr));
        if (FAILED(hr)) return false;
        set_render_target(back_target_.get());
        set_scissor_enabled(false);
        clear(ClearPlanes::ColorDepth, clear_argb, 1.0, 0);
        return SUCCEEDED(d_->BeginScene());
    }
    void end_frame(bool present) override {
        d_->EndScene();
        if (present) d_->Present(nullptr, nullptr, nullptr, nullptr);
    }
    void set_vsync(bool enabled) override {
        if (std::exchange(vsync_, enabled) == enabled) return;
        params_.PresentationInterval = enabled ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
        if (FAILED(reset())) log_line("VSync switch failed, will retry");
    }
    void resize(int width, int height) override {
        if (exclusive_ || width <= 0 || height <= 0) return;
        params_.BackBufferWidth = UINT(width);
        params_.BackBufferHeight = UINT(height);
        if (FAILED(reset())) log_line("Reset nach Größenänderung fehlgeschlagen, später erneut");
    }
    int width() const override { return back_target_->width(); }
    int height() const override { return back_target_->height(); }
    bool set_windowed(int width, int height) override {
        params_.Windowed = TRUE;
        params_.BackBufferFormat = D3DFMT_UNKNOWN;
        params_.FullScreen_RefreshRateInHz = 0;
        params_.BackBufferWidth = UINT(width);
        params_.BackBufferHeight = UINT(height);
        const HRESULT hr = reset();
        if (FAILED(hr)) {
            log_line("Reset ins Fenster %dx%d fehlgeschlagen, HRESULT %ld", width, height, long(hr));
            return false;
        }
        exclusive_ = false;
        return true;
    }

    bool find_mode(int width, int height, DisplayMode& out) const override {
        const UINT n = d3d_->GetAdapterModeCount(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8);
        bool found = false;
        long best = 0;
        for (UINT i = 0; i < n; ++i) {
            D3DDISPLAYMODE m;
            if (FAILED(d3d_->EnumAdapterModes(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8, i, &m))) continue;
            // The nearest mode by size, then the highest refresh rate.
            const long cost = labs(long(m.Width) - width) + labs(long(m.Height) - height);
            if (!found || cost < best || (cost == best && m.RefreshRate > out.refresh_rate)) {
                out = {int(m.Width), int(m.Height), m.RefreshRate};
                best = cost;
                found = true;
            }
        }
        return found;
    }

    bool set_exclusive(const DisplayMode& mode) override {
        const D3DPRESENT_PARAMETERS old = params_;
        params_.Windowed = FALSE;
        params_.BackBufferFormat = D3DFMT_X8R8G8B8;
        params_.BackBufferWidth = UINT(mode.width);
        params_.BackBufferHeight = UINT(mode.height);
        params_.FullScreen_RefreshRateInHz = mode.refresh_rate;
        const HRESULT hr = reset();
        if (SUCCEEDED(hr)) {
            exclusive_ = true;
            return true;
        }
        log_line("Vollbild %dx%d %u Hz abgelehnt, HRESULT %ld", mode.width, mode.height, mode.refresh_rate, long(hr));
        params_ = old;
        params_.Windowed = TRUE;
        params_.BackBufferFormat = D3DFMT_UNKNOWN;
        params_.FullScreen_RefreshRateInHz = 0;
        exclusive_ = false;
        reset();
        return false;
    }

    bool exclusive() const override { return exclusive_; }
    bool lost() const override { return d_->TestCooperativeLevel() == D3DERR_DEVICELOST; }

    bool read_back_buffer(std::vector<uint8_t>& bgra) override {
        const ComPtr<IDirect3DSurface9> back = back_target_->color_surface();
        D3DSURFACE_DESC desc;
        if (!back || FAILED(back->GetDesc(&desc))) return false;
        if (desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8) return false;
        ComPtr<IDirect3DSurface9> copy;
        D3DLOCKED_RECT lr;
        if (FAILED(d_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                                   nullptr)) ||
            FAILED(d_->GetRenderTargetData(back.get(), copy.get())) ||
            FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY)))
            return false;
        const size_t row = size_t(desc.Width) * 4;
        bgra.resize(row * desc.Height);
        for (UINT y = 0; y < desc.Height; ++y)
            std::memcpy(&bgra[y * row], static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch, row);
        copy->UnlockRect();
        return true;
    }

    bool save_screenshot(const std::string& path) override {
        std::vector<uint8_t> bgra;
        return read_back_buffer(bgra) && write_bmp(path, uint32_t(width()), uint32_t(height()), bgra);
    }

    // ---- targets and raster state ----

    RenderTarget* back_buffer_target() const override { return back_target_.get(); }
    RenderTarget* current_target() const override { return target_; }

    void set_render_target(RenderTarget* target) override {
        auto* t = target ? static_cast<D3d9RenderTarget*>(target) : back_target_.get();
        if (t != target_) {
            // Not both read and drawn into.
            if (const IDirect3DBaseTexture9* base = t->base_texture())
                for (uint32_t i = 0; i < kTextures; ++i)
                    if (set_textures_[i] == base) set_d3d_texture(i, nullptr);
            const ComPtr<IDirect3DSurface9> depth = t->depth_surface();
            d_->SetRenderTarget(0, t->color_surface().get());
            d_->SetDepthStencilSurface(depth.get());
            D3DSURFACE_DESC desc = {};
            has_depth_ = depth && SUCCEEDED(depth->GetDesc(&desc));
            has_stencil_ = has_depth_ && desc.Format == D3DFMT_D24S8;
            target_ = t;
            changed_textures_ = kAllTextures;  // the old target may be a texture again
        }
        set_viewport({0, 0, t->width(), t->height()});
        set_scissor(0, 0, t->width(), t->height());
    }

    void set_viewport(const Viewport& v) override {
        if (v.width <= 0 || v.height <= 0) return;
        viewport_ = v;
        const D3DVIEWPORT9 vp = {DWORD(v.x), DWORD(v.y), DWORD(v.width), DWORD(v.height), 0.0f, 1.0f};
        d_->SetViewport(&vp);
    }
    Viewport viewport() const override { return viewport_; }

    void set_scissor(int x, int y, int width, int height) override {
        scissor_ = {x, y, x + width, y + height};
        d_->SetScissorRect(&scissor_);
    }
    void set_scissor_enabled(bool enabled) override {
        scissor_enabled_ = enabled;
        render_state(D3DRS_SCISSORTESTENABLE, enabled ? TRUE : FALSE);
    }

    void clear(ClearPlanes planes, uint32_t argb, double depth_value, int stencil_value) override {
        DWORD flags = D3DCLEAR_TARGET;
        if (planes != ClearPlanes::Color && has_depth_) flags |= D3DCLEAR_ZBUFFER;
        if (planes == ClearPlanes::All && has_stencil_) flags |= D3DCLEAR_STENCIL;
        // The whole target: Direct3D 9 would only clear the viewport.
        const Viewport saved = viewport_;
        const Viewport full = {0, 0, target_->width(), target_->height()};
        const bool part = saved.x || saved.y || saved.width != full.width || saved.height != full.height;
        if (part) set_viewport(full);
        d_->Clear(0, nullptr, flags, argb, float(depth_value), DWORD(stencil_value));
        if (part) set_viewport(saved);
    }

    void set_blend_color(float r, float g, float b, float a) override {
        blend_color_ = {r, g, b, a};
        const auto byte = [](float v) { return DWORD(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        render_state(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(byte(a), byte(r), byte(g), byte(b)));
    }

    void copy_scaled(RenderTarget* from, const Viewport& part, RenderTarget* to) override {
        const ComPtr<IDirect3DSurface9> source = static_cast<D3d9RenderTarget*>(from)->color_surface();
        const ComPtr<IDirect3DSurface9> target = static_cast<D3d9RenderTarget*>(to)->color_surface();
        const RECT rect = {part.x, part.y, part.x + part.width, part.y + part.height};
        if (source && target) d_->StretchRect(source.get(), &rect, target.get(), nullptr, D3DTEXF_LINEAR);
    }

    // ---- resources ----

    std::unique_ptr<Texture> create_texture(const TextureDesc& desc) override {
        return checked(std::make_unique<D3d9Texture>(desc, context_), "texture", desc.render_target);
    }
    std::unique_ptr<CubeTexture> create_cube_texture(const CubeTextureDesc& desc) override {
        return checked(std::make_unique<D3d9CubeTexture>(desc, context_), "cube texture", desc.render_target);
    }
    std::unique_ptr<Buffer> create_buffer(const BufferDesc& desc) override {
        return checked(std::make_unique<D3d9Buffer>(desc, context_), "buffer");
    }
    std::unique_ptr<Shader> create_shader(ShaderStage stage, const ShaderCode& code) override {
        return std::make_unique<D3d9Shader>(stage, code, *context_);
    }
    std::unique_ptr<Program> create_program(const ProgramDesc& desc) override {
        return std::make_unique<D3d9Program>(desc);
    }
    std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc& desc) override {
        const auto* program = dynamic_cast<const D3d9Program*>(desc.program);
        if (!program || !desc.layout) throw std::runtime_error("Direct3D 9: pipeline without program or vertex layout");
        return std::make_unique<D3d9Pipeline>(desc, program->shaders(), context_);
    }
    std::unique_ptr<RenderTarget> create_render_target(Texture* color, uint32_t level, Texture* depth) override {
        return std::make_unique<D3d9RenderTarget>(static_cast<D3d9Texture*>(color), level,
                                                  static_cast<D3d9Texture*>(depth), context_);
    }
    std::unique_ptr<RenderTarget> create_cube_render_target(CubeTexture* cube, CubeFace face, uint32_t level,
                                                            Texture* depth) override {
        return std::make_unique<D3d9RenderTarget>(static_cast<D3d9CubeTexture*>(cube), face, level,
                                                  static_cast<D3d9Texture*>(depth), context_);
    }
    std::unique_ptr<Query> create_query() override { return std::make_unique<D3d9Query>(context_); }

    // ---- drawing ----

    void bind_pipeline(Pipeline* pipeline) override {
        if (pipeline == pipeline_) return;
        pipeline_ = static_cast<D3d9Pipeline*>(pipeline);
        if (!pipeline_) return;
        const PipelineDesc& p = pipeline_->desc();
        render_state(D3DRS_ZENABLE, p.depth.test ? D3DZB_TRUE : D3DZB_FALSE);
        render_state(D3DRS_ZWRITEENABLE, p.depth.write ? TRUE : FALSE);
        render_state(D3DRS_ZFUNC, d3d_compare(p.depth.func));
        render_state(D3DRS_ALPHABLENDENABLE, p.blend.enabled ? TRUE : FALSE);
        render_state(D3DRS_SRCBLEND, d3d_blend(p.blend.src));
        render_state(D3DRS_DESTBLEND, d3d_blend(p.blend.dst));
        render_state(D3DRS_CULLMODE, d3d_cull(p.cull));
        render_state(D3DRS_ALPHATESTENABLE, p.alpha_test ? TRUE : FALSE);
        render_state(D3DRS_ALPHAFUNC, d3d_compare(p.alpha_func));
        render_state(D3DRS_ALPHAREF, DWORD(std::lround(std::clamp(p.alpha_ref, 0.0f, 1.0f) * 255.0f)));
        render_state(D3DRS_COLORWRITEENABLE, (p.color_mask.r ? D3DCOLORWRITEENABLE_RED : 0u) |
                                                 (p.color_mask.g ? D3DCOLORWRITEENABLE_GREEN : 0u) |
                                                 (p.color_mask.b ? D3DCOLORWRITEENABLE_BLUE : 0u) |
                                                 (p.color_mask.a ? D3DCOLORWRITEENABLE_ALPHA : 0u));
    }

    void set_vertex_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t stride) override {
        if (slot < kStreams) streams_[slot] = {static_cast<D3d9Buffer*>(buffer), offset, stride};
    }
    void set_index_buffer(Buffer* buffer) override { index_buffer_ = static_cast<D3d9Buffer*>(buffer); }

    void set_texture(uint32_t slot, Texture* texture, const SamplerDesc& sampler) override {
        if (slot >= kTextures) return;
        textures_[slot] = {static_cast<D3d9Texture*>(texture), nullptr, sampler};
        changed_textures_ |= 1u << slot;
    }
    void set_cube_texture(uint32_t slot, CubeTexture* texture, const SamplerDesc& sampler) override {
        if (slot >= kTextures) return;
        textures_[slot] = {nullptr, static_cast<D3d9CubeTexture*>(texture), sampler};
        changed_textures_ |= 1u << slot;
    }

    void set_constant_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) override {
        if (slot < kTextures) uniforms_[slot] = {static_cast<D3d9Buffer*>(buffer), offset, size};
    }
    void bind_uniform_range(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) override {
        set_constant_buffer(slot, buffer, offset, size);
    }
    uint32_t uniform_buffer_alignment() const override { return 16; }

    void draw(PrimitiveTopology topology, uint32_t first_vertex, uint32_t vertex_count,
              uint32_t instance_count) override {
        const Primitives p = primitives(topology, vertex_count);
        if (!p.count || !prepare()) return;
        apply_streams();
        for (uint32_t i = 0; i < instance_count; ++i) {
            apply_constants(i);
            d_->DrawPrimitive(p.type, first_vertex, p.count);
        }
    }

    // NOLINTNEXTLINE(readability-function-size): render::Device gives the parameters
    void draw_indexed(PrimitiveTopology topology, uint32_t index_count, uint32_t first_index, int32_t base_vertex,
                      uint32_t instance_count, uint32_t vertex_count) override {
        const Primitives p = primitives(topology, index_count);
        if (!p.count || !index_buffer_ || !streams_[0].buffer || !streams_[0].stride || !prepare()) return;
        apply_streams();
        if (index_buffer_->indices() != set_indices_) {
            set_indices_ = index_buffer_->indices();
            d_->SetIndices(set_indices_);
        }
        if (!vertex_count)
            vertex_count =
                (streams_[0].buffer->size() - streams_[0].offset) / streams_[0].stride - uint32_t(base_vertex);
        for (uint32_t i = 0; i < instance_count; ++i) {
            apply_constants(i);
            d_->DrawIndexedPrimitive(p.type, base_vertex, 0, vertex_count, first_index, p.count);
        }
    }

    void draw_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                        uint32_t stride) override {
        const Primitives p = primitives(topology, vertex_count);
        if (!p.count || !prepare()) return;
        apply_constants(0);
        d_->DrawPrimitiveUP(p.type, p.count, vertices, stride);
        set_streams_[0] = {};  // the call unsets stream 0
    }

    // NOLINTNEXTLINE(readability-function-size): render::Device gives the parameters
    void draw_indexed_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                                uint32_t stride, const void* indices, uint32_t index_count, bool index32) override {
        const Primitives p = primitives(topology, index_count);
        if (!p.count || !prepare()) return;
        apply_constants(0);
        d_->DrawIndexedPrimitiveUP(p.type, 0, vertex_count, p.count, indices, index32 ? D3DFMT_INDEX32 : D3DFMT_INDEX16,
                                   vertices, stride);
        set_streams_[0] = {};  // the call unsets stream 0 and the indices
        set_indices_ = nullptr;
    }

    // ---- save / restore ----

    StateSnapshot save_state() const override {
        StateSnapshot s;
        s.target = target_;
        s.viewport = viewport_;
        s.scissor_x = scissor_.left;
        s.scissor_y = scissor_.top;
        s.scissor_w = scissor_.right - scissor_.left;
        s.scissor_h = scissor_.bottom - scissor_.top;
        s.scissor_enabled = scissor_enabled_;
        s.pipeline = pipeline_;
        for (uint32_t i = 0; i < kStreams; ++i) {
            s.vertex_buffers[i] = streams_[i].buffer;
            s.vertex_offsets[i] = streams_[i].offset;
            s.vertex_strides[i] = streams_[i].stride;
        }
        s.index_buffer = index_buffer_;
        for (uint32_t i = 0; i < kTextures; ++i) {
            s.textures[i] = textures_[i].texture;
            s.cube_textures[i] = textures_[i].cube;
            s.sampler_descs[i] = textures_[i].sampler;
            s.uniform_buffers[i] = uniforms_[i].buffer;
            s.uniform_offsets[i] = uniforms_[i].offset;
            s.uniform_sizes[i] = uniforms_[i].size;
        }
        std::copy(blend_color_.begin(), blend_color_.end(), s.blend_color);
        return s;
    }

    void restore_state(const StateSnapshot& s) override {
        set_render_target(alive(s.target));
        set_viewport(s.viewport);
        set_scissor(s.scissor_x, s.scissor_y, s.scissor_w, s.scissor_h);
        set_scissor_enabled(s.scissor_enabled);
        set_blend_color(s.blend_color[0], s.blend_color[1], s.blend_color[2], s.blend_color[3]);
        for (uint32_t i = 0; i < kStreams; ++i)
            set_vertex_buffer(i, alive(s.vertex_buffers[i]), s.vertex_offsets[i], s.vertex_strides[i]);
        set_index_buffer(alive(s.index_buffer));
        bind_pipeline(alive(s.pipeline));
        for (uint32_t i = 0; i < kTextures; ++i) {
            if (CubeTexture* cube = alive(s.cube_textures[i]))
                set_cube_texture(i, cube, s.sampler_descs[i]);
            else
                set_texture(i, alive(s.textures[i]), s.sampler_descs[i]);
            set_constant_buffer(i, alive(s.uniform_buffers[i]), s.uniform_offsets[i], s.uniform_sizes[i]);
        }
    }

private:
    struct StreamSlot {
        D3d9Buffer* buffer = nullptr;
        uint32_t offset = 0;
        uint32_t stride = 0;
    };
    struct SetStream {  // what the Direct3D device has
        IDirect3DVertexBuffer9* buffer = nullptr;
        uint32_t offset = 0;
        uint32_t stride = 0;
    };
    struct TextureSlot {
        D3d9Texture* texture = nullptr;
        D3d9CubeTexture* cube = nullptr;
        SamplerDesc sampler;
    };
    struct UniformSlot {
        D3d9Buffer* buffer = nullptr;
        uint32_t offset = 0;
        uint32_t size = 0;
    };

    template <class Interface>
    Interface* alive(Interface* resource) const {
        return resource && context_->alive.count(resource) ? resource : nullptr;
    }

    // A resource the card refuses is an error, except while the device is lost: then the reset creates it.
    template <class Resource>
    std::unique_ptr<Resource> checked(std::unique_ptr<Resource> resource, const char* what,
                                      bool comes_back = false) const {
        if (!resource->valid() && (!comes_back || d_->TestCooperativeLevel() == D3D_OK))
            throw std::runtime_error(std::string("Direct3D 9: cannot create ") + what);
        return resource;
    }

    // Device without a picture (D3DDEVTYPE_NULLREF, part of the normal runtime): takes every call and draws nothing.
    // With a locked or sleeping screen Direct3D 9 has no HAL device (D3DERR_NOTAVAILABLE) and unattended runs would not
    // get to the first frame. There is no WARP for Direct3D 9. NFSU_SOFTWARE_DEVICE=1 (only for tests) takes it always.
    void create_device(bool allow_null) {
        // Without D3DCREATE_FPU_PRESERVE Direct3D sets the FPU to 24 bits, as in the original (Caliko06 rt.h).
        IDirect3DDevice9** out = context_->device.put();
        const auto create = [&](D3DDEVTYPE type, DWORD vertices, D3DFORMAT depth) {
            params_.AutoDepthStencilFormat = depth;
            return d3d_->CreateDevice(D3DADAPTER_DEFAULT, type, params_.hDeviceWindow, vertices, &params_, out);
        };
        HRESULT hr = D3DERR_NOTAVAILABLE;
        if (!allow_null || !std::getenv("NFSU_SOFTWARE_DEVICE")) {
            hr = create(D3DDEVTYPE_HAL, D3DCREATE_HARDWARE_VERTEXPROCESSING, D3DFMT_D24S8);
            if (FAILED(hr)) hr = create(D3DDEVTYPE_HAL, D3DCREATE_SOFTWARE_VERTEXPROCESSING, D3DFMT_D16);
        }
        if (no_device(hr) && allow_null) {
            const long refused = long(hr);
            hr = create(D3DDEVTYPE_NULLREF, D3DCREATE_SOFTWARE_VERTEXPROCESSING, D3DFMT_D24S8);
            if (FAILED(hr)) hr = create(D3DDEVTYPE_NULLREF, D3DCREATE_SOFTWARE_VERTEXPROCESSING, D3DFMT_D16);
            if (SUCCEEDED(hr))
                log_line("Grafik: kein Gerät der Grafikkarte (HRESULT %ld), Gerät ohne Rastern (NULLREF)", refused);
        }
        if (SUCCEEDED(hr)) return;
        const std::string what = "CreateDevice fehlgeschlagen, HRESULT " + std::to_string(hr);
        if (no_device(hr)) throw NoDeviceError(what);
        throw std::runtime_error(what);
    }

    void read_limits() {
        D3DCAPS9 caps = {};
        if (SUCCEEDED(d_->GetDeviceCaps(&caps)) && caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC)
            max_anisotropy_ = (std::max)(DWORD(1), caps.MaxAnisotropy);
        D3DDEVICE_CREATION_PARAMETERS made = {};
        D3DDISPLAYMODE mode = {};
        if (FAILED(d_->GetCreationParameters(&made)) || FAILED(d_->GetDisplayMode(0, &mode))) return;
        max_samples_ = most_samples(made, D3DFMT_A8R8G8B8);
        constexpr DWORD kUse = D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING | D3DUSAGE_QUERY_FILTER;
        if (SUCCEEDED(d3d_->CheckDeviceFormat(made.AdapterOrdinal, made.DeviceType, mode.Format, kUse, D3DRTYPE_TEXTURE,
                                              D3DFMT_A16B16G16R16F)))
            max_float_samples_ = most_samples(made, D3DFMT_A16B16G16R16F);
    }

    uint32_t most_samples(const D3DDEVICE_CREATION_PARAMETERS& made, D3DFORMAT color) const {
        const auto supports = [&](D3DFORMAT format, uint32_t samples) {
            return SUCCEEDED(d3d_->CheckDeviceMultiSampleType(made.AdapterOrdinal, made.DeviceType, format, TRUE,
                                                              D3DMULTISAMPLE_TYPE(samples), nullptr));
        };
        for (const uint32_t samples : {8u, 4u, 2u})
            if (supports(color, samples) && supports(D3DFMT_D24S8, samples)) return samples;
        return 1;
    }

    // The enhanced look reads mipmapped textures with the anisotropic filter.
    DWORD min_filter(const SamplerDesc& s) const {
        const bool anisotropic = look_ == Look::Enhanced && max_anisotropy_ > 1 && s.min_filter == Filter::Linear &&
                                 s.mip_filter != MipFilter::None;
        return anisotropic ? DWORD(D3DTEXF_ANISOTROPIC) : d3d_filter(s.min_filter);
    }

    // Brings a lost device back if it can be had. An error: not yet.
    HRESULT restore() {
        const HRESULT state = d_->TestCooperativeLevel();
        if (state == D3D_OK) return reset_failed_ ? reset() : D3D_OK;
        if (state == D3DERR_DEVICELOST) return state;
        if (state == D3DERR_DEVICENOTRESET) return reset();
        throw std::runtime_error("D3D9-Gerät unbrauchbar, HRESULT " + std::to_string(state));
    }

    // Everything in D3DPOOL_DEFAULT has to be gone before Reset, also what the Direct3D device still holds.
    HRESULT reset() {
        unbind_all();
        back_target_->set_surfaces({}, {});
        for (VolatileResource* r : context_->volatiles) r->release();
        const HRESULT hr = d_->Reset(&params_);
        reset_failed_ = FAILED(hr);
        if (FAILED(hr)) return hr;
        for (VolatileResource* r : context_->volatiles) r->create();
        start_state();
        return hr;
    }

    void unbind_all() {
        ComPtr<IDirect3DSurface9> back;
        d_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put());
        if (back) d_->SetRenderTarget(0, back.get());
        d_->SetDepthStencilSurface(nullptr);
        for (uint32_t i = 0; i < kTextures; ++i) d_->SetTexture(i, nullptr);
        for (uint32_t i = 0; i < kStreams; ++i) d_->SetStreamSource(i, nullptr, 0, 0);
        d_->SetIndices(nullptr);
        d_->SetVertexShader(nullptr);
        d_->SetPixelShader(nullptr);
        // Direct3D keeps a counted reference to what it draws with, so a freed resource lives on there until now.
        set_textures_ = {};
        set_streams_ = {};
        set_indices_ = nullptr;
    }

    // A new or reset device has the default states of Direct3D 9 and the back buffer as target.
    void start_state() {
        ComPtr<IDirect3DSurface9> color, depth;
        d_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, color.put());
        d_->GetDepthStencilSurface(depth.put());
        back_target_->set_surfaces(color, depth);
        set_render_states_.fill(kUnknownState);
        for (auto& s : set_samplers_) s.fill(kUnknownState);
        set_textures_ = {};
        set_streams_ = {};
        set_indices_ = nullptr;
        set_declaration_ = nullptr;
        set_vs_ = nullptr;
        set_ps_ = nullptr;
        shaders_known_ = false;
        // No number a shader gets, so the first upload always differs.
        std::memset(&vs_constants_, 0xff, sizeof(vs_constants_));
        std::memset(&ps_constants_, 0xff, sizeof(ps_constants_));
        render_state(D3DRS_LIGHTING, FALSE);
        for (uint32_t i = 0; i < kTextures; ++i) sampler_state(i, D3DSAMP_MAXANISOTROPY, max_anisotropy_);
        pipeline_ = nullptr;
        target_ = nullptr;
        set_render_target(nullptr);
        set_scissor_enabled(scissor_enabled_);
        set_blend_color(blend_color_[0], blend_color_[1], blend_color_[2], blend_color_[3]);
    }

    void render_state(D3DRENDERSTATETYPE state, DWORD value) {
        DWORD& known = set_render_states_[size_t(state)];
        if (known == value && value != kUnknownState) return;
        known = value;
        d_->SetRenderState(state, value);
    }

    void sampler_state(uint32_t slot, D3DSAMPLERSTATETYPE state, DWORD value) {
        DWORD& known = set_samplers_[slot][size_t(state)];
        if (known == value) return;
        known = value;
        d_->SetSamplerState(slot, state, value);
    }

    void set_d3d_texture(uint32_t slot, IDirect3DBaseTexture9* texture) {
        if (set_textures_[slot] == texture) return;
        set_textures_[slot] = texture;
        d_->SetTexture(slot, texture);
    }

    // Declaration, shaders and textures. false: nothing to draw with.
    bool prepare() {
        if (!pipeline_) return false;
        const ShaderPair& shaders = pipeline_->shaders();
        if (set_declaration_ != pipeline_->declaration()) {
            set_declaration_ = pipeline_->declaration();
            d_->SetVertexDeclaration(set_declaration_);
        }
        if (!shaders_known_ || set_vs_ != shaders.vertex.get()) {
            set_vs_ = shaders.vertex.get();
            d_->SetVertexShader(set_vs_);
        }
        if (!shaders_known_ || set_ps_ != shaders.pixel.get()) {
            set_ps_ = shaders.pixel.get();
            d_->SetPixelShader(set_ps_);
        }
        shaders_known_ = true;
        if (changed_textures_) apply_textures();
        return true;
    }

    void apply_textures() {
        const IDirect3DBaseTexture9* drawn_into = target_->base_texture();
        for (uint32_t i = 0; i < kTextures; ++i) {
            if (!(changed_textures_ & 1u << i)) continue;
            const TextureSlot& t = textures_[i];
            IDirect3DBaseTexture9* base = nullptr;
            if (t.texture) base = t.texture->texture();
            if (t.cube) base = t.cube->texture();
            if (base == drawn_into) base = nullptr;
            set_d3d_texture(i, base);
            if (!base) continue;
            sampler_state(i, D3DSAMP_ADDRESSU, d3d_address(t.sampler.address_u));
            sampler_state(i, D3DSAMP_ADDRESSV, d3d_address(t.sampler.address_v));
            sampler_state(i, D3DSAMP_ADDRESSW, d3d_address(t.sampler.address_w));
            sampler_state(i, D3DSAMP_MINFILTER, min_filter(t.sampler));
            sampler_state(i, D3DSAMP_MAGFILTER, d3d_filter(t.sampler.mag_filter));
            sampler_state(i, D3DSAMP_MIPFILTER, d3d_mip_filter(t.sampler.mip_filter));
        }
        changed_textures_ = 0;
    }

    void apply_streams() {
        for (const VertexLayout::Stream& s : pipeline_->streams()) {
            const StreamSlot& want = streams_[s.slot];
            SetStream& have = set_streams_[s.slot];
            IDirect3DVertexBuffer9* vb = want.buffer ? want.buffer->vertices() : nullptr;
            if (have.buffer == vb && have.offset == want.offset && have.stride == want.stride) continue;
            have = {vb, want.offset, want.stride};
            d_->SetStreamSource(s.slot, vb, want.offset, want.stride);
        }
    }

    // The parts of the uniform buffers go to the registers their shader reads them from. Instances are one draw each,
    // with their own part (shader model 2 has no instance number).
    void apply_constants(uint32_t instance) {
        for (const ShaderPair::Block& block : pipeline_->shaders().blocks) {
            const UniformSlot& slot = uniforms_[block.binding];
            if (!slot.buffer) continue;
            const std::vector<uint8_t>& data = slot.buffer->uniforms();
            if (block.ranges.empty()) {
                if (instance > 0 || slot.offset >= data.size()) continue;
                const size_t left = data.size() - slot.offset;
                const size_t bytes = slot.size ? (std::min)(size_t(slot.size), left) : left;
                set_constants(ShaderStage::Vertex, 0, data.data() + slot.offset, uint32_t((bytes + 15) / 16));
                continue;
            }
            for (const ConstantRange& r : block.ranges) {
                if (instance > 0 && r.instance_stride == 0) continue;
                const size_t from = size_t(slot.offset) + r.offset + size_t(instance) * r.instance_stride;
                if (from + size_t(r.count) * 16 > data.size()) continue;
                set_constants(r.stage, r.first_register, data.data() + from, r.count);
            }
        }
    }

    void set_constants(ShaderStage stage, uint32_t first, const uint8_t* data, uint32_t count) {
        const bool vertex = stage == ShaderStage::Vertex;
        const uint32_t limit = vertex ? kVertexConstants : kPixelConstants;
        if (first >= limit) return;
        count = (std::min)(count, limit - first);
        float* known = vertex ? vs_constants_[first].data() : ps_constants_[first].data();
        const size_t bytes = size_t(count) * 16;
        if (std::memcmp(known, data, bytes) == 0) return;
        std::memcpy(known, data, bytes);
        if (vertex)
            d_->SetVertexShaderConstantF(first, known, count);
        else
            d_->SetPixelShaderConstantF(first, known, count);
    }

    void resource_destroyed(const void* resource) override {
        // The Direct3D device holds a reference of its own, only our pointers have to go.
        if (resource == static_cast<const Pipeline*>(pipeline_)) {
            pipeline_ = nullptr;
            set_declaration_ = nullptr;
            shaders_known_ = false;
        }
        if (resource == static_cast<const Buffer*>(index_buffer_)) index_buffer_ = nullptr;
        for (StreamSlot& s : streams_)
            if (resource == static_cast<const Buffer*>(s.buffer)) s = {};
        for (UniformSlot& u : uniforms_)
            if (resource == static_cast<const Buffer*>(u.buffer)) u = {};
        for (TextureSlot& t : textures_) {
            if (resource != static_cast<const Texture*>(t.texture) &&
                resource != static_cast<const CubeTexture*>(t.cube))
                continue;
            t.texture = nullptr;
            t.cube = nullptr;
            changed_textures_ = kAllTextures;
        }
        if (target_ && target_ != back_target_.get() && resource == static_cast<const RenderTarget*>(target_))
            set_render_target(nullptr);
    }

    uint64_t serial_ = 0;
    Look look_ = Look::Original;
    Reflections reflections_ = Reflections::Screen;
    bool vsync_ = true;
    uint32_t max_samples_ = 1;
    uint32_t max_float_samples_ = 0;
    DWORD max_anisotropy_ = 1;
    ComPtr<IDirect3D9> d3d_;
    ContextPtr context_;
    IDirect3DDevice9* d_ = nullptr;
    D3DPRESENT_PARAMETERS params_ = {};
    bool exclusive_ = false;
    bool reset_failed_ = false;
    HRESULT restored_ = D3D_OK;  // what restore() said last, to log only a change

    // What the game has asked for.
    std::unique_ptr<D3d9RenderTarget> back_target_;
    D3d9RenderTarget* target_ = nullptr;
    bool has_depth_ = false, has_stencil_ = false;
    Viewport viewport_;
    RECT scissor_ = {};
    bool scissor_enabled_ = false;
    std::array<float, 4> blend_color_ = {};
    D3d9Pipeline* pipeline_ = nullptr;
    std::array<StreamSlot, kStreams> streams_;
    D3d9Buffer* index_buffer_ = nullptr;
    std::array<TextureSlot, kTextures> textures_;
    uint32_t changed_textures_ = 0;  // a bit for each slot to set before the next draw
    std::array<UniformSlot, kTextures> uniforms_;

    // What the Direct3D device has, to leave out calls that change nothing.
    std::array<DWORD, 256> set_render_states_ = {};
    std::array<std::array<DWORD, 16>, kTextures> set_samplers_ = {};
    std::array<IDirect3DBaseTexture9*, kTextures> set_textures_ = {};
    std::array<SetStream, kStreams> set_streams_;
    IDirect3DIndexBuffer9* set_indices_ = nullptr;
    IDirect3DVertexDeclaration9* set_declaration_ = nullptr;
    IDirect3DVertexShader9* set_vs_ = nullptr;
    IDirect3DPixelShader9* set_ps_ = nullptr;
    bool shaders_known_ = false;
    std::array<std::array<float, 4>, kVertexConstants> vs_constants_ = {};
    std::array<std::array<float, 4>, kPixelConstants> ps_constants_ = {};
};

}  // namespace

std::unique_ptr<Device> create_device(const DeviceDesc& desc) {
    return std::make_unique<D3d9Device>(desc);
}

}  // namespace nfsu::render::d3d9
