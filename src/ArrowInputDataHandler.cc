#ifdef HAVE_ARROW

#include "ArrowInputDataHandler.h"
#include "ArrowDataSource.h"
#include <iostream>
#include <stdexcept>

std::vector<std::unique_ptr<DataSource>>
ArrowInputDataHandler::initializeDataSources(
    const std::string &filename,
    const std::vector<SourceConfig> &source_configs) {
  std::vector<std::unique_ptr<DataSource>> sources;

  for (size_t i = 0; i < source_configs.size(); ++i) {
    auto source = std::make_unique<ArrowDataSource>(source_configs[i], i);
    sources.push_back(std::move(source));
  }

  return sources;
}

void ArrowInputDataHandler::discoverCollections(
    const std::vector<std::unique_ptr<DataSource>> &sources) {
  if (sources.empty()) {
    std::cout << "Warning: No sources available for collection discovery"
              << std::endl;
    return;
  }

  // The sources keep references to the name lists, which are filled below once
  // the streams are open.
  for (const auto &source : sources) {
    source->initialize(tracker_collection_names_, calo_collection_names_,
                       gp_collection_names_);
  }

  const auto *arrow_source =
      dynamic_cast<const ArrowDataSource *>(sources[0].get());
  if (!arrow_source) {
    throw std::runtime_error("ArrowInputDataHandler: Expected ArrowDataSource");
  }
  for (const auto &[name, type] : arrow_source->getCollectionTypes()) {
    if (type == "edm4hep::SimTrackerHit") {
      tracker_collection_names_.push_back(name);
    } else if (type == "edm4hep::SimCalorimeterHit") {
      calo_collection_names_.push_back(name);
    }
  }
  // Frame parameters are not collections: the source always provides these
  gp_collection_names_ = {"GPIntKeys", "GPFloatKeys", "GPDoubleKeys",
                          "GPStringKeys"};

  std::cout << "Arrow collection names discovered:" << std::endl;
  std::cout << "  Tracker: ";
  for (const auto &name : tracker_collection_names_)
    std::cout << name << " ";
  std::cout << std::endl;
  std::cout << "  Calo: ";
  for (const auto &name : calo_collection_names_)
    std::cout << name << " ";
  std::cout << std::endl;
}

void ArrowInputDataHandler::copyPodioMetadata(
    const std::vector<std::unique_ptr<DataSource>> & /*sources*/) {
  std::cout
      << "Warning: Arrow input has no podio metadata, so the output can be "
         "read with ROOT but not with podio readers"
      << std::endl;
}

#endif // HAVE_ARROW
