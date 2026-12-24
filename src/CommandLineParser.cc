#include "CommandLineParser.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <getopt.h>
#include <glob.h>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <yaml-cpp/yaml.h>

namespace {

// Additional constraint on a numeric value
enum class Range { Any, NonNegative, Positive };

// Human-readable description of what a value of type T should look like
template <typename T> std::string expectedText(Range range) {
  if constexpr (std::is_same_v<T, bool>) {
    return "true or false";
  } else if constexpr (std::is_same_v<T, std::string>) {
    return "a string";
  } else {
    const std::string noun = std::is_floating_point_v<T> ? "number" : "integer";
    if (range == Range::Positive) {
      return "a positive " + noun;
    }
    if (range == Range::NonNegative || std::is_unsigned_v<T>) {
      return "a non-negative " + noun;
    }
    return std::is_floating_point_v<T> ? "a number" : "an integer";
  }
}

// Report a value that cannot be used for the option or key `where`. The value
// is quoted so that an empty string is visible.
[[noreturn]] void throwBadValue(const std::string &where,
                                const std::string &value,
                                const std::string &expected,
                                const std::string &reason = "") {
  std::string message =
      "invalid value '" + value + "' for " + where + ": expected " + expected;
  if (!reason.empty()) {
    message += " (" + reason + ")";
  }
  throw std::runtime_error(message);
}

// Check an already converted value against the range constraint
template <typename T>
void checkRange(const std::string &where, const std::string &text, T value,
                Range range) {
  if constexpr (std::is_floating_point_v<T>) {
    if (!std::isfinite(value)) {
      throwBadValue(where, text, expectedText<T>(range), "value is not finite");
    }
  }
  if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) {
    if (range != Range::Any && value < T{0}) {
      throwBadValue(where, text, expectedText<T>(range), "value is negative");
    }
    if (range == Range::Positive && value == T{0}) {
      throwBadValue(where, text, expectedText<T>(range), "value is zero");
    }
  }
}

// Convert the whole string `text` to a number of type T, or throw an error
// that names the option or key `where`, the value, and what was expected.
// Unlike std::stof and friends this rejects trailing characters ("12abc").
template <typename T>
T parseNumber(const std::string &where, const std::string &text,
              Range range = Range::Any) {
  const std::string expected = expectedText<T>(range);
  if (text.empty()) {
    throwBadValue(where, text, expected, "value is empty");
  }

  const char *begin = text.c_str();
  char *end = nullptr;
  bool out_of_range = false;
  T value{};
  errno = 0;
  if constexpr (std::is_floating_point_v<T>) {
    if constexpr (std::is_same_v<T, float>) {
      value = std::strtof(begin, &end);
    } else {
      value = std::strtod(begin, &end);
    }
    out_of_range = (errno == ERANGE);
  } else if constexpr (std::is_unsigned_v<T>) {
    const unsigned long long parsed = std::strtoull(begin, &end, 10);
    // strtoull silently wraps negative values around
    const size_t first = text.find_first_not_of(" \t\n\v\f\r");
    if (end != begin && text[first] == '-') {
      throwBadValue(where, text, expected, "value is negative");
    }
    out_of_range = (errno == ERANGE) || parsed > std::numeric_limits<T>::max();
    value = static_cast<T>(parsed);
  } else {
    const long long parsed = std::strtoll(begin, &end, 10);
    out_of_range = (errno == ERANGE) ||
                   parsed < std::numeric_limits<T>::min() ||
                   parsed > std::numeric_limits<T>::max();
    value = static_cast<T>(parsed);
  }

  if (end == begin) {
    throwBadValue(where, text, expected,
                  std::is_floating_point_v<T> ? "not a number"
                                              : "not an integer");
  }
  if (*end != '\0') {
    throwBadValue(where, text, expected,
                  "unexpected characters '" + std::string(end) +
                      "' after the number");
  }
  if (out_of_range) {
    throwBadValue(where, text, expected, "value is out of range");
  }
  checkRange(where, text, value, range);
  return value;
}

// Text of a YAML node for use in error messages
std::string yamlText(const YAML::Node &node) {
  if (node.IsScalar()) {
    return node.Scalar();
  }
  if (node.IsSequence()) {
    return "<list>";
  }
  if (node.IsMap()) {
    return "<map>";
  }
  return "";
}

