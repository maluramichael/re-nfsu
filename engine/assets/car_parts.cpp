#include "assets/car_parts.h"

#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kPartDatabase = 0x80034602;
constexpr uint32_t kPartHeader = 0x00034603;
constexpr uint32_t kPartRecords = 0x00034604;
constexpr uint32_t kPartAttributes = 0x00034605;
constexpr uint32_t kPartNames = 0x00034606;
constexpr uint32_t kCarTypeInfo = 0x00034600;
constexpr uint32_t kMaterial = 0x00135200;

constexpr size_t kPartRecordSize = 0x30;
constexpr size_t kAttributeSize = 8;
// Lader 0x57c8b0: 0x23 Records zu 0xc90 Byte (Caliko06 tuning.md Abschnitt 1).
constexpr size_t kCarTypeCount = 0x23;
constexpr size_t kCarTypeSize = 0xc90;
constexpr size_t kPhysicsOffset = 0x110;
constexpr size_t kWheelOffset = kPhysicsOffset + 0x10;
constexpr size_t kWheelStride = 0x30;
constexpr size_t kMaterialSize = 0xa0;
constexpr size_t kEngineSoundOffset = 0x9c0, kEngineSoundSize = 0x64;

const Chunk* find_child(const std::vector<Chunk>& chunks, uint32_t id) {
    for (const Chunk& c : chunks)
        if (c.id == id) return &c;
    return nullptr;
}

Vec3 read_vec3(ByteView v, size_t offset) {
    return {v.read<float>(offset), v.read<float>(offset + 4), v.read<float>(offset + 8)};
}

EngineSoundInfo read_engine_sound(ByteView r) {
    EngineSoundInfo s;
    s.nitrous_volume = r.read<int16_t>(0x06);
    s.engine_volume = r.read<int16_t>(0x0a);
    s.exhaust_volume = r.read<int16_t>(0x0c);
    s.up_drop = r.read<int16_t>(0x14);
    s.up_drop_ms = r.read<int16_t>(0x16);
    s.up_over = r.read<int16_t>(0x18);
    s.up_over_ms = r.read<int16_t>(0x1a);
    s.up_push_ms = r.read<int16_t>(0x1c);
    s.up_push = r.read<float>(0x20);
    s.down_drop = r.read<int16_t>(0x28);
    s.down_drop_ms = r.read<int16_t>(0x2a);
    s.down_blip = r.read<int16_t>(0x2c);
    s.down_blip_ms = r.read<int16_t>(0x2e);
    s.down_fall = r.read<int16_t>(0x30);
    s.down_fall_ms = r.read<int16_t>(0x32);
    s.down_join = r.read<float>(0x34);
    s.view_angle = r.read<int16_t>(0x3c);
    s.hood_view_angle = r.read<int16_t>(0x3e);
    s.surge_seconds = r.read<float>(0x40);
    s.surge_shift = r.read<float>(0x44);
    s.surge_volume = r.read<float>(0x48);
    s.surge_engine = r.read<float>(0x4c);
    s.surge_fall_ms = r.read<int16_t>(0x50);
    s.pitch = r.read<int16_t>(0x52);
    return s;
}

TurboSoundInfo read_turbo_sound(ByteView r) {
    return {r.read<int16_t>(0x00), r.read<int16_t>(0x02), r.read<float>(0x10)};
}

Vec3 scale(Vec3 v, float s) {
    return v * s;
}

}  // namespace

bool CarPart::attribute(uint32_t key, uint32_t& value) const {
    for (const auto& a : attributes) {
        if (a.first == key) {
            value = a.second;
            return true;
        }
    }
    return false;
}

uint32_t CarPart::attribute_or(uint32_t key, uint32_t fallback) const {
    uint32_t v = fallback;
    attribute(key, v);
    return v;
}

uint32_t CarPart::solid_for_lod(int lod) const {
    if (lod < 0 || lod > 3) throw std::out_of_range("Detailstufe muss 0..3 sein");
    if (lod == 0 && lod_solids[0] == 0) return lod_solids[1];
    return lod_solids[lod];
}

