#pragma once
// Calls script functions: globals such as SKSE's Input.TapKey, and those of a quest's own script. Main thread only; the
// answer comes back later, on a thread of the script engine, and must only store what it brings.

#include <functional>
#include <initializer_list>

namespace bridge::papyrus {

struct Answer {
    int number = 0;   // of a truth value, 0 or 1
    std::string text;
    std::uint32_t form = 0;
};
using Reply = std::function<void(const Answer&)>;

struct Value {
    enum class Type { Form, Text, Number, Decimal, Truth };
    Type type = Type::Form;
    std::uint32_t form = 0;
    const char* text = nullptr;
    int number = 0;
    float decimal = 0;

    static Value Form(const RE::TESForm* form) { return {Type::Form, form ? form->GetFormID() : 0}; }   // null: None
    static Value Text(const char* literal) { return {Type::Text, 0, literal}; }                         // kept as it is
    static Value Number(int number) { return {Type::Number, 0, nullptr, number}; }
    static Value Decimal(float number) { return {Type::Decimal, 0, nullptr, 0, number}; }
    static Value Truth(bool truth) { return {Type::Truth, 0, nullptr, truth ? 1 : 0}; }
};

// At most four values. False when the call couldn't be made; reply is then never called.
bool Global(const char* script, const char* function, std::initializer_list<Value> values, Reply reply = {});
bool Method(RE::TESQuest* quest, const char* script, const char* function, std::initializer_list<Value> values, Reply reply = {});

// Sets a property of a quest's own script.
bool SetProperty(RE::TESQuest* quest, const char* script, const char* property, bool truth);

}  // namespace bridge::papyrus
