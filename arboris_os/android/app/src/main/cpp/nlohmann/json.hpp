#ifndef NLOHMANN_JSON_HPP
#define NLOHMANN_JSON_HPP

#include <string>
#include <vector>
#include <unordered_map>
#include <sstream>
#include <algorithm>
#include <iostream>
#include <cstddef>
#include <type_traits>

namespace nlohmann {

class json {
public:
    enum Type { NULL_T, STRING_T, NUMBER_T, OBJECT_T, ARRAY_T, BOOL_T };
    Type type = NULL_T;
    std::string str_val;
    double num_val = 0.0;
    bool bool_val = false;
    std::unordered_map<std::string, json> obj_val;
    std::vector<json> arr_val;

    json() : type(NULL_T) {}
    json(std::nullptr_t) : type(NULL_T) {}
    json(const std::string& s) : type(STRING_T), str_val(s) {}
    json(const char* s) : type(STRING_T), str_val(s) {}
    json(double n) : type(NUMBER_T), num_val(n) {}
    json(int n) : type(NUMBER_T), num_val(static_cast<double>(n)) {}
    json(unsigned int n) : type(NUMBER_T), num_val(static_cast<double>(n)) {}
    json(long long n) : type(NUMBER_T), num_val(static_cast<double>(n)) {}
    json(unsigned long long n) : type(NUMBER_T), num_val(static_cast<double>(n)) {}
    json(bool b) : type(BOOL_T), bool_val(b) {}
    json(const std::unordered_map<std::string, json>& o) : type(OBJECT_T), obj_val(o) {}
    json(const std::vector<json>& a) : type(ARRAY_T), arr_val(a) {}
    json(const std::vector<uint32_t>& v) : type(ARRAY_T) {
        for (uint32_t x : v) arr_val.push_back(json(static_cast<double>(x)));
    }
    json(const std::vector<float>& v) : type(ARRAY_T) {
        for (float x : v) arr_val.push_back(json(static_cast<double>(x)));
    }
    json(std::initializer_list<std::pair<const std::string, json>> l) : type(OBJECT_T) {
        for (auto& p : l) obj_val[p.first] = p.second;
    }

    json& operator=(std::initializer_list<std::pair<const std::string, json>> l) {
        type = OBJECT_T;
        obj_val.clear();
        for (auto& p : l) obj_val[p.first] = p.second;
        return *this;
    }

    template<typename T>
    T get() const {
        if constexpr (std::is_same_v<T, std::string>) {
            return str_val;
        } else if constexpr (std::is_same_v<T, uint64_t>) {
            return static_cast<uint64_t>(num_val);
        } else if constexpr (std::is_same_v<T, uint32_t>) {
            return static_cast<uint32_t>(num_val);
        } else if constexpr (std::is_same_v<T, float>) {
            return static_cast<float>(num_val);
        } else if constexpr (std::is_same_v<T, bool>) {
            return bool_val;
        }
        return T{};
    }

    json& operator[](const std::string& key) {
        if (type == NULL_T) type = OBJECT_T;
        return obj_val[key];
    }

    const json& operator[](const std::string& key) const {
        if (type != OBJECT_T) {
            static const json null_json;
            return null_json;
        }
        auto it = obj_val.find(key);
        if (it != obj_val.end()) return it->second;
        static const json null_json;
        return null_json;
    }

    json& operator[](size_t index) {
        if (type == NULL_T) type = ARRAY_T;
        if (index >= arr_val.size()) arr_val.resize(index + 1);
        return arr_val[index];
    }

    const json& operator[](size_t index) const {
        if (type != ARRAY_T || index >= arr_val.size()) {
            static const json null_json;
            return null_json;
        }
        return arr_val[index];
    }

    std::string dump() const {
        std::stringstream ss;
        if (type == NULL_T) {
            ss << "null";
        } else if (type == STRING_T) {
            ss << "\"" << escape_string(str_val) << "\"";
        } else if (type == NUMBER_T) {
            ss << num_val;
        } else if (type == BOOL_T) {
            ss << (bool_val ? "true" : "false");
        } else if (type == ARRAY_T) {
            ss << "[";
            for (size_t i = 0; i < arr_val.size(); ++i) {
                if (i > 0) ss << ",";
                ss << arr_val[i].dump();
            }
            ss << "]";
        } else if (type == OBJECT_T) {
            ss << "{";
            bool first = true;
            for (auto& p : obj_val) {
                if (!first) ss << ",";
                first = false;
                ss << "\"" << escape_string(p.first) << "\":" << p.second.dump();
            }
            ss << "}";
        }
        return ss.str();
    }

