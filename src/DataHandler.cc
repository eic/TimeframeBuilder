#include "DataHandler.h"
#include "EDM4hepDataHandler.h"
#include "PodioEDM4hepDataHandler.h"
#include "PodioROOTDataHandler.h"
#ifdef HAVE_ARROW
#include "ArrowDataHandler.h"
#include "ArrowFromEDM4hepDataHandler.h"
#endif
#ifdef HAVE_HEPMC3
#include "HepMC3DataHandler.h"
#endif
#include <cmath>
#include <stdexcept>

void DataHandler::mergeEvents(std::vector<std::unique_ptr<DataSource>> &sources,
                              size_t timeframe_number, float timeframe_duration,
                              float bunch_crossing_period, float global_phase,
                              size_t crossings_per_rev,
                              const std::vector<bool> &bunch_pattern,
                              std::mt19937 &frame_rng) {
  current_timeframe_number_ = timeframe_number;

  std::uniform_int_distribution<size_t> uniform(0, crossings_per_rev - 1);
  size_t crossing = uniform(frame_rng);
  const size_t crossings_in_timeframe = static_cast<size_t>(
      std::floor(timeframe_duration / bunch_crossing_period));
  std::vector<float> populated_crossing_times;
  for (size_t crossing_in_timeframe = 0;
       crossing_in_timeframe < crossings_in_timeframe;
       ++crossing_in_timeframe) {
    if (bunch_pattern[crossing]) {
      populated_crossing_times.push_back(crossing_in_timeframe *
                                         bunch_crossing_period);
    }
    crossing = (crossing + 1) % crossings_per_rev;
  }
  const double live_fraction =
      static_cast<double>(populated_crossing_times.size()) /
      crossings_in_timeframe;

  size_t total_events_consumed = 0;
  // Iterate over all sources
  for (auto &source : sources) {
    const auto &config = source->getConfig();
    size_t entries_needed = source->getEntriesNeeded();
    if (!config.already_merged && !config.static_number_of_events &&
        (config.attach_to_beam || config.use_bunch_crossing)) {
      std::poisson_distribution<> poisson(timeframe_duration * live_fraction *
                                          config.mean_event_frequency);
      entries_needed = poisson(source->getRandomEngine());
    }
    int events_consumed = 0;

    // Process each event from this source
    for (size_t entry = 0; entry < entries_needed; ++entry) {
      // Load and prepare the event
      source->loadEvent(source->getCurrentEntryIndex());
      source->UpdateTimeOffset(timeframe_duration, bunch_crossing_period,
                               global_phase, populated_crossing_times);

      // Call format-specific processing
      processEvent(*source);

      source->setCurrentEntryIndex(source->getCurrentEntryIndex() + 1);
      events_consumed++;
    }
    total_events_consumed += events_consumed;

    std::cout << "Processed " << events_consumed << " events from source "
              << config.name << std::endl;
  }

  std::cout << "Total events consumed in timeframe " << timeframe_number << ": "
            << total_events_consumed << std::endl;
}

std::unique_ptr<DataHandler> DataHandler::create(const MergerConfig &config) {
  const std::string &filename = config.output_file;
  const std::string &reader = config.reader;

  // Helper lambda to check file extension
  auto hasExtension = [](const std::string &fn, const std::string &ext) {
    if (fn.length() < ext.length())
      return false;
    return fn.compare(fn.length() - ext.length(), ext.length(), ext) == 0;
  };

#ifdef HAVE_HEPMC3
  // Check if filename ends with .hepmc3.tree.root (more specific first)
  if (hasExtension(filename, ".hepmc3.tree.root")) {
    return std::make_unique<HepMC3DataHandler>();
  }
#endif

  // Check if filename ends with .edm4hep.root
  if (hasExtension(filename, ".edm4hep.root")) {
    if (reader == "podio") {
      // writer="root" (default): podio reader + same ROOT TTree output as the
      // ROOT backend
      //   -> PodioEDM4hepDataHandler (inherits EDM4hepDataHandler output, uses
      //   PodioEDM4hepDataSource input)
      // writer="podio": podio reader + podio::ROOTWriter frame output
      //   -> PodioROOTDataHandler
      if (config.writer == "podio") {
        return std::make_unique<PodioROOTDataHandler>();
      }
      return std::make_unique<PodioEDM4hepDataHandler>();
    }
    if (reader != "root") {
      throw std::runtime_error("Invalid reader value: '" + reader +
                               "'. Must be 'root' or 'podio'.");
    }
    return std::make_unique<EDM4hepDataHandler>();
  }

  // Arrow output: triggered by .arrow extension OR --writer arrow
  // (the latter allows writing to /dev/null for throughput-only benchmarks)
  if (hasExtension(filename, ".arrow") || config.writer == "arrow") {
#ifdef HAVE_ARROW
    if (reader == "root") {
      return std::make_unique<ArrowFromEDM4hepDataHandler>();
    }
    return std::make_unique<ArrowDataHandler>();
#else
    throw std::runtime_error(
        "Arrow output requested but this build was compiled without Arrow "
        "support.\n"
        "Rebuild with Arrow C++ installed and available to CMake.");
#endif
  }

  // Unsupported format
  std::string error_msg =
      "Unsupported data format: " + filename +
      "\n"
      "Currently supported formats:\n"
      "  - Files ending with '.edm4hep.root' (e.g., output.edm4hep.root)\n";
#ifdef HAVE_HEPMC3
  error_msg += "  - Files ending with '.hepmc3.tree.root' (e.g., "
               "output.hepmc3.tree.root)";
#else
  error_msg +=
      "\nHepMC3 support not available (HepMC3 library not found during build)";
#endif
  throw std::runtime_error(error_msg);
}