CarPartDatabase CarPartDatabase::load(const ChunkFile& globalb) {
    CarPartDatabase db;
    for (const Chunk& top : globalb.top_level()) {
        if (top.id != kPartDatabase) continue;
        const std::vector<Chunk> kids = globalb.children(top.payload);
        const Chunk* header = find_child(kids, kPartHeader);
        const Chunk* records = find_child(kids, kPartRecords);
        const Chunk* attributes = find_child(kids, kPartAttributes);
        const Chunk* names = find_child(kids, kPartNames);
        if (!header || !records || !attributes || !names)
            throw std::runtime_error(globalb.name() + ": Teile-Datenbank 0x80034602 unvollständig");

        // Kopf 0x34603: +0x10 Anzahl Teile, +0x18 Anzahl Attribute (carinfo.py parts(): hdr[4], hdr[6]).
        const uint32_t count = header->payload.read<uint32_t>(0x10);
        db.declared_attributes_ = header->payload.read<uint32_t>(0x18);
        if (count * kPartRecordSize > records->payload.size)
            throw std::runtime_error("Teile-Datenbank: weniger Records als im Kopf angegeben");

        db.parts_.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            const ByteView r = records->payload.sub(i * kPartRecordSize, kPartRecordSize);
            CarPart p;
            const uint32_t name_offset = r.read<uint32_t>(0x00);
            if (name_offset >= names->payload.size) throw std::runtime_error("Teile-Datenbank: Namensoffset außerhalb");
            p.name = names->payload.read_string(name_offset, names->payload.size - name_offset);
            p.car_hash = r.read<uint32_t>(0x04);
            p.part_hash = r.read<uint32_t>(0x08);
            p.brand_hash = r.read<uint32_t>(0x0c);
            p.slot = r.read<uint8_t>(0x10);
            p.level = r.read<uint8_t>(0x11);
            p.sub = r.read<uint8_t>(0x12);
            const uint32_t first_attribute = r.read<uint32_t>(0x14);
            const uint16_t attribute_count = r.read<uint16_t>(0x1c);
            for (int k = 0; k < 4; ++k) p.lod_solids[k] = r.read<uint32_t>(0x20 + 4 * k);
            for (uint32_t k = 0; k < attribute_count; ++k) {
                const ByteView a = attributes->payload.sub((first_attribute + k) * kAttributeSize, kAttributeSize);
                p.attributes.emplace_back(a.read<uint32_t>(0), a.read<uint32_t>(4));
            }
            db.parts_.push_back(std::move(p));
        }
        db.names_.assign(names->payload.begin(), names->payload.end());
        return db;
    }
    throw std::runtime_error(globalb.name() + ": keine Teile-Datenbank (Chunk 0x80034602)");
}

std::vector<const CarPart*> CarPartDatabase::parts_for(uint32_t car_hash, CarSlot slot) const {
    std::vector<const CarPart*> out;
    for (const CarPart& p : parts_)
        if (p.car_hash == car_hash && p.slot == static_cast<uint8_t>(slot)) out.push_back(&p);
    return out;
}

const CarPart* CarPartDatabase::stock_part(uint32_t car_hash, CarSlot slot) const {
    const CarPart* found = nullptr;
    for (const CarPart* p : parts_for(car_hash, slot)) {
        if (p->level != 0 || p->sub != 0) continue;
        if (found)
            throw std::runtime_error("Teile-Datenbank: zwei Serienteile für Slot " +
                                     std::to_string(static_cast<int>(slot)) + " (" + found->name + ", " + p->name +
                                     ")");
        found = p;
    }
    return found;
}

const CarPart* CarPartDatabase::find_by_name(CarSlot slot, const std::string& name) const {
    for (const CarPart& p : parts_)
        if (p.slot == static_cast<uint8_t>(slot) && p.name == name) return &p;
    return nullptr;
}

std::string CarPartDatabase::string_at(uint32_t offset) const {
    if (offset >= names_.size()) return {};
    return names_.substr(offset, names_.find('\0', offset) - offset);
}

float CarTypeInfo::ground_offset() const {
    float sum = 0;
    for (const CarWheel& w : wheels) sum += w.radius - w.hub.z;
    return sum / 4.0f;
}

