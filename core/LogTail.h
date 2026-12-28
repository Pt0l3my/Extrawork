#pragma once
// Reads what another program adds to its log, line by line, while it is still being written.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bridge {

class LogTail {
public:
    explicit LogTail(std::filesystem::path path) : path_(std::move(path)) {}
    void ToEnd();                       // skip what is there now
    std::vector<std::string> Read();    // the whole lines added since; a line not finished yet waits for the next call

private:
    std::filesystem::path path_;
    std::uintmax_t at_ = 0;
    std::string rest_;
};

}  // namespace bridge
