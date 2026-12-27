#include "assets/texture_pack.h"

#include <algorithm>
#include <map>
#include <stdexcept>

#include "assets/chunk_ids.h"
#include "assets/jdlz.h"

namespace nfsu {
namespace {

// D3DFORMAT-Werte aus den GPU-Einträgen (0x33310005 +0x14).
constexpr uint32_t kFmtP8 = 0x29;
constexpr uint32_t kFmtA8R8G8B8 = 0x15;
constexpr uint32_t kFmtX8R8G8B8 = 0x16;
constexpr uint32_t kFmtDXT1 = 0x31545844;
constexpr uint32_t kFmtDXT3 = 0x33545844;
constexpr uint32_t kFmtDXT5 = 0x35545844;

constexpr size_t kRecordSize = 0x7c;
constexpr size_t kGpuEntrySize = 0x20;
constexpr size_t kStreamEntrySize = 20;

struct Record {
    std::string name;
    uint32_t hash, pixel_offset, palette_offset, pixel_bytes, palette_bytes;
    uint16_t width, height;
    uint8_t mips;
};

struct Pack {
    size_t chunk_offset = 0;  // Kopf des 0xb3300000-Chunks, Bezug für Strom-Offsets
    std::string name;
    uint32_t key = 0;
    std::vector<Record> records;
    std::vector<uint32_t> gpu_formats;
    std::map<uint32_t, std::pair<size_t, size_t>> streams;  // Hash -> (Dateioffset, gepackte Länge)
    ByteView blob;
};

Record read_record(ByteView r) {
    Record x;
    x.name = r.read_string(0x0c, 0x18);
    x.hash = r.read<uint32_t>(0x24);
    x.pixel_offset = r.read<uint32_t>(0x30);
    x.palette_offset = r.read<uint32_t>(0x34);
    x.pixel_bytes = r.read<uint32_t>(0x38);
    x.palette_bytes = r.read<uint32_t>(0x3c);
    x.width = r.read<uint16_t>(0x44);
    x.height = r.read<uint16_t>(0x46);
    x.mips = r.read<uint8_t>(0x4e);
    return x;
}

bool to_pixel_format(uint32_t gpu, PixelFormat& out, bool& paletted) {
    paletted = false;
    switch (gpu) {
        case kFmtP8:
            out = PixelFormat::A8R8G8B8;
            paletted = true;
            return true;
        case kFmtA8R8G8B8:
            out = PixelFormat::A8R8G8B8;
            return true;
        case kFmtX8R8G8B8:
            out = PixelFormat::X8R8G8B8;
            return true;
        case kFmtDXT1:
            out = PixelFormat::DXT1;
            return true;
        case kFmtDXT3:
            out = PixelFormat::DXT3;
            return true;
        case kFmtDXT5:
            out = PixelFormat::DXT5;
            return true;
        default:
            return false;
    }
}

// Palette: 256 Einträge zu 4 Byte, gespeichert als R G B A, D3D erwartet B G R A.
std::vector<uint8_t> expand_paletted(ByteView indices, ByteView palette) {
    std::vector<uint8_t> out(indices.size * 4);
    for (size_t i = 0; i < indices.size; ++i) {
        const size_t p = static_cast<size_t>(indices.data[i]) * 4;
        if (p + 4 > palette.size) throw std::runtime_error("Palettenindex außerhalb der Palette");
        out[i * 4 + 0] = palette.data[p + 2];
        out[i * 4 + 1] = palette.data[p + 1];
        out[i * 4 + 2] = palette.data[p + 0];
        out[i * 4 + 3] = palette.data[p + 3];
    }
    return out;
}

TextureImage build_image(const ChunkFile& file, const Pack& pack, const Record& rec, uint32_t gpu) {
    TextureImage img;
    img.name = rec.name;
    img.pack = pack.name;
    img.hash = rec.hash;
    img.width = rec.width;
    img.height = rec.height;
    img.mip_count = rec.mips ? rec.mips : 1;
    bool paletted = false;
    if (!to_pixel_format(gpu, img.format, paletted))
        throw std::runtime_error("unbekanntes Texturformat in " + rec.name);

    ByteView pixels, palette;
    std::vector<uint8_t> unpacked;
    auto stream = pack.streams.find(rec.hash);
    if (stream != pack.streams.end()) {
        // Auto-Pakete: je Textur ein JDLZ-Strom, entpackt ab Pixel-Offset (Pixel, dann Palette).
        unpacked = jdlz_decompress(file.bytes().sub(stream->second.first, stream->second.second));
        ByteView u(unpacked.data(), unpacked.size());
        pixels = u.sub(0, rec.pixel_bytes);
        if (rec.palette_bytes) palette = u.sub(rec.palette_offset - rec.pixel_offset, rec.palette_bytes);
    } else {
        if (pack.blob.empty()) throw std::runtime_error("Texturpaket " + pack.name + " ohne Pixeldaten");
        pixels = pack.blob.sub(rec.pixel_offset, rec.pixel_bytes);
        if (rec.palette_bytes) palette = pack.blob.sub(rec.palette_offset, rec.palette_bytes);
    }

    if (paletted) {
        img.pixels = expand_paletted(pixels, palette);
    } else {
        img.pixels.assign(pixels.begin(), pixels.end());
    }
    return img;
}

}  // namespace

size_t mip_level_bytes(PixelFormat format, uint32_t w, uint32_t h) {
    switch (format) {
        case PixelFormat::DXT1:
            return size_t((w + 3) / 4) * ((h + 3) / 4) * 8;
        case PixelFormat::DXT3:
        case PixelFormat::DXT5:
            return size_t((w + 3) / 4) * ((h + 3) / 4) * 16;
        default:
            return size_t(w) * h * 4;
    }
}

size_t mip_chain_bytes(PixelFormat format, uint32_t w, uint32_t h, uint32_t mips) {
    size_t total = 0;
    for (uint32_t i = 0; i < (mips ? mips : 1); ++i) {
        total += mip_level_bytes(format, w, h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return total;
}

std::vector<TextureImage> load_texture_packs(const ChunkFile& file, const std::vector<uint32_t>* only) {
    using namespace chunk_id;
    const ByteView bytes = file.bytes();
    std::vector<Pack> packs;
    uint32_t node_key = 0;

    const auto current = [&]() -> Pack& {
        if (packs.empty()) throw std::runtime_error(file.name() + ": texture data in front of its pack");
        return packs.back();
    };

    file.walk([&](const Chunk& c, int) {
        const ByteView p = c.payload;
        switch (c.id) {
            case TexturePack:
                packs.emplace_back();
                packs.back().chunk_offset = c.offset;
                break;
            case TexturePackHeader:
                current().name = p.read_string(0x04, 0x1c);
                current().key = p.read<uint32_t>(0x60);
                break;
            case TexturePackStreams:
                for (size_t k = 0; k + kStreamEntrySize <= p.size; k += kStreamEntrySize) {
                    const uint32_t hash = p.read<uint32_t>(k);
                    const uint32_t offset = p.read<uint32_t>(k + 4);
                    const uint32_t length = p.read<uint32_t>(k + 8);
                    current().streams[hash] = {current().chunk_offset + offset, length};
                }
                break;
            case TextureRecords:
                for (size_t k = 0; k + kRecordSize <= p.size; k += kRecordSize)
                    current().records.push_back(read_record(p.sub(k, kRecordSize)));
                break;
            case TextureGpuEntries:
                for (size_t k = 0; k + kGpuEntrySize <= p.size; k += kGpuEntrySize)
                    current().gpu_formats.push_back(p.read<uint32_t>(k + 0x14));
                break;
            case TexturePackDataNode:
                node_key = p.read<uint32_t>(0x0c);
                break;
            case TexturePackPixels:
                // Gehört zum letzten Paket mit demselben Schlüssel (Speed.exe 0x545660).
                for (auto it = packs.rbegin(); it != packs.rend(); ++it) {
                    if (it->key == node_key) {
                        it->blob = c.aligned_payload(bytes, 0x80);
                        break;
                    }
                }
                break;
            default:
                break;
        }
    });

    std::vector<TextureImage> out;
    for (const Pack& pack : packs) {
        if (pack.records.size() != pack.gpu_formats.size())
            throw std::runtime_error("Texturpaket " + pack.name + ": Records und GPU-Einträge ungleich");
        for (size_t i = 0; i < pack.records.size(); ++i) {
            if (pack.records[i].pixel_bytes == 0) continue;
            if (only && std::find(only->begin(), only->end(), pack.records[i].hash) == only->end()) continue;
            out.push_back(build_image(file, pack, pack.records[i], pack.gpu_formats[i]));
        }
    }
    return out;
}

}  // namespace nfsu
