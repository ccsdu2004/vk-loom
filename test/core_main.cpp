#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

std::string expandUnit(const std::string& unit) {
    if (unit.empty()) {
        return {};
    }
    if (unit.find_first_of(".*?:") != std::string::npos) {
        return unit;
    }
    return unit + ".*";
}

void appendUnits(std::vector<std::string>& units, const std::string& value) {
    std::size_t start = 0;
    while (start <= value.size()) {
        const std::size_t end = value.find(',', start);
        const std::string unit =
            value.substr(start, end == std::string::npos ? std::string::npos
                                                         : end - start);
        if (!unit.empty()) {
            units.push_back(unit);
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
}

void printUnits() {
    const ::testing::UnitTest* instance = ::testing::UnitTest::GetInstance();
    for (int index = 0; index < instance->total_test_suite_count(); ++index) {
        std::printf("%s\n", instance->GetTestSuite(index)->name());
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> units;
    std::vector<std::string> arguments;
    bool list_units = false;

    for (int index = 0; index < argc; ++index) {
        const std::string argument = argv[index];
        if (index > 0 && (argument == "--unit" || argument == "-u")) {
            if (index + 1 >= argc) {
                std::fprintf(stderr, "loom_core_tests: --unit requires a name\n");
                return 2;
            }
            appendUnits(units, argv[++index]);
            continue;
        }
        if (argument.rfind("--unit=", 0) == 0) {
            appendUnits(units, argument.substr(7));
            continue;
        }
        if (argument == "--list-units") {
            list_units = true;
            continue;
        }
        arguments.push_back(argument);
    }

    if (!units.empty()) {
        arguments.erase(
            std::remove_if(arguments.begin(), arguments.end(),
                           [](const std::string& argument) {
                               return argument.rfind("--gtest_filter=", 0) ==
                                      0;
                           }),
            arguments.end());
        std::string filter;
        for (const std::string& unit : units) {
            if (!filter.empty()) {
                filter.push_back(':');
            }
            filter += expandUnit(unit);
        }
        arguments.push_back("--gtest_filter=" + filter);
    }

    std::vector<char*> gtest_argv;
    gtest_argv.reserve(arguments.size());
    for (std::string& argument : arguments) {
        gtest_argv.push_back(argument.data());
    }
    int gtest_argc = static_cast<int>(gtest_argv.size());
    ::testing::InitGoogleTest(&gtest_argc, gtest_argv.data());

    if (list_units) {
        printUnits();
        return 0;
    }
    return RUN_ALL_TESTS();
}
