#pragma once
// The rear view mirror of the race: RearViewMirrorCameraMover 0x485300 renders view 3 into a 256 x 64 target, lays the
// textures RVM (frame) and RVM_MASK (outline, alpha) over it (0x409580 before the player view) and the HUD pass
// 0x409cd0 puts it mirrored at (200, 15)..(440, 95) of the 640 x 480 screen. Details: docs/module-camera.md.
#include <cstdint>
#include <memory>

#include "core/math.h"
#include "gfx/gfx_device.h"
#include "gfx/viewport.h"
#if NFSU_D3D9
#include <d3d9.h>
#include "gfx/com_ptr.h"
#else
#include "gfx/native_sprite.h"
#include "render/device.h"
#endif

namespace nfsu {

class TextureCache;

// Player::ComputeHudFlags 0x42e620 sets bit 0x1000 and 0x408410 switches the view on.
struct RearViewState {
    bool option = true;           // [0x78a3e4], pause menu "Rearview Mirror"
    int pov = 0;                  // camera view: the mirror only inside the car (virtual 0x48b3c0: not 0, 1, 4)
    bool look_back = false;       // Player +0x4ad
    bool special_camera = false;  // jump and crash camera: another mover, outside the car
    bool drift = false;           // 0x42ab30
    bool race_over = false;       // the finish mask 0x40004 has no mirror
};
bool rear_view_shown(const RearViewState& state);

// 0x485300: eye 0.5 m above the car origin, looking straight back, up = up of the car.
Vec3 rear_view_eye(const Mat4& car);
Mat4 rear_view_matrix(const Mat4& car);
// 0x40dd00 for view 3: half angles fov / 2 and fov / 2 * 64 / 256 (no 1.1 and 1.21), near 0.75, far 192.
Mat4 rear_view_projection();

constexpr int kRearViewFov = 0x4e20;
constexpr uint32_t kFrameHash = 0x0000dbd4;  // string_hash("RVM"), 0x408610
constexpr uint32_t kMaskHash = 0xcf29d0df;   // string_hash("RVM_MASK")
// HUD pass 0x409eff..0x409f6a, 640 x 480: x 440 is the left edge of the target (u = 0), so the picture is mirrored.
constexpr float kLeft = 200, kTop = 15, kRight = 440, kBottom = 95;
constexpr int kRearViewWidth = 256, kRearViewHeight = 64;  // target 0x71aaa0

class RearViewMirror {
public:
    // Binds the mirror target and clears it black. false if it cannot be created (then there is no mirror).
    bool begin(GfxDevice* device);
    // Lays frame and mask over the picture and binds the old target again. textures needs INGAMEB.BUN.
    void finish(GfxDevice* device, const TextureCache& textures);
    // Draws the mirror onto the 640 x 480 screen at ui.
    void composite(GfxDevice* device, const ScreenRect& ui) const;
    // Before IDirect3DDevice9::Reset.
    void release_device_resources();
    GfxTexture* texture() const { return texture_.get(); }

private:
    bool ensure_target(GfxDevice* device);

#if NFSU_D3D9
    ComPtr<IDirect3DTexture9> texture_;
    ComPtr<IDirect3DSurface9> surface_, depth_, old_target_, old_depth_;
    D3DVIEWPORT9 old_viewport_ = {};
#else
    std::unique_ptr<render::Texture> texture_;
    std::unique_ptr<render::Texture> depth_;
    std::unique_ptr<render::RenderTarget> target_;
    mutable std::unique_ptr<gfx::SpriteRenderer> frame_sprite_;
    mutable std::unique_ptr<gfx::SpriteRenderer> mask_sprite_;
    mutable std::unique_ptr<gfx::SpriteRenderer> composite_sprite_;
    render::StateSnapshot saved_{};
    bool saved_valid_ = false;
#endif
    bool failed_ = false;
};

}  // namespace nfsu
