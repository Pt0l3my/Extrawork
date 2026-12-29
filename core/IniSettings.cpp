#include "core/IniSettings.h"

#include "core/IniFile.h"
#include "core/Text.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace bridge::touch {
namespace {

// In the page's order. tools/check_content.py compares every line with settings/TouchingYou.yaml. Four keys of the file
// aren't here, because the mod's DLL no longer reads them: iArmStage, [HeadPat] fLeanSpeed, fGroinHandPitch, fGroinHandDepth.
constexpr IniSetting kSettings[] = {
    // keys and language
    {"Touch", "iKey", Kind::Key, "75", 0, 0, ""},
    {"Touch", "iBothKey", Kind::Choice, "Left Shift", 0, 0, "Left Shift=42|Right Shift=54|Left Alt=56|Right Alt=184"},
    {"Display", "sLanguage", Kind::Choice, "English", 0, 0, "English=en|Japanese=ja|Same as the game=auto"},
    // touching
    {"Touch", "fTapTime", Kind::Number, "0.4", 0.1, 2, ""},
    {"Touch", "fHoldTime", Kind::Number, "0.5", 0.1, 5, ""},
    {"Touch", "fMaxDistance", Kind::Number, "250", 50, 1000, ""},
    {"Touch", "fCancelDistance", Kind::Number, "600", 100, 3000, ""},
    {"Touch", "fFaceSeconds", Kind::Number, "3", 0, 30, ""},
    {"Touch", "bOnlyHumanoid", Kind::Switch, "true", 0, 1, ""},
    {"Touch", "fCooldown", Kind::Number, "2", 0, 60, ""},
    {"Touch", "fRepeatWindow", Kind::Number, "30", 0, 300, ""},
    {"Touch", "iRepeatLimit", Kind::Whole, "3", 0, 20, ""},
    {"Touch", "bFromDialogue", Kind::Switch, "true", 0, 1, ""},
    // friends and strangers
    {"Touch", "iFriendRank", Kind::Whole, "1", -4, 4, ""},
    {"Touch", "iLoveRank", Kind::Whole, "2", -4, 4, ""},
    {"Touch", "iWarnAt", Kind::Whole, "3", 0, 20, ""},
    {"View", "fVoiceGap", Kind::Number, "2", 0, 30, ""},
    {"View", "bBorrowVoice", Kind::Switch, "true", 0, 1, ""},
    {"View", "fSwatSize", Kind::Number, "1", 0, 3, ""},
    {"View", "bCoverUp", Kind::Switch, "true", 0, 1, ""},
    // holding hands
    {"Grab", "fHoldTime", Kind::Number, "1", 0.1, 5, ""},
    {"Grab", "fMaxDistance", Kind::Number, "150", 50, 500, ""},
    {"Grab", "fBreakDistance", Kind::Number, "300", 100, 2000, ""},
    {"Grab", "fNeutralSeconds", Kind::Number, "4", 0, 120, ""},
    {"Grab", "fLowSeconds", Kind::Number, "0.6", 0, 60, ""},
    {"Grab", "fPlayerSpeed", Kind::Number, "0.7", 0.1, 1.5, ""},
    {"Grab", "fPlayerDrag", Kind::Number, "0.5", 0, 1, ""},
    {"Grab", "fPushSpeed", Kind::Number, "120", 0, 500, ""},
    {"Grab", "fOffsetSide", Kind::Number, "38", 0, 150, ""},
    {"Grab", "fOffsetBehind", Kind::Number, "48", -100, 200, ""},
    {"Grab", "fStandSide", Kind::Number, "42", 0, 150, ""},
    // arms and fingers while holding hands
    {"Grab", "bArms", Kind::Switch, "true", 0, 1, ""},
    {"Grab", "fArmBlendSeconds", Kind::Number, "0.25", 0, 2, ""},
    {"Grab", "bGrip", Kind::Switch, "true", 0, 1, ""},
    {"Grab", "fPalmDistance", Kind::Number, "3", -5, 15, ""},
    {"Grab", "fFingerCurl1", Kind::Number, "28", 0, 90, ""},
    {"Grab", "fFingerCurl2", Kind::Number, "50", 0, 110, ""},
    {"Grab", "fFingerCurl3", Kind::Number, "32", 0, 90, ""},
    {"Grab", "fHandForward", Kind::Number, "14", -20, 50, ""},
    // touch screen
    {"View", "bReactionSubtitles", Kind::Switch, "true", 0, 1, ""},
    {"View", "fDistance", Kind::Number, "75", 40, 140, ""},
    {"View", "bLivelyStance", Kind::Switch, "true", 0, 1, ""},
    {"View", "fCursorSpeed", Kind::Number, "1", 0.1, 5, ""},
    {"View", "fCursorSize", Kind::Number, "1", 0.2, 3, ""},
    {"Hand", "iModel", Kind::Choice, "Same as you", 0, 0, "Same as you=0|Male=1|Female=2"},
    {"View", "fGiveWay", Kind::Number, "1", 0, 3, ""},
    {"View", "fTickleSpeed", Kind::Number, "900", 100, 5000, ""},
    {"Hand", "fCrownRadius", Kind::Number, "4", 0, 20, ""},
    {"Hand", "fHover", Kind::Number, "2", 0, 20, ""},
    // the NPC's face and eyes
    {"View", "bFaceCamera", Kind::Switch, "true", 0, 1, ""},
    {"View", "fFaceMostTurn", Kind::Number, "65", 0, 80, ""},
    {"View", "fFaceLag", Kind::Number, "0.22", 0, 2, ""},
    {"View", "bEyesCamera", Kind::Switch, "true", 0, 1, ""},
    {"View", "fEyesUp", Kind::Number, "3", -30, 30, ""},
    // head pat, tickling and cheek
    {"HeadPat", "fLeanDegrees", Kind::Number, "18", -60, 60, ""},
    {"HeadPat", "fNeckShare", Kind::Number, "0.3", 0, 1, ""},
    {"HeadPat", "fFaceHold", Kind::Number, "0.8", 0, 10, ""},
    {"Tickle", "fSquirmDegrees", Kind::Number, "16", 0, 60, ""},
    {"Tickle", "fSquirmSpeed", Kind::Number, "450", 50, 3000, ""},
    {"View", "fCheekGrip", Kind::Number, "0.3", 0, 5, ""},
    {"View", "fPullDegrees", Kind::Number, "18", 0, 60, ""},
    {"Cheek", "fStretchRadius", Kind::Number, "3.5", 0, 10, ""},
    {"Cheek", "fStretchMax", Kind::Number, "2.5", 0, 10, ""},
    {"Cheek", "fStretchPerPixel", Kind::Number, "0.02", 0, 0.5, ""},
    {"Cheek", "fStretchOut", Kind::Number, "0.8", 0, 5, ""},
    {"Cheek", "sFaceSpots", Kind::Text, "", 0, 0, ""},
    // chest
    {"BreastKnead", "fLeanDegrees", Kind::Number, "8", 0, 45, ""},
    {"BreastKnead", "fActivateTime", Kind::Number, "0.25", 0, 3, ""},
    {"BreastKnead", "fActivateWay", Kind::Number, "30", 0, 300, ""},
    // where the hand lies on the cheek
    {"View", "fCheekHandUp", Kind::Number, "1", -5, 5, ""},
    {"View", "fCheekHandIn", Kind::Number, "1.2", -5, 5, ""},
    {"View", "fCheekHandTurn", Kind::Number, "-0.4", -5, 5, ""},
    {"View", "fCheekHandFront", Kind::Number, "0.6", -5, 5, ""},
    {"View", "fCheekHandRoll", Kind::Number, "35", -180, 180, ""},
    {"View", "fCheekHandTwist", Kind::Number, "45", -180, 180, ""},
    {"View", "fCheekHandPitch", Kind::Number, "0", -180, 180, ""},
    {"View", "fCheekHandOut", Kind::Number, "1.5", -20, 20, ""},
    {"View", "fCheekHandOffsetUp", Kind::Number, "-0.25", -20, 20, ""},
    {"View", "fCheekHandDepth", Kind::Number, "2", -20, 20, ""},
    // where the hand lies on the body
    {"View", "fChestHandRoll", Kind::Number, "-40", -180, 180, ""},
    {"View", "fChestHandTwist", Kind::Number, "55", -180, 180, ""},
    {"View", "fChestHandPitch", Kind::Number, "5", -180, 180, ""},
    {"View", "fChestHandOut", Kind::Number, "2.5", -20, 20, ""},
    {"View", "fChestHandUp", Kind::Number, "-3.5", -20, 20, ""},
    {"View", "fChestHandDepth", Kind::Number, "-2.25", -20, 20, ""},
    {"View", "bChestAutoFit", Kind::Switch, "true", 0, 1, ""},
    {"View", "fChestMeshReference", Kind::Number, "6.397942", -100, 100, ""},
    {"View", "fChestBoundReference", Kind::Number, "12.614706", -100, 100, ""},
    {"View", "fNippleHandRoll", Kind::Number, "135", -180, 180, ""},
    {"View", "fNippleHandTwist", Kind::Number, "40", -180, 180, ""},
    {"View", "fNippleHandPitch", Kind::Number, "-75", -180, 180, ""},
    {"View", "fNippleHandOut", Kind::Number, "1.5", -20, 20, ""},
    {"View", "fNippleHandUp", Kind::Number, "-0.5", -20, 20, ""},
    {"View", "fNippleHandDepth", Kind::Number, "1.25", -20, 20, ""},
    {"View", "fNippleHandAxisX", Kind::Number, "15", -180, 180, ""},
    {"View", "fNippleHandAxisY", Kind::Number, "25", -180, 180, ""},
    {"View", "fButtHandRoll", Kind::Number, "-35", -180, 180, ""},
    {"View", "fButtHandTwist", Kind::Number, "25", -180, 180, ""},
    {"View", "fButtHandPitch", Kind::Number, "0", -180, 180, ""},
    {"View", "fButtHandOut", Kind::Number, "4", -20, 20, ""},
    {"View", "fButtHandUp", Kind::Number, "-2.5", -20, 20, ""},
    {"View", "fButtHandDepth", Kind::Number, "-1.75", -20, 20, ""},
    {"View", "bButtAutoFit", Kind::Switch, "true", 0, 1, ""},
    {"View", "fGroinHandRoll", Kind::Number, "-170", -180, 180, ""},
    {"View", "fGroinHandTwist", Kind::Number, "5", -180, 180, ""},
    {"View", "fGroinHandContourPitch", Kind::Number, "0", -180, 180, ""},
    {"View", "fGroinHandOut", Kind::Number, "0", -20, 20, ""},
    {"View", "fGroinHandUp", Kind::Number, "-4", -20, 20, ""},
    {"View", "fGroinHandPadDepth", Kind::Number, "0", -20, 20, ""},
    // kissing
    {"View", "fKissDistance", Kind::Number, "79", 24, 85, ""},
    {"View", "fKissHeight", Kind::Number, "3.7", -8, 8, ""},
    {"View", "fKissAngleX", Kind::Number, "5", -45, 45, ""},
    {"View", "fKissAngleY", Kind::Number, "10", -45, 45, ""},
    // the gauge
    {"ContactGauge", "Mouth", Kind::Number, "0.5", 0, 20, ""},
    {"ContactGauge", "Chest", Kind::Number, "1", 0, 20, ""},
    {"ContactGauge", "Nipple", Kind::Number, "1.5", 0, 20, ""},
    {"ContactGauge", "Rear", Kind::Number, "0.8", 0, 20, ""},
    {"ContactGauge", "Front", Kind::Number, "2", 0, 20, ""},
    {"ContactGauge", "DragMultiplier", Kind::Number, "2", 1, 5, ""},
    {"ContactGauge", "DragSpeed", Kind::Number, "400", 10, 3000, ""},
    {"ContactGauge", "Cautious", Kind::Number, "95", 1, 95, ""},
    {"ContactGauge", "Normal", Kind::Number, "85", 1, 95, ""},
    {"ContactGauge", "Active", Kind::Number, "75", 1, 95, ""},
    {"ContactGauge", "Bold", Kind::Number, "65", 1, 95, ""},
    {"ContactGauge", "GraceSeconds", Kind::Number, "5", 0, 60, ""},
    {"ContactGauge", "IdleLoss", Kind::Number, "0.5", 0, 10, ""},
    {"ContactGauge", "LossPerGameHour", Kind::Number, "10", 0, 100, ""},
    {"ContactGauge", "ResetValue", Kind::Number, "50", 0, 90, ""},
    {"ContactGauge", "TransitionAt", Kind::Number, "70", 1, 95, ""},
    {"ContactGauge", "TransferCap", Kind::Number, "90", 1, 95, ""},
    {"ContactGauge", "CooldownSeconds", Kind::Number, "3", 1, 300, ""},
    {"ContactGauge", "ReadOSL", Kind::Switch, "true", 0, 1, ""},
    {"ContactGauge", "OStimSkin", Kind::Switch, "true", 0, 1, ""},
    // sounds
    {"TouchSounds", "bEnabled", Kind::Switch, "true", 0, 1, ""},
    {"TouchSounds", "sPinch", Kind::Text, "", 0, 0, ""},
    {"TouchSounds", "sLetGo", Kind::Text, "", 0, 0, ""},
    {"TouchSounds", "sTickle", Kind::Text, "", 0, 0, ""},
    {"TouchSounds", "sKiss", Kind::Text, "TouchingYou.esp|804|0.80", 0, 0, ""},
    {"TouchSounds", "sRear", Kind::Text, "", 0, 0, ""},
    {"TouchSounds", "sStroke", Kind::Text, "", 0, 0, ""},
    {"TouchSounds", "sSwat", Kind::Text, "TouchingYou.esp|80B|0.72", 0, 0, ""},
    {"TouchSounds", "sCover", Kind::Text, "TouchingYou.esp|80C|0.54", 0, 0, ""},
    {"View", "sSwatSound", Kind::Text, "Skyrim.esm|0C190D", 0, 0, ""},
    {"HeadPat", "sPatSound", Kind::Text, "TouchingYou.esp|800", 0, 0, ""},
    {"HeadPat", "fPatSoundGap", Kind::Number, "0.6", 0, 10, ""},
    {"Cheek", "sPullSound", Kind::Text, "TouchingYou.esp|801", 0, 0, ""},
    {"Cheek", "sReleaseSound", Kind::Text, "TouchingYou.esp|802", 0, 0, ""},
    {"BreastKnead", "sKneadSound", Kind::Text, "", 0, 0, ""},
    {"BreastKnead", "fKneadSoundGap", Kind::Number, "0.5", 0, 10, ""},
    // places on the screen
    {"HudLayout", "GaugeX", Kind::Whole, "187", 0, 1280, ""},
    {"HudLayout", "GaugeY", Kind::Whole, "591", 0, 720, ""},
    {"HudLayout", "ButtonX", Kind::Whole, "188", 0, 1280, ""},
    {"HudLayout", "ButtonY", Kind::Whole, "505", 0, 720, ""},
    {"Wardrobe", "X", Kind::Whole, "110", 0, 1280, ""},
    {"Wardrobe", "Y", Kind::Whole, "129", 0, 720, ""},
    // throwing
    {"Touch", "bThrowIsHarmless", Kind::Switch, "true", 0, 1, ""},
    {"Touch", "fThrowMinSpeed", Kind::Number, "2", 0, 30, ""},
    // throwing (after a restart of the game)
    {"Throw", "fPlayerGrabThrowImpulseBase", Kind::Number, "250", 0, 5000, ""},
    {"Throw", "fPlayerGrabThrowImpulseMax", Kind::Number, "1000", 0, 10000, ""},
    {"Throw", "fPlayerGrabThrowStrengthMult", Kind::Number, "500", 0, 5000, ""},
    {"Throw", "fPlayerGrabThrowDamageMult", Kind::Number, "5", 0, 100, ""},
    {"Events", "bDetectionEvent", Kind::Switch, "true", 0, 1, ""},
    {"Events", "bHitEventTarget", Kind::Switch, "true", 0, 1, ""},
    {"Events", "bHitEventThrownObject", Kind::Switch, "true", 0, 1, ""},
    {"Destruction", "bEnable", Kind::Switch, "true", 0, 1, ""},
    {"Destruction", "fDestructibleSelfDamage", Kind::Number, "1", 0, 100, ""},
    {"Destruction", "fDestructibleTargetDamage", Kind::Number, "1", 0, 100, ""},
    {"Destruction", "fDestructibleMinSpeed", Kind::Number, "8", 0, 100, ""},
    // carrying things (after a restart of the game)
    {"GameSettings", "fZKeyMaxContactDistance", Kind::Number, "30", 0, 500, ""},
    {"GameSettings", "fZKeyMaxForce", Kind::Number, "175", 0, 2000, ""},
    {"GameSettings", "fZKeyMaxForceWeightHigh", Kind::Number, "150", 0, 2000, ""},
    {"GameSettings", "fZKeyMaxForceWeightLow", Kind::Number, "0", 0, 2000, ""},
    {"GameSettings", "fZKeyObjectDamping", Kind::Number, "0.75", 0, 5, ""},
    {"GameSettings", "fZKeySpringDamping", Kind::Number, "0.5", 0, 5, ""},
    {"GameSettings", "fZKeySpringElasticity", Kind::Number, "0.2", 0, 5, ""},
    {"GameSettings", "fZKeyHeavyWeight", Kind::Number, "100", 0, 2000, ""},
    {"GameSettings", "fZKeyComplexHelperWeightMax", Kind::Number, "100", 0, 2000, ""},
};

std::optional<double> Number(std::string_view text) noexcept {
    text = Trim(text);
    double value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) return std::nullopt;
    return value;
}

