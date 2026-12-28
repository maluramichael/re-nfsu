#include "physics/car_info.h"

#include <cstring>
#include <stdexcept>
#include <utility>

#include "assets/chunk.h"
#include "assets/collision_shape.h"
#include "core/file.h"
#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

// Chunk-ID und Satzgröße: Lader 0x57c8b0 (tuning.md Abschnitt 1). Bewusst nicht in chunk_ids.h,
// das gehört dem Asset-Modul.
constexpr uint32_t kCarTypeInfoChunk = 0x00034600;
constexpr size_t kRecordSize = 0xc90;
constexpr size_t kPhys = 0x110;  // CarPhysicsInfo im Datensatz (carinfo.py PHYS)

Vec3 read_vec3(const ByteView& v, size_t o) {
    return {v.read<float>(o), v.read<float>(o + 4), v.read<float>(o + 8)};
}

template <size_t N>
std::array<float, N> read_floats(const ByteView& v, size_t o) {
    std::array<float, N> a{};
    for (size_t i = 0; i < N; ++i) a[i] = v.read<float>(o + 4 * i);
    return a;
}

TireInfo read_tire(const ByteView& p, size_t o) {
    TireInfo t;
    t.peak_slip_deg = p.read<float>(o + 0x0);
    t.load_scale = p.read<float>(o + 0x4);
    t.lateral_scale = p.read<float>(o + 0x8);
    t.static_friction = p.read<float>(o + 0xc);
    t.sliding_friction = p.read<float>(o + 0x10);
    return t;
}

CameraRow read_camera_row(const ByteView& r, size_t o) {
    CameraRow c;
    c.pov = r.read<int16_t>(o);
    c.aux = r.read<int16_t>(o + 2);
    c.distance = r.read<float>(o + 4);
    c.height = r.read<float>(o + 8);
    c.lateral = r.read<float>(o + 12);
    return c;
}

CarInfo parse_record(const ByteView& r) {
    CarInfo c;
    c.name = r.read_string(0x0, 0x20);
    c.geometry = r.read_string(0x40, 0x40);
    c.tuner = r.read<uint32_t>(0xc54) == 0;
    c.torque_boost = r.read<int8_t>(0xd8) != 0;

    const ByteView p = r.sub(kPhys, kRecordSize - kPhys);
    c.cg_offset = read_vec3(p, 0x0);
    for (size_t i = 0; i < 4; ++i) {
        const size_t o = 0x10 + i * 0x30;
        c.wheels[i].position = read_vec3(p, o);
        c.wheels[i].radius = p.read<float>(o + 0x10);
        c.wheels[i].width = p.read<float>(o + 0x14);
    }
    c.front_tire = read_tire(p, 0xd0);
    c.rear_tire = read_tire(p, 0xf0);
    c.mass = p.read<float>(0x110);
    c.dimensions = read_vec3(p, 0x114);
    c.inertia = {p.read<float>(0x120), p.read<float>(0x134), p.read<float>(0x148)};
    c.inertia_matrix = read_floats<16>(p, 0x120);
    c.ground_yaw_inertia = p.read<float>(0x160);
    for (size_t i = 0; i < 2; ++i) {
        SuspensionInfo& s = c.suspension[i];
        const size_t o = 0x170 + i * 0x20;
        s.progressive = p.read<float>(o + 0x0);
        s.spring = p.read<float>(o + 0x4);
        s.bump = p.read<float>(o + 0x8);
        s.rebound = p.read<float>(o + 0xc);
        s.anti_roll = p.read<float>(o + 0x10);
        s.max_travel = p.read<float>(o + 0x14);
        s.min_travel = p.read<float>(o + 0x18);
    }

    TransmissionInfo& t = c.transmission;
    t.launch_fraction = p.read<float>(0x1b0);
    t.final_drive_front = p.read<float>(0x1b8);
    t.final_drive_rear = p.read<float>(0x1bc);
    t.rear_drive_split = p.read<float>(0x1c0);
    t.gear_count = p.read<int32_t>(0x1c8);
    t.clutch_stiffness = p.read<float>(0x1c4);
    t.clutch_rate = p.read<float>(0x1cc);
    t.ratios = read_floats<8>(p, 0x1d0);

    EngineInfo& e = c.engine;
    e.idle_rpm = p.read<float>(0x1f0);
    e.redline_rpm = p.read<float>(0x1f4);
    e.max_rpm = p.read<float>(0x1f8);
    e.inertia = p.read<float>(0x1fc);
    e.torque = read_floats<9>(p, 0x200);
    e.turbo = read_floats<9>(p, 0x224);
    e.engine_brake = read_floats<3>(p, 0x248);

    c.drag = p.read<float>(0x260);
    c.aero = read_floats<3>(p, 0x264);
    c.steering_ratio = p.read<float>(0x270);
    c.brakes.brake_torque = p.read<float>(0x274);
    c.brakes.handbrake_torque = p.read<float>(0x278);
    c.brakes.front_share = p.read<float>(0x27c);
    c.rear_assist_base = p.read<float>(0x280);
    c.rear_assist_gain = p.read<float>(0x284);
    c.yaw_limit = p.read<float>(0x288);
    c.yaw_limit_alt = p.read<float>(0x28c);
    c.top_speed_limit = p.read<float>(0x290);
    c.nitrous_seconds = p.read<float>(0x2a0);
    c.nitrous_shots = p.read<int32_t>(0x2a4);
    c.nitrous_strength = p.read<float>(0x2ac);
    c.record.assign(r.data, r.data + r.size);

    for (size_t i = 0; i < 5; ++i) {
        c.camera_rows[i] = read_camera_row(r, 0xb60 + i * 16);
        c.camera_rows_alt[i] = read_camera_row(r, 0xbb0 + i * 16);
    }

    // Plausibilität: ein falscher Versatz fiele hier als Unsinn auf.
    if (c.name.empty() || !(c.mass > 0.1f && c.mass < 20.0f) || t.gear_count < 1 || t.gear_count > 6 ||
        !(e.idle_rpm > 0 && e.idle_rpm < e.redline_rpm && e.redline_rpm <= e.max_rpm))
        throw std::runtime_error("CarTypeInfo-Datensatz '" + c.name + "' ist unplausibel (Layout falsch?)");
    return c;
}

}  // namespace

