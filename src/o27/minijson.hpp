#pragma once

#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace minijson {

class Value {
  public:
    using array_type = std::vector<Value>;
    using object_type = std::map<std::string, Value>;
    using storage_type =
        std::variant<std::nullptr_t, bool, std::int64_t, std::string, array_type, object_type>;

    Value() : value_(nullptr) {}
    explicit Value(std::nullptr_t) : value_(nullptr) {}
    explicit Value(bool value) : value_(value) {}
    explicit Value(std::int64_t value) : value_(value) {}
    explicit Value(std::string value) : value_(std::move(value)) {}
    explicit Value(array_type value) : value_(std::move(value)) {}
    explicit Value(object_type value) : value_(std::move(value)) {}

    [[nodiscard]] const array_type& as_array() const {
        return get<array_type>("array");
    }

    [[nodiscard]] const object_type& as_object() const {
        return get<object_type>("object");
    }

    [[nodiscard]] const std::string& as_string() const {
        return get<std::string>("string");
    }

    [[nodiscard]] std::int64_t as_integer() const {
        return get<std::int64_t>("integer");
    }

    [[nodiscard]] bool as_bool() const {
        return get<bool>("boolean");
    }

    [[nodiscard]] const Value& at(const std::string& key) const {
        const auto& object = as_object();
        const auto iter = object.find(key);
        if (iter == object.end()) {
            throw std::runtime_error("missing JSON key: " + key);
        }
        return iter->second;
    }

    [[nodiscard]] bool contains(const std::string& key) const {
        const auto& object = as_object();
        return object.find(key) != object.end();
    }

  private:
    template <typename T>
    [[nodiscard]] const T& get(const char* expected) const {
        const auto* result = std::get_if<T>(&value_);
        if (result == nullptr) {
            throw std::runtime_error(std::string("JSON type mismatch, expected ") + expected);
        }
        return *result;
    }

    storage_type value_;
};

class Parser {
  public:
    explicit Parser(std::string_view input) : input_(input) {}

    [[nodiscard]] Value parse() {
        skip_space();
        Value result = parse_value();
        skip_space();
        if (position_ != input_.size()) {
            fail("trailing characters");
        }
        return result;
    }

  private:
    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error("JSON parse error at byte " + std::to_string(position_) +
                                 ": " + message);
    }

    void skip_space() {
        while (position_ < input_.size() &&
               std::isspace(static_cast<unsigned char>(input_[position_])) != 0) {
            ++position_;
        }
    }

    [[nodiscard]] char peek() const {
        if (position_ >= input_.size()) {
            fail("unexpected end of input");
        }
        return input_[position_];
    }

    char take() {
        const char value = peek();
        ++position_;
        return value;
    }

    void expect(char wanted) {
        if (take() != wanted) {
            fail(std::string("expected '") + wanted + "'");
        }
    }

    void expect_literal(std::string_view literal) {
        if (input_.substr(position_, literal.size()) != literal) {
            fail("expected " + std::string(literal));
        }
        position_ += literal.size();
    }

    [[nodiscard]] Value parse_value() {
        skip_space();
        switch (peek()) {
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case '"':
            return Value(parse_string());
        case 't':
            expect_literal("true");
            return Value(true);
        case 'f':
            expect_literal("false");
            return Value(false);
        case 'n':
            expect_literal("null");
            return Value(nullptr);
        default:
            if (peek() == '-' || std::isdigit(static_cast<unsigned char>(peek())) != 0) {
                return Value(parse_integer());
            }
            fail("unexpected token");
        }
    }

    [[nodiscard]] Value parse_object() {
        expect('{');
        skip_space();
        Value::object_type result;
        if (peek() == '}') {
            ++position_;
            return Value(std::move(result));
        }
        for (;;) {
            skip_space();
            if (peek() != '"') {
                fail("object key must be a string");
            }
            std::string key = parse_string();
            skip_space();
            expect(':');
            skip_space();
            auto inserted = result.emplace(std::move(key), parse_value());
            if (!inserted.second) {
                fail("duplicate object key");
            }
            skip_space();
            const char separator = take();
            if (separator == '}') {
                return Value(std::move(result));
            }
            if (separator != ',') {
                fail("expected ',' or '}'");
            }
        }
    }

    [[nodiscard]] Value parse_array() {
        expect('[');
        skip_space();
        Value::array_type result;
        if (peek() == ']') {
            ++position_;
            return Value(std::move(result));
        }
        for (;;) {
            result.push_back(parse_value());
            skip_space();
            const char separator = take();
            if (separator == ']') {
                return Value(std::move(result));
            }
            if (separator != ',') {
                fail("expected ',' or ']'");
            }
            skip_space();
        }
    }

    static void append_utf8(std::string& output, std::uint32_t codepoint) {
        if (codepoint <= 0x7fU) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7ffU) {
            output.push_back(static_cast<char>(0xc0U | (codepoint >> 6U)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        } else {
            output.push_back(static_cast<char>(0xe0U | (codepoint >> 12U)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        }
    }

    [[nodiscard]] std::string parse_string() {
        expect('"');
        std::string result;
        while (true) {
            const char value = take();
            if (value == '"') {
                return result;
            }
            if (static_cast<unsigned char>(value) < 0x20U) {
                fail("control character in string");
            }
            if (value != '\\') {
                result.push_back(value);
                continue;
            }
            const char escaped = take();
            switch (escaped) {
            case '"':
            case '\\':
            case '/':
                result.push_back(escaped);
                break;
            case 'b':
                result.push_back('\b');
                break;
            case 'f':
                result.push_back('\f');
                break;
            case 'n':
                result.push_back('\n');
                break;
            case 'r':
                result.push_back('\r');
                break;
            case 't':
                result.push_back('\t');
                break;
            case 'u': {
                std::uint32_t codepoint = 0;
                for (int index = 0; index < 4; ++index) {
                    const char digit = take();
                    codepoint <<= 4U;
                    if (digit >= '0' && digit <= '9') {
                        codepoint += static_cast<std::uint32_t>(digit - '0');
                    } else if (digit >= 'a' && digit <= 'f') {
                        codepoint += static_cast<std::uint32_t>(digit - 'a' + 10);
                    } else if (digit >= 'A' && digit <= 'F') {
                        codepoint += static_cast<std::uint32_t>(digit - 'A' + 10);
                    } else {
                        fail("invalid unicode escape");
                    }
                }
                append_utf8(result, codepoint);
                break;
            }
            default:
                fail("invalid string escape");
            }
        }
    }

    [[nodiscard]] std::int64_t parse_integer() {
        const std::size_t begin = position_;
        if (peek() == '-') {
            ++position_;
        }
        if (position_ >= input_.size() ||
            std::isdigit(static_cast<unsigned char>(input_[position_])) == 0) {
            fail("invalid number");
        }
        while (position_ < input_.size() &&
               std::isdigit(static_cast<unsigned char>(input_[position_])) != 0) {
            ++position_;
        }
        const std::string token(input_.substr(begin, position_ - begin));
        std::size_t consumed = 0;
        const std::int64_t value = std::stoll(token, &consumed);
        if (consumed != token.size()) {
            fail("invalid integer");
        }
        return value;
    }

    std::string_view input_;
    std::size_t position_ = 0;
};

inline Value parse_file(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("cannot open JSON file: " + path);
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    const std::string text = buffer.str();
    return Parser(text).parse();
}

} // namespace minijson
