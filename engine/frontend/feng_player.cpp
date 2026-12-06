#include "frontend/feng_player.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr uint8_t kColorTrack = 6;     // Spurart Farbe: vier int (Dump MU_Main_PC: Spur "Color" hat Art 6)
constexpr uint32_t kScriptLoop = 1;    // 'Sh' +8 Bit 0 bei "pulse" (800 ms, blinkt): Schleife (Annahme)
constexpr int kMaxMessageDepth = 16;   // Schutz gegen Nachrichtenschleifen zwischen Objekten
// Bit 31 der Objektflags: Objekte mit diesem Bit (ControllerMessageBG, Sprint_Group in
// MU_QuickRaceTrackSelect.fng) blendet der Spielcode ein, wenn er sie braucht. Annahme, im Bild geprüft.
constexpr uint32_t kHiddenUntilCode = 0x80000000;

float as_float(uint32_t v) {
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
uint32_t from_float(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

}  // namespace

std::array<uint32_t, 4> evaluate_track(const Track& track, float t) {
    const size_t n = track.param_size / 4;
    std::array<uint32_t, 4> out = track.base.value;
    if (track.deltas.empty()) return out;

    // Abweichung zur Zeit t: vor dem ersten Schlüssel dessen Wert, danach der letzte, dazwischen linear
    // (Interpolation 1) oder der vorige Schlüssel (0).
    const std::vector<TrackKey>& k = track.deltas;
    size_t next = 0;
    while (next < k.size() && float(k[next].time) <= t) ++next;
    const TrackKey* a = &k[next == 0 ? 0 : next - 1];
    const TrackKey* b = next < k.size() ? &k[next] : a;
    float w = 0;
    if (next > 0 && b != a && track.interpolation != 0 && k[next].time > a->time)
        w = (t - float(a->time)) / float(b->time - a->time);

    for (size_t i = 0; i < n; ++i) {
        if (track.param_type == kColorTrack) {
            const float da = float(int32_t(a->value[i])), db = float(int32_t(b->value[i]));
            const float delta = da + (db - da) * w;
            out[i] = uint32_t(int32_t(track.base.value[i]) + int32_t(std::lround(delta)));
        } else {
            const float da = as_float(a->value[i]), db = as_float(b->value[i]);
            out[i] = from_float(as_float(track.base.value[i]) + da + (db - da) * w);
        }
    }
    return out;
}

PackagePlayer::PackagePlayer(const FengPackage& package) : package_(&package) {
    states_.resize(package.objects.size());
    disabled_.assign(package.objects.size(), false);
    for (size_t i = 0; i < package.objects.size(); ++i) {
        const FengObject& o = package.objects[i];
        states_[i].data = o.data;
        states_[i].label_hash = o.label_hash;
        states_[i].visible = (o.flags & (object_flag::Invisible | kHiddenUntilCode)) == 0;
    }
    // FEPackage::LoadObjects 0x5013a0 startet nach dem Laden das Skript 0x1744b3 ("Init").
    for (size_t i = 0; i < states_.size(); ++i) run_script(int(i), script::Init);
}

void PackagePlayer::apply_tracks(int object) {
    ObjectState& s = states_[object];
    if (!s.script) return;
    for (const Track& t : s.script->tracks) {
        const std::array<uint32_t, 4> v = evaluate_track(t, s.time);
        const size_t n = t.param_size / 4u;
        for (size_t i = 0; i < n; ++i)
            if (t.offset + i < ObjectData::kMaxDwords) s.data.d[t.offset + i] = v[i];
    }
}

void PackagePlayer::fire_events(int object, float up_to) {
    const Script* script = states_[object].script;
    while (script && states_[object].script == script && states_[object].next_event < script->events.size()) {
        const ScriptEvent& e = script->events[states_[object].next_event];
        if (float(e.time) > up_to) break;
        ++states_[object].next_event;
        const int target = e.target_guid == 0 ? object : package_->find_guid(e.target_guid);
        if (target >= 0) send(target, e.message);
    }
}

bool PackagePlayer::run_script(int object, uint32_t script_hash) {
    if (object < 0 || size_t(object) >= states_.size()) return false;
    const Script* s = package_->objects[object].find_script(script_hash);
    if (!s) return false;
    ObjectState& st = states_[object];
    st.script = s;
    st.time = 0;
    st.next_event = 0;
    apply_tracks(object);
    fire_events(object, 0);
    return true;
}

void PackagePlayer::update(float dt_ms) {
    for (size_t i = 0; i < states_.size(); ++i) {
        ObjectState& st = states_[i];
        const Script* s = st.script;
        if (!s) continue;
        float t = st.time + dt_ms;
        const float length = float(s->length);
        if (t >= length) {
            fire_events(int(i), length);
            if (states_[i].script != s) continue;
            if ((s->flags & kScriptLoop) && length > 0) {
                t = std::fmod(t, length);
                st.next_event = 0;
                st.time = t;
                fire_events(int(i), t);
                apply_tracks(int(i));
                continue;
            }
            st.time = length;
            apply_tracks(int(i));
            st.script = nullptr;
            if (s->chain != 0) run_script(int(i), s->chain);
            continue;
        }
        st.time = t;
        fire_events(int(i), t);
        if (states_[i].script == s) apply_tracks(int(i));
    }
}

void PackagePlayer::send(int object, uint32_t message) {
    if (object < 0 || size_t(object) >= states_.size() || message_depth_ >= kMaxMessageDepth) return;
    ++message_depth_;
    const FengObject& o = package_->objects[object];
    for (const MessageHandler& h : o.handlers) {
        if (h.message != message) continue;
        for (const Response& r : h.responses) {
            // Antwortarten aus den Daten: 0 = Skript Ru starten, 2 = Nachricht Ru an den Bildschirmcode.
            // 0x301 und 0x501 kommen bei Knöpfen vor (Ru = Init bzw. 0), Bedeutung offen.
            if (r.kind == 0) {
                const int target = r.target == 0 ? object : package_->find_guid(r.target);
                run_script(target, r.param);
            } else if (r.kind == 2) {
                notifications_.push_back({r.param, o.hash});
            }
        }
    }
    --message_depth_;
}

std::vector<int> PackagePlayer::buttons() const {
    std::vector<int> out;
    for (size_t i = 0; i < states_.size(); ++i) {
        if (!package_->objects[i].is_button() || disabled_[i]) continue;
        bool shown = true;
        for (int p = int(i); p >= 0; p = package_->objects[p].parent) shown = shown && states_[p].visible;
        if (shown) out.push_back(int(i));
    }
    return out;
}

bool PackagePlayer::has_handler(int object, uint32_t message) const {
    for (const MessageHandler& h : package_->objects[object].handlers)
        if (h.message == message) return true;
    return false;
}

void PackagePlayer::highlight(int object, uint32_t message, uint32_t script_hash) {
    // Knöpfe mit 'MsgR' (MU_Main_PC) starten ihr Skript über die Antwort; Knöpfe ohne (Mode_1 in
    // MU_QuickRaceModeSelect.fng) haben nur die Skripte "Highlight"/"Unhighlight", die
    // FEObject::FireHighlight 0x4f8dd0 / FireUnHighlight 0x4f8ec0 starten (Annahme nach Namen).
    if (has_handler(object, message)) send(object, message);
    else run_script(object, script_hash);
}

void PackagePlayer::set_focus(int object) {
    if (object == focus_) return;
    if (focus_ >= 0) highlight(focus_, message::Unhighlight, script::Unhighlight);
    focus_ = object;
    if (focus_ >= 0) highlight(focus_, message::Highlight, script::Highlight);
}

bool PackagePlayer::move_focus(int dx, int dy) {
    const std::vector<int> list = buttons();
    if (list.empty()) return false;
    if (focus_ < 0) {
        set_focus(list.front());
        return true;
    }
    // Nächster Knopf in Pfeilrichtung, Abweichung quer zur Richtung zählt doppelt. Gibt es keinen,
    // springt die Auswahl ans andere Ende. Das Original sucht in FUN_004fa140 (nicht im Detail gelesen).
    const WorldTransform cur = world(focus_);
    int best = -1, wrap = -1;
    float best_score = std::numeric_limits<float>::max(), wrap_score = 0;
    for (int b : list) {
        if (b == focus_) continue;
        const WorldTransform w = world(b);
        const float ox = w.origin_x - cur.origin_x, oy = w.origin_y - cur.origin_y;
        const float along = ox * float(dx) + oy * float(dy);
        const float across = std::fabs(ox * float(dy) - oy * float(dx));
        if (along > 0.5f) {
            const float score = along + 2 * across;
            if (score < best_score) best_score = score, best = b;
        } else if (along < -0.5f) {
            const float score = -along - 2 * across;
            if (wrap < 0 || score > wrap_score) wrap_score = score, wrap = b;
        }
    }
    const int target = best >= 0 ? best : wrap;
    if (target < 0) return false;
    set_focus(target);
    return true;
}

void PackagePlayer::accept() {
    if (focus_ >= 0) send(focus_, message::Accept);
}

std::vector<Notification> PackagePlayer::take_notifications() {
    std::vector<Notification> out;
    out.swap(notifications_);
    return out;
}

void PackagePlayer::set_visible(int object, bool visible) {
    if (object >= 0 && size_t(object) < states_.size()) states_[object].visible = visible;
}

void PackagePlayer::set_enabled(int object, bool enabled) {
    if (object >= 0 && size_t(object) < states_.size()) disabled_[object] = !enabled;
}

void PackagePlayer::set_inactive(int object) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    set_enabled(object, false);
    states_[object].dimmed = true;
}

