#pragma once

#include <variant>
#include <vector>
#include <unordered_map>
#include <string>
#include <type_traits>
#include <initializer_list>
#include <stdexcept>
#include <cctype>
#include <sstream>
#include <iostream>

namespace carroll {
class json {
public:
    using array = std::vector<json>;
    using object = std::unordered_map<std::string, json>;
    using value_t = std::variant<std::monostate, bool, double, std::string, array, object>;

private:
    value_t m_value;

public:
    json() noexcept : m_value(std::monostate{}) {}
    json(std::nullptr_t) noexcept : m_value(std::monostate{}) {}
    json(bool b) noexcept : m_value(b) {}
    json(int i) noexcept : m_value(static_cast<double>(i)) {}
    json(double d) noexcept : m_value(d) {}
    json(const char* s) : m_value(std::string(s)) {}
    json(const std::string& s) : m_value(s) {}
    json(std::string&& s) : m_value(std::move(s)) {}
    json(array a) : m_value(std::move(a)) {}
    json(object o) : m_value(std::move(o)) {}

    template<typename T>
    json(std::initializer_list<T> init, std::enable_if_t<std::is_constructible_v<object::value_type, T>, int>* = 0)
        : m_value(object{}) {
        auto &o = std::get<object>(m_value);
        for (auto &p : init) o.emplace(p.first, p.second);
    }

    template<typename T>
    json(std::initializer_list<T> init, std::enable_if_t<!std::is_constructible_v<object::value_type, T>, int>* = 0)
        : m_value(array{}) {
        auto &a = std::get<array>(m_value);
        for (auto &e : init) a.emplace_back(e);
    }

    json(const json&) = default;
    json(json&&) noexcept = default;
    json& operator=(const json&) = default;
    json& operator=(json&&) noexcept = default;

    bool is_null() const noexcept { return std::holds_alternative<std::monostate>(m_value); }
    bool is_boolean() const noexcept { return std::holds_alternative<bool>(m_value); }
    bool is_number() const noexcept { return std::holds_alternative<double>(m_value); }
    bool is_string() const noexcept { return std::holds_alternative<std::string>(m_value); }
    bool is_array() const noexcept { return std::holds_alternative<array>(m_value); }
    bool is_object() const noexcept { return std::holds_alternative<object>(m_value); }

    json& operator[](const std::string& key) {
        if (!is_object()) m_value = object{};
        return std::get<object>(m_value)[key];
    }

    const json& operator[](const std::string& key) const {
        if (!is_object()) throw std::runtime_error("not an object");
        return std::get<object>(m_value).at(key);
    }

    json& operator[](size_t idx) {
        if (!is_array()) throw std::runtime_error("not an array");
        return std::get<array>(m_value).at(idx);
    }

    const json& operator[](size_t idx) const {
        if (!is_array()) throw std::runtime_error("not an array");
        return std::get<array>(m_value).at(idx);
    }

    bool contains(const std::string& key) const {
        if (!is_object()) return false;
        const auto &o = std::get<object>(m_value);
        return o.find(key) != o.end();
    }

    size_t size() const noexcept {
        if (is_array()) return std::get<array>(m_value).size();
        if (is_object()) return std::get<object>(m_value).size();
        return 0;
    }

    template<typename T>
    T get() const {
        if constexpr (std::is_same_v<T, std::string>) {
            if (!is_string()) throw std::runtime_error("type mismatch: not a string");
            return std::get<std::string>(m_value);
        }
        else if constexpr (std::is_same_v<T, double>) {
            if (!is_number()) throw std::runtime_error("type mismatch: not a number");
            return std::get<double>(m_value);
        }
        else if constexpr (std::is_same_v<T, bool>) {
            if (!is_boolean()) throw std::runtime_error("type mismatch: not a boolean");
            return std::get<bool>(m_value);
        }
        else if constexpr (std::is_same_v<T, array>) {
            if (!is_array()) throw std::runtime_error("type mismatch: not an array");
            return std::get<array>(m_value);
        }
        else if constexpr (std::is_same_v<T, object>) {
            if (!is_object()) throw std::runtime_error("type mismatch: not an object");
            return std::get<object>(m_value);
        }
        else {
            static_assert(!sizeof(T), "Unsupported get<T>() type");
        }
    }

    std::string dump(int indent = -1) const {
        std::ostringstream ss;
        dump_impl(ss, 0, indent);
        return ss.str();
    }

    friend std::ostream& operator<<(std::ostream& os, const json& j) {
        os << j.dump(4);
        return os;
    }

    static json parse(const std::string& input) {
        JsonParser p(input);
        return p.parse_value_top();
    }

private:
    void dump_impl(std::ostringstream& ss, int depth, int indent) const {
        if (is_null()) {
            ss << "null";
        }
        else if (is_boolean()) {
            ss << (std::get<bool>(m_value) ? "true" : "false");
        }
        else if (is_number()) {
            ss << std::get<double>(m_value);
        }
        else if (is_string()) {
            ss << '"' << escape_string(std::get<std::string>(m_value)) << '"';
        }
        else if (is_array()) {
            const auto &a = std::get<array>(m_value);
            if (indent > 0) {
                ss << "[\n";
                for (size_t i = 0; i < a.size(); ++i) {
                    ss << std::string((depth + 1) * indent, ' ');
                    a[i].dump_impl(ss, depth + 1, indent);
                    if (i + 1 < a.size()) ss << ',';
                    ss << '\n';
                }
                ss << std::string(depth * indent, ' ') << ']';
            } else {
                ss << '[';
                for (size_t i = 0; i < a.size(); ++i) {
                    a[i].dump_impl(ss, depth, indent);
                    if (i + 1 < a.size()) ss << ',';
                }
                ss << ']';
            }
        }
        else if (is_object()) {
            const auto &o = std::get<object>(m_value);
            if (indent > 0) {
                ss << "{\n";
                size_t i = 0;
                for (const auto &p : o) {
                    ss << std::string((depth + 1) * indent, ' ');
                    ss << '"' << escape_string(p.first) << "\": ";
                    p.second.dump_impl(ss, depth + 1, indent);
                    if (++i < o.size()) ss << ',';
                    ss << '\n';
                }
                ss << std::string(depth * indent, ' ') << '}';
            } else {
                ss << '{';
                size_t i = 0;
                for (const auto &p : o) {
                    ss << '"' << escape_string(p.first) << "\":";
                    p.second.dump_impl(ss, depth, indent);
                    if (++i < o.size()) ss << ',';
                }
                ss << '}';
            }
        }
    }

