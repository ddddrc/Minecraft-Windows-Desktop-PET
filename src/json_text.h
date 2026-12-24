

#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace jsonlite {

enum class Kind : unsigned char {
    Empty = 0,
    Flag,
    Int,
    Real,
    Text,
    List,
    Map,
};

struct Value {
    Kind kind = Kind::Empty;
    bool flag = false;
    double real = 0.0;
    std::string text;
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> map;

    bool isMap() const { return kind == Kind::Map; }
    bool isList() const { return kind == Kind::List; }
    bool isText() const { return kind == Kind::Text; }
    bool isNumber() const { return kind == Kind::Int || kind == Kind::Real; }

    const Value* get(std::string_view key) const;
    const char* textOrNull() const { return kind == Kind::Text ? text.c_str() : nullptr; }
};


bool Decode(std::string_view source, Value& out);

}   
