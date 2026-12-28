#include "audio/sound_patch.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "core/bytes.h"
#include "core/file.h"

namespace nfsu::audio {
namespace {

// Fields at the start of the file. The two lists lie behind the module.
constexpr size_t kHeaderSize = 0x18, kDescriptor = 0x1c, kCallList = 0x30, kClassList = 0x38;
// A program is described by its code, the template of an instance and the size of it (0x64dc20).
constexpr size_t kDescriptorCode = 0x28, kDescriptorTemplate = 0x2c, kDescriptorSize = 0x30;
constexpr uint32_t kInstanceHeader = 0x18;  // links of the sound server in front of the cells
constexpr size_t kClassEntry = 12;          // offset of a field in the descriptor, offset of the name, kind
constexpr uint32_t kClassField = 4;         // that field
constexpr uint32_t kClassName = 4;          // the name follows a number of the class
constexpr uint32_t kParamValues = 0x14;     // in the parameter node
constexpr uint8_t kSquareWave = 1;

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

// The descriptor of the program for a class of sounds.
uint32_t find_descriptor(ByteView file, std::string_view sound_class) {
    if (sound_class.empty()) return file.read<uint32_t>(kDescriptor);
    const size_t list = file.read<uint32_t>(kClassList);
    const uint32_t n = file.read<uint32_t>(list);
    for (uint32_t i = 0; i < n; ++i) {
        const size_t entry = list + 4 + kClassEntry * i;
        const size_t name = size_t(file.read<uint32_t>(entry + 4)) + kClassName;
        if (file.read_string(name, sound_class.size() + 1) == sound_class)
            return file.read<uint32_t>(entry) - kClassField;
    }
    throw std::runtime_error("no class " + std::string(sound_class));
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
    size_t operand(uint32_t& cell);
    void copy(Step step);
    void clear_flag();
    void add_immediate();
    void call();
};

uint32_t SoundPatch::ProgramReader::cell_at(int32_t offset) {
    const int64_t at = int64_t(base) + offset;
    if (at < 0 || at % 4 != 0 || at > int64_t(header.size)) throw std::runtime_error("cell out of range");
    end = (std::max)(end, static_cast<uint32_t>(at) + 4);
    return static_cast<uint32_t>(at);
}

// The cell an instruction works on: [esi], [esi + 8 bit] or [esi + 32 bit]. Returns the length up to there.
size_t SoundPatch::ProgramReader::operand(uint32_t& cell) {
    switch (byte(pc + 1)) {
        case 0x06:
            cell = cell_at(0);
            return 2;
        case 0x46:
            cell = cell_at(short_offset(byte(pc + 2)));
            return 3;
        case 0x86:
            cell = cell_at(header.read<int32_t>(pc + 2));
            return 6;
        default:
            throw std::runtime_error("unknown operand at " + std::to_string(pc));
    }
}

// Between eax and a cell.
void SoundPatch::ProgramReader::copy(Step step) {
    uint32_t cell = 0;
    const size_t length = operand(cell);
    patch.ops_.push_back({step, Node::Ignored, cell});
    pc += length;
}

// mov byte [cell], 0
void SoundPatch::ProgramReader::clear_flag() {
    uint32_t cell = 0;
    const size_t length = operand(cell);
    if (byte(pc + length) != 0) throw std::runtime_error("unknown value at " + std::to_string(pc));
    patch.ops_.push_back({Step::ClearFlag, Node::Ignored, cell});
    pc += length + 1;
}

// add esi moves the base on, add esp only tidies the stack.
void SoundPatch::ProgramReader::add_immediate() {
    const bool wide = byte(pc) == 0x81;
    const uint8_t target = byte(pc + 1);
    if (target != 0xc6 && target != 0xc4) throw std::runtime_error("unknown operand at " + std::to_string(pc));
    if (target == 0xc6) base += wide ? header.read<uint32_t>(pc + 2) : uint32_t(short_offset(byte(pc + 2)));
    pc += wide ? 6 : 3;
}

void SoundPatch::ProgramReader::call() {
    // Function numbers (table 0x6e9ae8 of Speed.exe 1.4) and what we make of them.
    struct Kind {
        uint32_t number;
        Node node;
    };
    static constexpr Kind kKinds[] = {
        {0, Node::Ignored},         // 0x64c650 the game let go of the sound
        {1, Node::Params},          // 0x64c660
        {4, Node::Ignored},         // 0x64c690 ends the patch
        {6, Node::Counter},         // 0x64ca00
        {7, Node::Random},          // 0x64ca50
        {10, Node::Trigger},        // 0x64cb90
        {12, Node::Latch},          // 0x64cc20
        {13, Node::Ignored},        // 0x64cc60 any of them, only used for the end
        {15, Node::Curve},          // 0x64cdd0
        {17, Node::Select},         // 0x64cf90
        {21, Node::ProductOfMany},  // 0x64d070
        {22, Node::Sum},            // 0x64d0d0
        {25, Node::Quotient},       // 0x64d120
        {27, Node::Voice},          // 0x64d860
        {28, Node::Wave},           // 0x64d960
        {29, Node::Ramp},           // 0x64da70
        {31, Node::Difference},     // 0x64db50
        {35, Node::Product},        // 0x64d0b0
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
        case 0x03:
            copy(Step::Add);
            return true;
        case 0x8b:
            if (byte(pc + 1) == 0x74 && byte(pc + 2) == 0x24)
                pc += 4;  // esi = the instance, from the stack
            else
                copy(Step::Load);
            return true;
        case 0xc6:
            clear_flag();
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

std::shared_ptr<const SoundPatch> SoundPatch::load(const std::string& path, std::string_view sound_class) {
    return parse(read_file(path), path, sound_class);
}

std::shared_ptr<const SoundPatch> SoundPatch::parse(std::vector<uint8_t> file, const std::string& name,
                                                    std::string_view sound_class) {
    auto patch = std::make_shared<SoundPatch>();
    try {
        const ByteView d(file.data(), file.size());
        if (std::memcmp(d.sub(0, 4).data, "ABKC", 4) != 0) throw std::runtime_error("no ABKC file");
        const ByteView header = d.sub(0, d.read<uint32_t>(kHeaderSize));
        patch->header_.assign(header.begin(), header.end());

        ProgramReader reader{*patch, header, offset_list(d, kCallList)};
        const size_t descriptor = find_descriptor(d, sound_class);
        reader.pc = header.read<uint32_t>(descriptor + kDescriptorCode);
        while (reader.step()) {
        }
        if (patch->params_ == 0 || patch->voices_.empty()) throw std::runtime_error("no patch with a voice");
        const uint32_t size = header.read<uint32_t>(descriptor + kDescriptorSize);
        if (size < kInstanceHeader || size - kInstanceHeader < reader.end)
            throw std::runtime_error("template too short");
        patch->read_template(header.read<uint32_t>(descriptor + kDescriptorTemplate) + kInstanceHeader,
                             size - kInstanceHeader);
    } catch (const std::exception& e) {
        throw std::runtime_error("Sound patch " + name + ": " + e.what());
    }
    return patch;
}

void SoundPatch::read_template(uint32_t start, uint32_t size) {
    const ByteView header(header_.data(), header_.size());
    const ByteView cells = header.sub(start, size);
    initial_.resize(size / 4);
    for (size_t i = 0; i < initial_.size(); ++i) initial_[i] = cells.read<int32_t>(4 * i);
    for (const uint32_t c : curves_) {
        const uint32_t record = static_cast<uint32_t>(initial_.at(c / 4));
        const uint16_t count = header.read<uint16_t>(record + 2);
        if (count == 0) throw std::runtime_error("empty curve");
        curve_value(header, record, count - 1);  // throws beyond the end
    }
    for (const Op& op : ops_) check_node(op);
}

// What a node says about itself has to fit: how many inputs it has and which wave it plays.
void SoundPatch::check_node(const Op& op) const {
    if (op.step != Step::Call) return;
    const auto cell = [&](uint32_t offset) { return initial_.at((size_t(op.at) + offset) / 4); };
    const uint32_t first = static_cast<uint32_t>(cell(0));
    if (op.node == Node::ProductOfMany) cell(4 + 4 * (first & 0xff));
    if (op.node == Node::Sum) cell(4 * (first & 0xff));
    if (op.node == Node::Latch) {
        const uint32_t triggers = first & 0xffff, count = first >> 16 & 0xff;
        if (triggers % 4 != 0) throw std::runtime_error("triggers between two cells");
        cell(triggers + 4 * count);
        cell(4 + 4 * count);
    }
    if (op.node == Node::Wave && (first & 0xff) != kSquareWave && cell(0xc) != 0)
        throw std::runtime_error("unknown wave " + std::to_string(first & 0xff));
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

void PatchState::advance(float dt) {
    rest_ += dt * 1000;
    while (rest_ >= kPatchTickMs) {
        tick(kPatchTickMs);
        rest_ -= kPatchTickMs;
    }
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
            case SoundPatch::Step::ClearFlag:
                cell(op.at) &= ~0xff;
                break;
        }
    }
}

int32_t PatchState::call(const SoundPatch::Op& op, float ms) {
    using Node = SoundPatch::Node;
    const uint32_t at = op.at;
    switch (op.node) {
        case Node::Counter:
            return counter(at);
        case Node::Random:
            return random(at);
        case Node::Trigger:
            return trigger(at);
        case Node::Latch:
            return latch(at);
        case Node::Curve:
            return curve(at);
        case Node::ProductOfMany:
            return product_of_many(at);
        case Node::Sum:
            return sum(at);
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
        case Node::Wave:
            return wave(at, ms);
        case Node::Ramp:
            return ramp(at, ms);
        case Node::Voice:
            return voice(at);
        case Node::Params:
            return cell(at + kParamValues);
        case Node::Ignored:
            break;
    }
    return 0;
}

// +0 lowest, +4 highest, +8 value, +0xc step (one byte with a sign), +0x10 trigger, +0x14 a value from outside that
// counts instead if it lies in the range. Goes round at both ends.
int32_t PatchState::counter(uint32_t at) {
    const int32_t low = cell(at), high = cell(at + 4), given = cell(at + 0x14);
    if (given >= low && given <= high) return given;
    int32_t& value = cell(at + 8);
    if (cell(at + 0x10) > 0) {
        value = wrapping_add(value, short_offset(static_cast<uint8_t>(cell(at + 0xc) & 0xff)));
        if (value > high)
            value = low;
        else if (value < low)
            value = high;
    }
    return value;
}

// +0 lowest, +4 how many values, +8 the last one, +0xc trigger for a new one.
int32_t PatchState::random(uint32_t at) {
    int32_t& last = cell(at + 8);
    const int32_t range = cell(at + 4);
    if (cell(at + 0xc) != 0 && range > 0) last = wrapping_add(cell(at), random_.below(range));
    return last;
}

// 1 once when the input at +0x14 comes into the range +0..+4, armed again in the range +8..+0xc. +0x10 state.
int32_t PatchState::trigger(uint32_t at) {
    const int32_t input = cell(at + 0x14);
    int32_t& fired = cell(at + 0x10);
    if (input >= cell(at) && input <= cell(at + 4)) {
        if (fired != 0) return 0;
        fired = 1;
        return 1;
    }
    if (input >= cell(at + 8) && input <= cell(at + 0xc)) fired = 0;
    return 0;
}

// Keeps a value until one of its triggers takes another. +0 offset of the triggers and their count, +4 the value, from
// +8 on one value per trigger.
int32_t PatchState::latch(uint32_t at) {
    const uint32_t first = static_cast<uint32_t>(cell(at));
    const uint32_t triggers = at + (first & 0xffff), count = first >> 16 & 0xff;
    for (uint32_t i = 0; i < count; ++i) {
        if (cell(triggers + 4 * i) == 0) continue;
        cell(at + 4) = cell(at + 8 + 4 * i);
        break;
    }
    return cell(at + 4);
}

// +0 count, +4 scale, from +8 on the inputs.
int32_t PatchState::product_of_many(uint32_t at) const {
    const uint32_t count = static_cast<uint32_t>(cell(at)) & 0xff;
    double product = cell(at + 8);
    for (uint32_t i = 1; i < count; ++i) product *= cell(at + 8 + 4 * i);
    return to_int(float(product * real(at + 4)));
}

// +0 count, from +4 on the inputs.
int32_t PatchState::sum(uint32_t at) const {
    const uint32_t count = static_cast<uint32_t>(cell(at)) & 0xff;
    int32_t total = cell(at + 4);
    for (uint32_t i = 1; i < count; ++i) total = wrapping_add(total, cell(at + 4 + 4 * i));
    return total;
}

// +0 kind, +4 phase 0..1, +8 length in ms, +0xc height. Only the square wave is built, half off and half on. The
// engines wire another kind but leave its length at 0; a bank that plays one is refused (check_node).
int32_t PatchState::wave(uint32_t at, float ms) {
    const int32_t length = cell(at + 8);
    if (length <= 0) return 0;
    const float phase = real(at + 4) - std::floor(real(at + 4));
    set_real(at + 4, phase + ms / float(length));
    return (cell(at) & 0xff) == kSquareWave && phase >= 0.5f ? cell(at + 0xc) : 0;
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

// +4 sample list, +0x14 sample, +0x18 plays, +0x24 pitch, +0x30 volume, +0x3c direction. The list is a count, then per
// sample 12 bytes with the place in the bank in the second word.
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
    v.volume = std::clamp(cell(at + 0x30), 0, kPatchFullVolume);
    v.azimuth = cell(at + 0x3c) & 0xffff;
    return v.on ? 1 : 0;
}

}  // namespace nfsu::audio
