#include "frontend/feng_package.h"

#include <cctype>
#include <cstring>
#include <stdexcept>

#include "assets/jdlz.h"
#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

// Vierbuchstabige Kennungen wie im Speicher (little-endian). Werte aus FUN_005013a0, FUN_005011e0,
// FUN_00500eb0 und FUN_00500e40 (Speed.exe), Bytes in FrontB.lzc geprüft.
constexpr uint32_t tag4(char a, char b, char c, uint8_t d) {
    return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(d) << 24;
}
constexpr uint32_t kFngMagic = 0xe76e4546;  // "FEn" 0xe7
constexpr uint32_t kPackageHeader = tag4('P', 'k', 'H', 'd');
[[maybe_unused]] constexpr uint32_t kTypeSizes = tag4('T', 'y', 'p', 'S');
constexpr uint32_t kResources = tag4('R', 'e', 's', 0xcc);
constexpr uint32_t kResourceNames = tag4('R', 's', 'N', 'm');
constexpr uint32_t kResourceRequests = tag4('R', 's', 'R', 'q');
constexpr uint32_t kObjects = tag4('O', 'b', 'j', 0xcc);
constexpr uint32_t kButtonCount = tag4('B', 'u', 't', 'n');
constexpr uint32_t kObject = tag4('F', 'O', 'b', 0xea);
constexpr uint32_t kObjectData = tag4('O', 'b', 'j', 'D');
constexpr uint32_t kScript = tag4('S', 'c', 'r', 'p');
constexpr uint32_t kMessageResponses = tag4('M', 's', 'g', 'R');

// Zweibuchstabige Feldkennungen (u16 little-endian, z. B. 'Ot' = 0x744f in FUN_005017d0).
constexpr uint16_t tag2(char a, char b) {
    return uint16_t(uint8_t(a) | uint8_t(b) << 8);
}

struct SubChunk {
    uint32_t id;
    ByteView data;
};

std::vector<SubChunk> sub_chunks(ByteView range, const std::string& where) {
    std::vector<SubChunk> out;
    size_t pos = 0;
    while (pos + 8 <= range.size) {
        const uint32_t id = range.read<uint32_t>(pos);
        const uint32_t size = range.read<uint32_t>(pos + 4);
        if (size > range.size - pos - 8) throw std::runtime_error(where + ": FEng-Chunk ragt über das Ende");
        out.push_back({id, range.sub(pos + 8, size)});
        pos += 8 + size;
    }
    return out;
}

struct Field {
    uint16_t tag;
    ByteView data;
};

std::vector<Field> fields(ByteView range, const std::string& where) {
    std::vector<Field> out;
    size_t pos = 0;
    while (pos + 4 <= range.size) {
        const uint16_t tag = range.read<uint16_t>(pos);
        const uint16_t len = range.read<uint16_t>(pos + 2);
        if (len > range.size - pos - 4) throw std::runtime_error(where + ": FEng-Feld ragt über das Ende");
        out.push_back({tag, range.sub(pos + 4, len)});
        pos += 4 + len;
    }
    return out;
}

uint32_t u32(const Field& f) {
    return f.data.size >= 4 ? f.data.read<uint32_t>(0) : 0;
}