// As SimpleIni reads a truth value.
std::optional<bool> Truth(std::string_view text) noexcept {
    text = Trim(text);
    if (text.empty()) return std::nullopt;
    switch (text.front()) {
        case 't': case 'T': case 'y': case 'Y': case '1': return true;
        case 'f': case 'F': case 'n': case 'N': case '0': return false;
        case 'o': case 'O':
            if (text.size() > 1 && (text[1] == 'n' || text[1] == 'N')) return true;
            if (text.size() > 1 && (text[1] == 'f' || text[1] == 'F')) return false;
            break;
        default: break;
    }
    return std::nullopt;
}

// Scan codes of the keys SkyrimNet's page can capture. It names keys as on a US keyboard, wherever the letter may be on
// the player's, so a fixed table finds the key that was pressed.
struct Scan {
    int key, code;
};
constexpr std::array kScans{
    Scan{8, 14},    Scan{13, 28},   Scan{19, 197},  Scan{20, 58},   Scan{32, 57},   Scan{33, 201},  Scan{34, 209},  Scan{35, 207},  Scan{36, 199},  Scan{37, 203},
    Scan{38, 200},  Scan{39, 205},  Scan{40, 208},  Scan{45, 210},  Scan{46, 211},  Scan{48, 11},   Scan{49, 2},    Scan{50, 3},    Scan{51, 4},    Scan{52, 5},
    Scan{53, 6},    Scan{54, 7},    Scan{55, 8},    Scan{56, 9},    Scan{57, 10},   Scan{65, 30},   Scan{66, 48},   Scan{67, 46},   Scan{68, 32},   Scan{69, 18},
    Scan{70, 33},   Scan{71, 34},   Scan{72, 35},   Scan{73, 23},   Scan{74, 36},   Scan{75, 37},   Scan{76, 38},   Scan{77, 50},   Scan{78, 49},   Scan{79, 24},
    Scan{80, 25},   Scan{81, 16},   Scan{82, 19},   Scan{83, 31},   Scan{84, 20},   Scan{85, 22},   Scan{86, 47},   Scan{87, 17},   Scan{88, 45},   Scan{89, 21},
    Scan{90, 44},   Scan{96, 82},   Scan{97, 79},   Scan{98, 80},   Scan{99, 81},   Scan{100, 75},  Scan{101, 76},  Scan{102, 77},  Scan{103, 71},  Scan{104, 72},
    Scan{105, 73},  Scan{106, 55},  Scan{107, 78},  Scan{109, 74},  Scan{110, 83},  Scan{111, 181}, Scan{112, 59},  Scan{113, 60},  Scan{114, 61},  Scan{115, 62},
    Scan{116, 63},  Scan{117, 64},  Scan{118, 65},  Scan{119, 66},  Scan{120, 67},  Scan{121, 68},  Scan{122, 87},  Scan{123, 88},  Scan{186, 39},  Scan{187, 13},
    Scan{188, 51},  Scan{189, 12},  Scan{190, 52},  Scan{191, 53},  Scan{192, 41},  Scan{219, 26},  Scan{220, 43},  Scan{221, 27},  Scan{222, 40},
};

