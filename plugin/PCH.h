#pragma once
// The bridge's precompiled header: CommonLibSSE-NG (its MIT line), spdlog and the standard library. Only the
// Windows build compiles this folder.

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef GetObject   // a macro of windows.h, and a method of the script engine's values

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace std::literals;
