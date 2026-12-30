#include "hud/hud_screen.h"

#include <algorithm>
#include <cstring>

#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "hud/hud_formulas.h"

namespace nfsu::hud {

using frontend::data_offset::Color;
using frontend::data_offset::Position;
using frontend::data_offset::Rotation;
using frontend::data_offset::Size;

HudScreen::HudScreen(const frontend::FengPackage& package) : player_(package), overrides_(package.objects.size()) {}

int HudScreen::find(const char* name) const {
    return find_hash(frontend::feng_hash(name));
}

int HudScreen::find_hash(uint32_t hash) const {
    return package().find_object(hash);
}

void HudScreen::set_visible(int object, bool visible) {
    if (object >= 0) player_.set_visible(object, visible);
}

void HudScreen::show_widget_object(int object) {
    if (object < 0) return;
    player_.set_visible(object, true);
    if (package().objects[object].type != frontend::ObjectType::Group) return;
    for (size_t i = 0; i < package().objects.size(); ++i)
        if (package().objects[i].parent == object) player_.set_visible(int(i), true);
}

void HudScreen::set_text(int object, const std::string& text) {
    if (object < 0) return;
    player_.set_text(object, std::u16string(text.begin(), text.end()));
}

void HudScreen::set_label(int object, uint32_t label_hash) {
    if (object >= 0) player_.set_label(object, label_hash);
}

void HudScreen::set_texture(int object, uint32_t texture_hash) {
    if (object >= 0) player_.set_texture(object, texture_hash);
}

void HudScreen::set_color(int object, uint32_t argb) {
    if (object >= 0) overrides_[object].argb = argb;
}

uint32_t HudScreen::color(int object) const {
    if (object < 0) return 0;
    const frontend::ObjectData d = data(object);
    auto ch = [&](int i) { return uint32_t(std::min(255, std::max(0, d.i(Color + i)))); };
    return ch(3) << 24 | ch(2) << 16 | ch(1) << 8 | ch(0);  // Datenblock B, G, R, A
}

void HudScreen::set_rotation_z(int object, float degrees) {
    if (object >= 0) overrides_[object].rotation = degrees;
}

void HudScreen::set_shift(int object, float dx, float dy) {
    if (object < 0) return;
    overrides_[object].shift_x = dx;
    overrides_[object].shift_y = dy;
}

void HudScreen::set_size(int object, float sx, float sy) {
    if (object < 0) return;
    overrides_[object].size_x = sx;
    overrides_[object].size_y = sy;
}

void HudScreen::set_position_x(int object, float x) {
    if (object >= 0) overrides_[object].x = x;
}

void HudScreen::place_after(int object, int previous, float gap) {
    if (object < 0 || previous < 0) return;
    const auto own = frontend::text_box(player_, object, fonts_, language_);
    const auto before = frontend::text_box(player_, previous, fonts_, language_);
    if (!own || !before) return;
    set_position_x(object, data(previous).f(Position) + before->x1 + gap - own->x0);
}

bool HudScreen::run_script(int object, const char* name) {
    return object >= 0 && player_.run_script(object, frontend::feng_hash(name));
}

bool HudScreen::script_running(int object, const char* name) const {
    if (object < 0) return false;
    const frontend::Script* s = player_.state(object).script;
    // PackagePlayer löst ein beendetes Skript (Zeit >= Länge) ab, 0x4f6ce0 prüft Zeit <= Länge.
    return s && s->hash == frontend::feng_hash(name);
}

frontend::ObjectData HudScreen::data(int object) const {
    frontend::ObjectData d = player_.state(object).data;
    const Override& o = overrides_[object];
    if (o.argb) {
        const uint32_t c = *o.argb;
        d.d[Color + 0] = c & 0xff;          // B
        d.d[Color + 1] = (c >> 8) & 0xff;   // G
        d.d[Color + 2] = (c >> 16) & 0xff;  // R
        d.d[Color + 3] = (c >> 24) & 0xff;  // A
    }
    if (o.size_x) d.set_f(Size, *o.size_x);
    if (o.size_y) d.set_f(Size + 1, *o.size_y);
    if (o.x) d.set_f(frontend::data_offset::Position, *o.x);
    if (o.shift_x != 0) d.set_f(Position, d.f(Position) + o.shift_x);
    if (o.shift_y != 0) d.set_f(Position + 1, d.f(Position + 1) + o.shift_y);
    return d;
}

WorldTransform HudScreen::world(int object) const {
    WorldTransform w;
    const frontend::FengObject& obj = package().objects[object];
    if (obj.parent >= 0) {
        w = world(obj.parent);
        // Gruppen skalieren ihre Kinder mit ihrer Size (wie frontend::PackagePlayer::world).
        const frontend::ObjectData pd = data(obj.parent);
        for (int k = 0; k < 2; ++k) {
            w.axis_x[k] *= pd.f(Size);
            w.axis_y[k] *= pd.f(Size + 1);
        }
    }
    const frontend::ObjectData d = data(object);
    const float px = d.f(Position), py = d.f(Position + 1), pz = d.f(Position + 2);
    w.origin_x += w.axis_x[0] * px + w.axis_y[0] * py;
    w.origin_y += w.axis_x[1] * px + w.axis_y[1] * py;
    w.depth += pz;

    // Drehung: Zeilenvektor mal 2 x 2-Matrix m. FEngSetRotationZ 0x4f6a70 baut m = [[c, s], [-s, c]] mit
    // c = sin(a + 0x4000), s = sin(a), a = Grad * pi/180 * 10430.378 (Angle16). Quaternionen aus dem Paket
    // werden wie D3DXMatrixRotationQuaternion gelesen (vermutet: 0x566bf0 macht aus m die Quaternion, der
    // Renderer daraus wieder m).
    float m00 = 1, m01 = 0, m10 = 0, m11 = 1;
    if (const auto& r = overrides_[object].rotation) {
        const uint16_t a = uint16_t(degrees_to_angle16(*r));
        const float c = angle16_sin(uint16_t(a + 0x4000)), s = angle16_sin(a);
        m00 = c;
        m01 = s;
        m10 = -s;
        m11 = c;
    } else {
        const float qx = d.f(Rotation), qy = d.f(Rotation + 1), qz = d.f(Rotation + 2), qw = d.f(Rotation + 3);
        if (qx != 0 || qy != 0 || qz != 0) {
            m00 = 1 - 2 * (qy * qy + qz * qz);
            m01 = 2 * (qx * qy + qz * qw);
            m10 = 2 * (qx * qy - qz * qw);
            m11 = 1 - 2 * (qx * qx + qz * qz);
        }
    }
    // Neuer Punkt p' = (p.x * m00 + p.y * m10, p.x * m01 + p.y * m11), danach die Achsen des Elternteils.
    const float ax[2] = {w.axis_x[0], w.axis_x[1]}, ay[2] = {w.axis_y[0], w.axis_y[1]};
    if (overrides_[object].pivot) {
        const float vx = d.f(frontend::data_offset::Pivot), vy = d.f(frontend::data_offset::Pivot + 1);
        const float ox = vx - (vx * m00 + vy * m10), oy = vy - (vx * m01 + vy * m11);
        w.origin_x += ax[0] * ox + ay[0] * oy;
        w.origin_y += ax[1] * ox + ay[1] * oy;
    }
    for (int k = 0; k < 2; ++k) {
        w.axis_x[k] = m00 * ax[k] + m01 * ay[k];
        w.axis_y[k] = m10 * ax[k] + m11 * ay[k];
    }
    for (int c = 0; c < 4; ++c) {
        const float own = std::min(255.0f, std::max(0.0f, float(d.i(Color + c))));
        w.color[c] = w.color[c] * own / 255.0f;
    }
    return w;
}

}  // namespace nfsu::hud
