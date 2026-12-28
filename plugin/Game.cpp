#include "plugin/PCH.h"

#include "plugin/Game.h"

namespace bridge::game {

void OpenLog(std::string_view name) {
    try {
        const auto folder = SKSE::log::log_directory();
        if (!folder) return;
        const auto path = *folder / (std::string(name) + ".log");
#ifdef SPDLOG_WCHAR_FILENAMES
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.wstring(), true);
#else
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
#endif
        auto log = std::make_shared<spdlog::logger>(std::string(name), std::move(sink));
        log->set_pattern("%H:%M:%S.%e [%l] %v");
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
    } catch (...) {
    }
}

void Main(std::function<void()> work) {
    if (const auto* tasks = SKSE::GetTaskInterface())
        tasks->AddTask([work = std::move(work)]() {
            try {
                work();
            } catch (const std::exception& error) {
                SKSE::log::error("On the main thread: {}", error.what());
            } catch (...) {
                SKSE::log::error("On the main thread: an unknown error");
            }
        });
}

double Seconds() noexcept { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

RE::Actor* Find(std::uint32_t formId) {
    auto* actor = formId != 0 ? RE::TESForm::LookupByID<RE::Actor>(formId) : nullptr;
    return actor && actor->Is3DLoaded() ? actor : nullptr;
}

bool Refused(RE::Actor* actor) {
    if (!actor) return true;
    const auto childRace = [](const RE::TESRace* race) { return race && race->data.flags.any(RE::RACE_DATA::Flag::kChild); };
    const auto* race = actor->GetRace();
    auto* base = actor->GetActorBase();
    if (!race || !base) return true;
    return actor->IsChild() || childRace(race) || childRace(base->GetRace());
}

std::string Name(RE::Actor* actor) {
    const char* name = actor ? actor->GetDisplayFullName() : nullptr;
    return name ? name : "";
}

std::vector<std::uint32_t> Witnesses(RE::Actor* first, RE::Actor* second, float range, bool adultsOnly) {
    std::vector<std::uint32_t> out;
    if (!first) return out;
    const auto consider = [&](RE::Actor* actor) {
        if (!actor || actor == first || actor == second || actor->IsDead() || !actor->Is3DLoaded()) return;
        if (adultsOnly && Refused(actor)) return;
        if (!actor->IsPlayerRef() && actor->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping) return;
        if (actor->GetPosition().GetDistance(first->GetPosition()) > range) return;
        bool unused = false;
        if (!actor->HasLineOfSight(first, unused) && !(second && actor->HasLineOfSight(second, unused))) return;
        const std::uint32_t id = actor->GetFormID();
        if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    };
    consider(RE::PlayerCharacter::GetSingleton());
    if (auto* lists = RE::ProcessLists::GetSingleton())
        for (auto& handle : lists->highActorHandles) consider(handle.get().get());
    return out;
}

std::vector<std::uint32_t> Adults() {
    std::vector<std::uint32_t> out;
    if (auto* player = RE::PlayerCharacter::GetSingleton(); !Refused(player)) out.push_back(player->GetFormID());
    if (auto* lists = RE::ProcessLists::GetSingleton())
        for (auto& handle : lists->highActorHandles)
            if (const auto actor = handle.get(); actor && !Refused(actor.get())) out.push_back(actor->GetFormID());
    return out;
}

Wording ToWording(std::string_view value) noexcept {
    if (value == "Plain") return Wording::Plain;
    if (value == "Left out") return Wording::LeftOut;
    return Wording::Blurred;
}

}  // namespace bridge::game