// Read parent[key] into `out` if the key is present, or throw an error that
// names the key, its context (file, line, source), the value, and what was
// expected.
template <typename T>
void readYAML(const YAML::Node &parent, const std::string &key,
              const std::string &context, T &out, Range range = Range::Any) {
  const YAML::Node node = parent[key];
  if (!node) {
    return;
  }
  // The position of an empty value is where the next token starts, which
  // would be misleading
  const std::string where =
      "'" + key + "' " + context +
      (node.IsNull() ? "" : " line " + std::to_string(node.Mark().line + 1));
  const std::string text = yamlText(node);
  T value{};
  try {
    value = node.as<T>();
  } catch (const YAML::Exception &) {
    throwBadValue(where, text, expectedText<T>(range),
                  node.IsNull() ? "value is empty" : "");
  }
  checkRange(where, text, value, range);
  out = value;
}

// Properties accepted as --source:NAME:PROPERTY
const char *const kSourceProperties =
    "input_files, skip, frequency, static_events, events_per_frame, "
    "bunch_crossing, beam_attachment, beam_angle, beam_speed, beam_spread, "
    "status_offset, keep_weight, already_merged, tree_name, repeat_on_eof";

// Whether a command-line argument is an option rather than a value. Negative
// numbers ("-3.14", "-.5") are values.
bool looksLikeOption(const char *arg) {
  return arg[0] == '-' &&
         !(std::isdigit(static_cast<unsigned char>(arg[1])) || arg[1] == '.');
}

} // namespace

void CommandLineParser::printUsage(const char *program_name) {
  std::cout
      << "Usage: " << program_name
      << " [options] input_file1 [input_file2 ...]\n"
      << "\nGeneral Options:\n"
      << "  --config FILE                YAML config file\n"
      << "  -o, --output FILE           Output file name (default: "
         "merged_timeframes.edm4hep.root)\n"
      << "  -n, --nevents N             Maximum number of timeframes to "
         "generate (default: 100)\n"
      << "  -d, --duration TIME         Timeframe duration in ns (default: "
         "20.0)\n"
      << "  -p, --bunch-period PERIOD   Bunch crossing period in ns (default: "
         "10.152)\n"
      << "  -g, --global-phase PHASE    Global phase adjustment in fraction of "
         "a crossing period (default: 0.5)\n"
      << "  -r, --crossings-per-rev N   Number of crossings per revolution "
         "(default: 1260)\n"
      << "  -a, --abort-gap N           Number of empty crossings at the end "
         "(default: 100)\n"
      << "  -l, --filled-crossings N    Fill every Nth crossing (default: 1)\n"
      << "  --random-seed SEED          Random number generator seed (default: "
         "0, use random_device)\n"
      << "  --writer BACKEND            Output writer: 'root' (TTree, "
         "default)\n"
      << "  -h, --help                  Show this help message\n"
      << "  -v, --version               Show version information\n"
      << "\nDefault Source Options (backward compatibility):\n"
      << "  -f, --frequency FREQ        Mean event frequency (events/ns) "
         "(default: 1.0)\n"
      << "  -b, --use-bunch-crossing    Enable bunch crossing logic\n"
      << "  -s, --static-events         Use static number of events per "
         "timeframe\n"
      << "  -e, --events-per-frame N    Static events per timeframe (default: "
         "1)\n"
      << "  --beam-attachment           Enable beam attachment with Gaussian "
         "smearing\n"
      << "  --beam-speed SPEED          Beam speed in mm/ns (default: "
         "299.792458)\n"
      << "  --beam-spread SPREAD        Beam spread for Gaussian smearing "
         "(default: 0.0)\n"
      << "  --status-offset OFFSET      Generator status offset (default: 0)\n"
      << "\nSource-Specific Options:\n"
      << "  --source:NAME               Create or select source named NAME\n"
      << "  --source:NAME:input_files FILE1,FILE2\n"
      << "                              Input files for source "
         "(comma-separated)\n"
      << "  --source:NAME:skip N\n"
      << "                              Skip N events from source files\n"
      << "  --source:NAME:frequency FREQ\n"
      << "                              Mean event frequency for source\n"
      << "  --source:NAME:static_events BOOL\n"
      << "                              Use static events (true/false)\n"
      << "  --source:NAME:events_per_frame N\n"
      << "                              Static events per timeframe\n"
      << "  --source:NAME:bunch_crossing BOOL\n"
      << "                              Enable bunch crossing (true/false)\n"
      << "  --source:NAME:beam_attachment BOOL\n"
      << "                              Enable beam attachment (true/false)\n"
      << "  --source:NAME:beam_speed SPEED\n"
      << "                              Beam speed in mm/ns\n"
      << "  --source:NAME:beam_spread SPREAD\n"
      << "                              Beam spread for Gaussian smearing\n"
      << "  --source:NAME:status_offset OFFSET\n"
      << "                              Generator status offset\n"
      << "  --source:NAME:keep_weight BOOL\n"
      << "                              Keep event weights (true/false)\n"
      << "  --source:NAME:repeat_on_eof BOOL\n"
      << "                              Repeat source when EOF reached "
         "(true/false)\n"
      << "\nExamples:\n"
      << "  # Create signal source with specific files and frequency\n"
      << "  " << program_name
      << " --source:signal:input_files "
         "signal1.edm4hep.root,signal2.edm4hep.root --source:signal:frequency "
         "0.5\n"
      << "  # Create background source with static events\n"
      << "  " << program_name
      << " --source:bg:input_files bg.edm4hep.root --source:bg:static_events "
         "true --source:bg:events_per_frame 2\n";
}

