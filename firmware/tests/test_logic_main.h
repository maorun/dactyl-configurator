#pragma once
// main() of each firmware logic test binary. Include it once at the end of each topic file.
// It runs the tests that TEST() registered, in source order, and rejects duplicate names.
// Option "--list" prints the test names (one per line) without running them; run_tests.sh uses it
// to check that a name is unique across all topic files.
#include <set>
#include <cstring>

// Returns the first name that two registered tests share, or nullptr.
static const char *firstDuplicateTestName(const std::vector<RegisteredTest> &tests) {
  std::set<std::string> seen;
  for (const auto &t : tests) {
    if (!seen.insert(t.name).second) return t.name;
  }
  return nullptr;
}

int main(int argc, char **argv) {
  const std::vector<RegisteredTest> &tests = testRegistry();
  if (argc > 1 && strcmp(argv[1], "--list") == 0) {
    for (const auto &t : tests) std::cout << t.name << "\n";
    return 0;
  }
  if (const char *dup = firstDuplicateTestName(tests)) {
    std::cerr << "Duplicate test name: " << dup << std::endl;
    return 2;
  }
  std::cout << "==================================================" << std::endl;
  std::cout << "  Dactyl Firmware Unit Test Suite" << std::endl;
  std::cout << "==================================================" << std::endl;
  int testsRun = 0;
  for (const auto &t : tests) {
    testsRun++;
    std::cout << "[ RUN      ] " << t.name << std::endl;
    t.fn();
    std::cout << "[       OK ] " << t.name << std::endl;
  }
  std::cout << "\nRan " << testsRun << " tests. All " << testsRun << " passed successfully!" << std::endl;
  return 0;
}
