#include "plugin/PCH.h"

#include "plugin/Papyrus.h"

namespace bridge::papyrus {
namespace {

using RE::BSScript::Variable;

class Result final : public RE::BSScript::IStackCallbackFunctor {
public:
    explicit Result(Reply reply) : reply_(std::move(reply)) {}
    void operator()(Variable value) override {
        try {
            Answer answer;
            if (value.IsInt()) answer.number = value.GetSInt();
            else if (value.IsBool()) answer.number = value.GetBool() ? 1 : 0;
            else if (value.IsString()) answer.text = std::string(value.GetString());
            else if (value.IsObject())
                if (const auto object = value.GetObject()) answer.form = static_cast<std::uint32_t>(object->GetHandle() & 0xFFFFFFFF);   // a form's handle ends in its form ID
            if (reply_) reply_(answer);
        } catch (...) {
        }
    }
    bool CanSave() const override { return false; }
    void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

private:
    Reply reply_;
};

// The arguments of one call. A form is kept by its ID and looked up as the engine asks for it; one that is gone, or none,
// goes as None. Each call gets its own, never deleted here: whether the engine keeps it isn't documented, and its few bytes
// are a better loss than a crash.
class Arguments final : public RE::BSScript::IFunctionArguments {
public:
    Arguments& Form(const RE::TESForm* form) { return Add({Type::Form, form ? form->GetFormID() : 0, nullptr, 0}); }
    Arguments& Text(const char* text) { return Add({Type::Text, 0, text, 0}); }   // a literal: kept as it is
    Arguments& Number(int number) { return Add({Type::Number, 0, nullptr, number}); }
    Arguments& Truth(bool truth) { return Add({Type::Truth, 0, nullptr, truth ? 1 : 0}); }

    bool operator()(RE::BSScrapArray<Variable>& to) const override {
        to.resize(static_cast<std::uint32_t>(count_));
        for (std::uint32_t i = 0; i < count_; ++i) {
            const Value& value = values_[i];
            switch (value.type) {
                case Type::Text: to[i].SetString(value.text); break;
                case Type::Number: to[i].SetSInt(value.number); break;
                case Type::Truth: to[i].SetBool(value.number != 0); break;
                case Type::Form: {
                    to[i].SetNone();
                    auto* form = value.form != 0 ? RE::TESForm::LookupByID(value.form) : nullptr;
                    if (auto* actor = form ? form->As<RE::Actor>() : nullptr) to[i].Pack(actor);
                    else if (auto* reference = form ? form->As<RE::TESObjectREFR>() : nullptr) to[i].Pack(reference);
                    break;
                }
            }
        }
        return true;
    }

private:
    enum class Type { Form, Text, Number, Truth };
    struct Value {
        Type type = Type::Form;
        RE::FormID form = 0;
        const char* text = nullptr;
        int number = 0;
    };
    Arguments& Add(Value value) {
        if (count_ < values_.size()) values_[count_++] = value;
        return *this;
    }
    std::array<Value, 3> values_{};
    std::size_t count_ = 0;
};

using Callback = RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>;

bool Storage(const char* function, Arguments* arguments, Reply reply) {
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    if (!vm) return false;
    Callback callback(new Result(std::move(reply)));
    return vm->DispatchStaticCall("StorageUtil", function, arguments, callback);
}

}  // namespace

bool Int(RE::TESForm* of, const char* key, int missing, Reply reply) {
    return Storage("GetIntValue", &(new Arguments)->Form(of).Text(key).Number(missing), std::move(reply));
}

bool String(RE::TESForm* of, const char* key, Reply reply) {
    return Storage("GetStringValue", &(new Arguments)->Form(of).Text(key).Text(""), std::move(reply));
}

bool Form(RE::TESForm* of, const char* key, Reply reply) {
    return Storage("GetFormValue", &(new Arguments)->Form(of).Text(key).Form(nullptr), std::move(reply));
}

bool ListCount(const char* key, Reply reply) {
    return Storage("FormListCount", &(new Arguments)->Form(nullptr).Text(key), std::move(reply));
}

bool ListAt(const char* key, int index, Reply reply) {
    return Storage("FormListGet", &(new Arguments)->Form(nullptr).Text(key).Number(index), std::move(reply));
}

bool Command(RE::TESQuest* quest, const char* script, const char* function, RE::Actor* actor, std::optional<bool> second, Reply reply) {
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
    if (!quest || !actor || !policy) return false;
    const RE::VMHandle handle = policy->GetHandleForObject(static_cast<RE::VMTypeID>(quest->GetFormType()), quest);
    RE::BSTSmartPointer<RE::BSScript::Object> object;
    if (!vm->FindBoundObject(handle, script, object) || !object) return false;
    auto* arguments = new Arguments;
    arguments->Form(actor);
    if (second) arguments->Truth(*second);
    Callback callback(new Result(std::move(reply)));
    return vm->DispatchMethodCall(object, function, arguments, callback);
}

}  // namespace bridge::papyrus
