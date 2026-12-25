// Gerät der Direct3D-9-Teilmenge auf OpenGL 4.1 Core (Zustand, Zeichnen, Ziele). Siehe gl_internal.h für die
// Festlegungen (Spiegelung, Tiefe, Pixelmitte) und docs/macos.md für die Grenzen.
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

#include "core/log.h"
#include "gl_resources.h"

namespace nfsu::d3dgl {
namespace {

struct SamplerState {
    DWORD addr_u = D3DTADDRESS_WRAP, addr_v = D3DTADDRESS_WRAP, addr_w = D3DTADDRESS_WRAP;
    DWORD mag = D3DTEXF_POINT, min = D3DTEXF_POINT, mip = D3DTEXF_NONE;
};

struct StageState {
    DWORD color_op = D3DTOP_DISABLE, color_arg1 = D3DTA_TEXTURE, color_arg2 = D3DTA_CURRENT;
    DWORD alpha_op = D3DTOP_DISABLE, alpha_arg1 = D3DTA_TEXTURE, alpha_arg2 = D3DTA_CURRENT;
    DWORD transform_flags = D3DTTFF_DISABLE;
};

constexpr int kStates = 256, kSamplers = 16, kStages = 8, kVsConsts = 128, kPsConsts = 16;

// Alles, was SetRenderState, SetTexture, SetTransform usw. ändern. Ein Zustandsblock kopiert es ganz.
struct State {
    std::array<DWORD, kStates> rs{};
    std::array<SamplerState, kSamplers> samp{};
    std::array<StageState, kStages> tss{};
    D3DMATRIX world{}, view{}, proj{};
    D3DVIEWPORT9 viewport{};
    RECT scissor{};
    std::array<Ref<IDirect3DBaseTexture9>, kSamplers> tex{};
    Ref<VertexBufferImpl> vb;
    UINT vb_offset = 0, vb_stride = 0;
    Ref<IndexBufferImpl> ib;
    DWORD fvf = 0;
    Ref<DeclarationImpl> decl;
    Ref<VertexShaderImpl> vs;
    Ref<PixelShaderImpl> ps;
    D3DMATERIAL9 material{};
    D3DLIGHT9 light{};
    bool light_on = false;
    std::array<float, kVsConsts * 4> vsc{};
    std::array<float, kPsConsts * 4> psc{};
};

D3DMATRIX identity_matrix() {
    D3DMATRIX m{};
    m._11 = m._22 = m._33 = m._44 = 1.0f;
    return m;
}

D3DMATRIX multiply(const D3DMATRIX& a, const D3DMATRIX& b) {
    D3DMATRIX r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

State initial_state() {
    State s;
    auto& rs = s.rs;
    rs.fill(0);
    rs[D3DRS_ZENABLE] = D3DZB_TRUE;
    rs[D3DRS_ZWRITEENABLE] = TRUE;
    rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_LIGHTING] = TRUE;
    rs[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    rs[D3DRS_AMBIENTMATERIALSOURCE] = D3DMCS_MATERIAL;
    rs[D3DRS_COLORWRITEENABLE] = 0xf;
    rs[D3DRS_BLENDFACTOR] = 0xffffffffu;
    s.tss[0].color_op = D3DTOP_MODULATE;
    s.tss[0].alpha_op = D3DTOP_SELECTARG1;
    s.world = s.view = s.proj = identity_matrix();
    s.material.Diffuse = {1, 1, 1, 1};
    s.material.Ambient = {1, 1, 1, 1};
    return s;
}

GLenum blend_factor(DWORD b) {
    switch (b) {
        case D3DBLEND_ZERO:
            return GL_ZERO;
        case D3DBLEND_ONE:
            return GL_ONE;
        case D3DBLEND_SRCALPHA:
            return GL_SRC_ALPHA;
        case D3DBLEND_INVSRCALPHA:
            return GL_ONE_MINUS_SRC_ALPHA;
        case D3DBLEND_BLENDFACTOR:
            return GL_CONSTANT_COLOR;
        case D3DBLEND_INVBLENDFACTOR:
            return GL_ONE_MINUS_CONSTANT_COLOR;
        default:
            return GL_ONE;
    }
}

GLenum compare_func(DWORD f) {
    switch (f) {
        case D3DCMP_NEVER:
            return GL_NEVER;
        case D3DCMP_LESS:
            return GL_LESS;
        case D3DCMP_EQUAL:
            return GL_EQUAL;
        case D3DCMP_LESSEQUAL:
            return GL_LEQUAL;
        case D3DCMP_GREATER:
            return GL_GREATER;
        case D3DCMP_NOTEQUAL:
            return GL_NOTEQUAL;
        case D3DCMP_GREATEREQUAL:
            return GL_GEQUAL;
        default:
            return GL_ALWAYS;
    }
}

GLenum wrap_mode(DWORD a) {
    return a == D3DTADDRESS_CLAMP ? GL_CLAMP_TO_EDGE : GL_REPEAT;
}

GLenum min_filter(const SamplerState& s) {
    const bool lin = s.min == D3DTEXF_LINEAR;
    switch (s.mip) {
        case D3DTEXF_POINT:
            return lin ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
        case D3DTEXF_LINEAR:
            return lin ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
        default:
            return lin ? GL_LINEAR : GL_NEAREST;
    }
}

GLenum primitive_mode(D3DPRIMITIVETYPE t) {
    switch (t) {
        case D3DPT_LINELIST:
            return GL_LINES;
        case D3DPT_TRIANGLESTRIP:
            return GL_TRIANGLE_STRIP;
        case D3DPT_TRIANGLEFAN:
            return GL_TRIANGLE_FAN;
        default:
            return GL_TRIANGLES;
    }
}

UINT vertex_count(D3DPRIMITIVETYPE t, UINT prims) {
    switch (t) {
        case D3DPT_LINELIST:
            return prims * 2;
        case D3DPT_TRIANGLESTRIP:
        case D3DPT_TRIANGLEFAN:
            return prims + 2;
        default:
            return prims * 3;
    }
}

// Vertexelemente eines FVF (Reihenfolge wie im SDK: Position, Normale, Diffuse, Texturkoordinaten).
std::vector<Element> fvf_elements(DWORD fvf, UINT& stride) {
    std::vector<Element> e;
    int off = 0;
    if (fvf & D3DFVF_XYZRHW) {
        e.push_back({0, off, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 0});
        off += 16;
    } else if (fvf & D3DFVF_XYZ) {
        e.push_back({0, off, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0});
        off += 12;
    }
    if (fvf & D3DFVF_NORMAL) {
        e.push_back({0, off, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0});
        off += 12;
    }
    if (fvf & D3DFVF_DIFFUSE) {
        e.push_back({0, off, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0});
        off += 4;
    }
    const int tex = int((fvf >> 8) & 0xf);
    for (int i = 0; i < tex; ++i) {
        e.push_back({0, off, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, i});
        off += 8;
    }
    stride = UINT(off);
    return e;
}

GLuint compile_shader(GLenum type, const std::string& source, const char* what) {
    const GLuint sh = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(sh, 1, &text, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetShaderInfoLog(sh, sizeof(log) - 1, nullptr, log);
        glDeleteShader(sh);
        throw std::runtime_error(std::string("GLSL ") + what + " nicht übersetzbar: " + log);
    }
    return sh;
}

struct Program {
    GLuint id = 0;
    GLint vc = -1, pc = -1, half = -1, alpha = -1;
    // nur feste Pipeline
    GLint wvp = -1, world = -1, rhw = -1, viewport = -1, lighting = -1, global_ambient = -1, mat_diffuse = -1,
          mat_ambient = -1, mat_emissive = -1, diffuse_src = -1, ambient_src = -1, light_on = -1, light_dir = -1,
          light_diffuse = -1, light_ambient = -1, has_tex = -1, color = -1, alpha_ops = -1;
    unsigned vs_serial = 0, ps_serial = 0;  // zuletzt hochgeladener Stand der Konstanten
    bool fixed = false;
};

Program link_program(const std::string& vs_text, const std::string& ps_text, bool fixed) {
    Program p;
    p.fixed = fixed;
    const std::string head = "#version 410 core\n";
    const GLuint vs = compile_shader(GL_VERTEX_SHADER, head + vertex_prelude() + vs_text, "Vertexshader");
    GLuint fs = 0;
    try {
        fs = compile_shader(GL_FRAGMENT_SHADER, head + fragment_prelude() + ps_text, "Pixelshader");
    } catch (...) {
        glDeleteShader(vs);
        throw;
    }
    p.id = glCreateProgram();
    glAttachShader(p.id, vs);
    glAttachShader(p.id, fs);
    glLinkProgram(p.id);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetProgramInfoLog(p.id, sizeof(log) - 1, nullptr, log);
        glDeleteProgram(p.id);
        throw std::runtime_error(std::string("GLSL-Programm nicht linkbar: ") + log);
    }
    auto loc = [&](const char* n) { return glGetUniformLocation(p.id, n); };
    p.vc = loc("vc");
    p.pc = loc("pc");
    p.half = loc("d3d_half");
    p.alpha = loc("d3d_alpha_test");
    glUseProgram(p.id);
    char name[8];
    for (int i = 0; i < 8; ++i) {
        std::snprintf(name, sizeof(name), "s%d", i);
        const GLint s = loc(name);
        if (s >= 0) glUniform1i(s, i);
    }
    if (fixed) {
        p.wvp = loc("u_wvp");
        p.world = loc("u_world");
        p.rhw = loc("u_rhw");
        p.viewport = loc("u_viewport");
        p.lighting = loc("u_lighting");
        p.global_ambient = loc("u_global_ambient");
        p.mat_diffuse = loc("u_mat_diffuse");
        p.mat_ambient = loc("u_mat_ambient");
        p.mat_emissive = loc("u_mat_emissive");
        p.diffuse_src = loc("u_diffuse_src");
        p.ambient_src = loc("u_ambient_src");
        p.light_on = loc("u_light_on");
        p.light_dir = loc("u_light_dir");
        p.light_diffuse = loc("u_light_diffuse");
        p.light_ambient = loc("u_light_ambient");
        p.has_tex = loc("u_has_tex");
        p.color = loc("u_color");
        p.alpha_ops = loc("u_alpha");
    }
    return p;
}

void set_color4(GLint loc, const D3DCOLORVALUE& c) {
    glUniform4f(loc, c.r, c.g, c.b, c.a);
}

void set_argb4(GLint loc, DWORD argb) {
    glUniform4f(loc, float((argb >> 16) & 0xff) / 255.0f, float((argb >> 8) & 0xff) / 255.0f,
                float(argb & 0xff) / 255.0f, float((argb >> 24) & 0xff) / 255.0f);
}

}  // namespace

class DeviceImpl final : public Counted<IDirect3DDevice9> {
public:
    DeviceImpl(SDL_Window* window, const D3DPRESENT_PARAMETERS& params);
    ~DeviceImpl() override;

