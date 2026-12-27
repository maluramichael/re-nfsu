#include "assets/road_network.h"

#include <stdexcept>
#include <string>

namespace nfsu {
namespace {

constexpr uint32_t kRoadSections = 0x00034121;
constexpr uint32_t kRoadLinks = 0x00034122;
constexpr uint32_t kRoadJunctions = 0x00034123;
constexpr uint32_t kSpawnPoints = 0x00034124;

constexpr size_t kSectionHeader = 0x27c;
constexpr size_t kNodeSize = 0x88;
constexpr size_t kLinkSize = 32;
constexpr size_t kJunctionSize = 0x170;
constexpr size_t kSpawnSize = 0x108;
constexpr size_t kLaneFlags = 0x265;  // + Spur (11..22)
constexpr int kFirstLane = 11;

std::runtime_error bad(const ChunkFile& f, const char* what) {
    return std::runtime_error(f.name() + ": Straßennetz: " + what);
}

RoadNode read_node(ByteView n) {
    RoadNode out;
    out.position = {n.read<float>(0), n.read<float>(4), n.read<float>(8)};
    out.forward = {n.read<float>(0xc), n.read<float>(0x10), 0.0f};
    out.backward = {n.read<float>(0x14), n.read<float>(0x18), 0.0f};
    out.width_left = n.read<float>(0x24);
    out.width_right = n.read<float>(0x28);
    out.cross_slope = n.read<float>(0x2c);
    out.slope[0] = n.read<float>(0x30);
    out.slope[1] = n.read<float>(0x34);
    out.route_distance = n.read<float>(0x38);
    for (int l = 0; l < 2 * kTrafficLanes; ++l) {
        out.lane_offset[size_t(l)] = float(n.read<int16_t>(0x3c + 2 * size_t(kFirstLane + l))) / 256.0f;
        out.lane_speed[size_t(l)] = n.read<uint8_t>(0x6a + size_t(kFirstLane + l));
    }
    for (size_t l = 0; l < out.line_offset.size(); ++l) {
        out.line_offset[l] = float(n.read<int16_t>(0x3c + 2 * l)) / 256.0f;
        out.line_speed[l] = n.read<uint8_t>(0x6a + l);
    }
    out.link[0] = n.read<uint8_t>(0x81);
    out.link[1] = n.read<uint8_t>(0x82);
    out.flags = n.read<uint32_t>(0x84);
    return out;
}

void read_sections(const ChunkFile& file, ByteView p, RoadNetwork& out) {
    size_t o = 0;
    while (o < p.size) {
        const ByteView head = p.sub(o, kSectionHeader);
        RoadSection s;
        s.id = head.read<int16_t>(0xa);
        s.list = head.read<int32_t>(0xc);
        const int count = head.read<int16_t>(0x10);
        if (count <= 0) throw bad(file, "Sektion ohne Knoten");
        if (s.id < 0 || s.id >= int(out.section_index.size()) || out.section_index[size_t(s.id)] >= 0)
            throw bad(file, "Sektions-id ungültig oder doppelt");
        for (int l = 0; l < 2 * kTrafficLanes; ++l)
            s.lanes[size_t(l)] = head.read<uint8_t>(kLaneFlags + size_t(kFirstLane + l)) != 0;
        for (size_t l = 0; l < s.racing_line.size(); ++l) s.racing_line[l] = head.read<uint16_t>(0x34 + l * 0x34) != 0;
        s.nodes.reserve(size_t(count));
        for (int i = 0; i < count; ++i)
            s.nodes.push_back(read_node(p.sub(o + kSectionHeader + size_t(i) * kNodeSize, kNodeSize)));
        o += kSectionHeader + size_t(count) * kNodeSize;
        out.section_index[size_t(s.id)] = int(out.sections.size());
        out.sections.push_back(std::move(s));
    }
}

template <size_t N>
void read_floats(ByteView r, size_t offset, std::array<float, N>& out) {
    for (size_t k = 0; k < N; ++k) out[k] = r.read<float>(offset + 4 * k);
}

void validate(const ChunkFile& file, const RoadNetwork& n) {
    auto has_node = [&](int section, int node) {
        const RoadSection* s = n.section(section);
        return s && node >= 0 && node < int(s->nodes.size());
    };
    for (const RoadLink& l : n.links)
        if (!has_node(l.to_section, l.to_node) || !has_node(l.from_section, l.from_node))
            throw bad(file, "Abzweig zeigt ins Leere");
    for (const RoadSection& s : n.sections)
        for (const RoadNode& node : s.nodes)
            for (const uint8_t k : node.link)
                if (k != 0xff && k >= n.links.size()) throw bad(file, "Abzweigindex außerhalb");
    for (const TrafficSpawnPoint& p : n.spawn_points) {
        const RoadSection* s = n.section(p.section);
        if (!s) throw bad(file, "Spawnpunkt ohne Sektion");
        for (const int16_t node : p.node)
            if (node != -1 && !has_node(p.section, node)) throw bad(file, "Spawnpunkt-Knoten außerhalb");
    }
    for (const RoadJunction& j : n.junctions)
        for (int k = 0; k < 2; ++k)
            if (!has_node(j.section[k], j.node[k])) throw bad(file, "Kreuzung zeigt ins Leere");
}

}  // namespace

RoadNetwork load_road_network(const ChunkFile& trackb) {
    RoadNetwork out;
    for (const Chunk& c : trackb.top_level()) {
        const ByteView p = c.payload;
        if (c.id == kRoadSections) {
            read_sections(trackb, p, out);
        } else if (c.id == kRoadLinks) {
            if (p.size % kLinkSize) throw bad(trackb, "Abzweige 0x34122 nicht in 32-Byte-Schritten");
            for (size_t o = 0; o < p.size; o += kLinkSize) {
                RoadLink l;
                l.to_node = p.read<uint16_t>(o + 4);
                l.from_node = p.read<uint16_t>(o + 6);
                l.to_section = p.read<uint8_t>(o + 9);
                l.from_section = p.read<uint8_t>(o + 0xa);
                l.racer_kind = p.read<uint8_t>(o + 0xb);
                l.traffic_rule = p.read<uint8_t>(o + 0xc);
                l.side = p.read<uint8_t>(o + 0xd);
                out.links.push_back(l);
            }
        } else if (c.id == kRoadJunctions) {
            if (p.size % kJunctionSize) throw bad(trackb, "Kreuzungen 0x34123 nicht in 0x170-Schritten");
            for (size_t o = 0; o < p.size; o += kJunctionSize) {
                RoadJunction j;
                j.type = p.read<int32_t>(o);
                j.section[0] = p.read<uint8_t>(o + 4);
                j.section[1] = p.read<uint8_t>(o + 5);
                j.node[0] = p.read<uint16_t>(o + 8);
                j.node[1] = p.read<uint16_t>(o + 0xa);
                out.junctions.push_back(j);
            }
        } else if (c.id == kSpawnPoints) {
            if (p.size % kSpawnSize) throw bad(trackb, "Spawnpunkte 0x34124 nicht in 0x108-Schritten");
            for (size_t o = 0; o < p.size; o += kSpawnSize) {
                const ByteView r = p.sub(o, kSpawnSize);
                TrafficSpawnPoint s;
                s.section = r.read<int32_t>(0);
                for (int k = 0; k < 2; ++k) {
                    s.node[k] = r.read<int16_t>(4 + 2 * size_t(k));
                    s.along[k] = r.read<float>(8 + 4 * size_t(k));
                }
                read_floats(r, 0x10, s.window_begin);
                read_floats(r, 0x70, s.gap_min);
                read_floats(r, 0x90, s.gap_max);
                read_floats(r, 0xb0, s.speed_mph);
                for (size_t k = 0; k < s.allowed.size(); ++k) s.allowed[k] = r.read<uint8_t>(0xd0 + k);
                read_floats(r, 0xe0, s.window_end);
                s.kind = r.read<uint8_t>(0x100);
                out.spawn_points.push_back(s);
            }
        }
    }
    validate(trackb, out);
    return out;
}

}  // namespace nfsu
