/**
 * @file SPF_Config_API.h
 * @brief API for programmatic interaction with plugin-specific configuration files.
 *
 * Unmodified public C ABI header matching TrackAndTruckDevs/SPF-Framework v1.2.6.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SPF_Config_Handle SPF_Config_Handle;
typedef struct SPF_JsonValue_Handle SPF_JsonValue_Handle;

typedef struct SPF_Config_API {
  SPF_Config_Handle* (*Cfg_GetContext)(const char* pluginName);

  // --- Value Getters ---
  int (*Cfg_GetString)(SPF_Config_Handle* h, const char* key, const char* defaultValue, char* out_buffer, int buffer_size);
  int64_t (*Cfg_GetInt)(SPF_Config_Handle* h, const char* key, int64_t defaultValue);
  int32_t (*Cfg_GetInt32)(SPF_Config_Handle* h, const char* key, int32_t defaultValue);
  double (*Cfg_GetFloat)(SPF_Config_Handle* h, const char* key, double defaultValue);
  bool (*Cfg_GetBool)(SPF_Config_Handle* h, const char* key, bool defaultValue);
  SPF_JsonValue_Handle* (*Cfg_GetJsonValueHandle)(SPF_Config_Handle* h, const char* key);

  // --- Value Setters ---
  void (*Cfg_SetString)(SPF_Config_Handle* h, const char* key, const char* value);
  void (*Cfg_SetInt)(SPF_Config_Handle* h, const char* key, int64_t value);
  void (*Cfg_SetInt32)(SPF_Config_Handle* h, const char* key, int32_t value);
  void (*Cfg_SetFloat)(SPF_Config_Handle* h, const char* key, double value);
  void (*Cfg_SetBool)(SPF_Config_Handle* h, const char* key, bool value);

  // --- ABI-safe extensions ---
  bool (*Cfg_HasKey)(SPF_Config_Handle* h, const char* key);
  void (*Cfg_Save)(SPF_Config_Handle* h);
  void (*Cfg_RemoveKey)(SPF_Config_Handle* h, const char* key);
  void (*Cfg_SetJsonString)(SPF_Config_Handle* h, const char* key, const char* json_literal);
  void (*Cfg_Reload)(SPF_Config_Handle* h);
  int (*Cfg_GetJsonString)(SPF_Config_Handle* h, const char* key, char* out_buffer, int buffer_size);
  SPF_Config_Handle* (*Cfg_CreateCustomContext)(const char* filePath);
  void (*Cfg_SetAutoSave)(SPF_Config_Handle* h, bool enabled);
} SPF_Config_API;

#ifdef __cplusplus
}
#endif