std::string ascii(ByteView v) {
    size_t n = 0;
    while (n < v.size && v.data[n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(v.data), n);
}

std::u16string utf16(ByteView v) {
    std::u16string s;
    for (size_t i = 0; i + 1 < v.size; i += 2) {
        const char16_t c = v.read<uint16_t>(i);
        if (c == 0) break;
        s.push_back(c);
    }
    return s;
}

// Dateiname ohne Verzeichnis und Endung: "\a\b\White16x16.bmp" -> "White16x16".
std::string resource_stem(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    return dot == std::string::npos ? base : base.substr(0, dot);
}

void read_resources(ByteView range, FengPackage& pkg) {
    ByteView names, requests;
    for (const SubChunk& c : sub_chunks(range, pkg.name)) {
        if (c.id == kResourceNames) names = c.data;
        if (c.id == kResourceRequests) requests = c.data;
    }
    if (requests.empty()) return;
    // RsRq: u32 Anzahl, dann je 6 Dwords {Pfad-Hash, Namensoffset, Art, 0, 0, 0} (FUN_005011e0).
    const uint32_t count = requests.read<uint32_t>(0);
    for (uint32_t i = 0; i < count; ++i) {
        const ByteView e = requests.sub(4 + size_t(i) * 24, 24);
        Resource r;
        r.path_hash = e.read<uint32_t>(0);
        const uint32_t name_offset = e.read<uint32_t>(4);
        r.kind = e.read<uint32_t>(8);
        if (name_offset >= names.size) throw std::runtime_error(pkg.name + ": Ressourcenname außerhalb von RsNm");
        r.path = ascii(names.sub(name_offset, names.size - name_offset));
        r.name_hash = feng_hash(resource_stem(r.path));
        pkg.resources.push_back(std::move(r));
    }
}

void read_object_data(ByteView range, FengObject& o, const std::string& where) {
    for (const Field& f : fields(range, where)) {
        switch (f.tag) {
            case tag2('O', 't'):
                // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): jeder uint32_t ist gültig
                o.type = static_cast<ObjectType>(u32(f));
                break;
            case tag2('O', 'n'):
                o.name = ascii(f.data);
                break;
            case tag2('O', 'P'):
                // FUN_005017d0 Fall 0x504f: obj+0xc guid, +0x10 Hash, +0x1c Flags, +0x22 (short) Ressource.
                if (f.data.size < 16) throw std::runtime_error(where + ": OP-Feld zu kurz");
                o.guid = f.data.read<uint32_t>(0);
                o.hash = f.data.read<uint32_t>(4);
                o.flags = f.data.read<uint32_t>(8);
                o.resource = f.data.read<int16_t>(12);
                break;
            case tag2('P', 'A'):
                o.parent_guid = u32(f);
                break;
            case tag2('S', 'A'): {
                // FUN_005017d0 Fall 0x4153: Länge / 4 Dwords nach obj+0x2c.
                const size_t n = f.data.size / 4;
                if (n > ObjectData::kMaxDwords) throw std::runtime_error(where + ": Datenblock zu groß");
                for (size_t k = 0; k < n; ++k) o.data.d[k] = f.data.read<uint32_t>(k * 4);
                o.data_dwords = static_cast<uint32_t>(n);
                break;
            }
            case tag2('I', 'f'):
                o.image_flags = u32(f);
                break;
            // String-Felder (FUN_00501ac0).
            case tag2('S', 't'):
                o.text = utf16(f.data);
                break;
            case tag2('S', 'H'):
                o.label_hash = u32(f);
                break;
            case tag2('S', 'L'):
                o.label_name = ascii(f.data);
                break;
            case tag2('S', 'j'):
                o.justification = u32(f);
                break;
            case tag2('S', 'l'):
                o.leading = static_cast<int32_t>(u32(f));
                break;
            case tag2('S', 'w'):
                o.max_width = u32(f);
                break;
            default:
                break;  // On-Zähler, Sb (Puffergröße) braucht die Engine nicht
        }
    }
}

std::array<uint32_t, 4> key_value(ByteView v, size_t at, size_t bytes) {
    std::array<uint32_t, 4> out{};
    for (size_t k = 0; k < bytes / 4 && k < 4; ++k) out[k] = v.read<uint32_t>(at + k * 4);
    return out;
}

// FEObject::LoadScripts 0x501ea0.
Script read_script(ByteView range, const std::string& where) {
    Script s;
    Track* track = nullptr;
    for (const Field& f : fields(range, where)) {
        switch (f.tag) {
            case tag2('S', 'n'):
                s.name = ascii(f.data);
                break;
            case tag2('S', 'h'):
                if (f.data.size < 12) throw std::runtime_error(where + ": Skriptkopf zu kurz");
                s.hash = f.data.read<uint32_t>(0);
                s.length = f.data.read<uint32_t>(4);
                s.flags = f.data.read<uint32_t>(8);
                break;
            case tag2('S', 'l'):
                s.length = u32(f);
                break;
            case tag2('S', 'f'):
                s.flags = u32(f);
                break;
            case tag2('S', 'c'):
                s.chain = u32(f);
                break;
            case tag2('F', 'I'): {
                // Spurkopf: Byte 0 Art, 1 Größe, 2 Interpolation, 3 Aktion, dann 24 Bit Länge.
                if (f.data.size < 8) throw std::runtime_error(where + ": Spurkopf zu kurz");
                s.tracks.emplace_back();
                track = &s.tracks.back();
                track->param_type = f.data.data[0];
                track->param_size = f.data.data[1];
                track->interpolation = f.data.data[2];
                track->action = f.data.data[3];
                track->length = f.data.read<uint32_t>(4) & 0xffffff;
                if (track->param_size == 0 || track->param_size > 16 || track->param_size % 4 != 0)
                    throw std::runtime_error(where + ": Spur mit Größe " + std::to_string(track->param_size));
                // Ohne 'To' liegt die Spur hinter der vorigen (cVar6 in 0x501ea0 zählt Größe / 4 auf).
                if (s.tracks.size() > 1) {
                    const Track& prev = s.tracks[s.tracks.size() - 2];
                    track->offset = prev.offset + prev.param_size / 4;
                }
                break;
            }
            case tag2('T', 'o'):
                if (track) track->offset = u32(f);
                break;
            case tag2('T', 't'):
                if (track) track->interpolation = static_cast<uint8_t>(u32(f));
                break;
            case tag2('T', 'a'):
                if (track) track->action = static_cast<uint8_t>(u32(f));
                break;
            case tag2('T', 'b'):
                if (track) {
                    track->base.time = static_cast<int32_t>(f.data.read<uint32_t>(0));
                    track->base.value = key_value(f.data, 4, track->param_size);
                }
                break;
            case tag2('K', 'd'): {
                if (!track) break;
                const size_t entry = size_t(track->param_size) + 4;
                const size_t n = f.data.size / entry;
                for (size_t k = 0; k < n; ++k) {
                    TrackKey key;
                    key.time = static_cast<int32_t>(f.data.read<uint32_t>(k * entry));
                    key.value = key_value(f.data, k * entry + 4, track->param_size);
                    if (k == 0)
                        track->base = key;
                    else
                        track->deltas.push_back(key);
                }
                break;
            }
            case tag2('E', 'V'):
                for (size_t k = 0; k + 12 <= f.data.size; k += 12)
                    s.events.push_back(
                        {f.data.read<uint32_t>(k), f.data.read<uint32_t>(k + 4), f.data.read<uint32_t>(k + 8)});
                break;
            default:
                break;
        }
    }
    return s;
}

std::vector<MessageHandler> read_responses(ByteView range, const std::string& where) {
    std::vector<MessageHandler> out;
    for (const Field& f : fields(range, where)) {
        switch (f.tag) {
            case tag2('M', 'i'):
                out.push_back({u32(f), {}});
                break;
            case tag2('R', 'i'):
                if (!out.empty()) out.back().responses.push_back({u32(f), 0, 0});
                break;
            case tag2('R', 'u'):
                if (!out.empty() && !out.back().responses.empty()) out.back().responses.back().param = u32(f);
                break;
            case tag2('R', 't'):
                if (!out.empty() && !out.back().responses.empty()) out.back().responses.back().target = u32(f);
                break;
            default:
                break;  // 'MC' Anzahl
        }
    }
    return out;
}

void read_objects(ByteView range, FengPackage& pkg) {
    for (const SubChunk& c : sub_chunks(range, pkg.name)) {
        if (c.id == kButtonCount && c.data.size >= 4) pkg.button_count = c.data.read<uint32_t>(0);
        if (c.id != kObject) continue;
        FengObject o;
        for (const SubChunk& part : sub_chunks(c.data, pkg.name)) {
            if (part.id == kObjectData)
                read_object_data(part.data, o, pkg.name);
            else if (part.id == kScript)
                o.scripts.push_back(read_script(part.data, pkg.name + "/" + o.name));
            else if (part.id == kMessageResponses) {
                auto h = read_responses(part.data, pkg.name + "/" + o.name);
                o.handlers.insert(o.handlers.end(), h.begin(), h.end());
            }
        }
        pkg.objects.push_back(std::move(o));
    }
    for (FengObject& o : pkg.objects) {
        if (o.parent_guid == 0) continue;
        o.parent = pkg.find_guid(o.parent_guid);
        if (o.parent < 0) throw std::runtime_error(pkg.name + "/" + o.name + ": Elternobjekt fehlt");
    }
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

float ObjectData::f(size_t idx) const {
    float v;
    std::memcpy(&v, &d[idx], 4);
    return v;
}

void ObjectData::set_f(size_t idx, float v) {
    std::memcpy(&d[idx], &v, 4);
}

const Script* FengObject::find_script(uint32_t script_hash) const {
    for (const Script& s : scripts)
        if (s.hash == script_hash) return &s;
    return nullptr;
}

int FengPackage::find_object(uint32_t object_hash) const {
    for (size_t i = 0; i < objects.size(); ++i)
        if (objects[i].hash == object_hash) return static_cast<int>(i);
    return -1;
}

int FengPackage::find_guid(uint32_t guid) const {
    for (size_t i = 0; i < objects.size(); ++i)
        if (objects[i].guid == guid) return static_cast<int>(i);
    return -1;
}

FengPackage parse_feng_package(ByteView fng, uint32_t chunk_hash) {
    if (fng.size < 8 || fng.read<uint32_t>(0) != kFngMagic)
        throw std::runtime_error("keine FEng-Datei (Kennung fehlt)");
    FengPackage pkg;
    pkg.chunk_hash = chunk_hash;
    const uint32_t size = fng.read<uint32_t>(4);
    if (size > fng.size - 8) throw std::runtime_error("FEng-Datei kürzer als ihr Kopf angibt");
    const ByteView body = fng.sub(8, size);
    const std::vector<SubChunk> parts = sub_chunks(body, "fng");
    for (const SubChunk& c : parts) {
        if (c.id != kPackageHeader) continue;
        // FUN_00500eb0: Version an Dateioffset 0x10 = PkHd +0 muss >= 0x20000 sein. Name ab PkHd +0x18.
        pkg.version = c.data.read<uint32_t>(0);
        if (pkg.version < 0x20000) throw std::runtime_error("FEng-Version zu alt");
        pkg.name = ascii(c.data.sub(0x18, c.data.size - 0x18));
    }
    if (pkg.name.empty()) throw std::runtime_error("FEng-Datei ohne PkHd");
    for (const SubChunk& c : parts) {
        if (c.id == kResources)
            read_resources(c.data, pkg);
        else if (c.id == kObjects)
            read_objects(c.data, pkg);
    }
    return pkg;
}

namespace {

constexpr uint32_t kRawPackage = 0x00030203;
constexpr uint32_t kPackedPackage = 0x00030210;

void collect_packages(const ChunkFile& file, const std::vector<Chunk>& chunks, std::vector<FengPackage>& out) {
    for (const Chunk& c : chunks) {
        if (c.id == kRawPackage) {
            // Meist die rohe .fng; in GLOBALB.BUN stecken in drei 0x30203-Chunks stattdessen 0x30210-Chunks.
            if (c.payload.size >= 4 && c.payload.read<uint32_t>(0) == kFngMagic)
                out.push_back(parse_feng_package(c.payload));
            else
                collect_packages(file, file.children(c.payload), out);
        } else if (c.id == kPackedPackage) {
            if (c.payload.size < 4) throw std::runtime_error(file.name() + ": Chunk 0x30210 zu kurz");
            const ByteView packed = c.payload.sub(4, c.payload.size - 4);
            if (!is_jdlz(packed))
                throw std::runtime_error(file.name() + ": Chunk 0x30210 nicht JDLZ (COMP wird nicht unterstützt)");
            const std::vector<uint8_t> fng = jdlz_decompress(packed);
            out.push_back(parse_feng_package({fng.data(), fng.size()}, c.payload.read<uint32_t>(0)));
        }
    }
}

}  // namespace

std::vector<FengPackage> load_feng_packages(const ChunkFile& file) {
    std::vector<FengPackage> out;
    collect_packages(file, file.top_level(), out);
    return out;
}

const FengPackage* find_package(const std::vector<FengPackage>& packages, const std::string& name) {
    const std::string want = lower(name);
    for (const FengPackage& p : packages)
        if (lower(p.name) == want) return &p;
    return nullptr;
}

}  // namespace nfsu::frontend
