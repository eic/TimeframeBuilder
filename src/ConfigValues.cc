#include "ConfigValues.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <glob.h>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace config_values {

namespace {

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

// Location of parent[key] = node for use in error messages. The position of an
// empty value is where the next token starts, which would be misleading.
std::string yamlWhere(const std::string &key, const std::string &context,
                      const YAML::Node &node) {
  return "'" + key + "' " + context +
         (node.IsNull() ? "" : " line " + std::to_string(node.Mark().line + 1));
}

} // namespace

template <typename T>
T parseNumber(const std::string &where, const std::string &text, Range range) {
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

bool parseBool(const std::string &where, const std::string &text) {
  std::string lower_value = text;
  std::transform(lower_value.begin(), lower_value.end(), lower_value.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  if (lower_value == "true" || lower_value == "1" || lower_value == "yes" ||
      lower_value == "on") {
    return true;
  }
  if (lower_value == "false" || lower_value == "0" || lower_value == "no" ||
      lower_value == "off") {
    return false;
  }
  throwBadValue(where, text, "true or false (or 1/0, yes/no, on/off)",
                text.empty() ? "value is empty" : "");
}

std::vector<std::string> splitCommaSeparated(const std::string &text) {
  std::vector<std::string> result;
  std::stringstream ss(text);
  std::string item;
  while (std::getline(ss, item, ',')) {
    if (!item.empty()) {
      result.push_back(item);
    }
  }
  return result;
}

std::vector<std::string>
expandGlobPatterns(const std::vector<std::string> &patterns) {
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
      globfree(&glob_result);
      throw std::runtime_error("cannot expand file pattern '" + pattern + "'");
    }

    globfree(&glob_result);
  }
  return expanded_files;
}

template <typename T>
void readYAML(const YAML::Node &parent, const std::string &key,
              const std::string &context, T &out, Range range) {
  const YAML::Node node = parent[key];
  if (!node) {
    return;
  }
  const std::string where = yamlWhere(key, context, node);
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

void readYAMLFiles(const YAML::Node &parent, const std::string &key,
                   const std::string &context, std::vector<std::string> &out) {
  const YAML::Node node = parent[key];
  if (!node) {
    return;
  }
  if (!node.IsSequence() && !node.IsNull()) {
    throwBadValue(yamlWhere(key, context, node), yamlText(node),
                  "a list of file names");
  }
  std::vector<std::string> patterns;
  for (const auto &file : node) {
    if (!file.IsScalar()) {
      throwBadValue(yamlWhere(key, context, file), yamlText(file),
                    "a file name");
    }
    patterns.push_back(file.Scalar());
  }
  out = expandGlobPatterns(patterns);
}

// The types used in MergerConfig and SourceConfig
template float parseNumber(const std::string &, const std::string &, Range);
template int parseNumber(const std::string &, const std::string &, Range);
template long long parseNumber(const std::string &, const std::string &, Range);
template unsigned int parseNumber(const std::string &, const std::string &,
                                  Range);
template size_t parseNumber(const std::string &, const std::string &, Range);

template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, bool &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, std::string &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, float &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, int &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, long long &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, unsigned int &, Range);
template void readYAML(const YAML::Node &, const std::string &,
                       const std::string &, size_t &, Range);

} // namespace config_values