bool CommandLineParser::parseBool(const std::string &option,
                                  const std::string &value) {
  std::string lower_value = value;
  std::transform(lower_value.begin(), lower_value.end(), lower_value.begin(),
                 ::tolower);
  if (lower_value == "true" || lower_value == "1" || lower_value == "yes" ||
      lower_value == "on") {
    return true;
  }
  if (lower_value == "false" || lower_value == "0" || lower_value == "no" ||
      lower_value == "off") {
    return false;
  }
  throwBadValue(option, value, "true or false (or 1/0, yes/no, on/off)",
                value.empty() ? "value is empty" : "");
}

std::vector<std::string>
CommandLineParser::splitCommaSeparated(const std::string &value) {
  std::vector<std::string> result;
  std::stringstream ss(value);
  std::string item;
  while (std::getline(ss, item, ',')) {
    if (!item.empty()) {
      result.push_back(item);
    }
  }
  return result;
}

std::vector<std::string> CommandLineParser::expandGlobPatterns(
    const std::vector<std::string> &patterns) {
  std::vector<std::string> expanded_files;
  for (const auto &pattern : patterns) {
    glob_t glob_result{};
    int ret = glob(pattern.c_str(), GLOB_TILDE, nullptr, &glob_result);

    if (ret == 0) {
      // matched files
      for (size_t i = 0; i < glob_result.gl_pathc; ++i) {
        expanded_files.emplace_back(glob_result.gl_pathv[i]);
      }
    } else if (ret == GLOB_NOMATCH) {
      bool has_wildcard = pattern.find_first_of("*?[") != std::string::npos;

      if (has_wildcard) {
        std::cerr << "Warning: No files matched wildcard pattern: " << pattern
                  << std::endl;
      } else {
        // treat as literal filename (local or XRootD)
        expanded_files.emplace_back(pattern);
      }
    } else {
      std::cerr << "Error: glob() failed for pattern: " << pattern << std::endl;
    }

    globfree(&glob_result);
  }
  return expanded_files;
}

SourceConfig *
CommandLineParser::findOrCreateSource(std::vector<SourceConfig> &sources,
                                      const std::string &name) {
  for (auto &source : sources) {
    if (source.name == name) {
      return &source;
    }
  }
  // Create new source
  SourceConfig new_source;
  new_source.name = name;
  sources.push_back(new_source);
  return &sources.back();
}

