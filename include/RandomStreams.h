#pragma once

#include <cstdint>
#include <random>
#include <string_view>

/**
 * Independent random streams.
 *
 * Every random draw belongs to exactly one stream, identified by
 * (seed, timeframe number, domain, name, occurrence). An engine is reseeded
 * from that identity at the start of every timeframe, so what is drawn for one
 * source in one timeframe does not depend on the other sources, on their
 * order, or on the timeframes built before it.
 */
namespace random_streams {

enum class Domain : std::uint32_t {
  Frame = 0,  // draws shared by all sources of a timeframe
  Source = 1, // draws of one source
};

// 64-bit FNV-1a: unlike std::hash it is the same on every compiler and
// platform, so seeds stay portable.
constexpr std::uint64_t fnv1a64(std::string_view text) {
  std::uint64_t hash = 0xcbf29ce484222325ULL;
  for (unsigned char c : text) {
    hash ^= c;
    hash *= 0x100000001b3ULL;
  }
  return hash;
}

inline void seed(std::mt19937 &engine, std::uint64_t seed,
                 std::uint64_t timeframe_number, Domain domain,
                 std::string_view name = {}, std::uint32_t occurrence = 0) {
  const std::uint64_t name_hash = fnv1a64(name);
  std::seed_seq seq{
      static_cast<std::uint32_t>(seed),
      static_cast<std::uint32_t>(seed >> 32),
      static_cast<std::uint32_t>(timeframe_number),
      static_cast<std::uint32_t>(timeframe_number >> 32),
      static_cast<std::uint32_t>(domain),
      static_cast<std::uint32_t>(name_hash),
      static_cast<std::uint32_t>(name_hash >> 32),
      occurrence,
  };
  engine.seed(seq);
}

} // namespace random_streams
