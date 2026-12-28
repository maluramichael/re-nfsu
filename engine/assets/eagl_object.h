#pragma once
// EA's animation data (EAGL) lie in the game files as ELF object files (32 bit, little endian): a skeleton in chunk
// 0xe34009, an animation bank in chunk 0xe34010. Speed.exe 1.4 loads both with EAGL::DynamicLoader 0x61eee0. Every
// relocation is an address inside .data, and the stored value already is the offset there, so nothing is patched here.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"

namespace nfsu {

class EaglObject {
public:
    struct Symbol {
        std::string name;
        uint32_t value = 0;  // offset in data()
    };

    // elf must outlive the object. Throws std::runtime_error or std::out_of_range on broken data; name goes into the
    // message.
    EaglObject(ByteView elf, const std::string& name);

    ByteView data() const { return data_; }
    // The first symbol whose name starts like this, nullptr without one.
    const Symbol* find(std::string_view prefix) const;

private:
    void read_symbols(ByteView table, ByteView names);

    ByteView data_;
    std::vector<Symbol> symbols_;
};

}  // namespace nfsu
