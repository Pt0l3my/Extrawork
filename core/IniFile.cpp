#include "core/IniFile.h"

#include "core/Text.h"

#include <algorithm>

namespace bridge {
namespace {

char Low(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
bool SameName(std::string_view a, std::string_view b) noexcept {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return Low(x) == Low(y); });
}

bool Comment(std::string_view trimmed) noexcept { return trimmed.starts_with(';') || trimmed.starts_with('#'); }

std::optional<std::string_view> SectionOf(std::string_view trimmed) noexcept {
    if (!trimmed.starts_with('[')) return std::nullopt;
    const auto close = trimmed.find(']');
    if (close == std::string_view::npos) return std::nullopt;
    return Trim(trimmed.substr(1, close - 1));
}

std::string OneLine(std::string_view value) {
    std::string out(value);
    for (char& c : out)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) c = ' ';
    return std::string(Trim(out));
}

}  // namespace

IniFile::IniFile(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) {
        mark_ = text.substr(0, 3);
        text.remove_prefix(3);
    }
    if (text.find("\r\n") != std::string_view::npos) eol_ = "\r\n";
    lastEnds_ = text.ends_with('\n');
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        lines_.emplace_back(line);
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + 1);
    }
}

IniFile::Place IniFile::Find(std::string_view section, std::string_view key) const {
    Place place;
    bool inside = false;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const std::string_view line = Trim(lines_[i]);
        if (line.empty()) continue;
        if (!Comment(line)) {
            if (const auto name = SectionOf(line)) inside = SameName(*name, section);
            else if (const auto equals = line.find('='); inside && equals != std::string_view::npos && SameName(Trim(line.substr(0, equals)), key)) place.line = i;
        }
        // a comment belongs to what follows it, so a new key goes before it when nothing of the section follows
        if (inside && !Comment(line)) place.end = i + 1;
    }
    return place;
}

bool IniFile::Has(std::string_view section) const { return Find(section, "").end != std::string::npos; }

std::optional<std::string> IniFile::Get(std::string_view section, std::string_view key) const {
    const Place place = Find(section, key);
    if (place.line == std::string::npos) return std::nullopt;
    const std::string_view line = lines_[place.line];
    return std::string(Trim(line.substr(line.find('=') + 1)));
}

void IniFile::Set(std::string_view section, std::string_view key, std::string_view value) {
    const std::string clean = OneLine(value);
    const Place place = Find(section, key);
    if (place.line != std::string::npos) {
        std::string& line = lines_[place.line];
        auto at = line.find('=') + 1;
        while (at < line.size() && line[at] == ' ') ++at;
        line = line.substr(0, at) + clean;
        return;
    }
    const std::string line = std::string(key) + " = " + clean;
    if (place.end != std::string::npos) {
        lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(place.end), line);
        return;
    }
    Add(section, "");
    lines_.push_back(line);
}

void IniFile::Add(std::string_view section, std::string_view comment) {
    if (!lines_.empty() && !Trim(lines_.back()).empty()) lines_.emplace_back();
    if (!comment.empty()) lines_.push_back("; " + OneLine(comment));
    lines_.push_back("[" + std::string(section) + "]");
    lastEnds_ = true;
}

std::string IniFile::Text() const {
    std::string out = mark_;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        out += lines_[i];
        if (i + 1 < lines_.size() || lastEnds_) out += eol_;
    }
    return out;
}

}  // namespace bridge
