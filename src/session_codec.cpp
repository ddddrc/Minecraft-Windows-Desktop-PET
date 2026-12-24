
#include "session_codec.h"
#include "inventory.h"
#include "log.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace sessioncodec {
namespace {

std::vector<std::string> SplitBy(const std::string& text, char sep) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= text.size()) {
        size_t at = text.find(sep, start);
        if (at == std::string::npos) {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, at - start));
        start = at + 1;
    }
    return parts;
}

int ParseInt(const std::string& s) {
    return (int)std::strtol(s.c_str(), nullptr, 10);
}

std::string PackStack(const ItemStack& st) {
    if (st.isEmpty()) return "-1,0,0";
    char buf[64];
    snprintf(buf, sizeof(buf), "%d,%d,%d", st.item, st.count, st.damage);
    return buf;
}

}   

std::string EncodeFurnaceRow(int band, int col, int row, const furnace::State& fs) {
    char buf[512];
    snprintf(buf, sizeof(buf), "fn|%d|%d|%d|%d|%d|%d|%d|%s|%s|%s\n",
             band, col, row,
             fs.fuelLeft, fs.fuelSpan, fs.cookDone, fs.cookSpan,
             PackStack(fs.items[0]).c_str(), PackStack(fs.items[1]).c_str(),
             PackStack(fs.items[2]).c_str());
    return buf;
}

bool DecodeFurnaceRow(const std::string& line, furnace::State& out, int& band, int& col, int& row) {
    const std::vector<std::string> fields = SplitBy(line, '|');
    if (fields.size() < 11 || fields[0] != "fn") return false;
    band = ParseInt(fields[1]);
    col = ParseInt(fields[2]);
    row = ParseInt(fields[3]);
    if (band < 0 || band > 1 || row < 0) return false;

    furnace::State fs;
    fs.fuelLeft = std::clamp(ParseInt(fields[4]), 0, 200000);
    fs.fuelSpan = std::clamp(ParseInt(fields[5]), 0, 200000);
    fs.cookDone = std::clamp(ParseInt(fields[6]), 0, 100000);
    fs.cookSpan = std::clamp(ParseInt(fields[7]), 0, 100000);

    for (int k = 0; k < 3; ++k) {
        const std::vector<std::string> itemFields = SplitBy(fields[(size_t)(8 + k)], ',');
        if (itemFields.size() < 2) continue;
        const int itemId = ParseInt(itemFields[0]);
        const int count = ParseInt(itemFields[1]);
        const int damage = itemFields.size() >= 3 ? ParseInt(itemFields[2]) : 0;
        if (itemId < 0 || count <= 0) continue;
        ItemStack st = MakeItemStack(itemId, count, damage);
        if (!st.isEmpty()) fs.items[k] = st;
    }
    if (!fs.items[0].isEmpty() && fs.cookSpan <= 0)
        fs.cookSpan = furnace::TotalCookTime(fs.items[0]);
    if (fs.cookSpan > 0 && fs.cookDone > fs.cookSpan)
        fs.cookDone = fs.cookSpan;
    out = fs;
    return true;
}

}   
