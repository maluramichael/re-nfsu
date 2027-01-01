#pragma once
// Builds small .abk modules for tests that have no game data: nodes with their cells and the wires between them, in the
// layout SoundPatch reads (docs/module-audio/driving.md, "The mixing rules in the bank"). Everything in here is made
// up.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "audio/sound_patch.h"

namespace nfsu::test {

class SoundModule {
public:
    // Appends a node with its cells and calls it. Returns the offset of its first cell.
    uint32_t node(uint32_t number, const std::vector<int32_t>& cells) {
        const auto at = static_cast<uint32_t>(cells_.size() * 4);
        cells_.insert(cells_.end(), cells.begin(), cells.end());
        base(at);
        code_.push_back(0xe8);
        calls_.push_back(code_.size());
        word(code_, number);
        return at;
    }
    // The parameters 0..count-1. Returns the offset of the first one.
    uint32_t params(size_t count) { return node(1, std::vector<int32_t>(5 + count)) + 0x14; }
    // One voice that always plays: the place of each sample, and where its cells are.
    uint32_t voice(std::vector<uint8_t> places) {
        std::vector<int32_t> cells(16);
        cells[6] = 1;
        cells[9] = audio::kPatchPitchUnit;
        const uint32_t at = node(27, cells);
        lists_.push_back({at + 4, std::move(places)});
        return at;
    }
    // Copies the result of the last node into a cell.
    void store(uint32_t cell) { access(0x89, cell); }
    // From now on every run: cell to = cell from.
    void wire(uint32_t from, uint32_t to) {
        access(0x8b, from);
        store(to);
    }
    // The result of the last node times a cell.
    void multiply(uint32_t cell) {
        code_.push_back(0x0f);
        access(0xaf, cell);
    }
    enum class Limit : uint8_t { Lesser = 0x7c, Greater = 0x7f };
    // One of the result of the last node and a cell.
    void limit(uint32_t cell, Limit which) {
        code_.insert(code_.end(), {0x8b, 0x8e});  // into the second register
        word(code_, cell - base_);
        code_.insert(code_.end(), {0x3b, 0xc1, static_cast<uint8_t>(which), 2, 0x8b, 0xc1});
    }
    // Gives the module a bank: how long the sample at each place from 1 on is, 0 for a place without one.
    void lengths(std::vector<double> seconds) { seconds_ = std::move(seconds); }
    void clear_flag(uint32_t cell) {
        access(0xc6, cell);
        code_.push_back(0);
    }

    std::vector<uint8_t> file(const std::string& sound_class) const;
    std::shared_ptr<const audio::SoundPatch> patch() const { return audio::SoundPatch::parse(file("TEST"), "test"); }

private:
    struct List {
        uint32_t cell = 0;
        std::vector<uint8_t> places;
    };

    static void word(std::vector<uint8_t>& out, uint32_t v) {
        for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<uint8_t>(v >> shift));
    }
    static void put(std::vector<uint8_t>& out, size_t at, size_t v) {
        for (size_t i = 0; i < 4; ++i) out.at(at + i) = static_cast<uint8_t>(v >> (8 * i));
    }
    void add_bank(std::vector<uint8_t>& f) const;
    void base(uint32_t at) {  // add esi, difference
        code_.insert(code_.end(), {0x81, 0xc6});
        word(code_, at - base_);
        base_ = at;
    }
    void access(uint8_t instruction, uint32_t cell) {  // [esi + 32 bit]
        code_.insert(code_.end(), {instruction, 0x86});
        word(code_, cell - base_);
    }

    std::vector<int32_t> cells_;
    std::vector<uint8_t> code_;
    std::vector<size_t> calls_;
    std::vector<List> lists_;
    std::vector<double> seconds_;
    uint32_t base_ = 0;
};

inline std::vector<uint8_t> SoundModule::file(const std::string& sound_class) const {
    constexpr size_t kDescriptor = 0x5c, kCode = 0x98, kHeader = 0x18;
    std::vector<uint8_t> f(kCode);
    f[0] = 'A', f[1] = 'B', f[2] = 'K', f[3] = 'C';
    f.insert(f.end(), code_.begin(), code_.end());
    f.push_back(0xc3);
    f.resize((f.size() + 3) / 4 * 4);
    const size_t start = f.size() + kHeader;
    put(f, kDescriptor + 0x28, kCode);
    put(f, kDescriptor + 0x2c, f.size());
    put(f, kDescriptor + 0x30, kHeader + cells_.size() * 4);
    f.resize(start);
    for (const int32_t c : cells_) word(f, static_cast<uint32_t>(c));
    for (const List& list : lists_) {
        put(f, start + list.cell, f.size());
        word(f, static_cast<uint32_t>(list.places.size()));
        for (const uint8_t place : list.places)
            for (const uint32_t v : {0u, uint32_t{place}, 0u}) word(f, v);
    }
    put(f, 0x18, f.size());
    put(f, 0x1c, kDescriptor);
    put(f, 0x30, f.size());
    word(f, static_cast<uint32_t>(calls_.size()));
    for (const size_t at : calls_) word(f, static_cast<uint32_t>(kCode + at));
    put(f, 0x38, f.size());
    word(f, 1);
    word(f, kDescriptor + 4);
    word(f, static_cast<uint32_t>(f.size() + 8));  // behind this word and the kind
    word(f, 1);
    word(f, 0);  // number of the class
    f.insert(f.end(), sound_class.begin(), sound_class.end());
    f.push_back(0);
    if (!seconds_.empty()) add_bank(f);
    return f;
}