// Touching You uses these itself and refuses them as the touch key: N, F6 and F7.
constexpr bool Taken(int code) noexcept { return code == 49 || code == 64 || code == 65; }

template <class Use>
void EachChoice(std::string_view choices, Use use) {
    while (!choices.empty()) {
        const auto end = choices.find('|');
        const std::string_view one = choices.substr(0, end);
        const auto equals = one.rfind('=');
        use(one.substr(0, equals), one.substr(equals + 1));
        if (end == std::string_view::npos) break;
        choices.remove_prefix(end + 1);
    }
}

std::string Name(const IniSetting& s) { return "[" + std::string(s.section) + "] " + s.key; }

}  // namespace

std::span<const IniSetting> IniSettings() noexcept { return kSettings; }

std::string PageKey(const IniSetting& setting) { return std::string(setting.section) + "_" + setting.key; }

int ScanCode(int virtualKey) noexcept {
    const auto at = std::find_if(kScans.begin(), kScans.end(), [&](const Scan& s) { return s.key == virtualKey; });
    return at == kScans.end() ? 0 : at->code;
}

std::optional<std::string> ToIni(const IniSetting& setting, std::string_view page) {
    switch (setting.kind) {
        case Kind::Switch: {
            const auto on = Truth(page);
            if (!on) return std::nullopt;
            return *on ? "true" : "false";
        }
        case Kind::Whole:
        case Kind::Number: {
            const auto value = Number(page);
            if (!value) return std::nullopt;
            const double held = std::clamp(*value, setting.lowest, setting.highest);
            if (setting.kind == Kind::Whole) return std::to_string(std::lround(held));
            char text[64];
            std::snprintf(text, sizeof text, "%.6f", held);
            return text;
        }
        case Kind::Key: {
            const auto value = Number(page);
            const int code = value && *value > 0 && *value < 256 ? ScanCode(static_cast<int>(*value)) : 0;
            if (code == 0 || Taken(code)) return std::nullopt;
            return std::to_string(code);
        }
        case Kind::Choice: {
            std::optional<std::string> found;
            EachChoice(setting.choices, [&](std::string_view shown, std::string_view kept) {
                if (shown == page) found = std::string(kept);
            });
            return found;
        }
        case Kind::Text: break;
    }
    return std::string(Trim(page));
}

