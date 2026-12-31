// Checks that buildEDM4hepFrame() keeps all data and relations of the merged
// collections. Exits with 1 if any check fails.
#include "EDM4hepFrameBuilder.h"
#include <edm4hep/CaloHitContributionCollection.h>
#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/SimCalorimeterHitCollection.h>
#include <edm4hep/SimTrackerHitCollection.h>
#include <iostream>
#include <stdexcept>

namespace {

int failures = 0;

void check(bool condition, const char *expression, int line) {
  if (!condition) {
    std::cerr << "line " << line << ": " << expression << " is false"
              << std::endl;
    ++failures;
  }
}
#define CHECK(expression) check((expression), #expression, __LINE__)

const std::vector<std::string> trackers{"VertexBarrelHits", "EmptyHits"};
const std::vector<std::string> calorimeters{"EcalBarrelHits"};
const std::vector<std::string> parameters{"GPIntKeys", "GPFloatKeys",
                                          "GPDoubleKeys", "GPStringKeys"};

// Particle 0 is the parent of particles 1 and 2. All members differ from their
// defaults, so that one that is not copied is noticed.
EDM4hepMergedCollections makeCollections() {
  EDM4hepMergedCollections c;
  c.event_headers.push_back({.eventNumber = 7, .timeStamp = 8, .weight = 0.5});
  c.sub_event_headers.push_back(
      {.eventNumber = 3, .runNumber = 1, .timeStamp = 2, .weight = 12.5});

  for (int i = 0; i < 3; ++i) {
    edm4hep::MCParticleData p;
    p.PDG = 11 + i;
    p.generatorStatus = 1001 + i;
    p.simulatorStatus = 21 + i;
    p.charge = -1.f;
    p.time = 31.f + i;
    p.mass = 0.1 + i;
    p.vertex = {1. + i, 2., 3.};
    p.endpoint = {4. + i, 5., 6.};
    p.momentum = {7. + i, 8., 9.};
    p.momentumAtEndpoint = {10. + i, 11., 12.};
    p.helicity = 1;
    c.mcparticles.push_back(p);
  }
  c.mcparticles[0].daughters_end = 2;
  c.mcparticles[1].parents_end = 1;
  c.mcparticles[2].parents_begin = 1;
  c.mcparticles[2].parents_end = 2;
  c.mcparticle_daughters_refs = {{1, 0}, {2, 0}};
  c.mcparticle_parents_refs = {{0, 0}, {0, 0}};

  edm4hep::SimTrackerHitData tracker_hit;
  tracker_hit.cellID = 41;
  tracker_hit.eDep = 0.42f;
  tracker_hit.time = 43.f;
  tracker_hit.pathLength = 44.f;
  tracker_hit.quality = 45;
  tracker_hit.position = {46., 47., 48.};
  tracker_hit.momentum = {49.f, 50.f, 51.f};
  c.tracker_hits["VertexBarrelHits"] = {tracker_hit};
  c.tracker_hit_particle_refs["VertexBarrelHits"] = {{2, 0}};
  c.tracker_hits["EmptyHits"] = {};
  c.tracker_hit_particle_refs["EmptyHits"] = {};

  for (int i = 0; i < 3; ++i) {
    edm4hep::CaloHitContributionData contribution;
    contribution.PDG = 22 + i;
    contribution.energy = 0.61f + i;
    contribution.time = 62.f + i;
    contribution.stepPosition = {63.f + i, 64.f, 65.f};
    contribution.stepLength = 66.f + i;
    c.calo_contributions["EcalBarrelHits"].push_back(contribution);
  }
  c.calo_contrib_particle_refs["EcalBarrelHits"] = {{0, 0}, {1, 0}, {2, 0}};
  for (unsigned i = 0; i < 2; ++i) {
    edm4hep::SimCalorimeterHitData hit;
    hit.cellID = 71 + i;
    hit.energy = 0.72f + i;
    hit.position = {73.f + i, 74.f, 75.f};
    hit.contributions_begin = i; // hit 0: contribution 0; hit 1: 1 and 2
    hit.contributions_end = 2 * i + 1;
    c.calo_hits["EcalBarrelHits"].push_back(hit);
  }

  c.gp_key_branches = {{"GPIntKeys", {"i"}},
                       {"GPFloatKeys", {"f"}},
                       {"GPDoubleKeys", {"d"}},
                       {"GPStringKeys", {"s", "t"}}};
  c.gp_int_values = {{1, 2}};
  c.gp_float_values = {{3.f}};
  c.gp_double_values = {{4.}};
  c.gp_string_values = {{"five"}, {"six"}};
  return c;
}

void checkContents() {
  const auto c = makeCollections();
  const auto frame = buildEDM4hepFrame(c, trackers, calorimeters, parameters);

  const auto &headers =
      frame.get<edm4hep::EventHeaderCollection>("EventHeader");
  CHECK(headers.size() == 1);
  CHECK(headers[0].getEventNumber() == 7);
  CHECK(headers[0].getTimeStamp() == 8);
  CHECK(headers[0].getWeight() == 0.5);
  const auto &sub_headers =
      frame.get<edm4hep::EventHeaderCollection>("SubEventHeaders");
  CHECK(sub_headers.size() == 1);
  CHECK(sub_headers[0].getEventNumber() == 3);
  CHECK(sub_headers[0].getRunNumber() == 1);
  CHECK(sub_headers[0].getTimeStamp() == 2);
  CHECK(sub_headers[0].getWeight() == 12.5);

  const auto &particles =
      frame.get<edm4hep::MCParticleCollection>("MCParticles");
  CHECK(particles.size() == 3);
  for (std::size_t i = 0; i < particles.size(); ++i) {
    const auto &p = particles[i];
    const auto &d = c.mcparticles[i];
    CHECK(p.getPDG() == d.PDG);
    CHECK(p.getGeneratorStatus() == d.generatorStatus);
    CHECK(p.getSimulatorStatus() == d.simulatorStatus);
    CHECK(p.getCharge() == d.charge);
    CHECK(p.getTime() == d.time);
    CHECK(p.getMass() == d.mass);
    CHECK(p.getVertex() == d.vertex);
    CHECK(p.getEndpoint() == d.endpoint);
    CHECK(p.getMomentum() == d.momentum);
    CHECK(p.getMomentumAtEndpoint() == d.momentumAtEndpoint);
    CHECK(p.getHelicity() == d.helicity);
  }
  CHECK(particles[0].getParents().empty());
  CHECK(particles[0].getDaughters().size() == 2);
  CHECK(particles[0].getDaughters()[0] == particles[1]);
  CHECK(particles[0].getDaughters()[1] == particles[2]);
  CHECK(particles[1].getParents().size() == 1);
  CHECK(particles[1].getParents()[0] == particles[0]);
  CHECK(particles[2].getParents().size() == 1);
  CHECK(particles[2].getParents()[0] == particles[0]);

  const auto &tracker_hits =
      frame.get<edm4hep::SimTrackerHitCollection>("VertexBarrelHits");
  CHECK(tracker_hits.size() == 1);
  const auto &tracker_data = c.tracker_hits.at("VertexBarrelHits")[0];
  CHECK(tracker_hits[0].getCellID() == tracker_data.cellID);
  CHECK(tracker_hits[0].getEDep() == tracker_data.eDep);
  CHECK(tracker_hits[0].getTime() == tracker_data.time);
  CHECK(tracker_hits[0].getPathLength() == tracker_data.pathLength);
  CHECK(tracker_hits[0].getQuality() == tracker_data.quality);
  CHECK(tracker_hits[0].getPosition() == tracker_data.position);
  CHECK(tracker_hits[0].getMomentum() == tracker_data.momentum);
  CHECK(tracker_hits[0].getParticle() == particles[2]);
  CHECK(frame.get("EmptyHits") != nullptr);

  const auto &contributions = frame.get<edm4hep::CaloHitContributionCollection>(
      "EcalBarrelHitsContributions");
  CHECK(contributions.size() == 3);
  for (std::size_t i = 0; i < contributions.size(); ++i) {
    const auto &d = c.calo_contributions.at("EcalBarrelHits")[i];
    CHECK(contributions[i].getPDG() == d.PDG);
    CHECK(contributions[i].getEnergy() == d.energy);
    CHECK(contributions[i].getTime() == d.time);
    CHECK(contributions[i].getStepPosition() == d.stepPosition);
    CHECK(contributions[i].getStepLength() == d.stepLength);
    CHECK(contributions[i].getParticle() == particles[i]);
  }
  const auto &calo_hits =
      frame.get<edm4hep::SimCalorimeterHitCollection>("EcalBarrelHits");
  CHECK(calo_hits.size() == 2);
  for (std::size_t i = 0; i < calo_hits.size(); ++i) {
    const auto &d = c.calo_hits.at("EcalBarrelHits")[i];
    CHECK(calo_hits[i].getCellID() == d.cellID);
    CHECK(calo_hits[i].getEnergy() == d.energy);
    CHECK(calo_hits[i].getPosition() == d.position);
  }
  CHECK(calo_hits[0].getContributions().size() == 1);
  CHECK(calo_hits[0].getContributions()[0] == contributions[0]);
  CHECK(calo_hits[1].getContributions().size() == 2);
  CHECK(calo_hits[1].getContributions()[0] == contributions[1]);
  CHECK(calo_hits[1].getContributions()[1] == contributions[2]);

  CHECK(frame.getParameter<std::vector<int>>("i") == c.gp_int_values[0]);
  CHECK(frame.getParameter<std::vector<float>>("f") == c.gp_float_values[0]);
  CHECK(frame.getParameter<std::vector<double>>("d") == c.gp_double_values[0]);
  CHECK(frame.getParameter<std::string>("s") == "five");
  CHECK(frame.getParameter<std::string>("t") == "six");
}

// A relation range beyond the list of references means corrupt input
void checkInvalidRange() {
  auto c = makeCollections();
  c.mcparticles[0].daughters_end = 99;
  bool thrown = false;
  try {
    buildEDM4hepFrame(c, trackers, calorimeters, parameters);
  } catch (const std::out_of_range &) {
    thrown = true;
  }
  CHECK(thrown);
}

} // namespace

int main() {
  checkContents();
  checkInvalidRange();
  std::cout << (failures == 0 ? "All checks passed" : "Some checks failed")
            << std::endl;
  return failures == 0 ? 0 : 1;
}
