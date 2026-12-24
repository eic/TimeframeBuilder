#include "TimeframeBuilder.h"
#include "RandomStreams.h"

#include <chrono>
#include <iostream>
#include <map>
#include <stdexcept>

TimeframeBuilder::TimeframeBuilder(const MergerConfig &config)
    : m_config(config) {
  // A seed of 0 asks for a non-reproducible run: pick the seed once, and store
  // it in the configuration so that it is printed and written to the output
  // metadata, and the run can be repeated.
  if (m_config.random_seed == 0) {
    std::random_device rd;
    do {
      m_config.random_seed = rd();
    } while (m_config.random_seed == 0);
    std::cout << "Random seed 0 requested: using seed " << m_config.random_seed
              << " from std::random_device (pass it as --random-seed to "
                 "reproduce this output)"
              << std::endl;
  }
}

void TimeframeBuilder::setDataHandler(std::unique_ptr<DataHandler> handler) {
  data_handler_ = std::move(handler);
}

void TimeframeBuilder::run() {
  std::cout << "Starting timeframe builder..." << std::endl;
  std::cout << "Sources: " << m_config.sources.size() << std::endl;
  std::cout << "Output file: " << m_config.output_file << std::endl;
  std::cout << "Max events: " << m_config.max_events << std::endl;
  std::cout << "Timeframe duration: " << m_config.timeframe_duration
            << std::endl;

  if (!data_handler_) {
    throw std::runtime_error(
        "No data handler set - call setDataHandler() before run()");
  }

  // Initialize data sources via the data handler
  // The data handler creates appropriate data sources for its format
  data_sources_ = data_handler_->initializeDataSources(m_config.output_file,
                                                       m_config.sources);

  // Sources are identified by name in the random streams. If a name is used
  // more than once, tell the sources apart by their occurrence.
  std::map<std::string, std::uint32_t> name_occurrences;
  for (auto &data_source : data_sources_) {
    data_source->setStreamOccurrence(
        name_occurrences[data_source->getName()]++);
  }

  data_handler_->initializeOutput(m_config, data_sources_);

  std::cout << "Processing " << m_config.max_events << " timeframes..."
            << std::endl;

  // Timing start
  auto start_time = std::chrono::high_resolution_clock::now();
  size_t events_generated = 0;
  for (; events_generated < m_config.max_events; ++events_generated) {
    // Reseed all random streams for this timeframe
    random_streams::seed(frame_gen, m_config.random_seed, events_generated,
                         random_streams::Domain::Frame);
    for (auto &data_source : data_sources_) {
      data_source->seedRandomEngine(m_config.random_seed, events_generated);
    }

    // Update number of events needed per source
    if (!updateInputNEvents(data_sources_)) {
      std::cout << "Reached end of input data, stopping at " << events_generated
                << " timeframes" << std::endl;
      break;
    }

    // Prepare for new timeframe
    data_handler_->prepareTimeframe();

    // Merge events from all sources
    data_handler_->mergeEvents(
        data_sources_, events_generated, m_config.timeframe_duration,
        m_config.bunch_crossing_period, m_config.global_phase,
        m_config.crossings_per_rev, m_config.bunch_pattern, frame_gen);

    // Write the timeframe
    data_handler_->writeTimeframe();

    if (events_generated % 10 == 0) {
      std::cout << "Processed " << events_generated << " timeframes..."
                << std::endl;
    }
  }
  // Timing end
  auto end_time = std::chrono::high_resolution_clock::now();
  std::chrono::duration<double> elapsed = end_time - start_time;
  double total_time = elapsed.count();
  double avg_time_per_event =
      (events_generated > 0) ? total_time / events_generated : 0.0;
  std::cout << "\nTiming report:" << std::endl;
  std::cout << "  Total time: " << total_time << " s" << std::endl;
  std::cout << "  Number of events: " << events_generated << std::endl;
  std::cout << "  Average time per event: " << avg_time_per_event << " s"
            << std::endl;

  // Finalize output
  data_handler_->finalize();

  std::cout << "Merging complete. Total timeframes processed: "
            << events_generated << std::endl;
  std::cout << "Output saved to: " << m_config.output_file << std::endl;
}

bool TimeframeBuilder::updateInputNEvents(
    std::vector<std::unique_ptr<DataSource>> &sources) {
  for (auto &data_source : sources) {
    const auto &config = data_source->getConfig();

    // Generate new number of events needed for this source
    if (config.already_merged) {
      // Already merged sources should only contribute 1 event (which is already
      // a full timeframe)
      data_source->setEntriesNeeded(1);
    } else if (config.static_number_of_events) {
      data_source->setEntriesNeeded(config.static_events_per_timeframe);
    } else {
      // Use Poisson for this source
      float mean_freq = config.mean_event_frequency;
      std::poisson_distribution<> poisson_dist(
          static_cast<double>(m_config.timeframe_duration) * mean_freq);
      size_t n = poisson_dist(data_source->getRandomEngine());
      data_source->setEntriesNeeded(n);
    }

    // Check enough events are available in this source
    if (!data_source->hasMoreEntries() && !config.repeat_on_eof) {
      std::cout << "Not enough events available in source " << config.name
                << std::endl;
      return false;
    }
  }

  return true;
}
