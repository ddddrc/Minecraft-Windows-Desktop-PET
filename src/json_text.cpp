
#include "json_text.h"
#include <cstdlib>

namespace jsonlite {

const Value* Value::get(std::string_view key) const {
    if (kind != Kind::Map) return nullptr;
    for (const auto& kv : map) {
        if (kv.first.size() == key.size() && kv.first.compare(0, key.size(), key.data()) == 0)
            return &kv.second;
    }
    return nullptr;
}

namespace {

class Reader {
public:
    explicit Reader(std::string_view src) : src_(src) {}

    bool DecodeDocument(Value& out) {
        EatGap();
        if (!ReadValue(out, 0)) return false;
        EatGap();
        return true;
    }

private:
    std::string_view src_;
    size_t pos_ = 0;
    static constexpr int kMaxDepth = 48;

    bool AtEnd() const { return pos_ >= src_.size(); }
    char Peek() const { return pos_ < src_.size() ? src_[pos_] : '\0'; }

    void EatGap() {
        while (!AtEnd()) {
            char ch = src_[pos_];
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') { ++pos_; continue; }
            break;
        }
    }

    bool Literal(std::string_view lit) {
        if (src_.size() - pos_ < lit.size()) return false;
        if (src_.compare(pos_, lit.size(), lit) != 0) return false;
        pos_ += lit.size();
        return true;
    }

    static void AppendUtf8(std::string& dst, unsigned code) {
        if (code < 0x80) {
            dst.push_back((char)code);
        } else if (code < 0x800) {
            dst.push_back((char)(0xC0u | (code >> 6)));
            dst.push_back((char)(0x80u | (code & 0x3Fu)));
        } else {
            dst.push_back((char)(0xE0u | (code >> 12)));
            dst.push_back((char)(0x80u | ((code >> 6) & 0x3Fu)));
            dst.push_back((char)(0x80u | (code & 0x3Fu)));
        }
    }

    bool ReadQuoted(std::string& out) {
        if (Peek() != '"') return false;
        ++pos_;
        out.clear();
        while (!AtEnd()) {
            char ch = src_[pos_++];
            if (ch == '"') return true;
            if (ch != '\\') { out.push_back(ch); continue; }
            if (AtEnd()) return false;
            char esc = src_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned code = 0;
                for (int i = 0; i < 4; ++i) {
                    if (AtEnd()) return false;
                    char h = src_[pos_++];
                    unsigned nib = 0;
                    if (h >= '0' && h <= '9') nib = (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') nib = (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') nib = (unsigned)(h - 'A' + 10);
                    else return false;
                    code = (code << 4) | nib;
                }
                AppendUtf8(out, code);
                break;
            }
            default:
                out.push_back(esc);
                break;
            }
        }
        return false;
    }

    bool ReadNumber(Value& out) {
        size_t begin = pos_;
        bool dotOrExp = false;
        if (Peek() == '-' || Peek() == '+') ++pos_;
        while (!AtEnd()) {
            char ch = src_[pos_];
            if (ch >= '0' && ch <= '9') { ++pos_; continue; }
            if (ch == '.' || ch == 'e' || ch == 'E') { dotOrExp = true; ++pos_; continue; }
            if ((ch == '+' || ch == '-') && pos_ > begin &&
                (src_[pos_ - 1] == 'e' || src_[pos_ - 1] == 'E')) { ++pos_; continue; }
            break;
        }
        if (pos_ == begin) return false;
        std::string token(src_.substr(begin, pos_ - begin));
        char* endp = nullptr;
        out.real = std::strtod(token.c_str(), &endp);
        if (!endp || *endp != '\0') return false;
        out.kind = dotOrExp ? Kind::Real : Kind::Int;
        out.text = std::move(token);
        return true;
    }

    bool ReadList(Value& out, int depth) {
        ++pos_;   
        out.kind = Kind::List;
        out.list.clear();
        EatGap();
        if (Peek() == ']') { ++pos_; return true; }
        for (;;) {
            EatGap();
            Value item;
            if (!ReadValue(item, depth + 1)) return false;
            out.list.push_back(std::move(item));
            EatGap();
            char ch = Peek();
            if (ch == ',') { ++pos_; continue; }
            if (ch == ']') { ++pos_; return true; }
            return false;
        }
    }

    bool ReadMap(Value& out, int depth) {
        ++pos_;   
        out.kind = Kind::Map;
        out.map.clear();
        EatGap();
        if (Peek() == '}') { ++pos_; return true; }
        for (;;) {
            EatGap();
            std::string key;
            if (!ReadQuoted(key)) return false;
            EatGap();
            if (Peek() != ':') return false;
            ++pos_;
            EatGap();
            Value item;
            if (!ReadValue(item, depth + 1)) return false;
            out.map.emplace_back(std::move(key), std::move(item));
            EatGap();
            char ch = Peek();
            if (ch == ',') { ++pos_; continue; }
            if (ch == '}') { ++pos_; return true; }
            return false;
        }
    }

    bool ReadValue(Value& out, int depth) {
        if (depth > kMaxDepth) return false;
        out = Value{};
        char ch = Peek();
        if (ch == '{') return ReadMap(out, depth);
        if (ch == '[') return ReadList(out, depth);
        if (ch == '"') { out.kind = Kind::Text; return ReadQuoted(out.text); }
        if (ch == 't' && Literal("true")) { out.kind = Kind::Flag; out.flag = true; return true; }
        if (ch == 'f' && Literal("false")) { out.kind = Kind::Flag; out.flag = false; return true; }
        if (ch == 'n' && Literal("null")) { out.kind = Kind::Empty; return true; }
        return ReadNumber(out);
    }
};

}   

bool Decode(std::string_view source, Value& out) {
    Reader r(source);
    return r.DecodeDocument(out);
}

}   
