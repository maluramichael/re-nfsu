#pragma once
// The renderer as the game sees it. The game owns no graphics API objects, only these interfaces. Backends: Direct3D 9
// in engine/render/d3d9/ (Windows, also XP), OpenGL 4.1 Core in engine/render/gl/. tests/test_render_backend.cpp
// checks what a backend has to keep to.
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "render/backend.h"
#include "render/look.h"
#include "render/types.h"

namespace nfsu::render {

struct TextureData {
    void* bits = nullptr;
    int pitch = 0;
};

class Texture {
public:
    Texture() = default;
    virtual ~Texture() = default;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&&) = delete;
    Texture& operator=(Texture&&) = delete;
    virtual uint32_t width(uint32_t level = 0) const = 0;
    virtual uint32_t height(uint32_t level = 0) const = 0;
    virtual uint32_t mip_levels() const = 0;
    virtual Format format() const = 0;
    virtual bool render_target() const = 0;
    virtual TextureData lock(uint32_t level = 0, LockMode mode = LockMode::Write) = 0;
    virtual void unlock(uint32_t level = 0) = 0;
};

class CubeTexture {
public:
    CubeTexture() = default;
    virtual ~CubeTexture() = default;
    CubeTexture(const CubeTexture&) = delete;
    CubeTexture& operator=(const CubeTexture&) = delete;
    CubeTexture(CubeTexture&&) = delete;
    CubeTexture& operator=(CubeTexture&&) = delete;
    virtual uint32_t edge() const = 0;
    virtual uint32_t mip_levels() const = 0;
    virtual Format format() const = 0;
    virtual bool render_target() const = 0;
    virtual TextureData lock(CubeFace face, uint32_t level = 0, LockMode mode = LockMode::Write) = 0;
    virtual void unlock(CubeFace face, uint32_t level = 0) = 0;
    // Render targets with a full chain of levels: makes the smaller levels from the largest one.
    virtual void build_levels() = 0;
};

class Buffer {
public:
    Buffer() = default;
    virtual ~Buffer() = default;
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&&) = delete;
    Buffer& operator=(Buffer&&) = delete;
    virtual uint32_t size() const = 0;
    virtual BufferKind kind() const = 0;
    virtual void update(uint32_t offset, const void* data, uint32_t bytes) = 0;
    virtual void* lock(uint32_t offset, uint32_t bytes, bool write_only = true) = 0;
    virtual void unlock() = 0;
};

class Shader {
public:
    Shader() = default;
    virtual ~Shader() = default;
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&&) = delete;
    Shader& operator=(Shader&&) = delete;
    virtual ShaderStage stage() const = 0;
};

class Program {
public:
    Program() = default;
    virtual ~Program() = default;
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    Program(Program&&) = delete;
    Program& operator=(Program&&) = delete;
};

class VertexLayout {
public:
    struct Stream {
        uint32_t slot = 0;
        uint32_t stride = 0;
    };
    VertexLayout() = default;
    VertexLayout(std::initializer_list<VertexAttribute> attributes, std::initializer_list<Stream> streams)
        : attributes_(attributes), streams_(streams) {}

    const VertexAttribute* attributes() const { return attributes_.data(); }
    uint32_t attribute_count() const { return static_cast<uint32_t>(attributes_.size()); }
    const Stream* streams() const { return streams_.data(); }
    uint32_t stream_count() const { return static_cast<uint32_t>(streams_.size()); }

private:
    std::vector<VertexAttribute> attributes_;
    std::vector<Stream> streams_;
};

class Pipeline {
public:
    Pipeline() = default;
    virtual ~Pipeline() = default;
    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;
    Pipeline(Pipeline&&) = delete;
    Pipeline& operator=(Pipeline&&) = delete;
};

class RenderTarget {
public:
    RenderTarget() = default;
    virtual ~RenderTarget() = default;
    RenderTarget(const RenderTarget&) = delete;
    RenderTarget& operator=(const RenderTarget&) = delete;
    RenderTarget(RenderTarget&&) = delete;
    RenderTarget& operator=(RenderTarget&&) = delete;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual Texture* color_texture() const = 0;
};

