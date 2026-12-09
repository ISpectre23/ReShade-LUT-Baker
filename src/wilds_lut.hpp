#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace wilds_lut {

using Rgb = std::array<double, 3>;
using Bytes = std::vector<std::uint8_t>;

inline constexpr int neutral_side = 33;
inline constexpr int model_side = 17;
inline constexpr std::size_t row_pitch = 512;
inline constexpr std::size_t payload_size = neutral_side * neutral_side * row_pitch;
inline constexpr std::string_view neutral_sha256 =
    "8ab0fb20a2e38f8d26aed72bc85b162ebbeb58046ceccd93219169af74a61540";

struct Cube {
    int side = 0;
    std::vector<Rgb> samples;
};

enum class Phase { prepare, convert };
enum class Status { complete, cancelled };

struct Progress {
    Phase phase;
    std::size_t done;
    std::size_t total;
};

// Called synchronously on the caller's thread. Return false to cancel.
using ProgressCallback = std::function<bool(const Progress &)>;

struct Result {
    Status status;
    Bytes payload;
};

// R varies fastest in Cube. A whitespace-only chain is an identity.
Cube parse_cube(std::string_view text);

// The model contains 17^3 interleaved RGB doubles, with B varying fastest.
std::vector<Rgb> read_model(const Bytes &little_endian_f64);

// Validate the SHA-256 of Neutral before calling. The module checks its layout and values.
// Empty Cube and identity Cube copy all bytes. Cancelled results have no payload.
Result convert(const Cube &grade, const Bytes &neutral, const std::vector<Rgb> &model,
               const ProgressCallback &progress = {});
Result convert(std::string_view cube, const Bytes &neutral, const std::vector<Rgb> &model,
               const ProgressCallback &progress = {});

} // namespace wilds_lut

