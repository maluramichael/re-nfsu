#pragma once
// A picture with depth that the game draws into and reads as a texture afterwards: the wet road, the rear view mirror.
#include <memory>

#include "render/device.h"

namespace nfsu::gfx {

class OffscreenPicture {
public:
    // Makes the picture in the wanted size, and again when that changes. If the graphics card refuses, it gets the
    // fallback size. false: not possible either, there is no picture until another size is wanted.
    // Frees the old textures, so call it before Device::save_state: a snapshot points to what is bound.
    bool ensure(render::Device& device, render::PictureSize wanted, render::PictureSize fallback, const char* name);

    render::Texture* texture() const { return color_.get(); }
    render::RenderTarget* target() const { return target_.get(); }  // binding it sets the viewport

private:
    bool make(render::Device& device, render::PictureSize size);
    void release();

    std::unique_ptr<render::Texture> color_;
    std::unique_ptr<render::Texture> depth_;
    std::unique_ptr<render::RenderTarget> target_;
    render::PictureSize wanted_;
};

}  // namespace nfsu::gfx
