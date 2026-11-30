// DataSource.cc - Base class implementation for shared functionality
#include "DataSource.h"
#include <cmath>

void DataSource::UpdateTimeOffset(
    float timeframe_duration, float bunch_crossing_period, float global_phase,
    const std::vector<float> &populated_crossing_times, std::mt19937 &rng) {
  float distance = 0.0f;

  // Calculate beam distance if needed (format-specific)
  if (!getConfig().already_merged && getConfig().attach_to_beam) {
    distance = calculateBeamDistance();
  }

  current_time_offset_ =
      generateTimeOffset(distance, timeframe_duration, bunch_crossing_period,
                         global_phase, populated_crossing_times, rng);
}

float DataSource::generateTimeOffset(
    float distance, float timeframe_duration, float bunch_crossing_period,
    float global_phase, const std::vector<float> &populated_crossing_times,
    std::mt19937 &rng) const {
  const auto &config = getConfig();

  // An event of a bunched beam belongs to a crossing. Without filled crossings
  // in the timeframe, or for a source that follows no bunch structure, the
  // time is uniform in the timeframe.
  const bool follows_bunches = !config.already_merged &&
                               (config.use_bunch_crossing ||
                                config.attach_to_beam || config.fixed_crossing);
  bool on_crossing = false;
  float time_offset;
  if (config.fixed_crossing && !config.already_merged) {
    // The caller placed the timeframe so that this crossing is a filled one
    time_offset = *config.fixed_crossing * bunch_crossing_period;
    on_crossing = true;
  } else if (follows_bunches && !populated_crossing_times.empty()) {
    std::uniform_int_distribution<size_t> uniform(
        0, populated_crossing_times.size() - 1);
    time_offset = populated_crossing_times[uniform(rng)];
    on_crossing = true;
  } else {
    std::uniform_real_distribution<float> uniform(0.0f, timeframe_duration);
    time_offset = uniform(rng);
  }

  if (on_crossing) {
    // Time at which the bunches of this crossing meet at the interaction point
    time_offset += global_phase * bunch_crossing_period;
  }

  if (!config.already_merged && config.attach_to_beam) {
    // A beam particle interacting at `distance` along the beam does so
    // distance / speed after its bunch passes the interaction point (before
    // it, for a negative distance), so the products arrive with the bunch.
    time_offset += distance / config.beam_speed;

    // Bunch length, as a Gaussian time spread
    if (config.beam_spread > 0.0f) {
      std::normal_distribution<float> spread_dist(0.0f, config.beam_spread);
      time_offset += spread_dist(rng);
    }
  }

  return time_offset;
}

float DataSource::calculateBeamDistance() const {
  const auto &config = getConfig();
  auto vertex = getBeamVertexPosition();

  // Distance is dot product of position vector relative to rotation around y of
  // beam relative to z-axis
  return vertex.z * std::cos(config.beam_angle) +
         vertex.x * std::sin(config.beam_angle);
}
