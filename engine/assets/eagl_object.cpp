#include "assets/eagl_object.h"

#include <algorithm>
#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kElfMagic = 0x464c457f;  // 7f "ELF"
constexpr size_t kSectionHeaderSize = 40;
constexpr size_t kSymbolSize = 16;
constexpr uint32_t kSymbolTable = 2;  // sh_type

struct Section {
    std::string name;
    uint32_t type = 0;
    ByteView bytes;
};

std::string string_at(ByteView table, size_t offset) {
    if (offset > table.size) throw std::out_of_range("string outside of its table");
    return table.read_string(offset, table.size - offset);
}

std::vector<Section> read_sections(ByteView elf) {
    const size_t table = elf.read<uint32_t>(32);
    const size_t entry_size = elf.read<uint16_t>(46), count = elf.read<uint16_t>(48);
    const size_t names_index = elf.read<uint16_t>(50);
    if (entry_size < kSectionHeaderSize || names_index >= count) throw std::runtime_error("broken section table");
    const auto bytes_of = [&](ByteView header) {
        return elf.sub(header.read<uint32_t>(16), header.read<uint32_t>(20));
    };
    const ByteView headers = elf.sub(table, entry_size * count);
    const ByteView names = bytes_of(headers.sub(names_index * entry_size, kSectionHeaderSize));
    std::vector<Section> out;
    for (size_t i = 0; i < count; ++i) {
        const ByteView h = headers.sub(i * entry_size, kSectionHeaderSize);
        out.push_back({string_at(names, h.read<uint32_t>(0)), h.read<uint32_t>(4), bytes_of(h)});
    }
    return out;
}

}  // namespace

EaglObject::EaglObject(ByteView elf, const std::string& name) {
    if (elf.read<uint32_t>(0) != kElfMagic) throw std::runtime_error(name + ": animation object without ELF header");
    const std::vector<Section> sections = read_sections(elf);
    const auto section = [&](std::string_view wanted) {
        const auto it =
            std::find_if(sections.begin(), sections.end(), [&](const Section& s) { return s.name == wanted; });
        if (it == sections.end())
            throw std::runtime_error(name + ": animation object without section " + std::string(wanted));
        return it->bytes;
    };
    data_ = section(".data");
    for (const Section& s : sections)
        if (s.type == kSymbolTable) read_symbols(s.bytes, section(".strtab"));
}

void EaglObject::read_symbols(ByteView table, ByteView names) {
    for (size_t at = 0; at + kSymbolSize <= table.size; at += kSymbolSize)
        symbols_.push_back({string_at(names, table.read<uint32_t>(at)), table.read<uint32_t>(at + 4)});
}

const EaglObject::Symbol* EaglObject::find(std::string_view prefix) const {
    const auto it = std::find_if(symbols_.begin(), symbols_.end(),
                                 [&](const Symbol& s) { return s.name.compare(0, prefix.size(), prefix) == 0; });
    return it == symbols_.end() ? nullptr : &*it;
}

}  // namespace nfsu
