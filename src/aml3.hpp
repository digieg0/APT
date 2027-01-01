#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace aml3 {

struct Event {
    std::uint32_t frame;
    std::uint32_t button = 1; // 1 = jump, 2 = left, 3 = right
    bool down = true;
    bool player_2 = false;
};

struct Macro {
    std::uint64_t tps = 240;
    std::uint64_t seed = 0;
    std::vector<Event> events;
};

// Convert four frame lists to chronologically ordered jump events.
// For equal frames: player 1 before player 2; press before release.
std::vector<Event> make_jump_events(
    const std::vector<std::uint32_t>& p1_press,
    const std::vector<std::uint32_t>& p1_release,
    const std::vector<std::uint32_t>& p2_press,
    const std::vector<std::uint32_t>& p2_release);

// Encode an AML v3 file (flags = 1) and append little-endian CRC32.
// Events must be in non-decreasing frame order. Same-frame order is preserved.
std::vector<std::uint8_t> encode(const Macro& macro);

// Write the encoded file. Throws std::exception on invalid data or I/O error.
void write_file(const std::filesystem::path& path, const Macro& macro);

} // namespace aml3
