// json.h - a small, dependency-free JSON value, parser and serializer.
// Sufficient for the configuration file; strings are UTF-8.
#pragma once

#include <string>
#include <vector>

namespace json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    Value(bool b) : type_(Type::Bool), bool_(b) {}
    Value(double n) : type_(Type::Number), number_(n) {}
    Value(int n) : type_(Type::Number), number_(n) {}
    Value(const char* s) : type_(Type::String), string_(s) {}
    Value(std::string s) : type_(Type::String), string_(std::move(s)) {}

    static Value makeArray();
    static Value makeObject();

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const { return isBool() ? bool_ : fallback; }
    double asNumber(double fallback = 0.0) const { return isNumber() ? number_ : fallback; }
    const std::string& asString() const;

    // Arrays.
    const std::vector<Value>& items() const { return items_; }
    void push(Value v);

    // Objects (insertion order is preserved).
    const Value* find(const std::string& key) const;
    void set(const std::string& key, Value v);
    const std::vector<std::string>& keys() const { return keys_; }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Value> items_;      // array items, or object values
    std::vector<std::string> keys_; // object keys (parallel to items_)
};

bool parse(const std::string& text, Value& out, std::string& error);
std::string serialize(const Value& v, int indent = 2);

}  // namespace json
