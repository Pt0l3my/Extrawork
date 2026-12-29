#pragma once
// Small text helpers. No game or SKSE headers: tested on Linux.

#include <string>
#include <string_view>
#include <vector>

namespace bridge {

// A string as a JSON string literal, quotes included. Control characters are escaped and bytes that are not
// valid UTF-8 become U+FFFD, so SkyrimNet's parser never refuses a name a mod wrote in another code page.
std::string JsonString(std::string_view text);

std::string_view Trim(std::string_view text) noexcept;

// "a", "a and b", "a, b and c"
std::string JoinWords(const std::vector<std::string>& words);

// Text for a decorator's plain-string result: braces go, or SkyrimNet would parse the string as JSON.
std::string PlainLine(std::string_view text);

// "Lydia" -> "Lydia's"; a name that ends in s takes the apostrophe alone ("Aventus'").
std::string Possessive(std::string_view name);

// Whether a settings page SkyrimNet gave as JSON holds anything: "{}" is a page it has not read yet. A page that was saved
// before an update has none of the settings the update added, though it shows them with their defaults, so what a page
// doesn't hold is at its default.
bool HoldsSettings(std::string_view json) noexcept;

std::string Replace(std::string text, std::string_view from, std::string_view to);

}  // namespace bridge
