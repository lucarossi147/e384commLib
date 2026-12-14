#include "goldenfile.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <gtest/gtest.h>

namespace golden {

namespace {

std::string read(const std::string &file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool updating() {
    return std::getenv("E384COMMLIB_UPDATE_GOLDEN") != nullptr;
}

}

std::string path(const std::string &relative) {
    return std::string(E384COMMLIB_GOLDEN_DIR) + "/" + relative;
}

std::string firstDifference(const std::string &expected, const std::string &actual) {
    std::istringstream e(expected), a(actual);
    std::string el, al;
    for (int line = 1; ; line++) {
        const bool he = static_cast <bool> (std::getline(e, el));
        const bool ha = static_cast <bool> (std::getline(a, al));
        if (!he && !ha) {
            return "no difference";
        }
        if (!he || !ha || el != al) {
            return "line " + std::to_string(line) + "\n  expected: " + (he ? el : "<end>")
                    + "\n  actual:   " + (ha ? al : "<end>");
        }
    }
}

void expectMatches(const std::string &relative, const std::string &actual) {
    const std::string file = path(relative);
    if (std::getenv("E384COMMLIB_PRINT_ACTUAL") != nullptr) { /*!< for reviewing new or changed output */
        std::printf("==== %s\n%s", relative.c_str(), actual.c_str());
    }
    if (updating()) {
        std::filesystem::create_directories(std::filesystem::path(file).parent_path());
        std::ofstream(file, std::ios::binary) << actual;
        return;
    }
    const std::string expected = read(file);
    ASSERT_FALSE(expected.empty()) << "missing golden file " << file;
    EXPECT_TRUE(expected == actual) << relative << ": " << firstDifference(expected, actual);
}

}
