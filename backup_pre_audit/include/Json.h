#ifndef TRADING_JSON_H
#define TRADING_JSON_H

#include <map>
#include <string>
#include <vector>

namespace trading {

class JsonValue {
public:
    enum class Type {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;

    JsonValue() : type_(Type::Null), bool_val_(false), num_val_(0.0) {}
    explicit JsonValue(bool b) : type_(Type::Bool), bool_val_(b), num_val_(0.0) {}
    explicit JsonValue(double n) : type_(Type::Number), bool_val_(false), num_val_(n) {}
    explicit JsonValue(const std::string& s) : type_(Type::String), bool_val_(false), num_val_(0.0), str_val_(s) {}
    explicit JsonValue(const Array& a) : type_(Type::Array), bool_val_(false), num_val_(0.0), arr_val_(a) {}
    explicit JsonValue(const Object& o) : type_(Type::Object), bool_val_(false), num_val_(0.0), obj_val_(o) {}

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const { return isBool() ? bool_val_ : fallback; }
    double asDouble(double fallback = 0.0) const { return isNumber() ? num_val_ : fallback; }
    int asInt(int fallback = 0) const { return isNumber() ? static_cast<int>(num_val_) : fallback; }
    const std::string& asString() const { return str_val_; }
    const Array& asArray() const { return arr_val_; }
    const Object& asObject() const { return obj_val_; }

    bool hasKey(const std::string& key) const;
    const JsonValue& get(const std::string& key) const;

    std::string getString(const std::string& key, const std::string& fallback = "") const;
    double getDouble(const std::string& key, double fallback = 0.0) const;
    int getInt(const std::string& key, int fallback = 0) const;
    bool getBool(const std::string& key, bool fallback = false) const;

    static bool parse(const std::string& input, JsonValue& out_value, std::string& out_error);
    static bool parseFile(const std::string& path, JsonValue& out_value, std::string& out_error);

private:
    Type type_;
    bool bool_val_;
    double num_val_;
    std::string str_val_;
    Array arr_val_;
    Object obj_val_;
};

} // namespace trading

#endif // TRADING_JSON_H
