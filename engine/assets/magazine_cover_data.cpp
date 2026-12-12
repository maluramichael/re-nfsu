#include "assets/magazine_cover_data.h"

#include <stdexcept>
#include <string>

namespace nfsu {

namespace {

constexpr int kTables = 8;
constexpr size_t kRecordSize[kTables] = {0x0c, 0x10, 0xa8, 0x10, 0x14, 0x38, 0x168, 0x50};
constexpr size_t kListPointers = 8;     // jeder Satz beginnt mit zwei Zeigern
constexpr size_t kChoiceBase = 0x28;    // Variante: erste Indexliste
constexpr size_t kChoiceStride = 0x40;  // 16 Indizes
constexpr size_t kChoiceCounts = 0x10;  // Variante: fünf Anzahlen

[[noreturn]] void fail(const ChunkFile& file, const std::string& what) {
    throw std::runtime_error(file.name() + ": Magazin-Titelseiten 0x30230: " + what);
}

// Eine Tabelle: Satz i liegt bei start + i * Satzlänge, `read` füllt ihn aus dem Satzanfang.
template <typename T, typename Reader>
std::vector<T> read_table(const ByteView& p, size_t start, uint32_t count, size_t size, Reader read) {
    std::vector<T> out;
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) out.push_back(read(p.sub(start + size_t(i) * size, size)));
    return out;
}

CoverVariant read_variant(const ByteView& r) {
    CoverVariant v;
    v.name = r.read<uint32_t>(kListPointers);
    for (int k = 0; k < kCoverChoiceLists; ++k) {
        v.count[size_t(k)] = r.read<int32_t>(kChoiceCounts + 4 * size_t(k));
        for (int i = 0; i < kCoverListCapacity; ++i)
            v.index[size_t(k)][size_t(i)] = r.read<int32_t>(kChoiceBase + kChoiceStride * size_t(k) + 4 * size_t(i));
    }
    return v;
}

CoverSlot read_slot(const ByteView& r) {
    CoverSlot s;
    s.name = r.read<uint32_t>(kListPointers);
    const int32_t n = r.read<int32_t>(kListPointers + 4);
    for (int32_t i = 0; i < n && i < kCoverListCapacity; ++i)
        s.variants.push_back(r.read<int32_t>(0x10 + 4 * size_t(i)));
    return s;
}

CoverPose read_pose(const ByteView& r) {
    CoverPose p;
    p.name = r.read<uint32_t>(kListPointers);
    for (size_t i = 0; i < p.values.size(); ++i) p.values[i] = r.read<float>(0xc + 4 * i);
    return p;
}

CoverHeadline read_headline(const ByteView& r) {
    CoverHeadline h;
    h.x = r.read<float>(0x94);
    h.y = r.read<float>(0x98);
    h.scale_x = r.read<float>(0x9c);
    h.scale_y = r.read<float>(0xa0);
    h.color = r.read<uint32_t>(0xa4);
    return h;
}

// Anzahlen und Anfang der acht Tabellen im Chunk; prüft, dass die Größe auf das Byte passt.
struct TableLayout {
    uint32_t count[kTables];
    size_t at[kTables];
};

TableLayout read_layout(const ChunkFile& globalb, const ByteView& p) {
    TableLayout l{};
    size_t total = sizeof(l.count);
    if (p.size < total) fail(globalb, "kürzer als die Anzahlen");
    for (int t = 0; t < kTables; ++t) {
        l.count[t] = p.read<uint32_t>(4 * size_t(t));
        if (l.count[t] > 0x1000) fail(globalb, "unsinnige Anzahl");
        l.at[t] = total;
        total += size_t(l.count[t]) * kRecordSize[t];
    }
    if (total != p.size) fail(globalb, "Größe passt nicht zu den Anzahlen");
    return l;
}

MagazineCoverData read_tables(const ByteView& p, const TableLayout& l) {
    const uint32_t(&count)[kTables] = l.count;
    const size_t(&at)[kTables] = l.at;

    MagazineCoverData d;
    d.names = read_table<uint32_t>(p, at[0], count[0], kRecordSize[0],
                                   [](const ByteView& r) { return r.read<uint32_t>(kListPointers); });
    d.mastheads = read_table<CoverMasthead>(p, at[1], count[1], kRecordSize[1], [](const ByteView& r) {
        return CoverMasthead{r.read<uint32_t>(8), r.read<uint32_t>(0xc)};
    });
    d.headlines = read_table<CoverHeadline>(p, at[2], count[2], kRecordSize[2], read_headline);
    d.models = read_table<CoverModel>(p, at[3], count[3], kRecordSize[3], [](const ByteView& r) {
        return CoverModel{r.read<uint32_t>(8), r.read<uint32_t>(0xc)};
    });
    d.backgrounds = read_table<CoverBackground>(p, at[4], count[4], kRecordSize[4], [](const ByteView& r) {
        return CoverBackground{r.read<uint32_t>(8), r.read<uint32_t>(0xc), r.read<uint32_t>(0x10)};
    });
    d.poses = read_table<CoverPose>(p, at[5], count[5], kRecordSize[5], read_pose);
    d.variants = read_table<CoverVariant>(p, at[6], count[6], kRecordSize[6], read_variant);
    d.slots = read_table<CoverSlot>(p, at[7], count[7], kRecordSize[7], read_slot);
    return d;
}

}  // namespace

MagazineCoverData load_magazine_cover_data(const ChunkFile& globalb) {
    std::vector<Chunk> all;
    globalb.walk([&](const Chunk& c, int) {
        if (c.id == kMagazineCoverChunk) all.push_back(c);
    });
    if (all.empty()) fail(globalb, "Chunk fehlt");
    const ByteView p = all.front().payload;
    return read_tables(p, read_layout(globalb, p));
}

}  // namespace nfsu
