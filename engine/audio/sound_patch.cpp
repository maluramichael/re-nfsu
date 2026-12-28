#include "audio/sound_patch.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "core/bytes.h"
#include "core/file.h"

namespace nfsu::audio {
namespace {

// Fields at the start of the file. The two lists lie behind the module.
constexpr size_t kHeaderSize = 0x18, kDescriptor = 0x1c, kCallList = 0x30, kPointerList = 0x34;
constexpr size_t kDescriptorCode = 0x28;  // in the descriptor: start of the program
constexpr uint32_t kParamValues = 0x14;   // in the parameter node
constexpr uint32_t kLastNodeSize = 0x10;  // the node that ends the patch

// fistp with the rounding mode of the game: to the nearest, halves to the even number.
int32_t to_int(double v) {
    if (v >= 2147483647.0) return INT32_MAX;
    if (!(v > -2147483648.0)) return INT32_MIN;  // also not a number, as fistp does
    return static_cast<int32_t>(std::nearbyint(v));
}

// The registers of the original wrap around, a signed int in C++ must not.
int32_t wrapping_add(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b));
}

int32_t wrapping_sub(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b));
}

// Offsets of one byte have a sign.
int32_t short_offset(uint8_t b) {
    return b < 0x80 ? b : b - 0x100;
}

// A list of the file: count, then so many offsets into the module.
std::vector<uint32_t> offset_list(ByteView file, size_t field) {
    const size_t at = file.read<uint32_t>(field);
    const uint32_t n = file.read<uint32_t>(at);
    if (n > file.size / 4) throw std::out_of_range("list longer than the file");
    std::vector<uint32_t> out(n);
    for (uint32_t i = 0; i < n; ++i) out[i] = file.read<uint32_t>(at + 4 + 4 * size_t(i));
    return out;
}

// Curve record: +0 u8 type (1 = 8 bit, 2 = 16 bit, 4 = 32 bit), +2 u16 count, +4 i32 min, +8 i32 max, +0xc f32 steps
// per input unit, +0x10 values.
int32_t curve_value(ByteView header, uint32_t record, int32_t index) {
    const uint8_t type = header.read<uint8_t>(record);
    const int32_t count = header.read<uint16_t>(record + 2);
    const size_t i = static_cast<size_t>(std::clamp(index, 0, count - 1));
    const size_t values = size_t(record) + 0x10;
    if (type == 1) return header.read<int8_t>(values + i);
    if (type == 2) return header.read<int16_t>(values + 2 * i);
    return header.read<int32_t>(values + 4 * i);
}

}  // namespace

// Walks through the program of a module. One base register runs through the instance, cells are base + offset.
struct SoundPatch::ProgramReader {
    SoundPatch& patch;
    ByteView header;
    std::vector<uint32_t> calls;  // offsets of the call operands
    size_t pc = 0;
    uint32_t base = 0;
    uint32_t end = 0;  // behind the last cell

    bool step();  // false at the end of the program

private:
    uint8_t byte(size_t at) const { return header.read<uint8_t>(at); }
    uint32_t cell_at(int32_t offset);
    void copy(Step step);
    void add_immediate();
    void clear();
    void call();
};

uint32_t SoundPatch::ProgramReader::cell_at(int32_t offset) {
    const int64_t at = int64_t(base) + offset;
    if (at < 0 || at % 4 != 0 || at > int64_t(header.size)) throw std::runtime_error("cell out of range");
    end = (std::max)(end, static_cast<uint32_t>(at) + 4);
    return static_cast<uint32_t>(at);
}

// Between eax and a cell: [esi], [esi + 8 bit] or [esi + 32 bit].
void SoundPatch::ProgramReader::copy(Step step) {
    int32_t offset = 0;
    size_t length = 2;
    switch (byte(pc + 1)) {
        case 0x06:
            break;
        case 0x46:
            offset = short_offset(byte(pc + 2));
            length = 3;
            break;
        case 0x86:
            offset = header.read<int32_t>(pc + 2);
            length = 6;
            break;
        default:
            throw std::runtime_error("unknown operand at " + std::to_string(pc));
    }
    patch.ops_.push_back({step, Node::Ignored, cell_at(offset)});
    pc += length;
}

