#pragma once

#include <charconv>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

// Keep unknown values as validated JSON fragments, including future nested
// extensions and integers too large for a double. Never deserialize objects.
namespace coach::wire {
using Object = std::map<std::string, std::string, std::less<>>;
inline void require(bool condition) {
    if (!condition) throw std::invalid_argument("invalid configuration JSON");
}

class Reader {
    std::string_view data;
    char peek() const { return data.empty() ? '\0' : data.front(); }
    bool take(char c) {
        if (data.empty() || peek() != c) return false;
        data.remove_prefix(1);
        return true;
    }
    void space() { while (take(' ') || take('\t') || take('\r') || take('\n')) {} }
    bool digit() { return peek() >= '0' && peek() <= '9'; }
    void digits() {
        require(digit());
        while (digit()) data.remove_prefix(1);
    }
    unsigned hex() {
        require(data.size() >= 4);
        unsigned code{};
        const auto [ptr, ec] = std::from_chars(data.data(), data.data()+4, code, 16);
        require(ec == std::errc{} && ptr == data.data()+4);
        data.remove_prefix(4);
        return code;
    }
    static void append(std::string& out, unsigned cp) {
        require(cp <= 0x10ffff && !(cp >= 0xd800 && cp <= 0xdfff));
        if (cp < 128) { out += static_cast<char>(cp); return; }
        const int n = cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
        out += static_cast<char>((n == 1 ? 0xc0 : n == 2 ? 0xe0 : 0xf0) | (cp >> (6*n)));
        for (int i = n-1; i >= 0; --i)
            out += static_cast<char>(0x80 | ((cp >> (6*i)) & 63));
    }
    std::string string() {
        require(take('"'));
        std::string out;
        while (!take('"')) {
            const unsigned char c = peek();
            require(c >= 32);
            data.remove_prefix(1);
            if (c == '\\') {
                if (take('u')) {
                    unsigned cp = hex();
                    if (cp >= 0xd800 && cp <= 0xdbff) {
                        require(take('\\') && take('u'));
                        const unsigned lo = hex();
                        require(lo >= 0xdc00 && lo <= 0xdfff);
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                    }
                    append(out, cp);
                } else {
                    const auto pos = std::string_view("\"\\/bfnrt").find(peek());
                    require(pos != std::string_view::npos);
                    out += "\"\\/\b\f\n\r\t"[pos];
                    data.remove_prefix(1);
                }
            } else if (c < 128) out += static_cast<char>(c);
            else {
                require(c >= 0xc2 && c <= 0xf4);
                const unsigned n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
                unsigned cp = c & (63 >> n);
                for (unsigned i=0; i<n; ++i) {
                    require((peek() & 0xc0) == 0x80);
                    cp = (cp << 6) | (peek() & 63);
                    data.remove_prefix(1);
                }
                require(cp >= (n == 1 ? 128u : n == 2 ? 2048u : 65536u));
                append(out, cp);
            }
        }
        return out;
    }
    void value(unsigned depth) {
        require(depth <= 32);
        if (peek() == '"') { string(); return; }
        if (peek() == '{') { object(depth); return; }
        if (take('[')) {
            space();
            if (take(']')) return;
            do { space(); value(depth+1); space(); } while (take(','));
            require(take(']'));
            return;
        }
        for (std::string_view literal : {"true", "false", "null"}) {
            if (data.starts_with(literal)) { data.remove_prefix(literal.size()); return; }
        }
        take('-');
        if (!take('0')) digits();
        if (take('.')) digits();
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            digits();
        }
    }
    Object object(unsigned depth) {
        require(take('{'));
        Object fields;
        space();
        if (take('}')) return fields;
        do {
            space();
            auto key = string();
            space();
            require(take(':'));
            space();
            const auto before = data;
            value(depth+1);
            require(fields.emplace(std::move(key), before.substr(0, before.size()-data.size())).second);
            space();
        } while (take(','));
        require(take('}'));
        return fields;
    }
public:
    explicit Reader(std::string_view input) : data(input) {}
    Object parse() {
        space();
        auto result = object(0);
        space();
        require(data.empty());
        return result;
    }
    std::string text() {
        auto result = string();
        require(data.empty());
        return result;
    }
};

inline std::string quote(std::string_view s) {
    std::string out = "\"";
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned char c : s) {
        if (c < 32) {
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        } else {
            if (c == '"' || c == '\\') out += '\\';
            out += static_cast<char>(c);
        }
    }
    return out + '"';
}
inline std::string encode(const Object& fields) {
    std::string out = "{";
    for (const auto& [key, val] : fields) {
        if (out.size() > 1) out += ',';
        out += quote(key) + ":" + val;
    }
    return out + '}';
}
} // namespace coach::wire
