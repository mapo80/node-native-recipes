#pragma once
#include <string>
#include <vector>

// The exported C++ entry point in these Node builds. Start once in a process.
namespace node { int Start(int argc, char **argv); }
inline int runExample(const std::string &folder, const std::string &library, const std::string &output) {
    // Node's argv storage must be contiguous and writable, including the terminating nulls.
    std::vector<std::string> words = { "node", folder + "/main.mjs", library, output };
    std::string storage;
    for (auto &s : words) storage += s + '\0';
    std::vector<char *> argv;
    auto next = storage.data();
    for (auto &s : words) { argv.push_back(next); next += s.size() + 1; }
    argv.push_back(nullptr);
    return node::Start(static_cast<int>(words.size()), argv.data());
}
