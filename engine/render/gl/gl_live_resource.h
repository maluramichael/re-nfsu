#pragma once
#include <memory>
#include <utility>

#include "render/gl/gl_state.h"

namespace nfsu::render::gl {

// Base for GL resource implementations that can be referenced by the device's binding shadow or a
// state snapshot. The resource is registered for its whole lifetime and unregistered before memory
// is released, so the observer can drop cached pointers before they dangle.
class GlLiveResource {
public:
    explicit GlLiveResource(std::shared_ptr<GlState> state) : state_(std::move(state)) {}
    ~GlLiveResource() {
        if (key_) state_->unregister_resource(key_);
    }
    GlLiveResource(const GlLiveResource&) = delete;
    GlLiveResource& operator=(const GlLiveResource&) = delete;
    GlLiveResource(GlLiveResource&&) = delete;
    GlLiveResource& operator=(GlLiveResource&&) = delete;

protected:
    // The device caches and snapshots resources through their public interface pointers. Register that
    // pointer, not the offset GlLiveResource subobject of a multiply inherited implementation.
    void track_live(const void* key) {
        key_ = key;
        state_->register_resource(key_);
    }
    const std::shared_ptr<GlState>& gl_state() const { return state_; }

private:
    std::shared_ptr<GlState> state_;
    const void* key_ = nullptr;
};

}  // namespace nfsu::render::gl
