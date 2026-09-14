// Tiny test harness standing in for Util.Tests / Util.Test_Caller.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <functional>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

namespace harness {

struct Failure {
    std::string message;
};

inline void assert_equals(const std::string& expect, const std::string& value,
                          const std::string& message) {
    if (expect != value) {
        throw Failure{message + ": expected '" + expect + "' got '" + value + "'"};
    }
}

inline void assert_equals(long long expect, long long value, const std::string& message) {
    if (expect != value) {
        throw Failure{message + ": expected " + std::to_string(expect) + " got " +
                      std::to_string(value)};
    }
}

inline void assert_true(bool cond, const std::string& message) {
    if (!cond) throw Failure{message};
}

inline void assert_matches(const std::string& pattern, const std::string& value,
                           const std::string& message) {
    if (!std::regex_match(value, std::regex(pattern))) {
        throw Failure{message + ": '" + value + "' does not match /" + pattern + "/"};
    }
}

struct Suite {
    std::vector<std::pair<std::string, std::function<void()>>> tests;
    void add(const std::string& name, std::function<void()> fn) { tests.emplace_back(name, fn); }

    int run() {
        int failed = 0;
        for (auto& [name, fn] : tests) {
            try {
                fn();
                std::cout << "PASS " << name << '\n';
            } catch (const Failure& f) {
                ++failed;
                std::cout << "FAIL " << name << ": " << f.message << '\n';
            } catch (const std::exception& e) {
                ++failed;
                std::cout << "FAIL " << name << ": exception " << e.what() << '\n';
            }
        }
        std::cout << tests.size() - failed << "/" << tests.size() << " passed\n";
        return failed == 0 ? 0 : 1;
    }
};

}  // namespace harness
