// A small JSON reader, enough for Vortex's deployment list (vortex.deployment*.json)
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace BackupTools::Json
{
struct Value
{
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    const Value* Get(const std::string& aKey) const;
};

// false (and aError set) when the text isn't valid JSON
bool Parse(const std::string& aText, Value& aOut, std::string* aError = nullptr);
} // namespace BackupTools::Json
