#include "plugin/PCH.h"

#include "plugin/SkyrimNet.h"

#include "core/Text.h"

namespace bridge::sn {
namespace {

int (*getVersion)() = nullptr;
int (*registerEvent)(const char*, const char*, std::uint32_t, std::uint32_t, const std::uint32_t*, std::uint32_t) = nullptr;
bool (*registerEventSchema)(const char*, const char*, const char*, const char*, const char*, const char*) = nullptr;
std::uint64_t (*formIdToUuid)(std::uint32_t) = nullptr;
std::uint32_t (*uuidToFormId)(std::uint64_t) = nullptr;
std::string (*getPluginConfig)(const char*) = nullptr;
std::string (*getPluginConfigValue)(const char*, const char*, const char*) = nullptr;
bool (*registerUuidDecorator)(const char*, const char*, std::function<std::string(std::uint64_t)>) = nullptr;
bool (*registerNativeActionHandler)(const char*, std::function<bool(std::uint64_t)>, std::function<bool(std::uint64_t, const char*)>) = nullptr;

template <class F>
void Find(HMODULE module, F& function, const char* name) {
    function = reinterpret_cast<F>(reinterpret_cast<void*>(::GetProcAddress(module, name)));
}

constexpr int kNeeded = 18;   // PublicRegisterEventSchema

bool Send(const char* type, const std::string& json, std::uint32_t from, std::uint32_t to, const std::vector<std::uint32_t>& audience) {
    // an empty audience would mean everyone nearby
    if (!registerEvent || audience.empty()) return false;
    try {
        return registerEvent(type, json.c_str(), from, to, audience.data(), static_cast<std::uint32_t>(audience.size())) != 0;
    } catch (...) {
        return false;
    }
}

}  // namespace

bool Connect() {
    const HMODULE module = ::GetModuleHandleW(L"SkyrimNet.dll");
    if (!module) {
        SKSE::log::error("SkyrimNet isn't loaded: nothing to do");
        return false;
    }
    Find(module, getVersion, "PublicGetVersion");
    const int version = Version();
    if (version < kNeeded) {
        SKSE::log::error("SkyrimNet's API is version {}, and this bridge needs {} or later: please update SkyrimNet", version, kNeeded);
        return false;
    }
    Find(module, registerEvent, "PublicRegisterEvent");
    Find(module, registerEventSchema, "PublicRegisterEventSchema");
    Find(module, formIdToUuid, "PublicFormIDToUUID");
    Find(module, uuidToFormId, "PublicUUIDToFormID");
    Find(module, getPluginConfig, "PublicGetPluginConfig");
    Find(module, getPluginConfigValue, "PublicGetPluginConfigValue");
    Find(module, registerUuidDecorator, "PublicRegisterUuidDecorator");
    Find(module, registerNativeActionHandler, "PublicRegisterNativeActionHandler");
    if (!registerEvent || !registerEventSchema || !formIdToUuid || !uuidToFormId || !getPluginConfigValue || !registerUuidDecorator) {
        SKSE::log::error("SkyrimNet's API {} lacks a function this bridge needs", version);
        return false;
    }
    SKSE::log::info("SkyrimNet found, API {}", version);
    return true;
}

int Version() noexcept {
    try {
        return getVersion ? getVersion() : 0;
    } catch (...) {
        return 0;
    }
}

bool EventType(const char* type, const char* name, const char* description) {
    if (!registerEventSchema) return false;
    try {
        const bool ok = registerEventSchema(type, name, description, R"json([{"name":"text","type":0,"required":true,"description":"What happened"}])json",
                                            R"json({"recent_events":"{{text}} ({{time_desc}})","raw":"{{text}}","compact":"{{text}}","verbose":"{{text}}"})json",
                                            R"json({"allowReaction":false,"interrupt":false})json");
        if (!ok) SKSE::log::error("SkyrimNet refused the event type {}", type);
        return ok;
    } catch (...) {
        return false;
    }
}

bool Tell(const char* type, const std::string& text, std::uint32_t from, std::uint32_t to, const std::vector<std::uint32_t>& audience) {
    return Send(type, "{\"text\":" + JsonString(text) + "}", from, to, audience);
}

bool TellAndAnswer(const std::string& text, std::uint32_t from, std::uint32_t to, const std::vector<std::uint32_t>& audience) {
    return Send("direct_narration", "{\"narration\":" + JsonString(text) + "}", from, to, audience);
}

std::uint64_t Uuid(std::uint32_t formId) noexcept {
    try {
        return formIdToUuid && formId != 0 ? formIdToUuid(formId) : 0;
    } catch (...) {
        return 0;
    }
}

std::set<std::uint64_t> Uuids(const std::vector<std::uint32_t>& formIds) {
    std::set<std::uint64_t> out;
    for (const std::uint32_t id : formIds)
        if (const std::uint64_t uuid = Uuid(id)) out.insert(uuid);
    return out;
}

std::uint32_t FormId(std::uint64_t uuid) noexcept {
    try {
        return uuidToFormId && uuid != 0 ? uuidToFormId(uuid) : 0;
    } catch (...) {
        return 0;
    }
}

std::string Setting(const char* plugin, const char* key, const char* fallback) {
    try {
        if (getPluginConfigValue) return getPluginConfigValue(plugin, key, fallback);
    } catch (...) {
    }
    return fallback;
}

std::optional<std::string> Stored(const char* plugin, const char* key) {
    constexpr const char* kNothing = "<no such value>";
    std::string value = Setting(plugin, key, kNothing);
    if (value == kNothing) return std::nullopt;
    return value;
}

std::string Page(const char* plugin) {
    try {
        if (getPluginConfig) return getPluginConfig(plugin);
    } catch (...) {
    }
    return "";
}

bool Switch(const char* plugin, const char* key, bool fallback) {
    const std::string value = Setting(plugin, key, fallback ? "true" : "false");
    if (value == "true" || value == "True" || value == "1") return true;
    if (value == "false" || value == "False" || value == "0") return false;
    return fallback;
}

int Number(const char* plugin, const char* key, int fallback, int lowest, int highest) {
    const std::string value = Setting(plugin, key, std::to_string(fallback).c_str());
    try {
        return std::clamp(static_cast<int>(std::stod(value)), lowest, highest);
    } catch (...) {
        return fallback;
    }
}

bool Decorator(const char* name, const char* description, std::function<std::string(std::uint64_t)> callback) {
    try {
        const bool ok = registerUuidDecorator && registerUuidDecorator(name, description, std::move(callback));
        if (!ok) SKSE::log::error("SkyrimNet refused the decorator {}", name);
        return ok;
    } catch (...) {
        return false;
    }
}

bool Action(const char* handler, std::function<bool(std::uint64_t)> can, std::function<bool(std::uint64_t, const char*)> run) {
    if (!registerNativeActionHandler) return false;
    try {
        const bool ok = registerNativeActionHandler(handler, std::move(can), std::move(run));
        if (!ok) SKSE::log::error("SkyrimNet refused the action handler {}", handler);
        return ok;
    } catch (...) {
        return false;
    }
}

}  // namespace bridge::sn