    static std::string escape_string(const std::string& s) {
        std::string out;
        for (char c : s) {
            switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                out += c;
            }
        }
        return out;
    }

    class JsonParser {
    private:
        const std::string& m_Source;
        std::size_t m_Position;

    public:
        JsonParser(const std::string& source) : m_Source(source), m_Position(0) {}

        json parse_value_top() {
            skip_whitespace();
            return parse_value();
        }

    private:
        void skip_whitespace() {
            while (m_Position < m_Source.size() && std::isspace(static_cast<unsigned char>(m_Source[m_Position]))) ++m_Position;
        }

        std::string parse_string() {
            std::string result;
            if (m_Position >= m_Source.size() || m_Source[m_Position] != '"') throw std::runtime_error("Expected '\"' at start of string.");
            ++m_Position;
            while (m_Position < m_Source.size() && m_Source[m_Position] != '"') {
                if (m_Source[m_Position] == '\\') {
                    ++m_Position;
                    if (m_Position >= m_Source.size()) throw std::runtime_error("Invalid escape sequence in string.");
                    switch (m_Source[m_Position]) {
                    case '"': result += '"'; break;
                    case '\\': result += '\\'; break;
                    case 'b': result += '\b'; break;
                    case 'f': result += '\f'; break;
                    case 'n': result += '\n'; break;
                    case 'r': result += '\r'; break;
                    case 't': result += '\t'; break;
                    default: throw std::runtime_error("Invalid escape sequence in string.");
                    }
                } else {
                    result += m_Source[m_Position];
                }
                ++m_Position;
            }
            if (m_Position >= m_Source.size() || m_Source[m_Position] != '"') throw std::runtime_error("Unterminated string literal in input.");
            ++m_Position;
            return result;
        }

        double parse_number() {
            size_t start = m_Position;
            bool seenDot = false;
            bool seenDash = false;
            if (m_Position < m_Source.size() && (m_Source[m_Position] == '-' )) ++m_Position;
            while (m_Position < m_Source.size() && (std::isdigit(static_cast<unsigned char>(m_Source[m_Position])) || m_Source[m_Position] == '.')) {
                if (m_Source[m_Position] == '.') {
                    if (seenDot) throw std::runtime_error("Improperly formatted numeric literal in JSON input.");
                    seenDot = true;
                }
                ++m_Position;
            }
            return std::stod(m_Source.substr(start, m_Position - start));
        }

        array parse_array() {
            array values;
            ++m_Position; // skip '['
            skip_whitespace();
            while (m_Position < m_Source.size() && m_Source[m_Position] != ']') {
                values.emplace_back(parse_value());
                skip_whitespace();
                if (m_Position < m_Source.size() && m_Source[m_Position] == ',') { ++m_Position; skip_whitespace(); }
                else if (m_Position < m_Source.size() && m_Source[m_Position] != ']') throw std::runtime_error("Expected ',' or ']' in array.");
            }
            if (m_Position >= m_Source.size() || m_Source[m_Position] != ']') throw std::runtime_error("Unterminated array in JSON input.");
            ++m_Position;
            return values;
        }

        object parse_object() {
            object obj;
            ++m_Position; // skip '{'
            skip_whitespace();
            while (m_Position < m_Source.size() && m_Source[m_Position] != '}') {
                std::string key = parse_string();
                skip_whitespace();
                if (m_Position >= m_Source.size() || m_Source[m_Position] != ':') throw std::runtime_error("Expected ':' after key in JSON input.");
                ++m_Position; skip_whitespace();
                json val = parse_value();
                obj.emplace(std::move(key), std::move(val));
                skip_whitespace();
                if (m_Position < m_Source.size() && m_Source[m_Position] == ',') { ++m_Position; skip_whitespace(); }
                else if (m_Position < m_Source.size() && m_Source[m_Position] != '}') throw std::runtime_error("Expected ',' or '}' in object in JSON input.");
            }
            if (m_Position >= m_Source.size() || m_Source[m_Position] != '}') throw std::runtime_error("Unterminated object in JSON input.");
            ++m_Position;
            return obj;
        }

        json parse_value() {
            skip_whitespace();
            if (m_Position >= m_Source.size()) throw std::runtime_error("Unexpected end of input while parsing value.");
            char c = m_Source[m_Position];
            if (c == '"') return json(parse_string());
            if (c == '{') return json(parse_object());
            if (c == '[') return json(parse_array());
            if (c == 't' && m_Source.compare(m_Position, 4, "true") == 0) { m_Position += 4; return json(true); }
            if (c == 'f' && m_Source.compare(m_Position, 5, "false") == 0) { m_Position += 5; return json(false); }
            if (c == 'n' && m_Source.compare(m_Position, 4, "null") == 0) { m_Position += 4; return json(nullptr); }
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '-') return json(parse_number());
            throw std::runtime_error("Invalid JSON value in input.");
        }
    };
};

} // namespace carroll
