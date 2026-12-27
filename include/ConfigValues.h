#pragma once

#include <string>
#include <vector>
#include <yaml-cpp/yaml.h>

/**
 * Conversion of command-line and YAML text to configuration values.
 *
 * All functions throw std::runtime_error for a value that cannot be used, with
 * a message that names the option or key, quotes the value, and says what was
 * expected.
 */
namespace config_values {

// Additional constraint on a numeric value
enum class Range { Any, NonNegative, Positive };

/**
 * Convert a whole string to a number. Unlike std::stof and friends this rejects
 * trailing characters ("12abc") and negative values for unsigned types.
 * Instantiated in ConfigValues.cc for the types used in the configuration.
 * @param where Option the value belongs to, for error messages
 * @param text Text to convert
 * @param range Constraint on the value
 */
template <typename T>
T parseNumber(const std::string &where, const std::string &text,
              Range range = Range::Any);

/**
 * Convert "true", "1", "yes", "on" and "false", "0", "no", "off"
 * (case-insensitively) to a boolean
 * @param where Option the value belongs to, for error messages
 * @param text Text to convert
 */
bool parseBool(const std::string &where, const std::string &text);

/**
 * Split comma-separated values, skipping empty ones
 */
std::vector<std::string> splitCommaSeparated(const std::string &text);

/**
 * Expand glob patterns in file paths (e.g., "*.root"). A path without wildcards
 * is kept as is, since it may be remote (XRootD). A pattern without matches
 * gives a warning.
 */
std::vector<std::string>
expandGlobPatterns(const std::vector<std::string> &patterns);

/**
 * Read parent[key] into `out`, or leave `out` unchanged if the key is absent.
 * Instantiated in ConfigValues.cc for the types used in the configuration.
 * @param context Where the parent is, for error messages ("in config.yml")
 * @param range Constraint on a numeric value
 */
template <typename T>
void readYAML(const YAML::Node &parent, const std::string &key,
              const std::string &context, T &out, Range range = Range::Any);

/**
 * Read the list of file names parent[key] into `out`, expanding glob patterns,
 * or leave `out` unchanged if the key is absent
 * @param context Where the parent is, for error messages ("in config.yml")
 */
void readYAMLFiles(const YAML::Node &parent, const std::string &key,
                   const std::string &context, std::vector<std::string> &out);

} // namespace config_values