    HRESULT TestCooperativeLevel() override { return D3D_OK; }
    HRESULT Reset(D3DPRESENT_PARAMETERS* params) override;
    HRESULT Present(const RECT*, const RECT*, HWND, const void*) override;
    HRESULT BeginScene() override { return D3D_OK; }
    HRESULT EndScene() override { return D3D_OK; }
    HRESULT Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override;

    HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                          IDirect3DTexture9** texture, void*) override {
        *texture = new TextureImpl(width, height, levels, usage, format, pool);
        return D3D_OK;
    }
    HRESULT CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL,
                              IDirect3DCubeTexture9** texture, void*) override {
        *texture = new CubeTextureImpl(edge, levels, usage, format);
        return D3D_OK;
    }
    HRESULT CreateVertexBuffer(UINT length, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9** buffer, void*) override {
        *buffer = new VertexBufferImpl(length);
        return D3D_OK;
    }
    HRESULT CreateIndexBuffer(UINT length, DWORD, D3DFORMAT format, D3DPOOL, IDirect3DIndexBuffer9** buffer,
                              void*) override {
        *buffer = new IndexBufferImpl(length, format);
        return D3D_OK;
    }
    HRESULT CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                      IDirect3DSurface9** surface, void*) override {
        *surface = SurfaceImpl::depth(width, height, format);
        return D3D_OK;
    }
    HRESULT CreateOffscreenPlainSurface(UINT width, UINT height, D3DFORMAT format, D3DPOOL, IDirect3DSurface9** surface,
                                        void*) override {
        *surface = SurfaceImpl::system_memory(width, height, format);
        return D3D_OK;
    }
    HRESULT CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** decl) override;
    HRESULT CreateVertexShader(const DWORD* function, IDirect3DVertexShader9** shader) override {
        *shader = new VertexShaderImpl(reinterpret_cast<const char*>(function));
        return D3D_OK;
    }
    HRESULT CreatePixelShader(const DWORD* function, IDirect3DPixelShader9** shader) override {
        *shader = new PixelShaderImpl(reinterpret_cast<const char*>(function));
        return D3D_OK;
    }
    HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** block) override;
    HRESULT CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** query) override {
        if (type != D3DQUERYTYPE_OCCLUSION) return D3DERR_NOTAVAILABLE;
        *query = new QueryImpl;
        return D3D_OK;
    }

    HRESULT GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** surface) override {
        back_surface_->AddRef();
        *surface = back_surface_.get();
        return D3D_OK;
    }
    HRESULT GetRenderTarget(DWORD, IDirect3DSurface9** surface) override {
        rt_->AddRef();
        *surface = rt_.get();
        return D3D_OK;
    }
    HRESULT SetRenderTarget(DWORD, IDirect3DSurface9* surface) override {
        if (!surface) return D3DERR_INVALIDCALL;
        rt_ = static_cast<SurfaceImpl*>(surface);
        target_dirty_ = true;
        // Direct3D 9 sets viewport and scissor rectangle to the whole new target; the half size targets of the
        // speed blur rely on it.
        st_.viewport = {0, 0, rt_->width(), rt_->height(), 0.0f, 1.0f};
        st_.scissor = {0, 0, int(rt_->width()), int(rt_->height())};
        return D3D_OK;
    }
    HRESULT GetDepthStencilSurface(IDirect3DSurface9** surface) override {
        ds_->AddRef();
        *surface = ds_.get();
        return D3D_OK;
    }
    HRESULT SetDepthStencilSurface(IDirect3DSurface9* surface) override {
        ds_ = surface ? static_cast<SurfaceImpl*>(surface) : auto_depth_;
        target_dirty_ = true;
        return D3D_OK;
    }
    HRESULT GetRenderTargetData(IDirect3DSurface9* render_target, IDirect3DSurface9* dest) override;
    HRESULT StretchRect(IDirect3DSurface9* src, const RECT* src_rect, IDirect3DSurface9* dst, const RECT* dst_rect,
                        D3DTEXTUREFILTERTYPE filter) override;

    HRESULT SetViewport(const D3DVIEWPORT9* vp) override {
        st_.viewport = *vp;
        return D3D_OK;
    }
    HRESULT GetViewport(D3DVIEWPORT9* vp) override {
        *vp = st_.viewport;
        return D3D_OK;
    }
    HRESULT SetScissorRect(const RECT* rect) override {
        st_.scissor = *rect;
        return D3D_OK;
    }
    HRESULT SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) override {
        if (state == D3DTS_VIEW) st_.view = *m;
        if (state == D3DTS_PROJECTION) st_.proj = *m;
        if (state == D3DTS_WORLD) st_.world = *m;
        return D3D_OK;
    }
    HRESULT GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m) override {
        *m = state == D3DTS_VIEW ? st_.view : state == D3DTS_PROJECTION ? st_.proj : st_.world;
        return D3D_OK;
    }
    HRESULT SetMaterial(const D3DMATERIAL9* m) override {
        st_.material = *m;
        return D3D_OK;
    }
    HRESULT SetLight(DWORD index, const D3DLIGHT9* l) override {
        if (index == 0) st_.light = *l;
        return D3D_OK;
    }
    HRESULT LightEnable(DWORD index, BOOL enable) override {
        if (index == 0) st_.light_on = enable != 0;
        return D3D_OK;
    }
    HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value) override {
        if (state < kStates) st_.rs[state] = value;
        return D3D_OK;
    }
    HRESULT GetRenderState(D3DRENDERSTATETYPE state, DWORD* value) override {
        *value = state < kStates ? st_.rs[state] : 0;
        return D3D_OK;
    }
    HRESULT SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override;
    HRESULT GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) override;
    HRESULT SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) override;
    HRESULT GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) override;
    HRESULT SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) override {
        if (stage >= kSamplers) return D3DERR_INVALIDCALL;
        st_.tex[stage] = texture;
        return D3D_OK;
    }

    HRESULT SetFVF(DWORD fvf) override {
        st_.fvf = fvf;
        st_.decl.reset();
        return D3D_OK;
    }
    HRESULT SetVertexDeclaration(IDirect3DVertexDeclaration9* decl) override {
        st_.decl = static_cast<DeclarationImpl*>(decl);
        if (decl) st_.fvf = 0;
        return D3D_OK;
    }
    HRESULT SetStreamSource(UINT, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) override {
        st_.vb = static_cast<VertexBufferImpl*>(buffer);
        st_.vb_offset = offset;
        st_.vb_stride = stride;
        return D3D_OK;
    }
    HRESULT SetIndices(IDirect3DIndexBuffer9* indices) override {
        st_.ib = static_cast<IndexBufferImpl*>(indices);
        return D3D_OK;
    }
    HRESULT SetVertexShader(IDirect3DVertexShader9* shader) override {
        st_.vs = static_cast<VertexShaderImpl*>(shader);
        return D3D_OK;
    }
    HRESULT SetPixelShader(IDirect3DPixelShader9* shader) override {
        st_.ps = static_cast<PixelShaderImpl*>(shader);
        return D3D_OK;
    }
    HRESULT SetVertexShaderConstantF(UINT reg, const float* data, UINT count) override {
        if (reg + count > kVsConsts) return D3DERR_INVALIDCALL;
        std::memcpy(&st_.vsc[size_t(reg) * 4], data, size_t(count) * 16);
        ++vs_serial_;
        return D3D_OK;
    }
    HRESULT SetPixelShaderConstantF(UINT reg, const float* data, UINT count) override {
        if (reg + count > kPsConsts) return D3DERR_INVALIDCALL;
        std::memcpy(&st_.psc[size_t(reg) * 4], data, size_t(count) * 16);
        ++ps_serial_;
        return D3D_OK;
    }

    HRESULT DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT prim_count) override;
    HRESULT DrawIndexedPrimitive(D3DPRIMITIVETYPE type, int base_vertex, UINT min_index, UINT num_vertices,
                                 UINT start_index, UINT prim_count) override;
    HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT prim_count, const void* data, UINT stride) override;
    HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT min_index, UINT num_vertices, UINT prim_count,
                                   const void* index_data, D3DFORMAT index_format, const void* vertex_data,
                                   UINT stride) override;

    // Für Zustandsblöcke.
    State& state() { return st_; }
    void state_applied() {
        ++vs_serial_;
        ++ps_serial_;
    }