void PackagePlayer::set_label(int object, uint32_t label_hash) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    states_[object].label_hash = label_hash;
    states_[object].has_text = false;
}

void PackagePlayer::set_text(int object, const std::u16string& text) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    states_[object].text = text;
    states_[object].has_text = true;
}

void PackagePlayer::set_texture(int object, uint32_t texture_hash) {
    if (object >= 0 && size_t(object) < states_.size()) states_[object].texture_hash = texture_hash;
}

void PackagePlayer::place(int object, float x, float y, float width, float height, int alpha) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    ObjectState& s = states_[object];
    s.script = nullptr;
    s.data.set_f(data_offset::Position, x);
    s.data.set_f(data_offset::Position + 1, y);
    s.data.set_f(data_offset::Size, width);
    s.data.set_f(data_offset::Size + 1, height);
    s.data.d[data_offset::Color + 3] = uint32_t(alpha);
}

WorldTransform PackagePlayer::world(int object) const {
    WorldTransform w;
    const FengObject& o = package_->objects[object];
    if (o.parent >= 0) {
        w = world(o.parent);
        // Gruppen skalieren ihre Kinder mit ihrer Size (Datenblock 14, 15).
        const ObjectData& pd = states_[o.parent].data;
        const float sx = pd.f(data_offset::Size), sy = pd.f(data_offset::Size + 1);
        for (int k = 0; k < 2; ++k) {
            w.axis_x[k] *= sx;
            w.axis_y[k] *= sy;
        }
    }
    const ObjectData& d = states_[object].data;
    const float px = d.f(data_offset::Position), py = d.f(data_offset::Position + 1), pz = d.f(data_offset::Position + 2);
    w.origin_x += w.axis_x[0] * px + w.axis_y[0] * py;
    w.origin_y += w.axis_x[1] * px + w.axis_y[1] * py;
    w.depth += pz;

    // Rotation (Quaternion x, y, z, w): obere 2 x 2 der Drehmatrix, also senkrechte Projektion.
    const float qx = d.f(data_offset::Rotation), qy = d.f(data_offset::Rotation + 1);
    const float qz = d.f(data_offset::Rotation + 2), qw = d.f(data_offset::Rotation + 3);
    if (qx != 0 || qy != 0 || qz != 0) {
        const float r00 = 1 - 2 * (qy * qy + qz * qz), r01 = 2 * (qx * qy - qz * qw);
        const float r10 = 2 * (qx * qy + qz * qw), r11 = 1 - 2 * (qx * qx + qz * qz);
        const float ax[2] = {w.axis_x[0], w.axis_x[1]}, ay[2] = {w.axis_y[0], w.axis_y[1]};
        for (int k = 0; k < 2; ++k) {
            w.axis_x[k] = ax[k] * r00 + ay[k] * r10;
            w.axis_y[k] = ax[k] * r01 + ay[k] * r11;
        }
    }
    for (int c = 0; c < 4; ++c) {
        const float own = std::min(255.0f, std::max(0.0f, float(d.i(data_offset::Color + c))));
        w.color[c] = w.color[c] * own / 255.0f;
    }
    if (states_[object].dimmed) w.color[3] *= 0.3f;
    return w;
}

}  // namespace nfsu::frontend
