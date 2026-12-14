#pragma once
// PC: no system properties. debug.rifts.X reads the environment variable RIFTS_X instead
// (debug.rifts.nomsaa -> RIFTS_NOMSAA=1).
#include <cstdlib>
#include <cstring>
#include <string>
#define PROP_VALUE_MAX 92
inline int __system_property_get(const char* name, char* value) {
    std::string n = name;
    if (n.rfind("debug.rifts.", 0) == 0) n = "RIFTS_" + n.substr(12);
    for (auto& c : n) c = (char) toupper((unsigned char) c);
    const char* v = getenv(n.c_str());
    if (!v) { value[0] = 0; return 0; }
    strncpy(value, v, PROP_VALUE_MAX - 1); value[PROP_VALUE_MAX - 1] = 0;
    return (int) strlen(value);
}
