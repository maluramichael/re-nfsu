#include "assets/track_data.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "core/hash.h"

namespace nfsu {
namespace {

// Chunk-IDs dieses Moduls (Caliko06 docs/re/assets.md, Tabelle "Chunk ids").
// Bewusst lokal statt in chunk_ids.h, damit parallele Arbeit dort nicht kollidiert.
constexpr uint32_t kTrackMarkers = 0x00034146;    // TrackPositionMarker, Lader 0x441ed0
constexpr uint32_t kRouteContainer = 0x80034147;  // TrackPathContainer, Lader 0x4441f0 -> 0x4434d0
constexpr uint32_t kRoutePaths = 0x00034148;      // TrackPath[] 0x28
constexpr uint32_t kRouteNodes = 0x00034149;      // TrackPathNode[] 0x14
constexpr uint32_t kRouteZones = 0x0003414a;      // TrackZone[] 0xb4
constexpr uint32_t kTrackInfos = 0x00034201;      // TrackInfoTable 0xfc, Lader 0x442040
constexpr uint32_t kUpgradePrices = 0x00034a01;
constexpr uint32_t kCareerEvents = 0x00034a02;  // EventDesc 0x14c, Lader 0x5a00a0 -> 0x5a0060

constexpr size_t kPathSize = 0x28;
constexpr size_t kNodeSize = 0x14;
constexpr size_t kZoneSize = 0xb4;
constexpr size_t kMarkerSize = 0x30;
constexpr size_t kTrackInfoSize = 0xfc;
constexpr size_t kEventSize = 0x14c;
constexpr int kMaxZoneVertices = 8;  // +0x3c..+0x7c: Platz für 8 xy-Paare

std::string where(const ChunkFile& f, const char* what) {
    return f.name() + ": " + what;
}

void read_route(const ChunkFile& file, const Chunk& container, TrackData& out) {
    for (const Chunk& c : file.children(container.payload)) {
        const ByteView p = c.payload;
        if (c.id == kRoutePaths) {
            if (p.size % kPathSize)
                throw std::runtime_error(where(file, "Routentabelle 0x34148 nicht in 0x28-Schritten"));
            for (size_t o = 0; o < p.size; o += kPathSize) {
                RoutePath r;
                r.closed = p.read<uint8_t>(o + 1) != 0;
                r.first_node = p.read<int16_t>(o + 2);
                r.end_node = p.read<int16_t>(o + 4);
                r.spline_points = p.read<int16_t>(o + 6);
                r.distance_offset = p.read<float>(o + 8);
                r.length = p.read<float>(o + 0xc);
                r.distance_scale = p.read<float>(o + 0x10);
                out.paths.push_back(r);
            }
        } else if (c.id == kRouteNodes) {
            if (p.size % kNodeSize)
                throw std::runtime_error(where(file, "Routenknoten 0x34149 nicht in 0x14-Schritten"));
            for (size_t o = 0; o < p.size; o += kNodeSize) {
                RouteNode n;
                n.x = p.read<float>(o);
                n.y = p.read<float>(o + 4);
                n.path = p.read<uint8_t>(o + 8);
                n.unknown9 = p.read<uint8_t>(o + 9);
                for (int k = 0; k < 3; ++k) n.links[k] = p.read<int16_t>(o + 0xa + 2 * k);
                n.distance = p.read<float>(o + 0x10);
                out.nodes.push_back(n);
            }
        } else if (c.id == kRouteZones) {
            if (p.size % kZoneSize) throw std::runtime_error(where(file, "Zonen 0x3414a nicht in 0xb4-Schritten"));
            for (size_t o = 0; o < p.size; o += kZoneSize) {
                TrackZone z;
                z.type = p.read<int32_t>(o);
                z.target_x = p.read<float>(o + 4);
                z.target_y = p.read<float>(o + 8);
                z.dir_x = p.read<float>(o + 0xc);
                z.dir_y = p.read<float>(o + 0x10);
                z.z_limit = p.read<float>(o + 0x14);
                z.selector = p.read<int8_t>(o + 0x18);
                for (int k = 0; k < 3; ++k) z.route_distance[k] = p.read<float>(o + 0x1c + 4 * k);
                z.min_x = p.read<float>(o + 0x28);
                z.min_y = p.read<float>(o + 0x2c);
                z.max_x = p.read<float>(o + 0x30);
                z.max_y = p.read<float>(o + 0x34);
                const int32_t count = p.read<int32_t>(o + 0x38);
                if (count < 0 || count > kMaxZoneVertices)
                    throw std::runtime_error(where(file, "Zone mit ungültiger Eckenzahl"));
                for (int k = 0; k < count; ++k)
                    z.polygon.push_back({p.read<float>(o + 0x3c + 8 * k), p.read<float>(o + 0x40 + 8 * k), 0.0f});
                for (int k = 0; k < 14; ++k) z.tail[k] = p.read<int32_t>(o + 0x7c + 4 * k);
                out.zones.push_back(z);
            }
        }
    }
}

void read_markers(const ChunkFile& file, const Chunk& c, TrackData& out) {
    // 0x441ed0: Zeilen beginnen an (Kopf + 0x17) & ~0xf, also an der nächsten 16-Byte-Grenze nach dem Kopf.
    const ByteView rows = c.aligned_payload(file.bytes(), 16);
    for (size_t o = 0; o + kMarkerSize <= rows.size; o += kMarkerSize) {
        TrackMarker m;
        // +0/+4 sind zur Laufzeit Listenzeiger (0x441ed0 überschreibt sie), in der Datei ohne Bedeutung.
        m.name_hash = rows.read<uint32_t>(o + 8);
        m.ordinal = rows.read<int32_t>(o + 0xc);
        m.position = {rows.read<float>(o + 0x10), rows.read<float>(o + 0x14), rows.read<float>(o + 0x18)};
        m.angle = rows.read<uint16_t>(o + 0x20);
        out.markers.push_back(m);
    }
}

void read_spheres(const ChunkFile& file, const Chunk& container, TrackData& out) {
    for (const Chunk& c : file.children(container.payload))
        if (c.id == kTriggerSpheres) out.sound_spheres = read_sound_spheres(c.aligned_payload(file.bytes(), 16));
}

void validate(const ChunkFile& file, const TrackData& d) {
    if (d.paths.empty()) throw std::runtime_error(where(file, "keine Route (0x34148)"));
    for (const RoutePath& p : d.paths) {
        if (p.first_node < 0 || p.end_node <= p.first_node || size_t(p.end_node) > d.nodes.size())
            throw std::runtime_error(where(file, "Routenknoten außerhalb der Knotentabelle"));
        if (!(p.length > 0.0f)) throw std::runtime_error(where(file, "Routenlänge nicht positiv"));
    }
}

}  // namespace

bool TrackZone::contains(float x, float y) const {
    if (x < min_x || x > max_x || y < min_y || y > max_y) return false;
    // Gerade/ungerade-Regel: Strahl nach +x zählt Kantenschnitte.
    bool inside = false;
    const size_t n = polygon.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const Vec3& a = polygon[i];
        const Vec3& b = polygon[j];
        if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) inside = !inside;
    }
    return inside;
}