// add esi moves the base on, add esp only tidies the stack.
void SoundPatch::ProgramReader::add_immediate() {
    const bool wide = byte(pc) == 0x81;
    const uint8_t target = byte(pc + 1);
    if (target != 0xc6 && target != 0xc4) throw std::runtime_error("unknown operand at " + std::to_string(pc));
    if (target == 0xc6) base += wide ? header.read<uint32_t>(pc + 2) : uint32_t(short_offset(byte(pc + 2)));
    pc += wide ? 6 : 3;
}

// mov byte [esi + 8 bit], 0
void SoundPatch::ProgramReader::clear() {
    if (byte(pc + 1) != 0x46 || byte(pc + 3) != 0) throw std::runtime_error("unknown operand at " + std::to_string(pc));
    patch.ops_.push_back({Step::Clear, Node::Ignored, cell_at(short_offset(byte(pc + 2)))});
    pc += 4;
}

void SoundPatch::ProgramReader::call() {
    // Function numbers (table 0x6e9ae8 of Speed.exe 1.4) and what we make of them.
    struct Kind {
        uint32_t number;
        Node node;
    };
    static constexpr Kind kKinds[] = {
        {0, Node::StartFlag},    // 0x64c650
        {1, Node::Params},       // 0x64c660
        {4, Node::Ignored},      // 0x64c690 ends the patch
        {7, Node::Random},       // 0x64ca50
        {10, Node::Ignored},     // 0x64cb90 family and level still fit
        {13, Node::Ignored},     // 0x64cc60 any of them
        {15, Node::Curve},       // 0x64cdd0
        {17, Node::Select},      // 0x64cf90
        {22, Node::Sum},         // 0x64d0d0
        {25, Node::Quotient},    // 0x64d120
        {27, Node::Voice},       // 0x64d860
        {28, Node::Ignored},     // 0x64d960 vibrato, the engine leaves its parameters at 0
        {29, Node::Ramp},        // 0x64da70
        {31, Node::Difference},  // 0x64db50
        {35, Node::Product},     // 0x64d0b0
    };
    if (std::find(calls.begin(), calls.end(), uint32_t(pc + 1)) == calls.end())
        throw std::runtime_error("call without an entry in the call list");
    const uint32_t number = header.read<uint32_t>(pc + 1);
    const Kind* kind =
        std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Kind& k) { return k.number == number; });
    if (kind == std::end(kKinds)) throw std::runtime_error("unknown node " + std::to_string(number));
    const uint32_t at = cell_at(0);
    if (kind->node == Node::Curve) patch.curves_.push_back(at);
    if (kind->node == Node::Voice) patch.voices_.push_back(at);
    if (kind->node == Node::Params) patch.params_ = at + kParamValues;
    patch.ops_.push_back({Step::Call, kind->node, at});
    pc += 5;
}

bool SoundPatch::ProgramReader::step() {
    switch (byte(pc)) {
        case 0x56:  // push esi
        case 0x5e:  // pop esi
            pc += 1;
            return true;
        case 0xe8:
            call();
            return true;
        case 0x89:
            copy(Step::Store);
            return true;
        case 0xc6:
            clear();
            return true;
        case 0x03:
            copy(Step::Add);
            return true;
        case 0x8b:
            if (byte(pc + 1) == 0x74 && byte(pc + 2) == 0x24)
                pc += 4;  // esi = the instance, from the stack
            else
                copy(Step::Load);
            return true;
        case 0x81:
        case 0x83:
            add_immediate();
            return true;
        case 0xc3:
            return false;
        default:
            throw std::runtime_error("unknown instruction at " + std::to_string(pc));
    }
}

std::shared_ptr<const SoundPatch> SoundPatch::load(const std::string& path) {
    return parse(read_file(path), path);
}