    static json parse(const std::string& json_str) {
        size_t index = 0;
        return parse_value(json_str, index);
    }

private:
    std::string escape_string(const std::string& s) const {
        std::string out;
        for (char c : s) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else out += c;
        }
        return out;
    }

    static void skip_whitespace(const std::string& s, size_t& i) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) {
            i++;
        }
    }

    static json parse_value(const std::string& s, size_t& i) {
        skip_whitespace(s, i);
        if (i >= s.size()) return json();

        if (s[i] == '"') {
            return parse_string(s, i);
        } else if (s[i] == '{') {
            return parse_object(s, i);
        } else if (s[i] == '[') {
            return parse_array(s, i);
        } else if (s[i] == 't' || s[i] == 'f') {
            return parse_bool(s, i);
        } else if (s[i] == 'n') {
            if (s.substr(i, 4) == "null") {
                i += 4;
                return json();
            }
        } else if (s[i] == '-' || (s[i] >= '0' && s[i] <= '9')) {
            return parse_number(s, i);
        }
        return json();
    }

    static json parse_string(const std::string& s, size_t& i) {
        i++; // skip '"'
        std::string val;
        while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\' && i + 1 < s.size()) {
                i++;
                if (s[i] == '"') val += '"';
                else if (s[i] == '\\') val += '\\';
                else if (s[i] == 'n') val += '\n';
                else if (s[i] == 'r') val += '\r';
                else if (s[i] == 't') val += '\t';
                else val += s[i];
            } else {
                val += s[i];
            }
            i++;
        }
        if (i < s.size()) i++; // skip '"'
        return json(val);
    }

    static json parse_number(const std::string& s, size_t& i) {
        size_t start = i;
        if (s[i] == '-') i++;
        while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) {
            i++;
        }
        double val = 0.0;
        double sign = 1.0;
        size_t idx = start;
        if (s[idx] == '-') {
            sign = -1.0;
            idx++;
        }
        while (idx < i && s[idx] >= '0' && s[idx] <= '9') {
            val = val * 10.0 + (s[idx] - '0');
            idx++;
        }
        if (idx < i && s[idx] == '.') {
            idx++;
            double factor = 0.1;
            while (idx < i && s[idx] >= '0' && s[idx] <= '9') {
                val += (s[idx] - '0') * factor;
                factor *= 0.1;
                idx++;
            }
        }
        return json(val * sign);
    }

    static json parse_bool(const std::string& s, size_t& i) {
        if (s[i] == 't') {
            if (s.substr(i, 4) == "true") {
                i += 4;
                return json(true);
            }
        } else {
            if (s.substr(i, 5) == "false") {
                i += 5;
                return json(false);
            }
        }
        return json(false);
    }

    static json parse_array(const std::string& s, size_t& i) {
        i++; // skip '['
        std::vector<json> arr;
        skip_whitespace(s, i);
        if (i < s.size() && s[i] == ']') {
            i++;
            return json(arr);
        }
        while (i < s.size()) {
            arr.push_back(parse_value(s, i));
            skip_whitespace(s, i);
            if (i < s.size() && s[i] == ']') {
                i++;
                break;
            }
            if (i < s.size() && s[i] == ',') {
                i++;
            }
        }
        return json(arr);
    }

    static json parse_object(const std::string& s, size_t& i) {
        i++; // skip '{'
        std::unordered_map<std::string, json> obj;
        skip_whitespace(s, i);
        if (i < s.size() && s[i] == '}') {
            i++;
            return json(obj);
        }
        while (i < s.size()) {
            skip_whitespace(s, i);
            if (s[i] != '"') return json(); // Key must be string
            json key_js = parse_string(s, i);
            skip_whitespace(s, i);
            if (s[i] != ':') return json();
            i++; // skip ':'
            json val = parse_value(s, i);
            obj[key_js.str_val] = val;
            skip_whitespace(s, i);
            if (i < s.size() && s[i] == '}') {
                i++;
                break;
            }
            if (i < s.size() && s[i] == ',') {
                i++;
            }
        }
        return json(obj);
    }
};

} // namespace nlohmann

#endif // NLOHMANN_JSON_HPP
