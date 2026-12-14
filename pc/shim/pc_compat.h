#pragma once
// Included first in every PC source (/FI): the POSIX bits the engine uses that Windows spells differently.
#ifdef __cplusplus
#include <ctime>
inline struct tm* localtime_r(const time_t* t, struct tm* out) { return localtime_s(out, t) == 0 ? out : nullptr; }
inline struct tm* gmtime_r(const time_t* t, struct tm* out) { return gmtime_s(out, t) == 0 ? out : nullptr; }
#endif
