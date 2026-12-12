# Dependencies and attribution

[Project overview](../README.md)

Firmware is a C/ESP-IDF reimplementation of Bartłomiej Bogusz's master's thesis
prototype, `ttgo-proj/speaker-auth`. Speaker models and inference belong to
the separate backend.

| Dependency | Version | License / notice |
| --- | --- | --- |
| ESP-IDF | 6.1, tested SDK | Apache-2.0 for the main SDK; [upstream license](https://github.com/espressif/esp-idf/blob/v6.1/LICENSE). Bundled dependencies have their own notices. |
| espressif/cjson | 1.7.19 | MIT; [notice](../LICENSES/cJSON.txt) |
| joltwallet/littlefs | 1.23.4 | MIT port; [notice](../LICENSES/esp_littlefs.txt) |
| LittleFS core | Included in the pinned port | BSD-3-Clause; [notice](../LICENSES/littlefs.txt) |

[Manifests](../main/idf_component.yml) and [dependencies.lock](../dependencies.lock)
pin the managed components. The LCD uses ESP-IDF's ST7789 driver and a local
bitmap font. Board pin assignments follow the classic LILYGO TTGO T-Display;
panel offsets were checked against the TFT_eSPI rotation configuration.
TFT_eSPI is not linked into the firmware.

A project-level license for the original firmware has not yet been added.