// Only the headers of the samples, there is nothing to hear (layout: audio/sound_bank.h, audio/pt_header.h).
inline void SoundModule::add_bank(std::vector<uint8_t>& f) const {
    constexpr size_t kTable = 0x14;
    constexpr double kRate = 22050;  // of a header that names none
    const size_t places = seconds_.size() + 1;
    std::vector<uint8_t> bank = {'B', 'N', 'K', 'l', 5, 0, static_cast<uint8_t>(places), 0};
    bank.resize(kTable + 4 * places);
    for (size_t place = 1; place < places; ++place) {
        const auto count = static_cast<uint32_t>(seconds_[place - 1] * kRate);
        if (count == 0) continue;
        const size_t entry = kTable + 4 * place;
        put(bank, entry, bank.size() - entry);
        bank.insert(bank.end(), {'P', 'T', 0, 0, 0x85, 4});
        for (int shift = 24; shift >= 0; shift -= 8) bank.push_back(static_cast<uint8_t>(count >> shift));
        bank.insert(bank.end(), {0x88, 1, 0, 0xff});
    }
    put(f, 0x20, f.size());
    put(f, 0x24, bank.size());
    f.insert(f.end(), bank.begin(), bank.end());
}

// Like the original one, but with one sample that sounds as loud as the wind blows: a voice for each side.
inline std::shared_ptr<const audio::SoundPatch> plain_wind() {
    SoundModule m;
    const uint32_t params = m.params(7);
    const auto side = [&](uint32_t volume, uint32_t azimuth) {
        const uint32_t cells = params + 7 * 4 + (volume == 1 ? 0 : 16 * 4);
        m.wire(params + 4 * volume, cells + 0x30);
        m.wire(params + 4 * azimuth, cells + 0x3c);
    };
    side(1, 3);
    side(4, 5);
    m.voice({1});
    m.voice({1});
    return m.patch();
}

// Samples at the places 30 to 42 as in the original, the volume in proportion to the strength.
inline std::shared_ptr<const audio::SoundPatch> plain_impact() {
    SoundModule m;
    const uint32_t params = m.params(5);
    const uint32_t product = params + 5 * 4, voice = product + 3 * 4;
    m.wire(params, product + 4);
    m.wire(params + 4 * 4, product + 8);
    m.wire(params + 4, voice + 0x24);
    m.wire(params + 3 * 4, voice + 0x14);
    m.node(35, {0x3c010204, 0, 0});  // 1 / 127
    m.store(voice + 0x30);
    m.voice({30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42});
    return m.patch();
}

// The sample at place 1, the volume in proportion to the strength.
inline std::shared_ptr<const audio::SoundPatch> plain_scrape() {
    SoundModule m;
    const uint32_t params = m.params(5);
    const uint32_t product = params + 5 * 4, voice = product + 3 * 4;
    m.wire(params, product + 4);
    m.wire(params + 4 * 4, product + 8);
    m.wire(params + 2 * 4, voice + 0x3c);
    m.node(35, {0x3c010204, 0, 0});  // 1 / 127
    m.store(voice + 0x30);
    m.voice({1});
    return m.patch();
}

// Plays one of the places as loud as the caller says, and ends when it is let go.
inline std::shared_ptr<const audio::SoundPatch> plain_road(std::vector<uint8_t> places) {
    using audio::RoadParam;
    SoundModule m;
    const uint32_t release = m.node(0, {0, 0, 0, 0, 0});
    const uint32_t end = release + 5 * 4, params = end + 4 * 4 + 5 * 4, voice = params + 6 * 4;
    m.store(end + 0xc);
    m.node(4, {0, 0, 0, 0});
    m.params(6);
    const std::pair<RoadParam, uint32_t> wires[] = {
        {RoadParam::Sample, 0x14}, {RoadParam::Pitch, 0x24}, {RoadParam::Volume, 0x30}, {RoadParam::Azimuth, 0x3c}};
    for (const auto& [param, cell] : wires) m.wire(params + 4 * static_cast<uint32_t>(param), voice + cell);
    m.voice(std::move(places));
    return m.patch();
}

}  // namespace nfsu::test
