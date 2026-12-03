#include "json.h"
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace json {

namespace {

struct Parser {
    const char* p;
    const char* end;
    int depth = 0;

    void skipSpace() {
        while (p < end) {
            if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
            else if (p + 1 < end && p[0] == '/' && p[1] == '/') { // tolerate // comments
                while (p < end && *p != '\n') ++p;
            } else break;
        }
    }

    bool literal(const char* word) {
        const char* q = p;
        for (; *word; ++word, ++q)
            if (q >= end || *q != *word) return false;
        p = q;
        return true;
    }

    bool string(std::string& out) {
        if (p >= end || *p != '"') return false;
        ++p;
        while (p < end && *p != '"') {
            char c = *p++;
            if (c == '\\' && p < end) {
                c = *p++;
                switch (c) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': break;
                case 'b': case 'f': break;
                case 'u': {
                    if (end - p < 4) return false;
                    const unsigned code = static_cast<unsigned>(std::strtoul(std::string(p, 4).c_str(), nullptr, 16));
                    p += 4;
                    if (code < 0x80) out += static_cast<char>(code);
                    else if (code < 0x800) {
                        out += static_cast<char>(0xC0 | (code >> 6));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    } else {
                        out += static_cast<char>(0xE0 | (code >> 12));
                        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    break;
                }
                default: out += c; break;
                }
            } else {
                out += c;
            }
        }
        if (p >= end) return false;
        ++p;
        return true;
    }

    bool value(Value& out) {
        if (++depth > 64) return false;
        skipSpace();
        if (p >= end) return false;
        bool ok = true;
        if (*p == '{') {
            out.type = Value::Type::Object;
            ++p;
            skipSpace();
            if (p < end && *p == '}') { ++p; --depth; return true; }
            while (ok) {
                skipSpace();
                std::string key;
                if (!string(key)) return false;
                skipSpace();
                if (p >= end || *p != ':') return false;
                ++p;
                Value v;
                if (!value(v)) return false;
                out.object[key] = std::move(v);
                skipSpace();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; break; }
                return false;
            }
        } else if (*p == '[') {
            out.type = Value::Type::Array;
            ++p;
            skipSpace();
            if (p < end && *p == ']') { ++p; --depth; return true; }
            while (true) {
                Value v;
                if (!value(v)) return false;
                out.array.push_back(std::move(v));
                skipSpace();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; break; }
                return false;
            }
        } else if (*p == '"') {
            out.type = Value::Type::String;
            ok = string(out.string);
        } else if (literal("true")) {
            out.type = Value::Type::Bool;
            out.boolean = true;
        } else if (literal("false")) {
            out.type = Value::Type::Bool;
        } else if (literal("null")) {
            out.type = Value::Type::Null;
        } else {
            char* stop = nullptr;
            out.number = std::strtod(p, &stop);
            if (stop == p) return false;
            out.type = Value::Type::Number;
            p = stop;
        }
        --depth;
        return ok;
    }
};

} // namespace

bool parse(const std::string& text, Value& out) {
    const char* begin = text.data();
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        begin += 3; // UTF-8 byte order mark
    Parser parser{ begin, text.data() + text.size() };
    return parser.value(out);
}

bool parseFile(const std::wstring& path, Value& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str(), out);
}

} // namespace json