void CommandLineParser::handleSourceOption(std::vector<SourceConfig> &sources,
                                           const std::string &option,
                                           const std::string *value_ptr,
                                           const std::string &next_arg) {
  // Expected format: --source:name or --source:name:property
  const std::string rest = option.substr(std::string("--source:").size());
  const size_t second_colon = rest.find(':');
  const std::string source_name = rest.substr(0, second_colon);
  if (source_name.empty()) {
    throw std::runtime_error("missing source name in option '" + option +
                             "': expected --source:NAME:PROPERTY VALUE");
  }

  // Handle --source:name (create source)
  if (second_colon == std::string::npos) {
    findOrCreateSource(sources, source_name);
    return;
  }

  // Handle --source:name:property
  const std::string property = rest.substr(second_colon + 1);
  static const std::string known = std::string(", ") + kSourceProperties + ",";
  if (property.empty() ||
      known.find(", " + property + ",") == std::string::npos) {
    throw std::runtime_error("unknown source property '" + property +
                             "' in option '" + option +
                             "': valid properties are " + kSourceProperties);
  }

  if (value_ptr == nullptr) {
    std::string message = "missing value for " + option;
    if (!next_arg.empty()) {
      message += " (it is followed by '" + next_arg + "')";
    }
    throw std::runtime_error(message);
  }
  const std::string &value = *value_ptr;

  SourceConfig *source = findOrCreateSource(sources, source_name);

  if (property == "input_files") {
    std::vector<std::string> files = splitCommaSeparated(value);
    source->input_files = expandGlobPatterns(files);
  } else if (property == "skip") {
    source->skip = parseNumber<long long>(option, value, Range::NonNegative);
  } else if (property == "frequency") {
    source->mean_event_frequency =
        parseNumber<float>(option, value, Range::NonNegative);
  } else if (property == "static_events") {
    source->static_number_of_events = parseBool(option, value);
  } else if (property == "events_per_frame") {
    source->static_events_per_timeframe = parseNumber<size_t>(option, value);
  } else if (property == "bunch_crossing") {
    source->use_bunch_crossing = parseBool(option, value);
  } else if (property == "beam_attachment") {
    source->attach_to_beam = parseBool(option, value);
  } else if (property == "beam_speed") {
    source->beam_speed = parseNumber<float>(option, value);
  } else if (property == "beam_spread") {
    source->beam_spread = parseNumber<float>(option, value, Range::NonNegative);
  } else if (property == "status_offset") {
    source->generator_status_offset = parseNumber<int32_t>(option, value);
  } else if (property == "keep_weight") {
    source->keep_weight = parseBool(option, value);
  } else if (property == "already_merged") {
    source->already_merged = parseBool(option, value);
  } else if (property == "tree_name") {
    source->tree_name = value;
  } else if (property == "beam_angle") {
    source->beam_angle = parseNumber<float>(option, value);
  } else if (property == "repeat_on_eof") {
    source->repeat_on_eof = parseBool(option, value);
  }
}

