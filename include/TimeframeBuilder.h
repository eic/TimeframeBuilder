#pragma once

#include "DataHandler.h"
#include "DataSource.h"
#include "MergerConfig.h"
#include <memory>
#include <random>
#include <string>
#include <vector>

/**
 * @class TimeframeBuilder
 * @brief Core timeframe merging engine independent of data format
 *
 * This class orchestrates the merging of events from multiple sources into
 * timeframes. It handles frequency sampling, timing relationships, and event
 * selection, but delegates the actual data I/O to a DataHandler implementation.
 * This allows the same merging logic to be used with different formats
 * (EDM4hep, HepMC3, etc.).
 */
class TimeframeBuilder {
public:
  TimeframeBuilder(const MergerConfig &config);

  /**
   * Set the data handler for managing input and output
   * @param handler Unique pointer to a DataHandler implementation
   */
  void setDataHandler(std::unique_ptr<DataHandler> handler);

  /**
   * Run the merging process
   */
  void run();

private:
  MergerConfig m_config;

  // Engine for draws that belong to a timeframe as a whole; reseeded for
  // every timeframe. Per-source draws use the sources' own engines.
  std::mt19937 frame_gen;

  // Data sources (managed by data handler)
  std::vector<std::unique_ptr<DataSource>> data_sources_;

  // Data handler (format-specific)
  std::unique_ptr<DataHandler> data_handler_;

  // Core functionality methods
  bool updateInputNEvents(std::vector<std::unique_ptr<DataSource>> &sources);
};
