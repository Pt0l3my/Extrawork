#pragma once
// Changes single values of an ini file and leaves everything else in it as it is: comments, order, spacing, line ends
// and keys nobody here knows. Reads as Touching You's own reader (SimpleIni) does: names in any case, a section may
// come twice, the last of two equal keys counts, and only a line that starts with ; or # is a comment.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bridge {

class IniFile {
public:
    explicit IniFile(std::string_view text);
    std::optional<std::string> Get(std::string_view section, std::string_view key) const;
    // A key that isn't there goes to the end of its section, a section that isn't there to the end of the file.
    // Line breaks and other control characters in the value become spaces.
    void Set(std::string_view section, std::string_view key, std::string_view value);
    bool Has(std::string_view section) const;
    void Add(std::string_view section, std::string_view comment);   // an empty section at the end of the file
    std::string Text() const;

private:
    struct Place {
        std::size_t line = std::string::npos;    // the key's line
        std::size_t end = std::string::npos;     // the line after the last one of the section that holds anything
    };
    Place Find(std::string_view section, std::string_view key) const;

    std::string mark_;               // the byte order mark, or nothing
    std::string_view eol_ = "\n";
    std::vector<std::string> lines_;
    bool lastEnds_ = false;          // the last line ends with a line break
};

}  // namespace bridge
