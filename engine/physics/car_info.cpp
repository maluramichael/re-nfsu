#include "physics/car_info.h"

#include <stdexcept>

#include "assets/chunk.h"

namespace nfsu {
namespace {

// Chunk-ID und Satzgröße: Lader 0x57c8b0 (tuning.md Abschnitt 1). Bewusst nicht in chunk_ids.h,
// das gehört dem Asset-Modul.
constexpr uint32_t kCarTypeInfoChunk = 0x00034600;
constexpr size_t kRecordSize = 0xc90;
constexpr size_t kPhys = 0x110;  // CarPhysicsInfo im Datensatz (carinfo.py PHYS)

Vec3 read_vec3(const ByteView& v, size_t o) { return {v.read<float>(o), v.read<float>(o + 4), v.read<float>(o + 8)}; }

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
        for (size_t o = 0; o < records.size; o += kRecordSize) cars.push_back(parse_record(records.sub(o, kRecordSize)));
    }
    if (cars.empty()) throw std::runtime_error(globalb.name() + ": kein CarTypeInfo-Chunk 0x34600");
    return cars;
}

const CarInfo& find_car_info(const std::vector<CarInfo>& cars, const std::string& name) {
    for (const CarInfo& c : cars)
        if (c.name == name) return c;
    throw std::runtime_error("Auto '" + name + "' steht nicht in GLOBALB.BUN (CarTypeInfo)");
}

}  // namespace nfsu
