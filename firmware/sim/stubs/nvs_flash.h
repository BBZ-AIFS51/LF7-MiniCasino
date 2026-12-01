#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NVS_NO_FREE_PAGES 0x110d
#define ESP_ERR_NVS_NEW_VERSION_FOUND 0x1110
inline esp_err_t nvs_flash_init_partition(const char*) { return ESP_OK; }
inline esp_err_t nvs_flash_erase_partition(const char*) { return ESP_OK; }