CarInfo upgraded(const CarInfo& stock, const UpgradeSpec& spec, DriveMode mode) {
    if (stock.record.size() != kRecordSize) throw std::runtime_error("CarInfo ohne Datensatz: " + stock.name);
    std::vector<uint8_t> rec = stock.record;
    // Tabellen ab Datensatz+0x110 (Serie, unverändert) und Ausgabeblock (Kopie von 0xac dwords, 0x575960).
    const std::vector<uint8_t> table(stock.record.begin() + kPhys, stock.record.end());
    auto tf = [&](size_t off) {
        float v;
        std::memcpy(&v, &table[off], 4);
        return v;
    };
    uint8_t* out = rec.data() + kPhys;
    auto of = [&](size_t off) -> float& { return *reinterpret_cast<float*>(out + off); };
    auto copy = [&](size_t dst, size_t src, size_t dwords) { std::memcpy(out + dst, &table[src], dwords * 4); };
    auto lv = [&](int path) {
        const int l = spec.level[size_t(path)];
        return l > 0 && l < 4 ? l : 0;
    };

    // 0x575a10 Fahrwerk (Pfad 1): Zeile l*0x50 + 0x6e0, Federn vorn/hinten ersetzen, Radhöhen und Schwerpunkt.
    if (int l = lv(1)) {
        const size_t row = size_t(l) * 0x50 + 0x6e0;
        copy(0x170, row, 8);
        copy(0x190, row + 0x20, 8);
        of(0x18) += tf(row + 0x44);
        of(0x48) += tf(row + 0x44);
        of(0x78) += tf(row + 0x48);
        of(0xa8) += tf(row + 0x48);
        of(0x8) -= tf(row + 0x40);
    }
    // 0x575a90 Reifen (Pfad 7): Zeile l*0x40 + 0x570, beide Reifenblöcke ersetzen; Junkman addiert vier Werte.
    if (int l = lv(7)) {
        copy(0xd0, size_t(l) * 0x40 + 0x570, 8);
        copy(0xf0, size_t(l) * 0x40 + 0x590, 8);
    }
    if (spec.junkman[7]) {
        of(0xdc) += tf(0x830);
        of(0xe0) += tf(0x838);
        of(0xfc) += tf(0x834);
        of(0x100) += tf(0x83c);
    }
    // 0x575b30 Bodeneffekt (Pfad 10, Zeile (l+0x6c)*0x10) und Spoiler (Pfad 9, (l+0x69)*0x10): Abtrieb addieren.
    for (const auto& [path, base] : {std::pair<int, size_t>{10, 0x6c}, {9, 0x69}})
        if (int l = lv(path))
            for (size_t k = 0; k < 3; ++k) of(0x264 + 4 * k) += tf((size_t(l) + base) * 0x10 + 4 * k);
    // Bremsen (Pfad 8, in 0x575960): Zeile (l+0x6f)*0x10 ersetzt +0x274..+0x27c; Junkman addiert auf +0x274.
    if (int l = lv(8)) copy(0x274, (size_t(l) + 0x6f) * 0x10, 3);
    if (spec.junkman[8]) of(0x274) += tf(0x82c);
    // 0x575bc0 Motor (Pfad 2, l*0x40+0x360) und ECU (Pfad 5, l*0x40+0x420): 13 Werte ab +0x1f0 und 3 ab +0x248
    // addieren; Turbo (Pfad 3, l*0x30+0x4f0) ersetzt die Turbokurve +0x224.
    for (const auto& [path, base] : {std::pair<int, size_t>{2, 0x360}, {5, 0x420}}) {
        if (int l = lv(path)) {
            const size_t row = size_t(l) * 0x40 + base;
            for (size_t k = 0; k < 13; ++k) of(0x1f0 + 4 * k) += tf(row + 4 * k);
            for (size_t k = 0; k < 3; ++k) of(0x248 + 4 * k) += tf(row + 0x34 + 4 * k);
        }
    }
    if (int l = lv(3)) copy(0x224, size_t(l) * 0x30 + 0x4f0, 9);
    // Danach addiert das Spiel die Turbokurve in die Drehmomentkurve; CarInfo hält beide getrennt
    // (effective_torque). Junkman Motor (0x840) und ECU (0x864) gehen auf die Kurve, Turbo (0x888) im Spiel auf
    // Kurve und Turbokurve, getrennt gehalten also nur auf die Turbokurve.
    for (size_t k = 0; k < 9; ++k) {
        if (spec.junkman[2]) of(0x200 + 4 * k) += tf(0x840 + 4 * k);
        if (spec.junkman[5]) of(0x200 + 4 * k) += tf(0x864 + 4 * k);
        if (spec.junkman[3]) of(0x224 + 4 * k) += tf(0x888 + 4 * k);
    }
    // Nitro (Pfad 4): Zeile (l+0x66)*0x10 nach +0x2a0..+0x2ac; Junkman addiert die Stärke (0x828).
    if (int l = lv(4)) copy(0x2a0, (size_t(l) + 0x66) * 0x10, 4);
    if (spec.junkman[4]) of(0x2ac) += tf(0x828);
    // 0x576360 Getriebe (Pfad 6): Zeile l*0x40+0x2a0, +0x1b0..+0x1c4, +0x1cc und 8 Übersetzungen ab +0x1d0;
    // Gangzahl = Übersetzungen ab Index 2 bis zur ersten 0. Junkman setzt die Antriebsaufteilung (+0x1c0, 0x824).
    if (int l = lv(6)) {
        const size_t row = size_t(l) * 0x40 + 0x2a0;
        copy(0x1b0, row, 6);
        copy(0x1cc, row + 0x1c, 1);
        copy(0x1d0, row + 0x20, 8);
        int32_t gears = 0;
        for (size_t k = 2; k < 8 && tf(row + 0x20 + 4 * k) != 0.0f; ++k) ++gears;
        std::memcpy(out + 0x1c8, &gears, 4);
    }
    if (spec.junkman[6]) copy(0x1c0, 0x824, 1);
    // BuildBodyInfo 0x576250 (Pfad 0): Faktor aus Zeile (l+0x2a)*0x10, Schwerpunkt x addieren, +0x160 ersetzen;
    // Junkman zieht 0x820 vom Faktor ab. Masse = Faktor * Serienmasse, Trägheit als Quader m/12 (b² + c²) (0x6cca6c).
    float factor = 1.0f;
    if (int l = lv(0)) {
        const size_t row = (size_t(l) + 0x2a) * 0x10;
        factor = tf(row);
        of(0x0) += tf(row + 4);
        of(0x160) = tf(row + 8);
    }
    if (spec.junkman[0]) factor -= tf(0x820);
    of(0x110) = factor * tf(0x110);
    const float m = of(0x110), a = of(0x114), b = of(0x118), c = of(0x11c);
    for (size_t k = 0; k < 16; ++k) of(0x120 + 4 * k) = (k % 5 == 0) ? 1.0f : 0.0f;
    of(0x120) = (c * c + b * b) * m * (1.0f / 12.0f);
    of(0x134) = (c * c + a * a) * m * (1.0f / 12.0f);
    of(0x148) = (b * b + a * a) * m * (1.0f / 12.0f);

    // 0x57f2b0 nach dem Bau. Die Schleife über die Reifen läuft einmal (Zähler 0, Schritt 2): vorn mit 1 - Zeile[4],
    // hinten mit Zeile[4]. Die Trägheit bleibt die der ungemischten Masse.
    auto blend = [&](size_t off, float k) { of(off) = (of(off) - tf(off)) * k + tf(off); };
    float aero_scale = 1.0f;
    if (mode == DriveMode::Drift) {
        const float split = of(0x1c0);
        const float* row = dyn::kDriveRows[split < 0.2f ? 0 : (split <= 0.8f ? 1 : 2)];
        blend(0x110, row[9 + lv(0)]);
        blend(0x160, row[13 + lv(0)]);
        const float tires = row[5 + lv(7)];
        for (size_t o : {size_t(0xdc), size_t(0xe0)}) blend(o, (1.0f - row[4]) * tires);
        for (size_t o : {size_t(0xfc), size_t(0x100)}) blend(o, row[4] * tires);
        aero_scale = row[17];
        of(0x1c0) = row[18];
    }
    const float aero_levels = float(lv(0) + lv(1) + lv(7)) * (1.0f / 9.0f);  // 0x6ccb88
    for (size_t k = 0; k < 3; ++k)
        of(0x264 + 4 * k) += (tf(0x6c0 + 4 * k) + tf(0x6f0 + 4 * k)) * aero_levels * aero_scale;
    CarInfo built = parse_record(ByteView{rec.data(), rec.size()});
    built.hull = stock.hull;
    return built;
}

