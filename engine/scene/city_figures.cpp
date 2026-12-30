// The people of CityView::figures: choice, light and the parameters of worldbone (RenderWorldModels 0x592100 and
// 0x591e40 of Speed.exe 1.4).
#include <algorithm>

#include "gfx/car_lighting.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/city_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
namespace {

constexpr float kReach = 1.5f;  // m from the hip to the end of a stretched arm, for the test against the view

Vec3 transform_point(Vec3 p, const Mat4& m) {
    using city_detail::row3;
    return row3(m, 0) * p.x + row3(m, 1) * p.y + row3(m, 2) * p.z + row3(m, 3);
}

}  // namespace

void City::collect_figures(const CityView& view, bool reflected, const Frustum& frustum) {
    std::vector<FigureDraw>& draws = reflected ? reflected_figures_ : figures_;
    draws.clear();
    if (!view.figures || !view.options.crowds) return;
    for (const SkinnedFigure& figure : *view.figures) {
        const auto model = models_.find(reflected ? figure.reflection_model : figure.model);
        if (model == models_.end() || !model->second->skinned()) continue;
        FigureDraw d;
        d.figure = &figure;
        d.model = model->second.get();
        d.world = reflected ? reflected_placement_matrix(figure.world) : figure.world;
        const Vec3 hip = transform_point(figure.center, d.world);
        const Vec3 reach = {kReach, kReach, kReach};
        if (!frustum.intersects(hip - reach, hip + reach)) continue;
        // The light is that of a car standing where the hip is (0x5437f0 goes on to 0x542e40).
        Mat4 frame = d.world;
        frame.m[3][0] = hip.x;
        frame.m[3][1] = hip.y;
        frame.m[3][2] = hip.z;
        d.light = sh_to_local(car_harmonics_world(view.forward, CarLightingScene::InGame, hip, light_tree_.query(hip)),
                              frame);
        d.local_eye = local_eye_position(frame, view.eye);
        draws.push_back(d);
    }
    // Only now, a growing vector would move the draws.
    std::vector<DrawItem>& items = reflected ? reflected_items_ : items_;
    for (const FigureDraw& d : draws) {
        DrawItem item;
        item.model = d.model;
        item.world = &d.world;
        item.figure = &d;
        items.push_back(item);
    }
}

uint32_t City::figure_params(const FrameState& f, const DrawCommand& command) {
    const Mat4 no_bone = Mat4::identity();
    const FigureDraw& d = *command.figure;
    SkinParams skin;
    const uint32_t hash = command.model->group_material(*command.group);
    const auto surface =
        std::find_if(surfaces_.begin(), surfaces_.end(), [&](const CarMaterial& m) { return m.hash == hash; });
    const CarMaterialConstants look = car_material_constants(surface == surfaces_.end() ? nullptr : &*surface);
    std::copy(std::begin(look.diffuse_min), std::end(look.diffuse_min), skin.diffuse_min);
    std::copy(std::begin(look.diffuse_range), std::end(look.diffuse_range), skin.diffuse_range);
    skin.light = d.light;
    for (size_t i = 0; i < SkinParams::kBones; ++i) {
        const size_t bone = command.group->bones[i];
        skin.bones[i] = bone < d.figure->bones.size() ? &d.figure->bones[bone] : &no_bone;
    }
    const uint32_t offset = shaders_->arena_add(WorldShaders::Bone, 1, 0, 0);
    shaders_->arena_set_skin(offset, skin);
    shaders_->arena_set(WorldShaders::Bone, offset, 0, d.world * f.view_projection);
    shaders_->arena_set_eye(offset, 0, d.local_eye);
    return offset;
}

}  // namespace nfsu