std::shared_ptr<const SoundPatch> SoundPatch::parse(std::vector<uint8_t> file, const std::string& name) {
    auto patch = std::make_shared<SoundPatch>();
    try {
        const ByteView d(file.data(), file.size());
        if (std::memcmp(d.sub(0, 4).data, "ABKC", 4) != 0) throw std::runtime_error("no ABKC file");
        const ByteView header = d.sub(0, d.read<uint32_t>(kHeaderSize));
        patch->header_.assign(header.begin(), header.end());

        ProgramReader reader{*patch, header, offset_list(d, kCallList)};
        reader.pc = header.read<uint32_t>(size_t(header.read<uint32_t>(kDescriptor)) + kDescriptorCode);
        while (reader.step()) {
        }
        if (patch->params_ == 0 || patch->voices_.empty() || patch->curves_.empty())
            throw std::runtime_error("no voice patch");
        patch->read_template(offset_list(d, kPointerList), (std::max)(reader.end, reader.base + kLastNodeSize));
    } catch (const std::exception& e) {
        throw std::runtime_error("Sound patch " + name + ": " + e.what());
    }
    return patch;
}

// The template of a fresh instance lies in the module. Its address stands in no field we know, but every curve node
// begins with a pointer to its record, and all pointers are in the pointer list.
void SoundPatch::read_template(const std::vector<uint32_t>& pointers, uint32_t size) {
    if (!std::is_sorted(pointers.begin(), pointers.end())) throw std::runtime_error("pointer list not sorted");
    const auto is_template = [&](uint32_t start) {
        return std::all_of(curves_.begin(), curves_.end(),
                           [&](uint32_t c) { return std::binary_search(pointers.begin(), pointers.end(), start + c); });
    };
    const auto first = std::find_if(pointers.begin(), pointers.end(),
                                    [&](uint32_t p) { return p > curves_[0] && is_template(p - curves_[0]); });
    if (first == pointers.end()) throw std::runtime_error("no template");
    const size_t start = *first - curves_[0];

    const ByteView header(header_.data(), header_.size());
    initial_.resize((size_t(size) + 3) / 4);
    for (size_t i = 0; i < initial_.size(); ++i) initial_[i] = header.read<int32_t>(start + 4 * i);
    for (const uint32_t c : curves_) {
        const uint32_t record = static_cast<uint32_t>(initial_[c / 4]);
        const uint16_t count = header.read<uint16_t>(record + 2);
        if (count == 0) throw std::runtime_error("empty curve");
        curve_value(header, record, count - 1);  // throws beyond the end
    }
}

// --- Instance --------------------------------------------------------------------------------

PatchState::PatchState(std::shared_ptr<const SoundPatch> patch, uint32_t seed)
    : patch_(std::move(patch)), cells_(patch_->initial_), voices_(patch_->voices_.size()), random_(seed) {}

float PatchState::real(uint32_t at) const {
    float v = 0;
    std::memcpy(&v, &cells_.at(at / 4), sizeof(v));
    return v;
}

void PatchState::set_real(uint32_t at, float v) {
    std::memcpy(&cells_.at(at / 4), &v, sizeof(v));
}

void PatchState::set_param(uint32_t index, int value) {
    cell(patch_->params_ + 4 * index) = value;
}

void PatchState::tick(float ms) {
    int32_t value = 0;
    for (const SoundPatch::Op& op : patch_->ops_) {
        switch (op.step) {
            case SoundPatch::Step::Call:
                value = call(op, ms);
                break;
            case SoundPatch::Step::Load:
                value = cell(op.at);
                break;
            case SoundPatch::Step::Add:
                value = wrapping_add(value, cell(op.at));
                break;
            case SoundPatch::Step::Store:
                cell(op.at) = value;
                break;
            case SoundPatch::Step::Clear:
                cell(op.at) &= ~0xff;
                break;
        }
    }
}