class Query {
public:
    Query() = default;
    virtual ~Query() = default;
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;
    Query(Query&&) = delete;
    Query& operator=(Query&&) = delete;
    virtual void begin() = 0;
    virtual void end() = 0;
    virtual bool available() const = 0;
    virtual uint32_t result() = 0;  // waits until the query result is available
};

struct StateSnapshot {
    RenderTarget* target = nullptr;
    Viewport viewport;
    int scissor_x = 0, scissor_y = 0, scissor_w = 0, scissor_h = 0;
    bool scissor_enabled = false;
    Pipeline* pipeline = nullptr;
    Buffer* vertex_buffers[8] = {};
    uint32_t vertex_offsets[8] = {};
    uint32_t vertex_strides[8] = {};
    Buffer* index_buffer = nullptr;
    Texture* textures[16] = {};
    CubeTexture* cube_textures[16] = {};
    SamplerDesc sampler_descs[16] = {};
    Buffer* uniform_buffers[16] = {};
    uint32_t uniform_offsets[16] = {};
    uint32_t uniform_sizes[16] = {};
    float blend_color[4] = {0, 0, 0, 0};
};

// The system gives no graphics device just now (screen asleep or locked, no graphics card, no OpenGL). Tests and
// nfsu_validate then report "skipped" (re-playbook HANDBUCH.md section 22), every other error stays an error.
struct NoDeviceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Device {
public:
    Device() = default;
    virtual ~Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(Device&&) = delete;
    // Unique per-device instance id, for per-device caches that must not alias a recreated device.
    virtual uint64_t serial() const = 0;
    virtual Backend backend() const = 0;  // the one that draws, never Auto
    virtual Look look() const = 0;
    // The most samples per pixel, up to 8, a target of this colour format with depth can have. 1: no multisampling,
    // 0: no target of this format that can be blended into and read with a filter.
    virtual uint32_t max_samples(Format color) const = 0;

    // ---- frame / presentation ----
    // false: the device is lost and this frame has to be left out. The backend brings everything back by itself,
    // render targets are black then.
    virtual bool begin_frame(uint32_t clear_argb) = 0;
    virtual void end_frame(bool present = true) = 0;
    virtual void resize(int width, int height) = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool read_back_buffer(std::vector<uint8_t>& bgra) = 0;
    virtual bool save_screenshot(const std::string& path) = 0;
    // Lost and not to be had back yet.
    virtual bool lost() const { return false; }

    // ---- window modes, only where the backend changes the mode of the screen itself ----
    virtual bool set_windowed(int width, int height) {
        resize(width, height);
        return true;
    }
    virtual bool set_exclusive(const DisplayMode&) { return false; }
    // The nearest mode of the screen. false: there is no exclusive full screen.
    virtual bool find_mode(int /*width*/, int /*height*/, DisplayMode&) const { return false; }
    virtual bool exclusive() const { return false; }

    // ---- targets and raster state ----
    virtual RenderTarget* back_buffer_target() const = 0;
    virtual RenderTarget* current_target() const = 0;
    virtual void set_render_target(RenderTarget* target) = 0;
    virtual void set_viewport(const Viewport& viewport) = 0;
    virtual Viewport viewport() const = 0;
    virtual void set_scissor(int x, int y, int width, int height) = 0;
    virtual void set_scissor_enabled(bool enabled) = 0;
    virtual void clear(ClearPlanes planes, uint32_t argb, double depth_value = 1.0, int stencil_value = 0) = 0;
    virtual void set_blend_color(float r, float g, float b, float a) = 0;
    // Copies a part of the colour of one target over the whole other one, scaled with a linear filter. The only way to
    // read the back buffer: Direct3D 9 has no texture for it.
    virtual void copy_scaled(RenderTarget* from, const Viewport& part, RenderTarget* to) = 0;