bool TrackZone::traffic_spacing(int level, float& min, float& max) const {
    if (type != ZoneTrafficDensity || level < 1 || level > 3) return false;
    min = float(tail[2 * level - 2]);
    max = float(tail[2 * level - 1]);
    return true;
}

float TrackMarker::heading() const {
    return float(angle) * (6.28318530718f / 65536.0f);
}

const TrackMarker* TrackData::marker(const std::string& name, int index) const {
    const uint32_t h = string_hash(name);
    int seen = 0;
    for (const TrackMarker& m : markers)
        if (m.name_hash == h && seen++ == index) return &m;
    return nullptr;
}

const TrackMarker* TrackData::marker_with_ordinal(const std::string& name, int ordinal) const {
    // 0x434640: beginnt mit dem ersten Treffer und nimmt den letzten mit passender Ordnungszahl.
    const uint32_t h = string_hash(name);
    const TrackMarker* found = nullptr;
    for (const TrackMarker& m : markers)
        if (m.name_hash == h && (m.ordinal == ordinal || !found)) found = &m;
    return found;
}

int TrackData::marker_count(const std::string& name) const {
    const uint32_t h = string_hash(name);
    int n = 0;
    for (const TrackMarker& m : markers) n += m.name_hash == h;
    return n;
}

TrackData load_track_data(const ChunkFile& trackb) {
    TrackData d;
    for (const Chunk& c : trackb.top_level()) {
        if (c.id == kRouteContainer)
            read_route(trackb, c, d);
        else if (c.id == kTrackMarkers)
            read_markers(trackb, c, d);
        else if (c.id == kTriggerContainer)
            read_spheres(trackb, c, d);
    }
    validate(trackb, d);
    return d;
}

