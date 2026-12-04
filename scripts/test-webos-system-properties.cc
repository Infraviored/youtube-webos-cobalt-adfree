#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

#include "webos_system_properties.h"

namespace {

using starboard::shared::webos::ExtractJsonStringValue;
using starboard::shared::webos::LoadWebOsSystemIdentityFromPaths;
using starboard::shared::webos::ParseWebOsSystemIdentity;
using starboard::shared::webos::WebOsSystemIdentity;

void TestFullLgC1Metadata() {
  const std::string device_json = R"({
    "model_name": "OLED65C16LA",
    "product_id": "OLED65C16LA",
    "board_type": "O20_DVB",
    "hardware_id": "HE_DTV_W21O_AFABATAA",
    "serial_number": "DO_NOT_USE"
  })";
  const std::string os_json = R"({
    "webos_release": "6.5.3",
    "webos_build_id": "1234",
    "webos_manufacturing_version": "03.53.45"
  })";

  const WebOsSystemIdentity id = ParseWebOsSystemIdentity(device_json, os_json);
  assert(id.brand_name == "LG");
  assert(id.system_integrator_name == "LG");
  assert(id.friendly_name == "LG webOS TV");
  assert(id.platform_name == "webOS.TV 6.5.3");
  assert(id.model_name == "OLED65C16LA");
  assert(id.chipset_model_number == "O20_DVB");
  assert(id.firmware_version == "03.53.45");
  assert(id.model_year == "2021");
}

void TestProductIdAndWebOsReleaseFallbacks() {
  const std::string device_json = R"({
    "product_id": "QNED86A6A",
    "hardware_id": "HE_DTV_W25M_AFABATAA"
  })";
  const std::string os_json = R"({
    "webos_release": "10.3.1"
  })";

  const WebOsSystemIdentity id = ParseWebOsSystemIdentity(device_json, os_json);
  assert(id.platform_name == "webOS.TV 10.3.1");
  assert(id.model_name == "QNED86A6A");
  assert(id.chipset_model_number == "HE_DTV_W25M_AFABATAA");
  assert(id.firmware_version == "10.3.1");
  assert(id.model_year == "2025");
}

void TestWebOsReleaseYearFallback() {
  const std::string device_json = R"({"device_name": "OLED55B9PLA"})";
  const std::string os_json = R"({"webos_release": "4.10.2"})";

  const WebOsSystemIdentity id = ParseWebOsSystemIdentity(device_json, os_json);
  assert(id.model_name == "OLED55B9PLA");
  assert(id.chipset_model_number == "webOS");
  assert(id.model_year == "2018");
}

void TestEmptyAndMissingFilesFallbacks() {
  const WebOsSystemIdentity empty_id = ParseWebOsSystemIdentity("", "");
  assert(empty_id.brand_name == "LG");
  assert(empty_id.system_integrator_name == "LG");
  assert(empty_id.friendly_name == "LG webOS TV");
  assert(empty_id.platform_name == "webOS.TV");
  assert(empty_id.model_name == "webOS_TV");
  assert(empty_id.chipset_model_number == "webOS");
  assert(empty_id.firmware_version == "0.0.0");
  assert(empty_id.model_year == "2022");

  const WebOsSystemIdentity missing_id = LoadWebOsSystemIdentityFromPaths(
      "/nonexistent/webos/device_info.json",
      "/nonexistent/webos/os_info.json");
  assert(missing_id.platform_name == "webOS.TV");
  assert(missing_id.model_name == "webOS_TV");
  assert(missing_id.chipset_model_number == "webOS");
  assert(missing_id.firmware_version == "0.0.0");
  assert(missing_id.model_year == "2022");
}

void TestMalformedAndTrickyJson() {
  // Key name embedded inside another string value must not false-match.
  const std::string embedded_key =
      R"({"note": "fake \"model_name\": \"WRONG\"", "model_name": "OLED55C36LC"})";
  std::string model;
  assert(ExtractJsonStringValue(embedded_key, "model_name", &model));
  assert(model == "OLED55C36LC");

  // Non-string values (numbers, booleans, null) and empty strings must fail cleanly.
  const std::string non_string =
      R"({"model_name": 12345, "board_type": null, "webos_release": "   "})";
  std::string out;
  assert(!ExtractJsonStringValue(non_string, "model_name", &out));
  assert(!ExtractJsonStringValue(non_string, "board_type", &out));
  assert(!ExtractJsonStringValue(non_string, "webos_release", &out));

  // Truncated / malformed JSON falls back safely without crashing.
  const WebOsSystemIdentity truncated =
      ParseWebOsSystemIdentity(R"({"model_name": "UNTERMINATED)", "{broken");
  assert(truncated.model_name == "webOS_TV");
  assert(truncated.platform_name == "webOS.TV");
  assert(truncated.firmware_version == "0.0.0");
}

void TestFileLoadingFromDisk() {
  char device_tmpl[] = "/tmp/ytaf-device-info-XXXXXX";
  char os_tmpl[] = "/tmp/ytaf-os-info-XXXXXX";
  const int device_fd = mkstemp(device_tmpl);
  const int os_fd = mkstemp(os_tmpl);
  assert(device_fd >= 0);
  assert(os_fd >= 0);

  const char device_body[] =
      "{\"model_name\":\"OLED48C11LB\",\"board_type\":\"O20_ATSC\","
      "\"hardware_id\":\"HE_DTV_W21O_AFABATAA\"}\n";
  const char os_body[] =
      "{\"webos_release\":\"6.5.3\",\"webos_manufacturing_version\":\"03.53.45\"}\n";

  assert(write(device_fd, device_body, std::strlen(device_body)) ==
         static_cast<ssize_t>(std::strlen(device_body)));
  assert(write(os_fd, os_body, std::strlen(os_body)) ==
         static_cast<ssize_t>(std::strlen(os_body)));
  close(device_fd);
  close(os_fd);

  const WebOsSystemIdentity loaded =
      LoadWebOsSystemIdentityFromPaths(device_tmpl, os_tmpl);
  unlink(device_tmpl);
  unlink(os_tmpl);

  assert(loaded.brand_name == "LG");
  assert(loaded.platform_name == "webOS.TV 6.5.3");
  assert(loaded.model_name == "OLED48C11LB");
  assert(loaded.chipset_model_number == "O20_ATSC");
  assert(loaded.firmware_version == "03.53.45");
  assert(loaded.model_year == "2021");
}

}  // namespace

int main() {
  TestFullLgC1Metadata();
  TestProductIdAndWebOsReleaseFallbacks();
  TestWebOsReleaseYearFallback();
  TestEmptyAndMissingFilesFallbacks();
  TestMalformedAndTrickyJson();
  TestFileLoadingFromDisk();
  std::puts("webos system properties tests passed.");
  return 0;
}
