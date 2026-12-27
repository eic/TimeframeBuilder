#pragma once

#include "MergerConfig.h"
#include <optional>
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
   * Find or create a source configuration by name
   * @param sources Vector of source configurations
   * @param name Name of the source
   * @return Pointer to the source configuration
   */
  static SourceConfig *findOrCreateSource(std::vector<SourceConfig> &sources,
                                          const std::string &name);

  /// A --source:NAME[:PROPERTY] option as given on the command line
  struct SourceOption {
    std::string option;
    std::optional<std::string> value;
    std::string next_arg; ///< Argument that follows if there is no value
  };

  /**
   * Apply a source-specific command-line option, overriding any earlier value
   * @param sources Vector of source configurations
   * @param source_option Option to apply
   * @throws std::runtime_error if the option or its value is invalid
   */
  static void applySourceOption(std::vector<SourceConfig> &sources,
                                const SourceOption &source_option);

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