    // ---- resources ----
    virtual std::unique_ptr<Texture> create_texture(const TextureDesc& desc) = 0;
    virtual std::unique_ptr<CubeTexture> create_cube_texture(const CubeTextureDesc& desc) = 0;
    virtual std::unique_ptr<Buffer> create_buffer(const BufferDesc& desc) = 0;
    virtual std::unique_ptr<Shader> create_shader(ShaderStage stage, const ShaderCode& code) = 0;
    virtual std::unique_ptr<Program> create_program(const struct ProgramDesc& desc) = 0;
    virtual std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc& desc) = 0;
    virtual std::unique_ptr<RenderTarget> create_render_target(Texture* color, uint32_t level = 0,
                                                               Texture* depth = nullptr) = 0;
    virtual std::unique_ptr<RenderTarget> create_cube_render_target(CubeTexture* cube, CubeFace face,
                                                                    uint32_t level = 0, Texture* depth = nullptr) = 0;
    virtual std::unique_ptr<Query> create_query() = 0;

    // ---- drawing ----
    virtual void bind_pipeline(Pipeline* pipeline) = 0;
    virtual void set_vertex_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t stride) = 0;
    virtual void set_index_buffer(Buffer* buffer) = 0;
    virtual void set_texture(uint32_t slot, Texture* texture, const SamplerDesc& sampler) = 0;
    virtual void set_cube_texture(uint32_t slot, CubeTexture* texture, const SamplerDesc& sampler) = 0;
    virtual void set_constant_buffer(uint32_t slot, Buffer* buffer, uint32_t offset = 0, uint32_t size = 0) = 0;
    // Binds a slice of a uniform buffer that was uploaded with set_constant_buffer in the same frame.
    virtual void bind_uniform_range(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) = 0;
    // Required offset alignment for bind_uniform_range slices.
    virtual uint32_t uniform_buffer_alignment() const = 0;
    virtual void draw(PrimitiveTopology topology, uint32_t first_vertex, uint32_t vertex_count,
                      uint32_t instance_count = 1) = 0;
    // vertex_count: how many vertices from base_vertex on the indices reach, 0: the rest of the buffer. Direct3D 9
    // transforms that many when the processor does it.
    virtual void draw_indexed(PrimitiveTopology topology, uint32_t index_count, uint32_t first_index = 0,
                              int32_t base_vertex = 0, uint32_t instance_count = 1, uint32_t vertex_count = 0) = 0;
    virtual void draw_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                                uint32_t stride) = 0;
    virtual void draw_indexed_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                                        uint32_t stride, const void* indices, uint32_t index_count,
                                        bool index32 = false) = 0;

    // ---- save / restore ----
    virtual StateSnapshot save_state() const = 0;
    virtual void restore_state(const StateSnapshot& state) = 0;
};

struct SamplerBinding {
    const char* name = nullptr;
    uint32_t unit = 0;
};

// A pair of shaders and the names of their inputs. The attribute locations mean the same in every shader: 0 position,
// 1 blend weight, 2 blend indices, 3 normal, 4 and 5 colour, 6 to 9 texture coordinates. Direct3D 9 turns them into
// semantics, OpenGL binds the names before and after linking (no layout qualifiers of GLSL 4.2 needed).
struct ProgramDesc {
    Shader* vertex = nullptr;
    Shader* fragment = nullptr;
    std::vector<AttributeBinding> attributes;
    std::vector<UniformBlockBinding> uniform_blocks;
    std::vector<SamplerBinding> samplers;
};

struct DeviceDesc {
    void* window = nullptr;  // HWND or SDL_Window*
    int width = 0;
    int height = 0;
    Backend backend =
        Backend::Auto;        // Auto: Direct3D 9 on Windows, else OpenGL. One that cannot start gives way to Auto.
    bool allow_null = false;  // without a graphics device take one that draws nothing (unattended runs)
    Look look = Look::Original;
};

// Throws NoDeviceError if there is no graphics device.
std::unique_ptr<Device> create_device(const DeviceDesc& desc);

// For the backends: the next Device::serial.
uint64_t next_device_serial();

}  // namespace nfsu::render