private:
    void create_back_buffer(UINT w, UINT h);
    void destroy_back_buffer();
    void bind_target();
    void bind_state();
    void bind_textures();
    void bind_vertex_layout(GLuint vbo, size_t base_offset, UINT stride);
    GLuint sampler_for(const SamplerState& s);
    Program& program();
    void set_color_attachment(GLuint fbo, SurfaceImpl* s);

    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    D3DPRESENT_PARAMETERS params_{};
    State st_ = initial_state();
    unsigned vs_serial_ = 1, ps_serial_ = 1;

    GLuint vao_ = 0, up_vbo_ = 0, up_ibo_ = 0;
    GLuint back_fbo_ = 0, back_color_ = 0, back_depth_ = 0;
    GLuint work_fbo_ = 0, copy_read_fbo_ = 0, copy_draw_fbo_ = 0;
    Ref<SurfaceImpl> back_surface_, auto_depth_, rt_, ds_;
    bool target_dirty_ = true;

    std::map<std::pair<VertexShaderImpl*, PixelShaderImpl*>, Program> programs_;
    Program fixed_program_;
    bool fixed_ready_ = false;
    Program* current_ = nullptr;
    std::unordered_map<uint32_t, GLuint> samplers_;
    bool vsync_ = true;
};

// ---- Zustandsblock ----