std::array<float, 9> CarInfo::effective_torque() const {
    std::array<float, 9> t{};
    for (size_t i = 0; i < t.size(); ++i) t[i] = engine.torque[i] + engine.turbo[i];
    return t;
}

const CameraRow* CarInfo::camera_row(int pov) const {
    for (const CameraRow& r : camera_rows)
        if (r.pov == pov) return &r;
    return nullptr;
}

std::vector<CarInfo> load_car_infos(const ChunkFile& globalb) {
    std::vector<CarInfo> cars;
    for (const Chunk& c : globalb.top_level()) {
        if (c.id != kCarTypeInfoChunk) continue;
        // Lader 0x57c8b0: Datensätze ab (chunk+0x17) & ~0xf, also 16-Byte-ausgerichtet ab Dateianfang.
        const ByteView records = c.aligned_payload(globalb.bytes(), 0x10);
        if (records.size % kRecordSize != 0)
            throw std::runtime_error(globalb.name() + ": Chunk 0x34600 hat " + std::to_string(records.size) +
                                     " Byte, kein Vielfaches von 0xc90");
        for (size_t o = 0; o < records.size; o += kRecordSize)
            cars.push_back(parse_record(records.sub(o, kRecordSize)));
    }
    if (cars.empty()) throw std::runtime_error(globalb.name() + ": kein CarTypeInfo-Chunk 0x34600");
    return cars;
}

void load_car_hull(CarInfo& info, const std::string& data_dir) {
    const std::string path = path_join(path_join(path_join(data_dir, "Cars"), info.name), "GEOMETRY.BIN");
    if (!file_exists(path)) return;
    for (const CollisionShape& shape : load_collision_shapes(ChunkFile::load(path))) {
        if (shape.name != info.name + "_CV" || shape.points.empty()) continue;  // the name a car takes (0x57f0d0)
        info.hull = std::make_shared<const ConvexHull>(ConvexHull::from_mesh(shape.points, shape.neighbours));
        return;
    }
}

const CarInfo& find_car_info(const std::vector<CarInfo>& cars, std::string_view name) {
    for (const CarInfo& c : cars)
        if (c.name == name) return c;
    throw std::runtime_error("Auto '" + std::string(name) + "' steht nicht in GLOBALB.BUN (CarTypeInfo)");
}

}  // namespace nfsu
