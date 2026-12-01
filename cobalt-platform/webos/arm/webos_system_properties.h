#ifndef STARBOARD_WEBOS_ARM_WEBOS_SYSTEM_PROPERTIES_H_
#define STARBOARD_WEBOS_ARM_WEBOS_SYSTEM_PROPERTIES_H_

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace starboard {
namespace shared {
namespace webos {

struct WebOsSystemIdentity {
  std::string brand_name;
  std::string system_integrator_name;
  std::string platform_name;
  std::string model_name;
  std::string chipset_model_number;
  std::string firmware_version;
  std::string friendly_name;
  std::string model_year;
};

namespace detail {

inline bool IsPrintableAscii(unsigned char ch) {
  return ch >= 0x20 && ch <= 0x7E;
}

inline std::string SanitizePropertyValue(const std::string& input) {
  size_t begin = 0;
  while (begin < input.size() &&
         std::isspace(static_cast<unsigned char>(input[begin]))) {
    ++begin;
  }
  size_t end = input.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(input[end - 1]))) {
    --end;
  }
  std::string out;
  out.reserve(end - begin);
  for (size_t i = begin; i < end; ++i) {
    const unsigned char ch = static_cast<unsigned char>(input[i]);
    if (IsPrintableAscii(ch)) {
      out.push_back(static_cast<char>(ch));
    }
  }
  return out;
}

inline bool ReadJsonStringToken(const std::string& json,
                                size_t quote_pos,
                                std::string* out,
                                size_t* next_pos) {
  if (quote_pos >= json.size() || json[quote_pos] != '"') {
    return false;
  }
  std::string result;
  size_t i = quote_pos + 1;
  while (i < json.size()) {
    const char ch = json[i];
    if (ch == '\\') {
      if (i + 1 >= json.size()) {
        return false;
      }
      const char esc = json[i + 1];
      switch (esc) {
        case '"':
        case '\\':
        case '/':
          result.push_back(esc);
          break;
        case 't':
          result.push_back(' ');
          break;
        default:
          // Ignore control/unicode escape sequences for simple metadata fields.
          break;
      }
      i += 2;
      continue;
    }
    if (ch == '"') {
      if (out) {
        *out = result;
      }
      if (next_pos) {
        *next_pos = i + 1;
      }
      return true;
    }
    result.push_back(ch);
    ++i;
  }
  return false;
}

inline std::string DeriveModelYearFromHardwareId(
    const std::string& hardware_id) {
  // LG OTA/hardware IDs embed a 2-digit model year, e.g. HE_DTV_W21O_AFABATAA
  // or HE_DTV_C22M_AFABATAA.
  for (size_t i = 0; i + 4 <= hardware_id.size(); ++i) {
    if (hardware_id[i] == '_' &&
        (hardware_id[i + 1] == 'W' || hardware_id[i + 1] == 'C') &&
        std::isdigit(static_cast<unsigned char>(hardware_id[i + 2])) &&
        std::isdigit(static_cast<unsigned char>(hardware_id[i + 3]))) {
      const int yy =
          (hardware_id[i + 2] - '0') * 10 + (hardware_id[i + 3] - '0');
      if (yy >= 16 && yy <= 35) {
        return "20" + hardware_id.substr(i + 2, 2);
      }
    }
  }
  return std::string();
}

inline std::string DeriveModelYearFromWebOsRelease(
    const std::string& webos_release) {
  if (webos_release.empty() ||
      !std::isdigit(static_cast<unsigned char>(webos_release[0]))) {
    return std::string();
  }
  const int major = std::atoi(webos_release.c_str());
  switch (major) {
    case 4:
      return "2018";
    case 5:
      return "2020";
    case 6:
      return "2021";
    case 7:
      return "2022";
    case 8:
      return "2023";
    case 9:
      return "2024";
    case 10:
      return "2025";
    case 11:
      return "2026";
    default:
      return std::string();
  }
}

inline std::string ReadSmallFile(const char* path) {
  if (!path || path[0] == '\0') {
    return std::string();
  }
  FILE* file = std::fopen(path, "r");
  if (!file) {
    return std::string();
  }
  char buffer[16384];
  const size_t bytes_read = std::fread(buffer, 1, sizeof(buffer) - 1, file);
  std::fclose(file);
  buffer[bytes_read] = '\0';
  return std::string(buffer, bytes_read);
}

}  // namespace detail

// Extracts the string value for a JSON object key from flat nyx metadata files.
// Only matches keys followed by ':' and a quoted string value; keys embedded
// inside other string values are ignored.
inline bool ExtractJsonStringValue(const std::string& json,
                                   const char* key,
                                   std::string* out) {
  if (!key || key[0] == '\0' || !out) {
    return false;
  }
  size_t pos = 0;
  while (pos < json.size()) {
    if (json[pos] != '"') {
      ++pos;
      continue;
    }
    std::string token;
    size_t after_token = pos;
    if (!detail::ReadJsonStringToken(json, pos, &token, &after_token)) {
      return false;
    }
    pos = after_token;

    size_t scan = pos;
    while (scan < json.size() &&
           std::isspace(static_cast<unsigned char>(json[scan]))) {
      ++scan;
    }
    if (scan >= json.size() || json[scan] != ':') {
      continue;
    }
    ++scan;
    while (scan < json.size() &&
           std::isspace(static_cast<unsigned char>(json[scan]))) {
      ++scan;
    }
    if (token != key) {
      // Skip past a string value so its contents are never misread as a key.
      if (scan < json.size() && json[scan] == '"') {
        size_t after_val = scan;
        if (!detail::ReadJsonStringToken(json, scan, nullptr, &after_val)) {
          return false;
        }
        pos = after_val;
      }
      continue;
    }
    if (scan >= json.size() || json[scan] != '"') {
      return false;
    }
    std::string raw_value;
    if (!detail::ReadJsonStringToken(json, scan, &raw_value, nullptr)) {
      return false;
    }
    const std::string sanitized = detail::SanitizePropertyValue(raw_value);
    if (sanitized.empty()) {
      return false;
    }
    *out = sanitized;
    return true;
  }
  return false;
}

inline WebOsSystemIdentity ParseWebOsSystemIdentity(
    const std::string& device_info_json,
    const std::string& os_info_json) {
  WebOsSystemIdentity id;
  id.brand_name = "LG";
  id.system_integrator_name = "LG";
  id.friendly_name = "LG webOS TV";

  std::string webos_release;
  ExtractJsonStringValue(os_info_json, "webos_release", &webos_release);
  id.platform_name =
      webos_release.empty() ? "webOS.TV" : ("webOS.TV " + webos_release);

  std::string model;
  if (!ExtractJsonStringValue(device_info_json, "model_name", &model) &&
      !ExtractJsonStringValue(device_info_json, "product_id", &model) &&
      !ExtractJsonStringValue(device_info_json, "device_name", &model)) {
    model = "webOS_TV";
  }
  id.model_name = model;

  std::string hardware_id;
  ExtractJsonStringValue(device_info_json, "hardware_id", &hardware_id);

  std::string chipset;
  if (!ExtractJsonStringValue(device_info_json, "board_type", &chipset)) {
    chipset = hardware_id.empty() ? "webOS" : hardware_id;
  }
  id.chipset_model_number = chipset;

  std::string firmware;
  if (!ExtractJsonStringValue(os_info_json, "webos_manufacturing_version",
                              &firmware)) {
    firmware = webos_release.empty() ? "0.0.0" : webos_release;
  }
  id.firmware_version = firmware;

  std::string year = detail::DeriveModelYearFromHardwareId(hardware_id);
  if (year.empty()) {
    year = detail::DeriveModelYearFromWebOsRelease(webos_release);
  }
  id.model_year = year.empty() ? "2022" : year;

  return id;
}

inline WebOsSystemIdentity LoadWebOsSystemIdentityFromPaths(
    const char* device_info_path,
    const char* os_info_path) {
  return ParseWebOsSystemIdentity(detail::ReadSmallFile(device_info_path),
                                  detail::ReadSmallFile(os_info_path));
}

inline const WebOsSystemIdentity& GetWebOsSystemIdentity() {
  static const WebOsSystemIdentity identity = LoadWebOsSystemIdentityFromPaths(
      "/var/run/nyx/device_info.json", "/var/run/nyx/os_info.json");
  return identity;
}

}  // namespace webos
}  // namespace shared
}  // namespace starboard

#endif  // STARBOARD_WEBOS_ARM_WEBOS_SYSTEM_PROPERTIES_H_
