#pragma once
// PapyrusUtil's StorageUtil, where Immersive Nudity keeps its state. The keys of no form (nullptr) are the global ones.

#include "plugin/Papyrus.h"

namespace bridge::storage {

using papyrus::Reply;
using papyrus::Value;

inline constexpr const char* kUtil = "StorageUtil";

inline bool Int(const RE::TESForm* of, const char* key, int missing, Reply reply) {
    return papyrus::Global(kUtil, "GetIntValue", {Value::Form(of), Value::Text(key), Value::Number(missing)}, std::move(reply));
}
inline bool String(const RE::TESForm* of, const char* key, Reply reply) {
    return papyrus::Global(kUtil, "GetStringValue", {Value::Form(of), Value::Text(key), Value::Text("")}, std::move(reply));
}
inline bool Form(const RE::TESForm* of, const char* key, Reply reply) {
    return papyrus::Global(kUtil, "GetFormValue", {Value::Form(of), Value::Text(key), Value::Form(nullptr)}, std::move(reply));
}
inline bool ListCount(const char* key, Reply reply) { return papyrus::Global(kUtil, "FormListCount", {Value::Form(nullptr), Value::Text(key)}, std::move(reply)); }
inline bool ListAt(const char* key, int index, Reply reply) {
    return papyrus::Global(kUtil, "FormListGet", {Value::Form(nullptr), Value::Text(key), Value::Number(index)}, std::move(reply));
}
inline bool SetInt(const char* key, int number) { return papyrus::Global(kUtil, "SetIntValue", {Value::Form(nullptr), Value::Text(key), Value::Number(number)}); }
inline bool SetFloat(const char* key, float number) { return papyrus::Global(kUtil, "SetFloatValue", {Value::Form(nullptr), Value::Text(key), Value::Decimal(number)}); }

}  // namespace bridge::storage
