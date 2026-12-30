#pragma once
#include <cstdio>
#define ESP_RST_POWERON 1
inline int esp_reset_reason() { return 4; }

#define ESP_RST_SW 3
inline void esp_restart() { printf("RESTART\n"); fflush(stdout); }