std::vector<CarTypeInfo> load_car_types(const ChunkFile& globalb) {
    for (const Chunk& top : globalb.top_level()) {
        if (top.id != kCarTypeInfo) continue;
        // Lader 0x57c8b0: Daten ab (chunk + 0x17) & ~0xf, also 16-Byte-ausgerichtet.
        const ByteView data = top.aligned_payload(globalb.bytes(), 0x10);
        if (data.size < kCarTypeCount * kCarTypeSize)
            throw std::runtime_error(globalb.name() + ": CarTypeInfo-Chunk kürzer als 35 Records");
        std::vector<CarTypeInfo> out;
        for (size_t i = 0; i < kCarTypeCount; ++i) {
            const ByteView r = data.sub(i * kCarTypeSize, kCarTypeSize);
            CarTypeInfo c;
            c.index = static_cast<int>(i);
            c.name = r.read_string(0x00, 0x20);
            c.geometry_path = r.read_string(0x40, 0x20);
            c.maker = r.read_string(0xc0, 0x10);
            c.usage = r.read<uint32_t>(0xc54);
            c.unlock_group = r.read<uint16_t>(0xc58);
            c.price = r.read<int32_t>(0xc7c);
            c.rim_outer_radius = r.read<uint8_t>(0xdc);
            for (size_t k = 0; k < c.traffic_weight.size(); ++k) c.traffic_weight[k] = r.read<float>(0xc60 + 4 * k);
            const size_t paints = r.read<uint8_t>(0xd9);  // s8 im Spiel, in den Daten 0..8
            for (size_t k = 0; paints <= 8 && k < paints; ++k) c.traffic_paints.push_back(r.read<uint8_t>(0xc80 + k));
            for (size_t w = 0; w < 4; ++w) {
                const size_t o = kWheelOffset + w * kWheelStride;
                CarWheel& wheel = c.wheels[w];
                wheel.hub = read_vec3(r, o);
                wheel.radius = r.read<float>(o + 0x10);
                wheel.width = r.read<float>(o + 0x14);
                wheel.track = r.read<float>(o + 0x1c);
                wheel.wide_track = r.read<float>(o + 0x20);
            }
            for (size_t k = 0; k < c.engine_sound.size(); ++k) {
                const ByteView record = r.sub(kEngineSoundOffset + k * kEngineSoundSize, kEngineSoundSize);
                c.engine_sound[k] = read_engine_sound(record);
                c.turbo_sound[k] = read_turbo_sound(record);
            }
            out.push_back(std::move(c));
        }
        return out;
    }
    throw std::runtime_error(globalb.name() + ": keine CarTypeInfo (Chunk 0x34600)");
}

std::vector<CarMaterial> load_materials(const ChunkFile& globalb) {
    std::vector<CarMaterial> out;
    for (const Chunk& c : globalb.top_level()) {
        if (c.id != kMaterial) continue;
        const ByteView p = c.payload;
        if (p.size < kMaterialSize) throw std::runtime_error(globalb.name() + ": Material-Record zu kurz");
        CarMaterial m;
        m.hash = p.read<uint32_t>(0x0c);
        m.name = p.read_string(0x14, 0x1c);
        // Formeln Speed.exe 0x40fae0 (Caliko06 car_assets.md Abschnitt 3).
        m.diffuse_min = scale(read_vec3(p, 0x34), p.read<float>(0x30));
        m.diffuse_range = scale(read_vec3(p, 0x44), p.read<float>(0x40)) - m.diffuse_min;
        m.alpha = p.read<float>(0x50);
        m.alpha_range = p.read<float>(0x54) - m.alpha;  // 0x40fae0: DiffuseRange.w = +0x54 - +0x50
        m.specular_power = p.read<float>(0x58);
        m.specular_min = scale(read_vec3(p, 0x60), p.read<float>(0x5c));
        m.specular_range = scale(read_vec3(p, 0x70), p.read<float>(0x6c)) - m.specular_min;
        m.envmap_power = p.read<float>(0x7c);
        m.envmap_min = scale(read_vec3(p, 0x84), p.read<float>(0x80) * 0.5f);
        m.envmap_range = scale(read_vec3(p, 0x94), p.read<float>(0x90) * 0.5f) - m.envmap_min;
        out.push_back(std::move(m));
    }
    return out;
}

}  // namespace nfsu