std::string TrackInfo::trackb_path() const {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Tracks\\TRACKB%d.lzc", int(id));
    return buf;
}

std::vector<TrackInfo> load_track_infos(const ChunkFile& globalb) {
    std::vector<TrackInfo> out;
    globalb.walk([&](const Chunk& c, int) {
        if (c.id != kTrackInfos) return;
        const ByteView p = c.payload;
        if (p.size % kTrackInfoSize)
            throw std::runtime_error(where(globalb, "Streckenliste 0x34201 nicht in 0xfc-Schritten"));
        for (size_t o = 0; o < p.size; o += kTrackInfoSize) {
            TrackInfo t;
            t.name = p.read_string(o, 0x20);
            t.directory = p.read_string(o + 0x20, 0x20);
            t.region = p.read_string(o + 0x40, 8);
            t.region_directory = p.read_string(o + 0x48, 0x20);
            t.open = p.read<uint8_t>(o + 0x69) != 0;
            t.id = p.read<int16_t>(o + 0x6c);
            t.mode_bits = p.read<uint32_t>(o + 0x74);
            for (int k = 0; k < 8; ++k) t.ai_start_section[k] = p.read<int16_t>(o + 0xa8 + 2 * k);
            for (int k = 0; k < 8; ++k) t.traffic_count[k] = p.read<int8_t>(o + 0xc0 + k);
            for (int k = 0; k < 2; ++k) {
                t.traffic_no_start_gap[k] = p.read<uint8_t>(o + 0xc8 + k) != 0;
                t.traffic_start_gap[k] = p.read<float>(o + 0xcc + 4 * k);
                t.traffic_spacing[k] = p.read<float>(o + 0xd4 + 4 * k);
            }
            t.display_name = p.read_string(o + 0xdc, 0x20);
            for (int k = 0; k < 2; ++k) {
                t.record_lap_ms[k] = double(p.read<float>(o + 0x80 - 4 * k));
                t.record_drift[k] = p.read<int32_t>(o + 0x88 - 4 * k);
            }
            out.push_back(t);
        }
    });
    if (out.empty()) throw std::runtime_error(where(globalb, "keine Streckenliste 0x34201"));
    return out;
}

const TrackInfo* find_track(const std::vector<TrackInfo>& tracks, int id) {
    for (const TrackInfo& t : tracks)
        if (t.id == id) return &t;
    return nullptr;
}

namespace {
// Gegnerzeilen eines Events (+0xd4, drei Zeilen zu 0x1c, Anzahl +0x128).
std::vector<CareerOpponent> read_opponents(const ChunkFile& frontb, ByteView p, size_t o) {
    std::vector<CareerOpponent> out;
    const uint32_t opponents = p.read<uint32_t>(o + 0x128);
    if (opponents > 3) throw std::runtime_error(where(frontb, "Event mit mehr als 3 Gegnern"));
    for (uint32_t k = 0; k < opponents; ++k) {
        const size_t r = o + 0xd4 + 0x1c * k;
        CareerOpponent op;
        op.name = p.read_string(r, 8);
        op.preset_hash = p.read<uint32_t>(r + 0xc);
        for (int s = 0; s < 3; ++s) op.skill[s] = p.read<int16_t>(r + 0x10 + 2 * s);
        op.rating = p.read<int16_t>(r + 0x16);
        op.aggression = p.read<uint8_t>(r + 0x18);
        out.push_back(op);
    }
    return out;
}
}  // namespace