void CommandLineParser::loadYAMLConfig(const std::string &config_file,
                                       MergerConfig &config) {
  YAML::Node yaml;
  try {
    yaml = YAML::LoadFile(config_file);
  } catch (const YAML::BadFile &) {
    throw std::runtime_error("cannot read config file '" + config_file + "'");
  } catch (const YAML::Exception &e) {
    throw std::runtime_error("cannot parse config file '" + config_file +
                             "': " + e.what());
  }

  if (!yaml.IsMap() && !yaml.IsNull()) {
    throw std::runtime_error("config file '" + config_file +
                             "' must contain a map of settings");
  }

  const std::string context = "in " + config_file;
  readYAML(yaml, "output_file", context, config.output_file);
  readYAML(yaml, "max_events", context, config.max_events);
  readYAML(yaml, "timeframe_duration", context, config.timeframe_duration,
           Range::Positive);
  readYAML(yaml, "bunch_crossing_period", context, config.bunch_crossing_period,
           Range::Positive);
  readYAML(yaml, "global_phase", context, config.global_phase);
  readYAML(yaml, "crossings_per_rev", context, config.crossings_per_rev,
           Range::Positive);
  readYAML(yaml, "abort_gap", context, config.abort_gap);
  readYAML(yaml, "filled_crossings", context, config.filled_crossings,
           Range::Positive);
  readYAML(yaml, "random_seed", context, config.random_seed);
  readYAML(yaml, "introduce_offsets", context, config.introduce_offsets);

  if (yaml["writer"]) {
    readYAML(yaml, "writer", context, config.writer);
    if (config.writer != "root") {
      throw std::runtime_error("Invalid writer value in YAML config: '" +
                               config.writer + "'. Must be 'root'.");
    }
  }

  if (yaml["sources"]) {
    config.sources.clear();
    // Either a list of sources with a 'name' field, or a dictionary of sources
    // with the name as key. Both preserve the order in the file.
    const YAML::Node sources_yaml = yaml["sources"];
    if (!sources_yaml.IsSequence() && !sources_yaml.IsMap() &&
        !sources_yaml.IsNull()) {
      throw std::runtime_error("'sources' in " + config_file +
                               " must be a list or a dictionary of sources");
    }
    const bool keyed_by_name = sources_yaml.IsMap();
    std::set<std::string> source_names;
    for (const auto &entry : sources_yaml) {
      const YAML::Node source_yaml = keyed_by_name ? entry.second : entry;
      SourceConfig source;
      if (keyed_by_name)
        source.name = entry.first.as<std::string>();
      // How error messages refer to this source
      std::string label =
          (keyed_by_name
               ? "source '" + source.name + "'"
               : "source #" + std::to_string(config.sources.size() + 1)) +
          " in " + config_file;
      if (!source_yaml.IsMap() && !source_yaml.IsNull()) {
        throw std::runtime_error(label + " must be a dictionary of settings");
      }
      if (source_yaml["name"]) {
        std::string name;
        readYAML(source_yaml, "name", "of " + label, name);
        if (keyed_by_name && name != source.name) {
          throw std::runtime_error(label + " has a different 'name': '" + name +
                                   "'");
        }
        source.name = name;
        label = "source '" + name + "' in " + config_file;
      }
      if (!source_names.insert(source.name).second) {
        throw std::runtime_error("duplicate source name '" + source.name +
                                 "' in " + config_file +
                                 ": source names must be unique (a source "
                                 "without 'name' is called '" +
                                 SourceConfig{}.name + "')");
      }
      const std::string source_context = "of " + label;
      if (source_yaml["input_files"]) {
        for (const auto &f : source_yaml["input_files"]) {
          std::string pattern;
          try {
            pattern = f.as<std::string>();
          } catch (const YAML::Exception &) {
            throwBadValue("'input_files' " + source_context + " line " +
                              std::to_string(f.Mark().line + 1),
                          yamlText(f), "a file name");
          }
          std::vector<std::string> expanded_files =
              expandGlobPatterns({pattern});
          source.input_files.insert(source.input_files.end(),
                                    expanded_files.begin(),
                                    expanded_files.end());
        }
      }
      readYAML(source_yaml, "skip", source_context, source.skip,
               Range::NonNegative);
      readYAML(source_yaml, "already_merged", source_context,
               source.already_merged);
      readYAML(source_yaml, "static_number_of_events", source_context,
               source.static_number_of_events);
      readYAML(source_yaml, "static_events_per_timeframe", source_context,
               source.static_events_per_timeframe);
      readYAML(source_yaml, "mean_event_frequency", source_context,
               source.mean_event_frequency, Range::NonNegative);
      readYAML(source_yaml, "use_bunch_crossing", source_context,
               source.use_bunch_crossing);
      readYAML(source_yaml, "attach_to_beam", source_context,
               source.attach_to_beam);
      readYAML(source_yaml, "beam_angle", source_context, source.beam_angle);
      readYAML(source_yaml, "beam_speed", source_context, source.beam_speed);
      readYAML(source_yaml, "beam_spread", source_context, source.beam_spread,
               Range::NonNegative);
      readYAML(source_yaml, "generator_status_offset", source_context,
               source.generator_status_offset);
      readYAML(source_yaml, "keep_weight", source_context, source.keep_weight);
      readYAML(source_yaml, "repeat_on_eof", source_context,
               source.repeat_on_eof);
      config.sources.push_back(source);
    }
  }
}

void CommandLineParser::mergeCliSources(
    MergerConfig &config, const std::vector<SourceConfig> &cli_sources) {
  // CLI sources can override YAML sources with the same name
  for (const auto &cli_source : cli_sources) {
    bool found = false;
    for (auto &existing_source : config.sources) {
      if (existing_source.name == cli_source.name) {
        // Override YAML source with CLI values (only non-default values)
        if (!cli_source.input_files.empty()) {
          existing_source.input_files = cli_source.input_files;
        }
        if (cli_source.mean_event_frequency != 1.0f) {
          existing_source.mean_event_frequency =
              cli_source.mean_event_frequency;
        }
        if (cli_source.static_number_of_events) {
          existing_source.static_number_of_events =
              cli_source.static_number_of_events;
        }
        if (cli_source.static_events_per_timeframe != 1) {
          existing_source.static_events_per_timeframe =
              cli_source.static_events_per_timeframe;
        }
        if (cli_source.use_bunch_crossing) {
          existing_source.use_bunch_crossing = cli_source.use_bunch_crossing;
        }
        if (cli_source.attach_to_beam) {
          existing_source.attach_to_beam = cli_source.attach_to_beam;
        }
        if (cli_source.beam_speed != 299.792458f) {
          existing_source.beam_speed = cli_source.beam_speed;
        }
        if (cli_source.beam_spread != 0.0f) {
          existing_source.beam_spread = cli_source.beam_spread;
        }
        if (cli_source.generator_status_offset != 0) {
          existing_source.generator_status_offset =
              cli_source.generator_status_offset;
        }
        if (cli_source.keep_weight) {
          existing_source.keep_weight = cli_source.keep_weight;
        }
        if (cli_source.skip != 0) {
          existing_source.skip = cli_source.skip;
        }
        if (cli_source.already_merged) {
          existing_source.already_merged = cli_source.already_merged;
        }
        if (cli_source.tree_name != "events") {
          existing_source.tree_name = cli_source.tree_name;
        }
        if (cli_source.beam_angle != 0.0f) {
          existing_source.beam_angle = cli_source.beam_angle;
        }
        if (cli_source.repeat_on_eof) {
          existing_source.repeat_on_eof = cli_source.repeat_on_eof;
        }
        found = true;
        break;
      }
    }
    if (!found) {
      // Add new CLI source
      config.sources.push_back(cli_source);
    }
  }
}

