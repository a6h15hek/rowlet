#pragma once
#include "base.h"
struct wifi_ap_record_t { int rssi, primary, second; unsigned phy_11n:1, phy_11ax:1; }; inline int esp_wifi_sta_get_ap_info(wifi_ap_record_t *) { return 0; }
