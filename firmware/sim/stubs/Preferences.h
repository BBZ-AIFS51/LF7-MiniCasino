// Preferences (NVS) im Speicher, fuer den PC-Simulator.
#pragma once
#include <stdint.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

class Preferences {
 public:
  bool begin(const char* ns, bool readOnly = false, const char* partition = nullptr) {
    (void)partition;
    ns_ = ns;
    (void)readOnly;
    return true;
  }
  void end() {}
  bool isKey(const char* k) { return data()[ns_].count(k) > 0; }
  bool remove(const char* k) { return data()[ns_].erase(k) > 0; }
  bool clear() {
    data()[ns_].clear();
    return true;
  }
  size_t putBytes(const char* k, const void* v, size_t n) {
    auto& e = data()[ns_][k];
    e.assign((const uint8_t*)v, (const uint8_t*)v + n);
    return n;
  }
  size_t getBytes(const char* k, void* out, size_t n) {
    auto& m = data()[ns_];
    auto it = m.find(k);
    if (it == m.end() || it->second.size() > n) return 0;
    memcpy(out, it->second.data(), it->second.size());
    return it->second.size();
  }
  size_t getBytesLength(const char* k) {
    auto& m = data()[ns_];
    auto it = m.find(k);
    return it == m.end() ? 0 : it->second.size();
  }
#define SIM_PREF(T, Name)                                                  \
  size_t put##Name(const char* k, T v) { return putBytes(k, &v, sizeof v); } \
  T get##Name(const char* k, T def = 0) {                                  \
    T v;                                                                   \
    return getBytes(k, &v, sizeof v) == sizeof v ? v : def;                \
  }
  SIM_PREF(uint8_t, UChar)
  SIM_PREF(int8_t, Char)
  SIM_PREF(uint16_t, UShort)
  SIM_PREF(int16_t, Short)
  SIM_PREF(uint32_t, UInt)
  SIM_PREF(int32_t, Int)
  SIM_PREF(uint32_t, ULong)
  SIM_PREF(int32_t, Long)
  SIM_PREF(uint64_t, ULong64)
  SIM_PREF(bool, Bool)
#undef SIM_PREF
  size_t putString(const char* k, const char* v) { return putBytes(k, v, strlen(v) + 1); }
  size_t getString(const char* k, char* out, size_t n) {
    size_t got = getBytes(k, out, n);
    if (!got && n) out[0] = 0;
    return got;
  }

 private:
  static std::map<std::string, std::map<std::string, std::vector<uint8_t>>>& data() {
    static std::map<std::string, std::map<std::string, std::vector<uint8_t>>> d;
    return d;
  }
  std::string ns_;
};
