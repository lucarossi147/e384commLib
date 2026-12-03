/*! Force-included in the test build (GCC/Clang). The library is built with MSVC, whose headers bring in
 *  these declarations transitively, and a few Windows APIs are called outside #ifdef _WIN32. */
#ifndef TEST_COMPAT_H
#define TEST_COMPAT_H

#ifdef __cplusplus
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <sys/stat.h>

using std::round;
using std::fabs;

inline void Sleep(unsigned long milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}
#endif

#endif
