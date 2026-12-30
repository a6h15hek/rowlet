#pragma once
struct esp_task_wdt_config_t { unsigned timeout_ms, idle_core_mask; bool trigger_panic; }; inline int esp_task_wdt_reconfigure(const esp_task_wdt_config_t *) { return 0; }