int32_t PatchState::call(const SoundPatch::Op& op, float ms) {
    using Node = SoundPatch::Node;
    const uint32_t at = op.at;
    switch (op.node) {
        case Node::Curve:
            return curve(at);
        case Node::Product:
            return to_int(float(double(cell(at + 8)) * cell(at + 4) * real(at)));
        case Node::Difference:
            return (std::max)(cell(at), wrapping_sub(cell(at + 4), cell(at + 8)));
        case Node::Quotient:
            // In 64 bits: the smallest int divided by -1 does not fit and stops the program.
            return cell(at + 4) != 0 ? static_cast<int32_t>(int64_t(cell(at)) / cell(at + 4)) : 0;
        case Node::Select: {
            const int32_t index = cell(at + 4), count = cell(at) & 0xff;
            return index > 0 && index <= count ? cell(at + 4 + 4 * uint32_t(index)) : 0;
        }
        case Node::Ramp:
            return ramp(at, ms);
        case Node::Voice:
            return voice(at);
        case Node::StartFlag:
            return std::exchange(cell(at + 0x10), 0);
        case Node::Random:
            return random(at);
        case Node::Sum:
            return sum(at);
        case Node::Params:
            return cell(at + kParamValues);  // the first one
        case Node::Ignored:
            break;
    }
    return 0;
}

int32_t PatchState::curve(uint32_t at) const {
    const ByteView header(patch_->header_.data(), patch_->header_.size());
    const uint32_t record = static_cast<uint32_t>(cell(at));
    const int32_t low = header.read<int32_t>(record + 4), high = header.read<int32_t>(record + 8);
    const float scale = header.read<float>(record + 0xc);
    const int32_t x = wrapping_sub(std::clamp(cell(at + 0xc), low, (std::max)(low, high)), low);
    if (scale == 1.0f) return curve_value(header, record, x);
    const float place = float(x) * scale;
    const int32_t i = to_int(place - 0.5f);
    const int32_t a = curve_value(header, record, i), b = curve_value(header, record, wrapping_add(i, 1));
    return to_int(float(a) + (float(b) - float(a)) * (place - float(i)));
}

// +0 value, +4 change per tick, +8 and +0xc target and time it was worked out for, +0x10 time in ms, +0x18 target.
int32_t PatchState::ramp(uint32_t at, float ms) {
    const int32_t target = cell(at + 0x18), time = cell(at + 0x10);
    const float value = real(at);
    if (value == float(target)) return target;
    if (target != cell(at + 8) || time != cell(at + 0xc)) {
        cell(at + 8) = target;
        cell(at + 0xc) = time;
        if (time <= 0) {
            set_real(at, float(target));
            return target;
        }
        set_real(at + 4, (float(target) - value) / float(time) * ms);
    }
    const float slope = real(at + 4);
    float next = value + slope;
    if (slope >= 0 ? next > float(target) : next < float(target)) next = float(target);
    set_real(at, next);
    return to_int(next);
}

// +0 lowest value, +4 how many, +8 the value, +0xc set: draw a new one.
int32_t PatchState::random(uint32_t at) {
    const int32_t range = cell(at + 4);
    if (cell(at + 0xc) != 0 && range > 0) cell(at + 8) = wrapping_add(cell(at), random_.below(range));
    return cell(at + 8);
}

// +0 how many (one byte), +4 the values. The first one counts in any case.
int32_t PatchState::sum(uint32_t at) const {
    const uint32_t count = static_cast<uint32_t>(cell(at)) & 0xff;
    int32_t total = cell(at + 4);
    for (uint32_t i = 1; i < count; ++i) total = wrapping_add(total, cell(at + 4 + 4 * i));
    return total;
}

// +4 sample list, +0x14 sample, +0x18 plays, +0x24 pitch, +0x30 volume. The list is a count, then per sample 12
// bytes with the place in the bank in the second word.
int32_t PatchState::voice(uint32_t at) {
    const ByteView header(patch_->header_.data(), patch_->header_.size());
    const size_t index =
        static_cast<size_t>(std::find(patch_->voices_.begin(), patch_->voices_.end(), at) - patch_->voices_.begin());
    PatchVoice& v = voices_[index];
    const uint32_t list = static_cast<uint32_t>(cell(at + 4));
    const int32_t count = header.read<int32_t>(list);
    const int32_t sample = std::clamp(cell(at + 0x14), 0, (std::max)(0, count - 1));
    v.on = cell(at + 0x18) == 1;
    v.slot = header.read<int32_t>(size_t(list) + 4 + 12 * size_t(sample) + 4);
    v.pitch = std::clamp(cell(at + 0x24), 0, 0xffff);
    v.volume = std::clamp(cell(at + 0x30), 0, 0x7fff);
    return v.on ? 1 : 0;
}

}  // namespace nfsu::audio
