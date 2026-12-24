#pragma once

#include "MergerConfig.h"
#include <string>
#include <vector>

/**
 * @class CommandLineParser
 * @brief Handles configuration and parameter parsing from command-line
 * arguments and YAML files
 */
class CommandLineParser {
public:
  /**
   * Parse command-line arguments and optional YAML configuration file
   * @param argc Number of command-line arguments
   * @param argv Command-line arguments array
   * @return Populated MergerConfig structure
   * @throws std::runtime_error if required parameters are missing
   */
  static MergerConfig parse(int argc, char *argv[]);

private:
  /**
   * Print usage information to console
   * @param program_name Name of the program
   */
  static void printUsage(const char *program_name);

  /**
   * Parse boolean values from strings (handles "true", "1", "yes", "on" and
   * "false", "0", "no", "off", case-insensitively)
   * @param option Name of the option the value belongs to, for error messages
   * @param value String representation of boolean
   * @return Boolean value
   * @throws std::runtime_error if the value is not a boolean
   */
  static bool parseBool(const std::string &option, const std::string &value);

  /**
   * Split comma-separated values into a vector
   * @param value Comma-separated string
   * @return Vector of individual values
   */
  static std::vector<std::string> splitCommaSeparated(const std::string &value);

  /**
   * Expand glob patterns in file paths (e.g., "*.root") to actual file lists
   * @param patterns Vector of glob patterns
   * @return Vector of expanded file paths
   */
  static std::vector<std::string>
  expandGlobPatterns(const std::vector<std::string> &patterns);

  /**
   * Find or create a source configuration by name
   * @param sources Vector of source configurations
   * @param name Name of the source
   * @return Pointer to the source configuration
   */
  static SourceConfig *findOrCreateSource(std::vector<SourceConfig> &sources,
                                          const std::string &name);

  /**
   * Handle source-specific command-line options
   * @param sources Vector of source configurations
   * @param option Option as given (format: --source:name:property)
   * @param value Option value, or nullptr if no value was given
   * @param next_arg Argument following the option when no value was given
   * @throws std::runtime_error if the option or its value is invalid
   */
  static void handleSourceOption(std::vector<SourceConfig> &sources,
                                 const std::string &option,
                                 const std::string *value,
                                 const std::string &next_arg);

  /**
   * Load configuration from YAML file
   * The sources can be a list (with 'name' fields) or a dictionary (with the
   * names as keys). Source names must be unique.
   * @param config_file Path to YAML configuration file
   * @param config MergerConfig to populate
   * @throws std::runtime_error if the sources are malformed or share a name
   */
  static void loadYAMLConfig(const std::string &config_file,
                             MergerConfig &config);

  /**
   * Merge CLI-specified sources with YAML-loaded sources
   * CLI sources can override YAML sources with the same name
   * @param config MergerConfig to merge into
   * @param cli_sources Sources specified on command line
   */
  static void mergeCliSources(MergerConfig &config,
                              const std::vector<SourceConfig> &cli_sources);

  /**
   * Validate the final configuration has required input files
   * Removes sources with no input files and warns about them
   * @param config MergerConfig to validate (modified in place)
   * @throws std::runtime_error if no valid sources remain
   */
  static void validateConfiguration(MergerConfig &config);

  /**
   * Print the parsed configuration to console
   * @param config MergerConfig to print
   */
  static void printConfiguration(const MergerConfig &config);
};
