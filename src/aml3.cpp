#include "aml3.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <tuple>

namespace aml3 {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
constexpr std::size_t max_file_size = 64 * 1024 * 1024;
constexpr std::size_t max_events = 10'000'000;
struct Model {
    u32 probability = 2048;
    u32 count = 0;
    void update(u32 bit) {
        const auto divisor = std::min(count + 2, 32u);
        if (bit) probability -= probability / divisor;
        else probability += (4096u - probability) / divisor;
        if (count < 30) ++count;
    }
};

class RangeEncoder {
    std::vector<u8>& out;
    u64 low = 0;
    u32 range = 0xffffffffu;
    u8 cache = 0;
    std::size_t cache_size = 1;

    void shift_low() {
        const auto lo = static_cast<u32>(low);
        const auto carry = static_cast<u32>(low >> 32);
        if (lo < 0xff000000u || carry != 0) {
            u8 temp = cache;
            do {
                out.push_back(static_cast<u8>(temp + carry));
                temp = 0xff;
            } while (--cache_size != 0);
            cache = static_cast<u8>(lo >> 24);
        }
        ++cache_size;
        low = static_cast<u32>(lo << 8);
    }

    void normalize() {
        if (range < 0x01000000u) {
            range <<= 8;
            shift_low();
        }
    }

public:
    explicit RangeEncoder(std::vector<u8>& output) : out(output) {}
    void bit(Model& model, u32 value) {
        const u32 bound = (range >> 12) * model.probability;
        if (value) {
            low += bound;
            range -= bound;
        } else range = bound;
        model.update(value);
        normalize();
    }
    void direct_bit(u32 value) {
        range >>= 1;
        if (value) low += range;
        normalize();
    }
    template<std::size_t N>
    void tree(std::array<Model,N>& models, u32 value, u32 bits) {
        u32 node = 1;
        while (bits > 0) {
            --bits;
            const auto v = (value >> bits) & 1u;
            bit(models[node], v);
            node = (node << 1) | v;
        }
    }
    void finish() {
        for (int i = 0; i < 5; ++i) shift_low();
    }
};

class EventEncoder {
    RangeEncoder& encoder;
    std::array<Model,2> player_models{};
    std::array<std::array<Model,4>,4> button_models{};
    std::array<Model,8> hold_models{};
    std::array<std::array<Model,64>,16> t1_models{};
    std::array<std::array<std::array<Model,4>,64>,16> t2_models{};
    std::array<u32,2> previous_button{};
    std::array<bool,8> held{};
    u32 previous_player = 0;
    u32 current_frame = 0;

    void delta(u32 context, u32 value) {
        u32 symbol = 0;
        for (u32 v = value; v; v >>= 1) ++symbol;
        encoder.tree(t1_models[context], symbol, 6);
        if (!symbol) return;
        const u32 adaptive_bits = std::min(2u, symbol - 1);
        const u32 direct_bits = symbol - 1 - adaptive_bits;
        const u32 prefix = (value >> direct_bits) & ((1u << adaptive_bits) - 1u);
        encoder.tree(t2_models[context][symbol], prefix, adaptive_bits);
        for (u32 i = direct_bits; i > 0; --i)
            encoder.direct_bit((value >> (i - 1)) & 1u);
    }

public:
    explicit EventEncoder(RangeEncoder& output) : encoder(output) {}
    void event(const Event& e) {
        if (e.button < 1 || e.button > 3) throw std::invalid_argument("button must be 1, 2 or 3");
        if (e.frame < current_frame) throw std::invalid_argument("events must be ordered by frame");
        const u32 player = e.player_2 ? 1u : 0u;
        encoder.bit(player_models[previous_player], player);
        previous_player = player;
        const u32 button_index = e.button - 1;
        encoder.tree(button_models[previous_button[player]], button_index, 2);
        previous_button[player] = e.button;
        const u32 hold_index = player * 4 + button_index;
        encoder.bit(hold_models[hold_index], held[hold_index] != e.down);
        held[hold_index] = e.down;
        const u32 context = hold_index * 2 + static_cast<u32>(!e.down);
        delta(context, e.frame - current_frame);
        current_frame = e.frame;
    }
};

void append_varint(std::vector<u8>& data, u64 value) {
    while (value >= 128) {
        data.push_back(static_cast<u8>((value & 0x7f) | 0x80));
        value >>= 7;
    }
    data.push_back(static_cast<u8>(value));
}

u32 crc32(const std::vector<u8>& data) {
    u32 crc = 0xffffffffu;
    for (const auto byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return ~crc;
}
} // namespace

std::vector<Event> make_jump_events(
    const std::vector<u32>& p1_press, const std::vector<u32>& p1_release,
    const std::vector<u32>& p2_press, const std::vector<u32>& p2_release) {
    std::vector<Event> result;
    auto add = [&](const std::vector<u32>& frames, bool down, bool p2) {
        if (frames.size() > max_events - result.size())
            throw std::invalid_argument("too many events");
        for (const auto f : frames) result.push_back({f, 1, down, p2});
    };
    add(p1_press, true, false);
    add(p1_release, false, false);
    add(p2_press, true, true);
    add(p2_release, false, true);
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return std::make_tuple(a.frame, a.player_2, !a.down) <
               std::make_tuple(b.frame, b.player_2, !b.down);
    });
    return result;
}

std::vector<u8> encode(const Macro& macro) {
    if (macro.tps == 0) throw std::invalid_argument("TPS must be greater than zero");
    if (macro.events.size() > max_events) throw std::invalid_argument("too many events");
    std::vector<u8> result{'A','M','L',3,1};
    append_varint(result, macro.tps);
    append_varint(result, macro.seed);
    append_varint(result, macro.events.size());
    RangeEncoder range(result);
    EventEncoder encoder(range);
    for (const auto& event : macro.events) {
        encoder.event(event);
        if (result.size() > max_file_size - 4)
            throw std::length_error("AML file exceeds 64 MiB");
    }
    range.finish();
    if (result.size() > max_file_size - 4) throw std::length_error("AML file exceeds 64 MiB");
    const u32 checksum = crc32(result);
    for (u32 i = 0; i < 4; ++i)
        result.push_back(static_cast<u8>(checksum >> (8 * i)));
    return result;
}

void write_file(const std::filesystem::path& path, const Macro& macro) {
    const auto bytes = encode(macro);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot open output file");
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) throw std::runtime_error("failed to write AML file");
}
} // namespace aml3