class StateBlockImpl final : public Counted<IDirect3DStateBlock9> {
public:
    explicit StateBlockImpl(DeviceImpl* device) : device_(device) { Capture(); }
    HRESULT Capture() override {
        saved_ = std::make_unique<State>(device_->state());
        return D3D_OK;
    }
    HRESULT Apply() override {
        device_->state() = *saved_;
        device_->state_applied();
        return D3D_OK;
    }

private:
    Ref<DeviceImpl> device_;
    std::unique_ptr<State> saved_;
};

// ---- DeviceImpl ----

DeviceImpl::DeviceImpl(SDL_Window* window, const D3DPRESENT_PARAMETERS& params) : window_(window), params_(params) {
    context_ = SDL_GL_CreateContext(window);
    if (!context_) throw std::runtime_error(std::string("OpenGL-Kontext nicht anlegbar: ") + SDL_GetError());
    SDL_GL_MakeCurrent(window, context_);
    const bool hidden = (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0;
    vsync_ = params.PresentationInterval == D3DPRESENT_INTERVAL_ONE && !hidden;
    SDL_GL_SetSwapInterval(vsync_ ? 1 : 0);
    log_line("OpenGL: %s, %s, GLSL %s", glGetString(GL_RENDERER), glGetString(GL_VERSION),
             glGetString(GL_SHADING_LANGUAGE_VERSION));
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &up_vbo_);
    glGenBuffers(1, &up_ibo_);
    glGenFramebuffers(1, &work_fbo_);
    glGenFramebuffers(1, &copy_read_fbo_);
    glGenFramebuffers(1, &copy_draw_fbo_);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_FRAMEBUFFER_SRGB);  // ausdrücklich aus: Direct3D 9 schreibt ohne sRGB-Umrechnung
    glEnable(GL_PROGRAM_POINT_SIZE);
    create_back_buffer(params.BackBufferWidth, params.BackBufferHeight);
    fixed_program_ = link_program(kFixedVertexShader, kFixedFragmentShader, true);
    fixed_ready_ = true;
    gl_check("Geraet anlegen");
}

DeviceImpl::~DeviceImpl() {
    for (auto& p : programs_) glDeleteProgram(p.second.id);
    if (fixed_ready_) glDeleteProgram(fixed_program_.id);
    for (auto& s : samplers_) glDeleteSamplers(1, &s.second);
    rt_.reset();
    ds_.reset();
    back_surface_.reset();
    auto_depth_.reset();
    destroy_back_buffer();
    glDeleteFramebuffers(1, &work_fbo_);
    glDeleteFramebuffers(1, &copy_read_fbo_);
    glDeleteFramebuffers(1, &copy_draw_fbo_);
    glDeleteBuffers(1, &up_vbo_);
    glDeleteBuffers(1, &up_ibo_);
    glDeleteVertexArrays(1, &vao_);
    if (context_) SDL_GL_DeleteContext(context_);
}

