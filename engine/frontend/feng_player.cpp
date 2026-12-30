#include "frontend/feng_player.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#include <utility>

#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr uint8_t kColorTrack = 6;       // Spurart Farbe: vier int (Dump MU_Main_PC: Spur "Color" hat Art 6)
constexpr uint8_t kQuaternionTrack = 5;  // Spurart Rotation: x, y, z, w (Dump: Spuren auf Dword 10 haben Art 5)
constexpr uint32_t kScriptLoop = 1;      // 'Sh' +8 Bit 0 bei "pulse" (800 ms, blinkt): Schleife (Annahme)
// Response kinds of 'MsgR' (Speed.exe 1.4, 0x4f1040). The conditions test the script that runs on the object.
namespace response {
constexpr uint32_t kRunScript = 0, kForward = 1, kNotify = 2, kIfScript = 0x300, kIfNotScript = 0x301, kElse = 0x500,
                   kEndIf = 0x501;
}
constexpr int kMaxMessageDepth = 16;  // Schutz gegen Nachrichtenschleifen zwischen Objekten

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

using Quat = std::array<float, 4>;  // x, y, z, w

Quat as_quat(const std::array<uint32_t, 4>& v) {
    return {as_float(v[0]), as_float(v[1]), as_float(v[2]), as_float(v[3])};
}

// Rotationsspur (FUN_004fc100 Fall 5): zwischen zwei Schlüsseln die Kugelinterpolation auf dem kurzen Weg, ab einem
// Skalarprodukt von 0,999 (0x6cc96c) linear mit Normieren (FUN_004fc640); das Ergebnis wird mit dem Grundwert
// MULTIPLIZIERT (FEQuaternion_Multiply 0x4fbfc0), nicht addiert.
Quat quat_between(Quat a, const Quat& b, float t) {
    float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (dot < 0) {
        for (float& c : a) c = -c;
        dot = -dot;
    }
    float wa = 1 - t, wb = t;
    if (dot < 0.999f) {
        const float angle = std::acos(dot), scale = 1.0f / std::sin(angle);
        wa = std::sin((1 - t) * angle) * scale;
        wb = std::sin(t * angle) * scale;
    }
    Quat out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] * wa + b[i] * wb;
    const float length = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (length <= 1e-6f) return {0, 0, 0, 1};
    for (float& c : out) c /= length;
    return out;
}

Quat quat_multiply(const Quat& base, const Quat& d) {
    return {base[3] * d[0] + d[3] * base[0] + (d[1] * base[2] - base[1] * d[2]),
            base[3] * d[1] + d[3] * base[1] + (d[2] * base[0] - base[2] * d[0]),
            base[3] * d[2] + d[3] * base[2] + (d[0] * base[1] - base[0] * d[1]),
            base[3] * d[3] - (base[0] * d[0] + base[1] * d[1] + base[2] * d[2])};
}

// Index of the Else or EndIf that ends the branch at position at (0x4fe500).
size_t end_of_branch(const std::vector<Response>& responses, size_t at) {
    int depth = 1;
    while (++at < responses.size()) {
        const uint32_t kind = responses[at].kind;
        if (kind == response::kIfScript || kind == response::kIfNotScript) ++depth;
        if (kind == response::kEndIf) --depth;
        if (depth == 0 || (kind == response::kElse && depth == 1)) break;
    }
    return at;
}

// Buttons with this condition ignore the highlight while their Init script fades them in.
bool waits_for_init(const FengObject& o) {
    for (const MessageHandler& h : o.handlers)
        for (const Response& r : h.responses)
            if (h.message == message::Highlight && r.kind == response::kIfNotScript && r.param == script::Init)
                return true;
    return false;
}

// Messages that scripts of the package send to all objects.
std::set<uint32_t> broadcast_messages(const FengPackage& package) {
    std::set<uint32_t> out;
    for (const FengObject& o : package.objects)
        for (const Script& s : o.scripts)
            for (const ScriptEvent& e : s.events)
                if (e.target_guid == 0) out.insert(e.message);
    return out;
}

// The Init script of these objects goes on with "HIDE", and one of the broadcasts starts "APPEAR".
bool waits_for_appear(const FengObject& o, const std::set<uint32_t>& broadcasts) {
    const Script* init = o.find_script(script::Init);
    if (!init || init->chain != script::kHide || !o.find_script(script::kAppear)) return false;
    for (const MessageHandler& h : o.handlers)
        for (const Response& r : h.responses)
            if (r.kind == response::kRunScript && r.param == script::kAppear && broadcasts.count(h.message) != 0)
                return true;
    return false;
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

    if (track.param_type == kQuaternionTrack && n == 4) {
        const Quat q = quat_multiply(as_quat(track.base.value), quat_between(as_quat(a->value), as_quat(b->value), w));
        for (size_t i = 0; i < 4; ++i) out[i] = from_float(q[i]);
        return out;
    }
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
        // Nur Bit 0 blendet aus (RenderObject 0x4f5640). Bit 31 überspringt der Zeichendurchlauf 0x4f04e0 nur bei
        // FEngine-Byte 0 == 0, und der PC setzt es im Konstruktor auf 1 (0x4f52a3).
        states_[i].visible = (o.flags & object_flag::Invisible) == 0;
    }
    find_fade_ins();
    // FEPackage::LoadObjects 0x5013a0 startet nach dem Laden das Skript 0x1744b3 ("Init").
    for (size_t i = 0; i < states_.size(); ++i) run_script(int(i), script::Init);
}