bool SameValue(const IniSetting& setting, std::string_view a, std::string_view b) {
    a = Trim(a);
    b = Trim(b);
    if (a == b) return true;
    if (setting.kind == Kind::Switch) {
        const auto one = Truth(a), other = Truth(b);
        return one && other && *one == *other;
    }
    if (setting.kind == Kind::Text) return false;
    const auto one = Number(a), other = Number(b);
    return one && other && std::abs(*one - *other) <= 5e-6 * std::max(1.0, std::abs(*one));
}

std::map<std::string, std::string> PageValues(const std::function<std::string(const char* key, const char* standard)>& ask) {
    std::map<std::string, std::string> values;
    for (const IniSetting& setting : kSettings) {
        const std::string key = PageKey(setting);
        values.emplace(key, ask(key.c_str(), setting.standard));
    }
    return values;
}

IniUpdate UpdateIni(std::string_view text, const std::map<std::string, std::string>& page, IniMode mode) {
    IniUpdate out;
    IniFile file(text);
    for (const IniSetting& setting : kSettings) {
        const std::string key = PageKey(setting);
        const auto said = page.find(key);
        if (said == page.end()) continue;
        const auto wanted = ToIni(setting, said->second);
        if (!wanted) {
            out.refused.push_back(Name(setting));
            continue;
        }
        const std::string standard = ToIni(setting, setting.standard).value_or("");
        const auto kept = file.Get(kPageSection, key);
        const bool news = !SameValue(setting, *wanted, kept.value_or(standard));
        const auto now = file.Get(setting.section, setting.key);
        const bool differs = !now || !SameValue(setting, *now, *wanted);
        if (mode != IniMode::Nothing && news) {
            if (!file.Has(kPageSection)) file.Add(kPageSection, "What Touching You's page in SkyrimNet last said about the settings above. Touching You itself doesn't read it.");
            file.Set(kPageSection, key, *wanted);
        }
        if (!differs) continue;
        if (mode == IniMode::Page || (mode == IniMode::Changes && news)) {
            file.Set(setting.section, setting.key, *wanted);
            out.changed.push_back(Name(setting) + ": " + now.value_or("nothing") + " -> " + *wanted);
            out.keys = out.keys || setting.kind == Kind::Key || std::string_view(setting.key) == "iBothKey";
        } else if (now) {
            out.kept.push_back(Name(setting) + " = " + *now);
        }
    }
    out.text = file.Text();
    return out;
}

}  // namespace bridge::touch
