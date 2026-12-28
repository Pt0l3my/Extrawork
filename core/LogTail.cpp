#include "core/LogTail.h"

#include <algorithm>
#include <fstream>
#include <system_error>

namespace bridge {
namespace {
constexpr std::uintmax_t kMostAtOnce = 1024 * 1024;
constexpr std::size_t kLongestLine = 16 * 1024;
}  // namespace

void LogTail::ToEnd() {
    std::error_code error;
    const auto size = std::filesystem::file_size(path_, error);
    at_ = error ? 0 : size;
    rest_.clear();
}

std::vector<std::string> LogTail::Read() {
    std::vector<std::string> lines;
    std::error_code error;
    const auto size = std::filesystem::file_size(path_, error);
    if (error) return lines;
    if (size < at_) {   // started anew
        at_ = 0;
        rest_.clear();
    }
    if (size == at_) return lines;
    std::ifstream file(path_, std::ios::binary);
    if (!file) return lines;
    file.seekg(static_cast<std::streamoff>(at_));
    std::string chunk(static_cast<std::size_t>(std::min(size - at_, kMostAtOnce)), '\0');
    file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    chunk.resize(static_cast<std::size_t>(std::max<std::streamsize>(file.gcount(), 0)));
    at_ += chunk.size();
    rest_ += chunk;
    std::size_t from = 0;
    for (std::size_t end = rest_.find('\n'); end != std::string::npos; end = rest_.find('\n', from)) {
        std::string line = rest_.substr(from, end - from);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        from = end + 1;
    }
    rest_.erase(0, from);
    if (rest_.size() > kLongestLine) rest_.clear();
    return lines;
}

}  // namespace bridge