void PackagePlayer::find_fade_ins() {
    fade_ins_.resize(package_->objects.size());
    const std::set<uint32_t> broadcasts = broadcast_messages(*package_);
    for (size_t i = 0; i < fade_ins_.size(); ++i)
        fade_ins_[i].waiting = waits_for_appear(package_->objects[i], broadcasts);
}

void PackagePlayer::end_fade_in(int object) {
    const FadeIn fade = std::exchange(fade_ins_[static_cast<size_t>(object)], {});
    if (fade.waiting && fade.highlighted) send(object, message::Highlight);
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
        if (e.target_guid == 0)
            broadcasts_.push_back(e.message);
        else
            send(package_->find_guid(e.target_guid), e.message);
    }
}

// Target 0 is every object with a handler (Speed.exe 1.4, 0x4f0b00). The original queues the messages of the scripts
// and delivers them after all objects have moved on (0x4ef2a3), so a started script does not lose the time of this
// step. What the started scripts send themselves waits for the next update: a loop of messages cannot hang the page.
void PackagePlayer::deliver_broadcasts() {
    const std::vector<uint32_t> messages = std::exchange(broadcasts_, {});
    for (const uint32_t message : messages)
        for (size_t i = 0; i < states_.size(); ++i) send(static_cast<int>(i), message);
}

bool PackagePlayer::run_script(int object, uint32_t script_hash) {
    if (object < 0 || size_t(object) >= states_.size()) return false;
    const Script* s = package_->objects[object].find_script(script_hash);
    if (!s) return false;
    if (script_hash != script::Init && script_hash != script::kHide && script_hash != script::kAppear)
        fade_ins_[static_cast<size_t>(object)] = {};  // the screen code shows the object itself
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
            if (s->hash == script::kAppear) end_fade_in(static_cast<int>(i));
            // When the menu has faded in (message 0x35f8620b), the screen code of the original highlights the current
            // button, for example at 0x4b3304. Until then its own condition refuses the highlight.
            if (int(i) == focus_ && s->hash == script::Init && waits_for_init(package_->objects[i]))
                run_script(focus_, script::Highlight);
            continue;
        }
        st.time = t;
        fire_events(int(i), t);
        if (states_[i].script == s) apply_tracks(int(i));
    }
    deliver_broadcasts();
    if (icon_row_) icon_row_->update(*this, dt_ms);
}

void PackagePlayer::send(int object, uint32_t message) {
    if (object < 0 || size_t(object) >= states_.size() || message_depth_ >= kMaxMessageDepth) return;
    FadeIn& fade = fade_ins_[static_cast<size_t>(object)];
    if (fade.waiting && (message == message::Highlight || message == message::Unhighlight)) {
        fade.highlighted = message == message::Highlight;
        return;
    }
    ++message_depth_;
    const FengObject& o = package_->objects[object];
    for (const MessageHandler& h : o.handlers) {
        if (h.message != message) continue;
        for (size_t i = 0; i < h.responses.size(); ++i) {
            const Response& r = h.responses[i];
            const Script* running = states_[object].script;
            const bool matches = running && running->hash == r.param;
            if (r.kind == response::kRunScript) {
                const int target = r.target == 0 ? object : package_->find_guid(r.target);
                run_script(target, r.param);
            } else if (r.kind == response::kForward) {
                send(package_->find_guid(r.target), r.param);  // targets without an object are broadcasts, not built
            } else if (r.kind == response::kNotify) {
                notifications_.push_back({r.param, o.hash});
            } else if ((r.kind == response::kIfScript && !matches) || (r.kind == response::kIfNotScript && matches) ||
                       r.kind == response::kElse) {
                i = end_of_branch(h.responses, i);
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
    if (has_handler(object, message))
        send(object, message);
    else
        run_script(object, script_hash);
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

void PackagePlayer::fit_text(int object, float width) {
    if (object >= 0 && size_t(object) < states_.size()) states_[object].fit_width = width;
}

void PackagePlayer::set_position(int object, float x, float y) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    ObjectState& s = states_[object];
    s.script = nullptr;
    s.data.set_f(data_offset::Position, x);
    s.data.set_f(data_offset::Position + 1, y);
}

void PackagePlayer::set_color(int object, int red, int green, int blue) {
    if (object < 0 || size_t(object) >= states_.size()) return;
    ObjectState& s = states_[object];
    s.script = nullptr;
    s.data.d[data_offset::Color] = uint32_t(blue);  // Reihenfolge B, G, R, A
    s.data.d[data_offset::Color + 1] = uint32_t(green);
    s.data.d[data_offset::Color + 2] = uint32_t(red);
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
    const float px = d.f(data_offset::Position), py = d.f(data_offset::Position + 1),
                pz = d.f(data_offset::Position + 2);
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
