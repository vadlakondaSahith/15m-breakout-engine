#include "Json.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace trading {

namespace {

class Parser {
public:
    explicit Parser(const std::string& src) : src_(src), pos_(0), line_(1), col_(1) {}

    bool parseRoot(JsonValue& out, std::string& err) {
        skipWhitespace();
        if (!parseValue(out, err)) return false;
        skipWhitespace();
        if (pos_ < src_.size()) {
            err = formatError("Unexpected trailing characters");
            return false;
        }
        return true;
    }

private:
    const std::string& src_;
    size_t pos_;
    int line_;
    int col_;

    char peek() const { return pos_ < src_.size() ? src_[pos_] : '\0'; }
    char advance() {
        char c = src_[pos_++];
        if (c == '\n') {
            ++line_;
            col_ = 1;
        } else {
            ++col_;
        }
        return c;
    }

    void skipWhitespace() {
        while (pos_ < src_.size()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    std::string formatError(const std::string& msg) const {
        std::ostringstream oss;
        oss << msg << " at line " << line_ << ", column " << col_;
        return oss.str();
    }

    bool parseValue(JsonValue& out, std::string& err) {
        skipWhitespace();
        if (pos_ >= src_.size()) {
            err = formatError("Unexpected end of JSON input");
            return false;
        }
        char c = peek();
        if (c == '{') return parseObject(out, err);
        if (c == '[') return parseArray(out, err);
        if (c == '"') {
            std::string s;
            if (!parseString(s, err)) return false;
            out = JsonValue(s);
            return true;
        }
        if (c == 't') return parseLiteral("true", JsonValue(true), out, err);
        if (c == 'f') return parseLiteral("false", JsonValue(false), out, err);
        if (c == 'n') return parseLiteral("null", JsonValue(), out, err);
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out, err);
        }
        err = formatError(std::string("Unexpected character '") + c + "'");
        return false;
    }

    bool parseLiteral(const char* lit, const JsonValue& val, JsonValue& out, std::string& err) {
        for (size_t i = 0; lit[i] != '\0'; ++i) {
            if (pos_ >= src_.size() || peek() != lit[i]) {
                err = formatError(std::string("Expected '") + lit + "'");
                return false;
            }
            advance();
        }
        out = val;
        return true;
    }

    bool parseString(std::string& out, std::string& err) {
        if (peek() != '"') {
            err = formatError("Expected '\"'");
            return false;
        }
        advance();
        out.clear();
        while (pos_ < src_.size()) {
            char c = advance();
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    err = formatError("Unterminated escape sequence");
                    return false;
                }
                char e = advance();
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default:
                        err = formatError("Unsupported escape sequence");
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        err = formatError("Unterminated string literal");
        return false;
    }

    bool parseNumber(JsonValue& out, std::string& err) {
        size_t start = pos_;
        if (peek() == '-') advance();
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(peek()))) {
            err = formatError("Invalid number");
            return false;
        }
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
            advance();
        }
        if (pos_ < src_.size() && peek() == '.') {
            advance();
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(peek()))) {
                err = formatError("Invalid decimal number");
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
                advance();
            }
        }
        if (pos_ < src_.size() && (peek() == 'e' || peek() == 'E')) {
            advance();
            if (pos_ < src_.size() && (peek() == '+' || peek() == '-')) advance();
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(peek()))) {
                err = formatError("Invalid exponent in number");
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
                advance();
            }
        }
        std::string num_str = src_.substr(start, pos_ - start);
        char* end_ptr = nullptr;
        double val = std::strtod(num_str.c_str(), &end_ptr);
        if (end_ptr == num_str.c_str()) {
            err = formatError("Failed to parse number");
            return false;
        }
        out = JsonValue(val);
        return true;
    }

    bool parseArray(JsonValue& out, std::string& err) {
        advance(); // '['
        JsonValue::Array arr;
        skipWhitespace();
        if (peek() == ']') {
            advance();
            out = JsonValue(arr);
            return true;
        }
        while (true) {
            JsonValue item;
            if (!parseValue(item, err)) return false;
            arr.push_back(item);
            skipWhitespace();
            if (peek() == ']') {
                advance();
                out = JsonValue(arr);
                return true;
            }
            if (peek() != ',') {
                err = formatError("Expected ',' or ']' in array");
                return false;
            }
            advance();
        }
    }

    bool parseObject(JsonValue& out, std::string& err) {
        advance(); // '{'
        JsonValue::Object obj;
        skipWhitespace();
        if (peek() == '}') {
            advance();
            out = JsonValue(obj);
            return true;
        }
        while (true) {
            skipWhitespace();
            if (peek() != '"') {
                err = formatError("Expected string key in object");
                return false;
            }
            std::string key;
            if (!parseString(key, err)) return false;
            skipWhitespace();
            if (peek() != ':') {
                err = formatError("Expected ':' after object key");
                return false;
            }
            advance();
            JsonValue val;
            if (!parseValue(val, err)) return false;
            obj[key] = val;
            skipWhitespace();
            if (peek() == '}') {
                advance();
                out = JsonValue(obj);
                return true;
            }
            if (peek() != ',') {
                err = formatError("Expected ',' or '}' in object");
                return false;
            }
            advance();
        }
    }
};

const JsonValue& nullJsonValue() {
    static const JsonValue kNull;
    return kNull;
}

} // namespace

bool JsonValue::hasKey(const std::string& key) const {
    if (!isObject()) return false;
    return obj_val_.find(key) != obj_val_.end();
}

const JsonValue& JsonValue::get(const std::string& key) const {
    if (!isObject()) return nullJsonValue();
    Object::const_iterator it = obj_val_.find(key);
    if (it == obj_val_.end()) return nullJsonValue();
    return it->second;
}

std::string JsonValue::getString(const std::string& key, const std::string& fallback) const {
    const JsonValue& v = get(key);
    return v.isString() ? v.asString() : fallback;
}

double JsonValue::getDouble(const std::string& key, double fallback) const {
    const JsonValue& v = get(key);
    return v.isNumber() ? v.asDouble(fallback) : fallback;
}

int JsonValue::getInt(const std::string& key, int fallback) const {
    const JsonValue& v = get(key);
    return v.isNumber() ? v.asInt(fallback) : fallback;
}

bool JsonValue::getBool(const std::string& key, bool fallback) const {
    const JsonValue& v = get(key);
    return v.isBool() ? v.asBool(fallback) : fallback;
}

bool JsonValue::parse(const std::string& input, JsonValue& out_value, std::string& out_error) {
    Parser parser(input);
    return parser.parseRoot(out_value, out_error);
}

bool JsonValue::parseFile(const std::string& path, JsonValue& out_value, std::string& out_error) {
    std::ifstream ifs(path.c_str(), std::ios::in);
    if (!ifs.is_open()) {
        out_error = "Failed to open JSON file: " + path;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parse(oss.str(), out_value, out_error);
}

} // namespace trading