void CommandLineParser::validateConfiguration(MergerConfig &config) {
  // Remove sources with no input files and warn about them
  auto it = config.sources.begin();
  while (it != config.sources.end()) {
    if (it->input_files.empty()) {
      std::cerr
          << "Warning: Source '" << it->name
          << "' has no input files specified - removing from configuration"
          << std::endl;
      it = config.sources.erase(it);
    } else {
      ++it;
    }
  }

  // After cleanup, ensure we have at least one valid source
  if (config.sources.empty()) {
    throw std::runtime_error("No valid sources with input files specified");
  }

  const std::string bunch_error = "Invalid bunch structure configuration: ";
  if (config.crossings_per_rev == 0) {
    throw std::runtime_error(bunch_error +
                             "crossings per revolution must be at least 1");
  }
  if (config.abort_gap >= config.crossings_per_rev) {
    throw std::runtime_error(
        bunch_error + "abort gap (" + std::to_string(config.abort_gap) +
        ") must be smaller than the crossings per revolution (" +
        std::to_string(config.crossings_per_rev) + ")");
  }
  if (config.filled_crossings == 0) {
    throw std::runtime_error(bunch_error +
                             "filled crossings must be at least 1");
  }
  if (!(config.bunch_crossing_period > 0.0f)) {
    throw std::runtime_error(bunch_error + "bunch crossing period (" +
                             std::to_string(config.bunch_crossing_period) +
                             " ns) must be positive");
  }
  if (!(config.timeframe_duration >= config.bunch_crossing_period)) {
    throw std::runtime_error(
        bunch_error + "timeframe duration (" +
        std::to_string(config.timeframe_duration) +
        " ns) must be at least the bunch crossing period (" +
        std::to_string(config.bunch_crossing_period) + " ns)");
  }

  const size_t filled_region = config.crossings_per_rev - config.abort_gap;
  config.bunch_pattern.assign(config.crossings_per_rev, false);
  size_t filled_spacing = 0;
  for (size_t crossing = 0; crossing < filled_region; ++crossing) {
    if (++filled_spacing == config.filled_crossings) {
      filled_spacing = 0;
      config.bunch_pattern[crossing] = true;
    }
  }

  if (std::none_of(config.bunch_pattern.begin(), config.bunch_pattern.end(),
                   [](bool filled) { return filled; })) {
    throw std::runtime_error(
        "Invalid bunch structure configuration: bunch pattern has no "
        "valid crossings");
  }
}

