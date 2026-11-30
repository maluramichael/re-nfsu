#include "assets/track_stream.h"

#include <stdexcept>

namespace nfsu {
namespace {

// Chunk-IDs nur dieses Moduls (Caliko06 docs/re/assets.md, Tabelle "Chunk ids").
// Die Tabellen 0x34151..0x34154 liegen im Container 0x80034150, walk steigt von selbst hinein.
constexpr uint32_t kStreamRows = 0x00034107;
constexpr uint32_t kBoundaryPolygons = 0x00034151;
constexpr uint32_t kVisibleSets = 0x00034152;
constexpr uint32_t kAlwaysOn = 0x00034154;
constexpr uint32_t kTrackInfos = 0x00034201;

constexpr size_t kRowSize = 0x38;
constexpr size_t kPolygonSize = 0x8c;
constexpr size_t kVisibleSize = 0x94;
constexpr size_t kAlwaysSize = 0x20;
constexpr size_t kTrackInfoSize = 0xfc;

constexpr int kMaxPolygonPoints = 16;  // (0x8c - 0xc) / 8
constexpr int kMaxVisible = 64;        // (0x94 - 0x14) / 2
constexpr int kMaxAlways = 8;          // (0x20 - 0x10) / 2

}  // namespace

bool StreamBoundary::contains(float x, float y) const {
    // Gerade-Ungerade-Regel. Die Randbehandlung von PointInPolygon2D (gerufen aus 0x446fd0) ist
    // nicht nachgelesen; Polygone grenzen aneinander, ein Punkt genau auf der Kante ist ohne Folgen.
    bool inside = false;
    const size_t n = xy.size() / 2;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float xi = xy[i * 2], yi = xy[i * 2 + 1], xj = xy[j * 2], yj = xy[j * 2 + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) inside = !inside;
    }
    return inside;
}

int TrackStream::find_boundary(float x, float y) const {
    for (size_t i = 0; i < boundaries.size(); ++i)
        if (boundaries[i].contains(x, y)) return static_cast<int>(i);
    return -1;
}

TrackStream load_track_stream(const ChunkFile& trackb, int track_id) {
    TrackStream out;
    std::vector<StreamBoundary> polygons;
    std::vector<StreamBoundary> visible;
    trackb.walk([&](const Chunk& c, int) {
        const ByteView p = c.payload;
        if (c.id == kStreamRows) {
            for (size_t k = 0; k + kRowSize <= p.size; k += kRowSize) {
                const ByteView r = p.sub(k, kRowSize);
                StreamRow row;
                row.name = r.read_string(0, 8);
                row.id = r.read<int16_t>(0x08);
                row.preload = r.read<uint8_t>(0x0a) != 0;
                row.file_index = r.read<uint32_t>(0x10);
                row.offset = r.read<uint32_t>(0x14);
                row.size = r.read<uint32_t>(0x18);
                out.rows.push_back(row);
            }
        } else if (c.id == kBoundaryPolygons) {
            for (size_t k = 0; k + kPolygonSize <= p.size; k += kPolygonSize) {
                const ByteView r = p.sub(k, kPolygonSize);
                StreamBoundary b;
                b.id = r.read<int16_t>(0x08);
                const int n = r.read<int16_t>(0x0a);
                if (n < 3 || n > kMaxPolygonPoints)
                    throw std::runtime_error(trackb.name() + ": Grenzpolygon " + std::to_string(b.id) + " mit " +
                                             std::to_string(n) + " Ecken");
                for (int i = 0; i < n * 2; ++i) b.xy.push_back(r.read<float>(0x0c + i * 4));
                polygons.push_back(std::move(b));
            }
        } else if (c.id == kVisibleSets) {
            for (size_t k = 0; k + kVisibleSize <= p.size; k += kVisibleSize) {
                const ByteView r = p.sub(k, kVisibleSize);
                StreamBoundary b;
                b.id = r.read<int16_t>(0x08);
                const int n = r.read<int32_t>(0x10);
                if (n < 0 || n > kMaxVisible)
                    throw std::runtime_error(trackb.name() + ": Sichtliste " + std::to_string(b.id) + " mit " +
                                             std::to_string(n) + " Einträgen");
                for (int i = 0; i < n; ++i) b.sections.push_back(r.read<int16_t>(0x14 + i * 2));
                visible.push_back(std::move(b));
            }
        } else if (c.id == kAlwaysOn) {
            for (size_t k = 0; k + kAlwaysSize <= p.size; k += kAlwaysSize) {
                const ByteView r = p.sub(k, kAlwaysSize);
                if (r.read<int32_t>(0x08) != track_id) continue;
                const int n = r.read<int32_t>(0x0c);
                for (int i = 0; i < n && i < kMaxAlways; ++i) out.always.push_back(r.read<int16_t>(0x10 + i * 2));
            }
        }
    });

    // Sichtliste + Polygon gleicher id (0x446db0 sucht das Polygon in beiden Polygonlisten).
    for (StreamBoundary& v : visible) {
        for (const StreamBoundary& poly : polygons) {
            if (poly.id == v.id) {
                v.xy = poly.xy;
                break;
            }
        }
        if (!v.xy.empty()) out.boundaries.push_back(std::move(v));
    }
    return out;
}

std::vector<TrackInfo> load_track_infos(const ChunkFile& globalb) {
    std::vector<TrackInfo> out;
    globalb.walk([&](const Chunk& c, int) {
        if (c.id != kTrackInfos) return;
        for (size_t k = 0; k + kTrackInfoSize <= c.payload.size; k += kTrackInfoSize) {
            const ByteView r = c.payload.sub(k, kTrackInfoSize);
            TrackInfo t;
            t.name = r.read_string(0x00, 0x20);
            t.region = r.read_string(0x40, 0x08);
            t.track_id = r.read<int16_t>(0x6c);
            t.sky_hash = r.read<uint32_t>(0x74);
            out.push_back(t);
        }
    });
    return out;
}

}  // namespace nfsu
