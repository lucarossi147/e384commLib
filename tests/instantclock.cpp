/*! Test-only: sleeping returns immediately.
 *
 *  The library sleeps while it waits for the hardware (initializeHW, modality switches, ...). With no hardware
 *  there is nothing to wait for, and the traces must not depend on timing. These definitions interpose the C
 *  library's sleep functions for the whole test executable (std::this_thread::sleep_for ends up here). */
#include <ctime>

extern "C" {

int nanosleep(const struct timespec *, struct timespec *) {
    return 0;
}

int clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *) {
    return 0;
}

int usleep(unsigned int) {
    return 0;
}

}