void DeviceImpl::create_back_buffer(UINT w, UINT h) {
    glGenTextures(1, &back_color_);
    glBindTexture(GL_TEXTURE_2D, back_color_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GLsizei(w), GLsizei(h), 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
    glGenRenderbuffers(1, &back_depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, back_depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, GLsizei(w), GLsizei(h));
    glGenFramebuffers(1, &back_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, back_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, back_color_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, back_depth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Bildpuffer unvollständig");
    back_surface_ = Ref<SurfaceImpl>(SurfaceImpl::back_buffer(w, h));
    back_surface_->Release();  // new SurfaceImpl zählt 1, Ref hat noch einmal gezählt
    auto_depth_ = Ref<SurfaceImpl>(SurfaceImpl::depth(w, h, D3DFMT_D24S8));
    auto_depth_->Release();
    rt_ = back_surface_;
    ds_ = auto_depth_;
    st_.viewport = {0, 0, w, h, 0.0f, 1.0f};
    st_.scissor = {0, 0, int(w), int(h)};
    target_dirty_ = true;
}

void DeviceImpl::destroy_back_buffer() {
    if (back_fbo_) glDeleteFramebuffers(1, &back_fbo_);
    if (back_color_) glDeleteTextures(1, &back_color_);
    if (back_depth_) glDeleteRenderbuffers(1, &back_depth_);
    back_fbo_ = back_color_ = back_depth_ = 0;
}

HRESULT DeviceImpl::Reset(D3DPRESENT_PARAMETERS* params) {
    const bool resized =
        params->BackBufferWidth != params_.BackBufferWidth || params->BackBufferHeight != params_.BackBufferHeight;
    params_ = *params;
    if (resized) {
        // Die Ziele, die auf dem alten Bildpuffer standen, folgen dem neuen.
        const bool rt_was_back = rt_.get() == back_surface_.get();
        const bool ds_was_auto = ds_.get() == auto_depth_.get();
        rt_.reset();
        ds_.reset();
        back_surface_.reset();
        auto_depth_.reset();
        destroy_back_buffer();
        create_back_buffer(params->BackBufferWidth, params->BackBufferHeight);
        if (!rt_was_back) rt_ = back_surface_;
        (void)ds_was_auto;
    }
    return D3D_OK;
}

HRESULT DeviceImpl::Present(const RECT*, const RECT*, HWND, const void*) {
    if (SDL_GetWindowFlags(window_) & SDL_WINDOW_HIDDEN) return D3D_OK;  // nichts zu zeigen, -shot liest den Puffer
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window_, &dw, &dh);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, back_fbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const bool same = dw == int(params_.BackBufferWidth) && dh == int(params_.BackBufferHeight);
    // Zeile 0 des Bildpuffers ist oben, die des Fensters unten: beim Kopieren spiegeln.
    glBlitFramebuffer(0, 0, GLsizei(params_.BackBufferWidth), GLsizei(params_.BackBufferHeight), 0, dh, dw, 0,
                      GL_COLOR_BUFFER_BIT, same ? GL_NEAREST : GL_LINEAR);
    SDL_GL_SwapWindow(window_);
    target_dirty_ = true;
    gl_check("Present");
    return D3D_OK;
}

void DeviceImpl::set_color_attachment(GLuint fbo, SurfaceImpl* s) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    if (s->kind() == SurfaceImpl::Kind::BackBuffer)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, back_color_, 0);
    else
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, s->texture_target(), s->texture_id(),
                               GLint(s->level()));
}

void DeviceImpl::bind_target() {
    if (!target_dirty_) {
        // Der Bildpuffer kann zwischendurch gewechselt haben (Present, StretchRect): jedes Mal neu binden ist billig.
    }
    const bool default_target = rt_.get() == back_surface_.get() && ds_.get() == auto_depth_.get();
    if (default_target) {
        glBindFramebuffer(GL_FRAMEBUFFER, back_fbo_);
    } else {
        set_color_attachment(work_fbo_, rt_.get());
        if (ds_->kind() == SurfaceImpl::Kind::Depth) {
            const bool stencil = ds_->format() != D3DFMT_D16;
            // Tiefe und Schablone getrennt anhängen: erst DEPTH_STENCIL_ATTACHMENT und dann DEPTH_ATTACHMENT auf 0
            // hätte die Tiefe wieder gelöst.
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ds_->renderbuffer());
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                                      stencil ? ds_->renderbuffer() : 0);
        } else {
            // Die Tiefenfläche des Bildpuffers auf einem fremden Ziel: gleiche Größe vorausgesetzt.
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, back_depth_);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, back_depth_);
        }
    }
    target_dirty_ = false;
}

HRESULT DeviceImpl::Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) {
    bind_target();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xff);
    GLbitfield mask = 0;
    if (flags & D3DCLEAR_TARGET) {
        glClearColor(float((color >> 16) & 0xff) / 255.0f, float((color >> 8) & 0xff) / 255.0f,
                     float(color & 0xff) / 255.0f, float((color >> 24) & 0xff) / 255.0f);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & D3DCLEAR_ZBUFFER) {
        glClearDepth(double(z));
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (flags & D3DCLEAR_STENCIL) {
        glClearStencil(GLint(stencil));
        mask |= GL_STENCIL_BUFFER_BIT;
    }
    if (count > 0 && rects) {
        glEnable(GL_SCISSOR_TEST);
        for (DWORD i = 0; i < count; ++i) {
            glScissor(rects[i].x1, rects[i].y1, rects[i].x2 - rects[i].x1, rects[i].y2 - rects[i].y1);
            glClear(mask);
        }
        glDisable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
        glClear(mask);
    }
    gl_check("Clear");
    return D3D_OK;
}

HRESULT DeviceImpl::CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** decl) {
    std::vector<Element> list;
    for (const D3DVERTEXELEMENT9* e = elements; e->Stream != 0xFF; ++e)
        list.push_back({e->Stream, e->Offset, e->Type, e->Usage, e->UsageIndex});
    *decl = new DeclarationImpl(std::move(list));
    return D3D_OK;
}

HRESULT DeviceImpl::CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9** block) {
    *block = new StateBlockImpl(this);
    return D3D_OK;
}

HRESULT DeviceImpl::GetRenderTargetData(IDirect3DSurface9* render_target, IDirect3DSurface9* dest) {
    auto* src = static_cast<SurfaceImpl*>(render_target);
    auto* dst = static_cast<SurfaceImpl*>(dest);
    if (dst->kind() != SurfaceImpl::Kind::SystemMemory || dst->width() != src->width() ||
        dst->height() != src->height())
        return D3DERR_INVALIDCALL;
    set_color_attachment(copy_read_fbo_, src);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, copy_read_fbo_);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, GLsizei(src->width()), GLsizei(src->height()), GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                 dst->memory().data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    target_dirty_ = true;
    gl_check("GetRenderTargetData");
    return D3D_OK;
}

HRESULT DeviceImpl::StretchRect(IDirect3DSurface9* src_s, const RECT* src_rect, IDirect3DSurface9* dst_s,
                                const RECT* dst_rect, D3DTEXTUREFILTERTYPE filter) {
    auto* src = static_cast<SurfaceImpl*>(src_s);
    auto* dst = static_cast<SurfaceImpl*>(dst_s);
    const RECT sr = src_rect ? *src_rect : RECT{0, 0, int(src->width()), int(src->height())};
    const RECT dr = dst_rect ? *dst_rect : RECT{0, 0, int(dst->width()), int(dst->height())};
    set_color_attachment(copy_read_fbo_, src);
    set_color_attachment(copy_draw_fbo_, dst);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, copy_read_fbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copy_draw_fbo_);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(sr.left, sr.top, sr.right, sr.bottom, dr.left, dr.top, dr.right, dr.bottom, GL_COLOR_BUFFER_BIT,
                      filter == D3DTEXF_LINEAR ? GL_LINEAR : GL_NEAREST);
    target_dirty_ = true;
    gl_check("StretchRect");
    return D3D_OK;
}

