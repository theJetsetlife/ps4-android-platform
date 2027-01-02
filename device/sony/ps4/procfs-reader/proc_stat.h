// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cinttypes>
#include <cstdio>
#include <string>

namespace ps4 {

// Reads utime and stime (fields 14 and 15) from the text of /proc/<pid>/stat.
// The process name in field 2 may contain spaces and parentheses, so the
// fields are counted from the last ')'.
inline bool parseProcStat(const std::string& stat, int64_t* user, int64_t* kernel) {
    const size_t name = stat.rfind(')');
    if (name == std::string::npos) return false;
    return sscanf(stat.c_str() + name + 1,
                  " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %" SCNd64 " %" SCNd64,
                  user, kernel) == 2;
}

// Reads the memory that belongs to the process alone from /proc/<pid>/statm:
// resident pages without the shared ones.
inline bool parseProcStatm(const std::string& statm, int64_t* pages) {
    int64_t resident = 0, shared = 0;
    if (sscanf(statm.c_str(), "%*d %" SCNd64 " %" SCNd64, &resident, &shared) != 2) return false;
    *pages = resident > shared ? resident - shared : 0;
    return true;
}

}  // namespace ps4