void CommandLineParser::printConfiguration(const MergerConfig &config) {
  std::cout << "=== Timeframe Merger Configuration ===" << std::endl;
  std::cout << "Sources: " << config.sources.size() << std::endl;
  for (size_t i = 0; i < config.sources.size(); ++i) {
    const auto &source = config.sources[i];
    std::cout << "Source " << i << " input files: ";
    for (const auto &file : source.input_files) {
      std::cout << file << " ";
    }
    std::cout << std::endl;
    std::cout << "  Name: " << source.name << std::endl;
    std::cout << "  Events skipped: " << source.skip << std::endl;
    std::cout << "  Static number of events: "
              << (source.static_number_of_events ? "true" : "false")
              << std::endl;
    std::cout << "  Events per timeframe: "
              << source.static_events_per_timeframe << std::endl;
    std::cout << "  Mean event frequency: " << source.mean_event_frequency
              << " events/ns" << std::endl;
    std::cout << "  Use bunch crossing: "
              << (source.use_bunch_crossing ? "true" : "false") << std::endl;
    std::cout << "  Beam attachment: "
              << (source.attach_to_beam ? "true" : "false") << std::endl;
    std::cout << "  Beam speed: " << source.beam_speed << " mm/ns" << std::endl;
    std::cout << "  Beam spread: " << source.beam_spread << std::endl;
    std::cout << "  Generator status offset: " << source.generator_status_offset
              << std::endl;
    std::cout << "  Keep weight: " << (source.keep_weight ? "true" : "false")
              << std::endl;
    std::cout << "  Repeat on EOF: "
              << (source.repeat_on_eof ? "true" : "false") << std::endl;
  }
  std::cout << "Output file: " << config.output_file << std::endl;
  std::cout << "Max events: " << config.max_events << std::endl;
  std::cout << "Timeframe duration: " << config.timeframe_duration << " ns"
            << std::endl;
  std::cout << "Bunch crossing period: " << config.bunch_crossing_period
            << " ns" << std::endl;
  std::cout << "Crossing global phase: " << config.global_phase << std::endl;
  std::cout << "Crossings per revolution: " << config.crossings_per_rev
            << std::endl;
  std::cout << "Abort gap: " << config.abort_gap << " crossings" << std::endl;
  std::cout << "Filled crossings: " << config.filled_crossings << std::endl;
  std::cout << "Random seed: " << config.random_seed
            << (config.random_seed == 0 ? " (using random_device)" : "")
            << std::endl;
  std::cout << "Introduce offsets: "
            << (config.introduce_offsets ? "true" : "false") << std::endl;
  std::cout << "Writer backend: " << config.writer << std::endl;
  std::cout << "================================================" << std::endl;
}