HRESULT DeviceImpl::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) {
    if (stage >= kStages) return D3DERR_INVALIDCALL;
    StageState& s = st_.tss[stage];
    switch (type) {
        case D3DTSS_COLOROP:
            s.color_op = value;
            break;
        case D3DTSS_COLORARG1:
            s.color_arg1 = value;
            break;
        case D3DTSS_COLORARG2:
            s.color_arg2 = value;
            break;
        case D3DTSS_ALPHAOP:
            s.alpha_op = value;
            break;
        case D3DTSS_ALPHAARG1:
            s.alpha_arg1 = value;
            break;
        case D3DTSS_ALPHAARG2:
            s.alpha_arg2 = value;
            break;
        case D3DTSS_TEXTURETRANSFORMFLAGS:
            s.transform_flags = value;
            break;
    }
    return D3D_OK;
}

HRESULT DeviceImpl::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) {
    if (stage >= kStages) return D3DERR_INVALIDCALL;
    const StageState& s = st_.tss[stage];
    switch (type) {
        case D3DTSS_COLOROP:
            *value = s.color_op;
            break;
        case D3DTSS_COLORARG1:
            *value = s.color_arg1;
            break;
        case D3DTSS_COLORARG2:
            *value = s.color_arg2;
            break;
        case D3DTSS_ALPHAOP:
            *value = s.alpha_op;
            break;
        case D3DTSS_ALPHAARG1:
            *value = s.alpha_arg1;
            break;
        case D3DTSS_ALPHAARG2:
            *value = s.alpha_arg2;
            break;
        case D3DTSS_TEXTURETRANSFORMFLAGS:
            *value = s.transform_flags;
            break;
    }
    return D3D_OK;
}

HRESULT DeviceImpl::SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) {
    if (sampler >= kSamplers) return D3DERR_INVALIDCALL;
    SamplerState& s = st_.samp[sampler];
    switch (type) {
        case D3DSAMP_ADDRESSU:
            s.addr_u = value;
            break;
        case D3DSAMP_ADDRESSV:
            s.addr_v = value;
            break;
        case D3DSAMP_ADDRESSW:
            s.addr_w = value;
            break;
        case D3DSAMP_MAGFILTER:
            s.mag = value;
            break;
        case D3DSAMP_MINFILTER:
            s.min = value;
            break;
        case D3DSAMP_MIPFILTER:
            s.mip = value;
            break;
    }
    return D3D_OK;
}

HRESULT DeviceImpl::GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) {
    if (sampler >= kSamplers) return D3DERR_INVALIDCALL;
    const SamplerState& s = st_.samp[sampler];
    switch (type) {
        case D3DSAMP_ADDRESSU:
            *value = s.addr_u;
            break;
        case D3DSAMP_ADDRESSV:
            *value = s.addr_v;
            break;
        case D3DSAMP_ADDRESSW:
            *value = s.addr_w;
            break;
        case D3DSAMP_MAGFILTER:
            *value = s.mag;
            break;
        case D3DSAMP_MINFILTER:
            *value = s.min;
            break;
        case D3DSAMP_MIPFILTER:
            *value = s.mip;
            break;
    }
    return D3D_OK;
}

GLuint DeviceImpl::sampler_for(const SamplerState& s) {
    const uint32_t key = (s.addr_u & 3u) | (s.addr_v & 3u) << 2 | (s.addr_w & 3u) << 4 | (s.mag & 3u) << 6 |
                         (s.min & 3u) << 8 | (s.mip & 3u) << 10;
    auto it = samplers_.find(key);
    if (it != samplers_.end()) return it->second;
    GLuint id = 0;
    glGenSamplers(1, &id);
    glSamplerParameteri(id, GL_TEXTURE_WRAP_S, GLint(wrap_mode(s.addr_u)));
    glSamplerParameteri(id, GL_TEXTURE_WRAP_T, GLint(wrap_mode(s.addr_v)));
    glSamplerParameteri(id, GL_TEXTURE_WRAP_R, GLint(wrap_mode(s.addr_w)));
    glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, s.mag == D3DTEXF_LINEAR ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, GLint(min_filter(s)));
    samplers_[key] = id;
    return id;
}

Program& DeviceImpl::program() {
    if (st_.vs && st_.ps) {
        const auto key = std::make_pair(st_.vs.get(), st_.ps.get());
        auto it = programs_.find(key);
        if (it == programs_.end()) it = programs_.emplace(key, link_program(st_.vs->text, st_.ps->text, false)).first;
        return it->second;
    }
    return fixed_program_;
}

void DeviceImpl::bind_textures() {
    for (int i = 0; i < 8; ++i) {
        glActiveTexture(GL_TEXTURE0 + GLenum(i));
        IDirect3DBaseTexture9* t = st_.tex[size_t(i)].get();
        GLuint id = 0;
        GLenum target = GL_TEXTURE_2D;
        if (auto* t2 = dynamic_cast<TextureImpl*>(t)) {
            id = t2->id();
            if (gl_debug() && !t2->complete()) {
                static std::unordered_map<const void*, bool> reported;
                if (!reported[t2]) {
                    reported[t2] = true;
                    log_line("GL: Textur %ux%u Format %d Stufen %u gefüllt %u (unvollständig)", t2->width(0),
                             t2->height(0), int(t2->format()), t2->levels(), t2->filled_levels());
                }
            }
        } else if (auto* tc = dynamic_cast<CubeTextureImpl*>(t)) {
            id = tc->id();
            target = GL_TEXTURE_CUBE_MAP;
        }
        // Beide Ziele leeren, damit ein Shader mit anderem Sampler-Typ nicht fremde Reste liest.
        glBindTexture(target == GL_TEXTURE_2D ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, 0);
        glBindTexture(target, id);
        glBindSampler(GLuint(i), id ? sampler_for(st_.samp[size_t(i)]) : 0);
    }
    glActiveTexture(GL_TEXTURE0);
}

