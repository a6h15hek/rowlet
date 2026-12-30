#include "base.h"

#include <cstring>
#include <string>
inline esp_err_t httpd_query_key_value(const char *q, const char *k, char *v, size_t n) { const std::string s = std::string("&") + q, w = std::string("&") + k + "="; const size_t i = s.find(w); if (i == std::string::npos) return -1; const std::string x = s.substr(i + w.size(), s.find('&', i + 1) == std::string::npos ? std::string::npos : s.find('&', i + 1) - i - w.size()); if (x.size() >= n) return -1; memcpy(v, x.c_str(), x.size() + 1); return 0; }
