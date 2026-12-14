#ifndef GOLDENFILE_H
#define GOLDENFILE_H

#include <string>

/*! Golden files: text produced by the original, hand-written device code.
 *
 *  A test compares what the code produces now with the golden file. Goldens are written only when the
 *  environment variable E384COMMLIB_UPDATE_GOLDEN is set: that is a human decision (see CLAUDE.md).
 *  E384COMMLIB_PRINT_ACTUAL prints what the code produces, to review it without touching the goldens. */
namespace golden {

/*! Path of a golden file, relative to tests/golden, e.g. "snapshot/Emcr10MHz_V01.txt" */
std::string path(const std::string &relative);

/*! First line where two texts differ, or "no difference" */
std::string firstDifference(const std::string &expected, const std::string &actual);

/*! Compares `actual` with the golden file (or writes it in update mode). Use inside a gtest. */
void expectMatches(const std::string &relative, const std::string &actual);

}

#endif // GOLDENFILE_H