std::vector<CareerEvent> load_career_events(const ChunkFile& frontb) {
    std::vector<CareerEvent> out;
    frontb.walk([&](const Chunk& c, int) {
        if (c.id != kCareerEvents) return;
        const ByteView p = c.payload;
        if (p.size % kEventSize) throw std::runtime_error(where(frontb, "Events 0x34a02 nicht in 0x14c-Schritten"));
        for (size_t o = 0; o < p.size; o += kEventSize) {
            CareerEvent e;
            e.id = p.read<uint32_t>(o);
            e.kind = p.read<uint32_t>(o + 4);
            e.mode = p.read<uint32_t>(o + 8);
            e.required_stars = p.read<uint32_t>(o + 0x18);
            e.url_category = p.read<int16_t>(o + 0x34);
            e.url_rank = p.read<int16_t>(o + 0x36);
            for (int d = 0; d < 3; ++d) {
                e.time_limit[d] = p.read<float>(o + 0x1c + 4 * d);
                e.purse[d] = p.read<float>(o + 0x28 + 4 * d);
                e.ai_factor[d] = p.read<float>(o + 0x13c + 4 * d);
            }
            const uint32_t rewards = p.read<uint32_t>(o + 0x74);
            if (rewards > 5) throw std::runtime_error(where(frontb, "Event mit mehr als 5 Belohnungen"));
            for (uint32_t k = 0; k < rewards; ++k)
                e.rewards.push_back({p.read<uint32_t>(o + 0x38 + 12 * k), p.read<uint32_t>(o + 0x3c + 12 * k),
                                     p.read<uint32_t>(o + 0x40 + 12 * k)});
            const uint16_t prereqs = p.read<uint16_t>(o + 0xaa);
            if (prereqs > 6) throw std::runtime_error(where(frontb, "Event mit mehr als 6 Voraussetzungen"));
            for (uint16_t k = 0; k < prereqs; ++k) e.prerequisites.push_back(p.read<int16_t>(o + 0x9c + 2 * k));
            e.prerequisite_rule = p.read<uint16_t>(o + 0xa8);
            e.movie_before = p.read_string(o + 0xac, 12);
            e.movie_lost = p.read_string(o + 0xb8, 12);
            e.movie_won = p.read_string(o + 0xc4, 12);
            e.forced_car = p.read<uint32_t>(o + 0xd0);
            e.rubber_band = p.read<float>(o + 0x12c);
            e.host = p.read<uint32_t>(o + 0x130);
            e.traffic_level = p.read<uint32_t>(o + 0x134);
            e.start_position = p.read<uint32_t>(o + 0x138);
            e.pedal_limit_row = p.read<uint32_t>(o + 0x148);
            if (e.pedal_limit_row > 2) throw std::runtime_error(where(frontb, "event with an unknown pedal limit"));
            const uint32_t stages = p.read<uint32_t>(o + 0x98);
            if (stages > 8) throw std::runtime_error(where(frontb, "Event mit mehr als 8 Etappen"));
            for (uint32_t k = 0; k < stages; ++k) {
                CareerStage s;
                s.track = p.read<int16_t>(o + 0x78 + 4 * k);
                s.laps = p.read<uint8_t>(o + 0x7a + 4 * k);
                s.reverse = p.read<uint8_t>(o + 0x7b + 4 * k);
                e.stages.push_back(s);
            }
            e.opponents = read_opponents(frontb, p, o);
            out.push_back(e);
        }
    });
    return out;
}

std::vector<UpgradePrice> load_upgrade_prices(const ChunkFile& frontb) {
    std::vector<UpgradePrice> out;
    frontb.walk([&](const Chunk& c, int) {
        if (c.id != kUpgradePrices) return;
        const ByteView p = c.payload;
        for (size_t o = 0; o + 0x20 <= p.size; o += 0x20) {
            UpgradePrice row;
            row.category = p.read<uint32_t>(o);
            for (int l = 0; l < 3; ++l) row.price[l] = p.read<int32_t>(o + 4 + 4 * size_t(l));
            for (int l = 0; l < 4; ++l) row.points[l] = p.read<int32_t>(o + 0x10 + 4 * size_t(l));
            out.push_back(row);
        }
    });
    return out;
}

const CareerEvent* find_career_event(const std::vector<CareerEvent>& events, uint32_t id) {
    for (const CareerEvent& e : events)
        if (e.id == id) return &e;
    return nullptr;
}

}  // namespace nfsu