MergerConfig CommandLineParser::parse(int argc, char *argv[]) {
  MergerConfig config;
  SourceConfig default_source; // Default source config
  std::string config_file = "";
  std::vector<SourceConfig> cli_sources; // Sources defined via CLI

  // First pass: extract source-specific options and process them separately
  std::vector<char *> remaining_args;
  remaining_args.push_back(argv[0]); // program name

  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];

    if (arg.find("--source:") == 0) {
      // Handle source-specific option
      std::string value = "";
      bool has_value = false;
      const std::string next_arg = (i + 1 < argc) ? argv[i + 1] : "";

      if (i + 1 < argc && !looksLikeOption(argv[i + 1])) {
        value = argv[i + 1];
        has_value = true;
        i++; // Skip the value argument
      }

      handleSourceOption(cli_sources, arg, has_value ? &value : nullptr,
                         has_value ? "" : next_arg);
    } else {
      // Regular argument - keep for standard processing
      remaining_args.push_back(argv[i]);
    }
  }

  // Update argc/argv for standard getopt processing
  int new_argc = remaining_args.size();
  char **new_argv = remaining_args.data();

  static struct option long_options[] = {
      {"config", required_argument, 0, 1004},
      {"output", required_argument, 0, 'o'},
      {"nevents", required_argument, 0, 'n'},
      {"duration", required_argument, 0, 'd'},
      {"frequency", required_argument, 0, 'f'},
      {"bunch-period", required_argument, 0, 'p'},
      {"global-phase", required_argument, 0, 'g'},
      {"crossings-per-rev", required_argument, 0, 'r'},
      {"abort-gap", required_argument, 0, 'a'},
      {"filled-crossings", required_argument, 0, 'l'},
      {"random-seed", required_argument, 0, 1005},
      {"use-bunch-crossing", no_argument, 0, 'b'},
      {"static-events", no_argument, 0, 's'},
      {"events-per-frame", required_argument, 0, 'e'},
      {"beam-attachment", no_argument, 0, 1000},
      {"beam-speed", required_argument, 0, 1001},
      {"beam-spread", required_argument, 0, 1002},
      {"status-offset", required_argument, 0, 1003},
      {"keep-weight", required_argument, 0, 1006},
      {"writer", required_argument, 0, 1008},
      {"help", no_argument, 0, 'h'},
      {"version", no_argument, 0, 'v'},
      {0, 0, 0, 0}};

  // Name of an option as shown in error messages, e.g. "-d/--duration"
  auto optionName = [](int code) {
    std::string name;
    if (code > 0 && code < 256) {
      name = std::string("-") + static_cast<char>(code);
    }
    for (const struct option *o = long_options; o->name != nullptr; ++o) {
      if (o->val == code) {
        name += (name.empty() ? "--" : "/--") + std::string(o->name);
      }
    }
    return name;
  };

  int opt;
  int option_index = 0;
  opterr = 0; // errors are reported below, naming the option

  // The leading ':' makes getopt return ':' for a missing option argument
  while ((opt = getopt_long(new_argc, new_argv, ":o:n:d:f:p:g:r:a:l:bse:hv",
                            long_options, &option_index)) != -1) {
    const std::string name = optionName(opt);
    switch (opt) {
    case 1004:
      config_file = optarg;
      break;
    case 'o':
      config.output_file = optarg;
      break;
    case 'n':
      config.max_events = parseNumber<size_t>(name, optarg);
      break;
    case 'd':
      config.timeframe_duration =
          parseNumber<float>(name, optarg, Range::Positive);
      break;
    case 'f':
      default_source.mean_event_frequency =
          parseNumber<float>(name, optarg, Range::NonNegative);
      break;
    case 'p':
      config.bunch_crossing_period =
          parseNumber<float>(name, optarg, Range::Positive);
      break;
    case 'g':
      config.global_phase = parseNumber<float>(name, optarg);
      break;
    case 'r':
      config.crossings_per_rev =
          parseNumber<size_t>(name, optarg, Range::Positive);
      break;
    case 'a':
      config.abort_gap = parseNumber<size_t>(name, optarg);
      break;
    case 'l':
      config.filled_crossings =
          parseNumber<size_t>(name, optarg, Range::Positive);
      break;
    case 'b':
      default_source.use_bunch_crossing = true;
      break;
    case 's':
      default_source.static_number_of_events = true;
      break;
    case 'e':
      default_source.static_events_per_timeframe =
          parseNumber<size_t>(name, optarg);
      break;
    case 1000:
      default_source.attach_to_beam = true;
      break;
    case 1001:
      default_source.beam_speed = parseNumber<float>(name, optarg);
      break;
    case 1002:
      default_source.beam_spread =
          parseNumber<float>(name, optarg, Range::NonNegative);
      break;
    case 1003:
      default_source.generator_status_offset =
          parseNumber<int32_t>(name, optarg);
      break;
    case 1006:
      default_source.keep_weight = parseBool(name, optarg);
      break;
    case 1005:
      config.random_seed = parseNumber<unsigned int>(name, optarg);
      break;
    case 1008:
      config.writer = optarg;
      if (config.writer != "root") {
        throw std::runtime_error("Invalid --writer value: '" + config.writer +
                                 "'. Must be 'root'.");
      }
      break;
    case 'h':
      printUsage(new_argv[0]);
      std::exit(0);
    case 'v':
      std::cout << "TimeframeBuilder version: " << TIMEFRAME_BUILDER_VERSION_STR
                << std::endl;
      std::exit(0);
    case ':':
      throw std::runtime_error("missing value for " + optionName(optopt) +
                               " (use --help for usage)");
    default: {
      // Unknown short options are reported in optopt; for unknown or
      // ambiguous long options the offending argument is the previous one
      std::string bad = new_argv[optind - 1];
      if (bad.rfind("--", 0) != 0 && optopt > 0 && optopt < 256) {
        bad = std::string("-") + static_cast<char>(optopt);
      }
      throw std::runtime_error("unknown or ambiguous option, or unexpected "
                               "value for an option without one: '" +
                               bad + "' (use --help for usage)");
    }
    }
  }

  // If config_file specified, parse YAML
  if (!config_file.empty()) {
    loadYAMLConfig(config_file, config);
  }

  // Merge CLI sources with existing config sources
  mergeCliSources(config, cli_sources);

  // Positional input files form a default source of their own, so its name must
  // not be in use already
  for (int i = optind; i < new_argc; i++) {
    default_source.input_files.push_back(new_argv[i]);
  }

  if (!default_source.input_files.empty() &&
      std::any_of(config.sources.begin(), config.sources.end(),
                  [&](const SourceConfig &source) {
                    return source.name == default_source.name;
                  })) {
    throw std::runtime_error(
        "duplicate source name '" + default_source.name +
        "': input files without --source:NAME:input_files form a source named "
        "'" +
        default_source.name + "', which is already defined");
  }

  // If we have command-line files or no sources from any method, add default
  // source
  if (!default_source.input_files.empty() ||
      (config.sources.empty() && cli_sources.empty())) {
    config.sources.push_back(default_source);
  }

  // Validate configuration
  validateConfiguration(config);

  // Print configuration
  printConfiguration(config);

  return config;
}
