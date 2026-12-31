#pragma once

#include "DataSource.h"
#include "MergerConfig.h"
#include <memory>
#include <string>
#include <vector>

/**
 * @class DataHandler
 * @brief Abstract base class for handling both input and output in different
 * formats
 *
 * This class provides the interface for handling data I/O in various formats
 * (EDM4hep, HepMC3, etc.). Each concrete implementation handles the
 * format-specific details of:
 * - Creating appropriate DataSource instances for input
 * - Reading and merging events
 * - Writing merged timeframe data to output files
 */
class DataHandler {
public:
  virtual ~DataHandler() = default;

  /**
   * Initialize data sources and output file
   * @param filename Output file path
   * @param source_configs Vector of source configurations
   * @return Vector of initialized data sources
   */
  virtual std::vector<std::unique_ptr<DataSource>>
  initializeDataSources(const std::string &filename,
                        const std::vector<SourceConfig> &source_configs) = 0;

  /**
   * Initialize output file and prepare for writing merged timeframes
   * @param config Merger configuration
   */
  virtual void initializeOutput(
      const MergerConfig &config,
      const std::vector<std::unique_ptr<DataSource>> &data_sources) = 0;

  /**
   * Prepare for a new timeframe (clear buffers, etc.)
   */
  virtual void prepareTimeframe() = 0;

  /**
   * Process and merge events from all sources into the current timeframe
   * @param sources Vector of data sources
   * @param timeframe_number Current timeframe number
   * @param timeframe_duration Duration of the timeframe in ns
   * @param bunch_crossing_period Bunch crossing period in ns
   * @param global_phase Bunch crossing global_phase fraction of crossing period
   * @param frame_rng Random engine for draws that belong to the timeframe as
   *        a whole (bunch pattern phase). Per-source draws use each source's
   *        own engine.
   */
  virtual void mergeEvents(std::vector<std::unique_ptr<DataSource>> &sources,
                           size_t timeframe_number, float timeframe_duration,
                           float bunch_crossing_period, float global_phase,
                           size_t crossings_per_rev,
                           const std::vector<bool> &bunch_pattern,
                           std::mt19937 &frame_rng) final;

  /**
   * Write the completed timeframe to output
   */
  virtual void writeTimeframe() = 0;

  /**
   * Finalize and close the output file
   */
  virtual void finalize() = 0;

  /**
   * Get the format name
   */
  virtual std::string getFormatName() const = 0;

protected:
  /**
   * Process a single loaded event during merging
   * Implemented by concrete handlers for format-specific logic
   * Called after loadEvent and UpdateTimeOffset have been applied
   */
  virtual void processEvent(DataSource &source) = 0;

  size_t current_timeframe_number_ = 0;

public:
  /**
   * Factory method to create appropriate data handler for a configuration
   * @param config Merger configuration (output file name and backends used)
   * @return Unique pointer to appropriate DataHandler implementation
   * @throws std::runtime_error if format is not supported
   */
  static std::unique_ptr<DataHandler> create(const MergerConfig &config);
};
