#ifndef CHILDPROCESS_H
#define CHILDPROCESS_H

#include <unistd.h>

/*! Defined only in coverage builds (gcc --coverage) */
extern "C" void __gcov_dump(void) __attribute__((weak));

/*! Ends a forked child without running the parent's exit handlers (gtest would report the running test again),
 *  writing coverage data first when the build collects it. */
[[noreturn]] inline void endChildProcess() {
    if (__gcov_dump != nullptr) {
        __gcov_dump();
    }
    _exit(0);
}

#endif // CHILDPROCESS_H