void DeviceImpl::bind_vertex_layout(GLuint vbo, size_t base_offset, UINT stride) {
    std::vector<Element> fvf_list;
    const std::vector<Element>* elements;
    UINT s = stride;
    if (st_.decl) {
        elements = &st_.decl->elements;
    } else {
        UINT fvf_stride = 0;
        fvf_list = fvf_elements(st_.fvf, fvf_stride);
        elements = &fvf_list;
        if (s == 0) s = fvf_stride;
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    bool used[kAttribCount] = {};
    for (const Element& e : *elements) {
        const int loc = attrib_location(e.usage, e.index);
        if (loc < 0 || loc >= kAttribCount) continue;
        const auto* ptr = reinterpret_cast<const void*>(base_offset + size_t(e.offset));
        glEnableVertexAttribArray(GLuint(loc));
        switch (e.type) {
            case D3DDECLTYPE_FLOAT1:
                glVertexAttribPointer(GLuint(loc), 1, GL_FLOAT, GL_FALSE, GLsizei(s), ptr);
                break;
            case D3DDECLTYPE_FLOAT2:
                glVertexAttribPointer(GLuint(loc), 2, GL_FLOAT, GL_FALSE, GLsizei(s), ptr);
                break;
            case D3DDECLTYPE_FLOAT3:
                glVertexAttribPointer(GLuint(loc), 3, GL_FLOAT, GL_FALSE, GLsizei(s), ptr);
                break;
            case D3DDECLTYPE_FLOAT4:
                glVertexAttribPointer(GLuint(loc), 4, GL_FLOAT, GL_FALSE, GLsizei(s), ptr);
                break;
            case D3DDECLTYPE_D3DCOLOR:
                // Vier Bytes B, G, R, A im Speicher: GL_BGRA ordnet sie zu (ARB_vertex_array_bgra, Teil von 3.2).
                glVertexAttribPointer(GLuint(loc), GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE, GLsizei(s), ptr);
                break;
            default:
                glDisableVertexAttribArray(GLuint(loc));
                continue;
        }
        used[loc] = true;
    }
    for (int loc = 0; loc < kAttribCount; ++loc) {
        if (used[loc]) continue;
        glDisableVertexAttribArray(GLuint(loc));
        // Ohne Eintrag liefert Direct3D Weiß als Diffuse und sonst 0, w = 1.
        if (loc == 4)
            glVertexAttrib4f(GLuint(loc), 1, 1, 1, 1);
        else
            glVertexAttrib4f(GLuint(loc), 0, 0, 0, 1);
    }
}

void DeviceImpl::bind_state() {
    bind_target();
    const auto& rs = st_.rs;
    const D3DVIEWPORT9& vp = st_.viewport;
    glViewport(GLint(vp.X), GLint(vp.Y), GLsizei(vp.Width), GLsizei(vp.Height));
    glDepthRange(double(vp.MinZ), double(vp.MaxZ));

    // Tiefe
    if (rs[D3DRS_ZENABLE]) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(compare_func(rs[D3DRS_ZFUNC]));
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthMask(rs[D3DRS_ZWRITEENABLE] ? GL_TRUE : GL_FALSE);
    // Mischen
    if (rs[D3DRS_ALPHABLENDENABLE]) {
        glEnable(GL_BLEND);
        glBlendFunc(blend_factor(rs[D3DRS_SRCBLEND]), blend_factor(rs[D3DRS_DESTBLEND]));
        const DWORD f = rs[D3DRS_BLENDFACTOR];
        glBlendColor(float((f >> 16) & 0xff) / 255.0f, float((f >> 8) & 0xff) / 255.0f, float(f & 0xff) / 255.0f,
                     float((f >> 24) & 0xff) / 255.0f);
    } else {
        glDisable(GL_BLEND);
    }
    // Flächen: Zeilen liegen wie unter Direct3D (siehe gl_internal.h), die Wicklung bleibt deshalb gleich:
    // Direct3D-Vorderseite (im Uhrzeigersinn) ist hier die OpenGL-Vorderseite.
    switch (rs[D3DRS_CULLMODE]) {
        case D3DCULL_CW:
            glEnable(GL_CULL_FACE);
            glCullFace(GL_FRONT);
            break;
        case D3DCULL_CCW:
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            break;
        default:
            glDisable(GL_CULL_FACE);
            break;
    }
    const DWORD cw = rs[D3DRS_COLORWRITEENABLE];
    glColorMask((cw & 1) ? GL_TRUE : GL_FALSE, (cw & 2) ? GL_TRUE : GL_FALSE, (cw & 4) ? GL_TRUE : GL_FALSE,
                (cw & 8) ? GL_TRUE : GL_FALSE);
    if (rs[D3DRS_SCISSORTESTENABLE]) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(st_.scissor.left, st_.scissor.top, st_.scissor.right - st_.scissor.left,
                  st_.scissor.bottom - st_.scissor.top);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    glDisable(GL_STENCIL_TEST);

    // Programm und Uniforms
    Program& p = program();
    current_ = &p;
    glUseProgram(p.id);
    if (p.half >= 0) glUniform2f(p.half, 1.0f / float(vp.Width), 1.0f / float(vp.Height));
    if (p.alpha >= 0) {
        glUniform2i(p.alpha, rs[D3DRS_ALPHATESTENABLE] ? GLint(rs[D3DRS_ALPHAFUNC]) : 0,
                    GLint(rs[D3DRS_ALPHAREF] & 0xff));
    }
    if (p.fixed) {
        const D3DMATRIX wvp = multiply(multiply(st_.world, st_.view), st_.proj);
        glUniformMatrix4fv(p.wvp, 1, GL_FALSE, &wvp.m[0][0]);
        glUniformMatrix4fv(p.world, 1, GL_FALSE, &st_.world.m[0][0]);
        glUniform1i(p.rhw, (st_.fvf & D3DFVF_XYZRHW) ? 1 : 0);
        glUniform4f(p.viewport, float(vp.X), float(vp.Y), float(vp.Width), float(vp.Height));
        glUniform1i(p.lighting, rs[D3DRS_LIGHTING] && (st_.fvf & D3DFVF_NORMAL) ? 1 : 0);
        set_argb4(p.global_ambient, rs[D3DRS_AMBIENT]);
        set_color4(p.mat_diffuse, st_.material.Diffuse);
        set_color4(p.mat_ambient, st_.material.Ambient);
        set_color4(p.mat_emissive, st_.material.Emissive);
        glUniform1i(p.diffuse_src, rs[D3DRS_DIFFUSEMATERIALSOURCE] == D3DMCS_MATERIAL ? 0 : 1);
        glUniform1i(p.ambient_src, rs[D3DRS_AMBIENTMATERIALSOURCE] == D3DMCS_MATERIAL ? 0 : 1);
        glUniform1i(p.light_on, st_.light_on ? 1 : 0);
        const D3DVECTOR d = st_.light.Direction;
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        glUniform3f(p.light_dir, len > 0 ? d.x / len : 0, len > 0 ? d.y / len : 0, len > 0 ? d.z / len : -1);
        set_color4(p.light_diffuse, st_.light.Diffuse);
        set_color4(p.light_ambient, st_.light.Ambient);
        glUniform1i(p.has_tex, st_.tex[0] ? 1 : 0);
        const StageState& t = st_.tss[0];
        glUniform3i(p.color, GLint(t.color_op), GLint(t.color_arg1), GLint(t.color_arg2));
        glUniform3i(p.alpha_ops, GLint(t.alpha_op), GLint(t.alpha_arg1), GLint(t.alpha_arg2));
    } else {
        if (p.vc >= 0 && p.vs_serial != vs_serial_) {
            glUniform4fv(p.vc, kVsConsts, st_.vsc.data());
            p.vs_serial = vs_serial_;
        }
        if (p.pc >= 0 && p.ps_serial != ps_serial_) {
            glUniform4fv(p.pc, kPsConsts, st_.psc.data());
            p.ps_serial = ps_serial_;
        }
    }
    bind_textures();
}

HRESULT DeviceImpl::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT prim_count) {
    if (!st_.vb) return D3DERR_INVALIDCALL;
    bind_state();
    bind_vertex_layout(st_.vb->id(), st_.vb_offset, st_.vb_stride);
    glDrawArrays(primitive_mode(type), GLint(start), GLsizei(vertex_count(type, prim_count)));
    gl_check("DrawPrimitive");
    return D3D_OK;
}

HRESULT DeviceImpl::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, int base_vertex, UINT, UINT, UINT start_index,
                                         UINT prim_count) {
    if (!st_.vb || !st_.ib) return D3DERR_INVALIDCALL;
    bind_state();
    bind_vertex_layout(st_.vb->id(), st_.vb_offset, st_.vb_stride);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, st_.ib->id());
    const bool wide = st_.ib->format() != D3DFMT_INDEX16;
    const auto offset = static_cast<size_t>(start_index) * (wide ? 4 : 2);
    glDrawElementsBaseVertex(primitive_mode(type), GLsizei(vertex_count(type, prim_count)),
                             wide ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(offset),
                             base_vertex);
    gl_check("DrawIndexedPrimitive");
    return D3D_OK;
}

HRESULT DeviceImpl::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT prim_count, const void* data, UINT stride) {
    const UINT n = vertex_count(type, prim_count);
    bind_state();
    glBindBuffer(GL_ARRAY_BUFFER, up_vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(size_t(n) * stride), data, GL_STREAM_DRAW);
    bind_vertex_layout(up_vbo_, 0, stride);
    glDrawArrays(primitive_mode(type), 0, GLsizei(n));
    gl_check("DrawPrimitiveUP");
    return D3D_OK;
}

HRESULT DeviceImpl::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT, UINT num_vertices, UINT prim_count,
                                           const void* index_data, D3DFORMAT index_format, const void* vertex_data,
                                           UINT stride) {
    const UINT n = vertex_count(type, prim_count);
    const bool wide = index_format != D3DFMT_INDEX16;
    bind_state();
    glBindBuffer(GL_ARRAY_BUFFER, up_vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(size_t(num_vertices) * stride), vertex_data, GL_STREAM_DRAW);
    bind_vertex_layout(up_vbo_, 0, stride);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, up_ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(size_t(n) * (wide ? 4 : 2)), index_data, GL_STREAM_DRAW);
    glDrawElements(primitive_mode(type), GLsizei(n), wide ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
    gl_check("DrawIndexedPrimitiveUP");
    return D3D_OK;
}

// ---- Direct3D-Objekt ----

class Direct3DImpl final : public Counted<IDirect3D9> {
public:
    HRESULT GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER9* id) override {
        std::snprintf(id->Driver, sizeof(id->Driver), "OpenGL 4.1 Core");
        std::snprintf(id->Description, sizeof(id->Description), "Direct3D-9-Teilmenge auf OpenGL");
        std::snprintf(id->DeviceName, sizeof(id->DeviceName), "default");
        return D3D_OK;
    }
    // Kein Moduswechsel des Bildschirms (SDL kennt keinen exklusiven Modus): die Anzeige fällt auf randlos zurück.
    UINT GetAdapterModeCount(UINT, D3DFORMAT) override { return 0; }
    HRESULT EnumAdapterModes(UINT, D3DFORMAT, UINT, D3DDISPLAYMODE*) override { return D3DERR_INVALIDCALL; }
    HRESULT CreateDevice(UINT, D3DDEVTYPE, HWND focus_window, DWORD, D3DPRESENT_PARAMETERS* params,
                         IDirect3DDevice9** device) override {
        auto* window = static_cast<SDL_Window*>(params->hDeviceWindow ? params->hDeviceWindow : focus_window);
        if (!window) return D3DERR_INVALIDCALL;
        try {
            *device = new DeviceImpl(window, *params);
        } catch (const std::exception& e) {
            log_line("Grafik: %s", e.what());
            return D3DERR_NOTAVAILABLE;
        }
        return D3D_OK;
    }
};

}  // namespace nfsu::d3dgl

IDirect3D9* Direct3DCreate9(UINT) {
    return new nfsu::d3dgl::Direct3DImpl;
}
