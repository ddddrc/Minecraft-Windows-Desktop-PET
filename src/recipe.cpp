

#include "recipe.h"
#include <windows.h>
#include "json_text.h"
#include "mc_files.h"
#include "registry.h"
#include "log.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace recipe {
namespace {

std::string RemoveNamespace(std::string_view raw) {
    size_t colon = raw.find(':');
    if (colon == std::string_view::npos) return std::string(raw);
    return std::string(raw.substr(colon + 1));
}

int LookupItemId(const std::string& rawName) {
    if (rawName.empty()) return -1;
    const std::string clean = RemoveNamespace(rawName);
    const mc::ItemProps* props = mc::ItemByVanilla(clean.c_str());
    return props ? props->id : -1;
}




struct TagLibrary {
    std::wstring folder;
    bool folderReady = false;
    std::unordered_map<std::string, std::vector<int>> memo;
    std::unordered_set<std::string> visiting;

    const std::vector<int>& Expand(const std::string& rawRef) {
        std::string name = RemoveNamespace(rawRef[0] == '#' ? std::string_view(rawRef).substr(1)
                                                           : std::string_view(rawRef));
        auto hit = memo.find(name);
        if (hit != memo.end()) return hit->second;
        std::vector<int> collected;
        if (!visiting.count(name)) {
            visiting.insert(name);
            if (folderReady) {
                std::string body;
                std::wstring wname(name.begin(), name.end());
                if (mcfiles::ReadTextFile(folder + L"\\" + wname + L".json", body)) {
                    jsonlite::Value doc;
                    if (jsonlite::Decode(body, doc) && doc.isMap()) {
                        const jsonlite::Value* values = doc.get("values");
                        if (values && values->isList()) {
                            for (const jsonlite::Value& entry : values->list) {
                                std::string ref;
                                if (entry.isText()) {
                                    ref = entry.text;
                                } else if (entry.isMap()) {
                                    if (const jsonlite::Value* idv = entry.get("id"))
                                        if (idv->isText()) ref = idv->text;
                                }
                                if (ref.empty()) continue;
                                if (ref[0] == '#') {
                                    const std::vector<int>& sub = Expand(ref);
                                    collected.insert(collected.end(), sub.begin(), sub.end());
                                } else {
                                    int id = LookupItemId(ref);
                                    if (id >= 0) collected.push_back(id);
                                }
                            }
                        }
                    } else {
                        Glog("[recipe] warn: bad tag json %s\n", name.c_str());
                    }
                } else {
                    Glog("[recipe] warn: missing tag %s\n", name.c_str());
                }
            }
            visiting.erase(name);
        }
        std::sort(collected.begin(), collected.end());
        collected.erase(std::unique(collected.begin(), collected.end()), collected.end());
        auto inserted = memo.emplace(name, std::move(collected));
        return inserted.first->second;
    }
};

TagLibrary g_tags;

void AppendIngredientName(const std::string& ref, std::vector<int>& sink) {
    if (ref.empty()) return;
    if (ref[0] == '#') {
        const std::vector<int>& ids = g_tags.Expand(ref);
        sink.insert(sink.end(), ids.begin(), ids.end());
    } else {
        int id = LookupItemId(ref);
        if (id >= 0) sink.push_back(id);
    }
}

Ingredient CompileIngredient(const jsonlite::Value& node) {
    Ingredient result;
    if (node.isText()) {
        AppendIngredientName(node.text, result.items);
    } else if (node.isList()) {
        for (const jsonlite::Value& elem : node.list)
            if (elem.isText()) AppendIngredientName(elem.text, result.items);
    } else if (node.isMap()) {
        if (const jsonlite::Value* t = node.get("tag")) {
            if (t->isText()) AppendIngredientName("#" + t->text, result.items);
        } else if (const jsonlite::Value* i = node.get("item")) {
            if (i->isText()) AppendIngredientName(i->text, result.items);
        } else if (const jsonlite::Value* i = node.get("id")) {
            if (i->isText()) AppendIngredientName(i->text, result.items);
        }
    }
    std::sort(result.items.begin(), result.items.end());
    result.items.erase(std::unique(result.items.begin(), result.items.end()), result.items.end());
    return result;
}


bool CompileResult(const jsonlite::Value& doc, int& itemOut, int& countOut) {
    itemOut = -1;
    countOut = 1;
    const jsonlite::Value* res = doc.get("result");
    if (!res) return false;
    if (res->isText()) {
        itemOut = LookupItemId(res->text);
        return itemOut >= 0;
    }
    if (res->isMap()) {
        const jsonlite::Value* idv = res->get("id");
        if (!idv || !idv->isText()) return false;
        itemOut = LookupItemId(idv->text);
        if (const jsonlite::Value* cnt = res->get("count"))
            if (cnt->isNumber()) countOut = std::max(1, (int)cnt->real);
        return itemOut >= 0;
    }
    return false;
}




bool TrimBoundingBox(const std::vector<std::string>& src, int& outW, int& outH,
                     std::vector<char>& outCells) {
    int minX = INT_MAX, maxX = -1, minY = INT_MAX, maxY = -1;
    for (int y = 0; y < (int)src.size(); ++y) {
        for (int x = 0; x < (int)src[y].size(); ++x) {
            if (src[y][x] == ' ') continue;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    if (maxX < 0 || maxY < 0) return false;
    outW = maxX - minX + 1;
    outH = maxY - minY + 1;
    outCells.assign((size_t)outW * outH, ' ');
    for (int y = 0; y < (int)src.size(); ++y)
        for (int x = 0; x < (int)src[y].size(); ++x)
            if (src[y][x] != ' ' && y >= minY && y <= maxY && x >= minX && x <= maxX)
                outCells[(size_t)(y - minY) * outW + (x - minX)] = src[y][x];
    return true;
}

struct CraftWindow {
    int width = 0;
    int height = 0;
    int nonEmpty = 0;
    ItemStack cell[9];
};

bool CropCraftGrid(const ItemStack* grid, int w, int h, CraftWindow& win) {
    int minX = w, maxX = -1, minY = h, maxY = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (!grid[(size_t)y * w + x].isEmpty()) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
    if (maxX < 0) return false;
    win.width = maxX - minX + 1;
    win.height = maxY - minY + 1;
    win.nonEmpty = 0;
    for (int y = 0; y < win.height; ++y)
        for (int x = 0; x < win.width; ++x) {
            ItemStack st = grid[(size_t)(y + minY) * w + (x + minX)];
            win.cell[(size_t)y * win.width + x] = st;
            if (!st.isEmpty()) ++win.nonEmpty;
        }
    return true;
}

bool FitsShaped(const Recipe& r, const CraftWindow& win, bool mirrored) {
    if (win.width != r.width || win.height != r.height) return false;
    if (win.nonEmpty != r.ingredientCount()) return false;
    for (int y = 0; y < r.height; ++y) {
        for (int x = 0; x < r.width; ++x) {
            int patternX = mirrored ? (r.width - 1 - x) : x;
            const Ingredient& want = r.grid[(size_t)y * r.width + patternX];
            const ItemStack& got = win.cell[(size_t)y * win.width + x];
            if (!want.isEmpty()) {
                if (!want.matches(got)) return false;
            } else if (!got.isEmpty()) {
                return false;
            }
        }
    }
    return true;
}

bool FitsShapeless(const Recipe& r, const CraftWindow& win) {
    const int slots = (int)r.ingredients.size();
    if (slots <= 0 || win.nonEmpty != slots) return false;
    ItemStack picked[9];
    int pickedCount = 0;
    for (int i = 0; i < win.width * win.height && pickedCount < 9; ++i)
        if (!win.cell[i].isEmpty()) picked[pickedCount++] = win.cell[i];
    if (pickedCount != slots) return false;

    
    int owner[9];
    std::fill(owner, owner + slots, -1);
    struct Aug {
        const Recipe& rec;
        const ItemStack* items;
        int n;
        int* owner;
        bool Try(int ingredient, bool* seen) {
            for (int slot = 0; slot < n; ++slot) {
                if (seen[slot] || !rec.ingredients[ingredient].matches(items[slot])) continue;
                seen[slot] = true;
                if (owner[slot] < 0 || Try(owner[slot], seen)) {
                    owner[slot] = ingredient;
                    return true;
                }
            }
            return false;
        }
    };
    Aug matcher{ r, picked, slots, owner };
    for (int ing = 0; ing < slots; ++ing) {
        bool seen[9] = {};
        if (!matcher.Try(ing, seen)) return false;
    }
    return true;
}




std::vector<Recipe> g_book;
bool g_loaded = false;
bool g_verified = false;

bool LoadOneRecipe(const std::wstring& fileName, const jsonlite::Value& doc, Recipe& out) {
    const jsonlite::Value* typeNode = doc.get("type");
    if (!typeNode || !typeNode->isText()) return false;
    const std::string type = RemoveNamespace(typeNode->text);
    const size_t dot = fileName.find_last_of(L'.');
    std::wstring stem = (dot == std::wstring::npos) ? fileName : fileName.substr(0, dot);
    out.name.assign(stem.begin(), stem.end());
    if (!CompileResult(doc, out.resultItem, out.resultCount)) return false;
    if (out.resultCount <= 0) out.resultCount = 1;

    if (type == "crafting_shaped") {
        out.kind = Kind::Shaped;
        const jsonlite::Value* pat = doc.get("pattern");
        const jsonlite::Value* keyNode = doc.get("key");
        if (!pat || !pat->isList() || !keyNode || !keyNode->isMap()) return false;
        std::vector<std::string> rows;
        rows.reserve(pat->list.size());
        for (const jsonlite::Value& row : pat->list) rows.push_back(row.isText() ? row.text : std::string());
        std::vector<char> cells;
        int w = 0, h = 0;
        if (!TrimBoundingBox(rows, w, h, cells)) return false;
        if (w > 3 || h > 3) return false;
        std::unordered_map<char, Ingredient> keyed;
        for (const auto& kv : keyNode->map) {
            if (kv.first.empty()) continue;
            Ingredient ing = CompileIngredient(kv.second);
            if (ing.isEmpty()) return false;
            keyed[kv.first[0]] = std::move(ing);
        }
        out.width = w;
        out.height = h;
        out.grid.assign((size_t)w * h, Ingredient{});
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                char mark = cells[(size_t)y * w + x];
                if (mark == ' ') continue;
                auto it = keyed.find(mark);
                if (it == keyed.end()) return false;
                out.grid[(size_t)y * w + x] = it->second;
            }
        }
        out.symmetrical = true;
        for (int y = 0; y < h && out.symmetrical; ++y)
            for (int x = 0; x < w; ++x)
                if (!out.grid[(size_t)y * w + x].sameAs(out.grid[(size_t)y * w + (w - 1 - x)])) {
                    out.symmetrical = false;
                    break;
                }
        return true;
    }
    if (type == "crafting_shapeless") {
        out.kind = Kind::Shapeless;
        const jsonlite::Value* list = doc.get("ingredients");
        if (!list || !list->isList() || list->list.empty() || list->list.size() > 9) return false;
        for (const jsonlite::Value& item : list->list) {
            Ingredient ing = CompileIngredient(item);
            if (ing.isEmpty()) return false;
            out.ingredients.push_back(std::move(ing));
        }
        return true;
    }
    if (type == "smelting") {
        out.kind = Kind::Smelting;
        const jsonlite::Value* ing = doc.get("ingredient");
        if (!ing) return false;
        out.input = CompileIngredient(*ing);
        if (out.input.isEmpty()) return false;
        if (const jsonlite::Value* ct = doc.get("cookingtime"))
            if (ct->isNumber()) out.cookingTime = std::max(1, (int)ct->real);
        if (const jsonlite::Value* xp = doc.get("experience"))
            if (xp->isNumber()) out.experience = (float)xp->real;
        return true;
    }
    return false;
}

}   

bool Ingredient::matches(const ItemStack& st) const {
    if (st.isEmpty() || items.empty()) return false;
    return std::binary_search(items.begin(), items.end(), st.item);
}

bool Recipe::fits2x2() const {
    if (kind == Kind::Shaped) return width <= 2 && height <= 2;
    if (kind == Kind::Shapeless) return (int)ingredients.size() <= 4;
    return false;
}

int Recipe::ingredientCount() const {
    if (kind == Kind::Shaped) {
        int total = 0;
        for (const Ingredient& ing : grid) if (!ing.isEmpty()) ++total;
        return total;
    }
    if (kind == Kind::Shapeless) return (int)ingredients.size();
    return 1;
}

void Init() {
    if (g_loaded) return;
    g_loaded = true;
    g_book.clear();
    g_tags = TagLibrary{};
    std::wstring tagDir;
    g_tags.folderReady = mcfiles::LocateSubdir(L"tags\\item", tagDir);
    if (g_tags.folderReady) g_tags.folder = tagDir;
    else Glog("[recipe] warn: tags/item dir not found\n");

    std::wstring recipeDir;
    if (!mcfiles::LocateSubdir(L"recipe", recipeDir)) {
        Glog("[recipe] ERROR: data/mc/recipe dir not found\n");
        return;
    }
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd{};
    HANDLE handle = FindFirstFileW((recipeDir + L"\\*.json").c_str(), &fd);
    if (handle != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.emplace_back(fd.cFileName);
        } while (FindNextFileW(handle, &fd));
        FindClose(handle);
    }
    std::sort(names.begin(), names.end());

    int shaped = 0, shapeless = 0, smelting = 0, rejected = 0;
    for (const std::wstring& fname : names) {
        std::string text;
        if (!mcfiles::ReadTextFile(recipeDir + L"\\" + fname, text)) continue;
        jsonlite::Value doc;
        if (!jsonlite::Decode(text, doc) || !doc.isMap()) { ++rejected; continue; }
        Recipe rec;
        if (!LoadOneRecipe(fname, doc, rec)) { ++rejected; continue; }
        if (rec.kind == Kind::Shaped) ++shaped;
        else if (rec.kind == Kind::Shapeless) ++shapeless;
        else ++smelting;
        g_book.push_back(std::move(rec));
    }

    
    bool clean = rejected == 0 && !g_book.empty();
    auto validIngredient = [](const Ingredient& ing) {
        if (ing.isEmpty()) return false;
        for (int id : ing.items) if (!mc::ItemById(id)) return false;
        return true;
    };
    for (const Recipe& r : g_book) {
        if (!mc::ItemById(r.resultItem)) clean = false;
        if (r.kind == Kind::Smelting) {
            if (!validIngredient(r.input)) clean = false;
        } else if (r.kind == Kind::Shapeless) {
            for (const Ingredient& ing : r.ingredients) if (!validIngredient(ing)) clean = false;
        } else {
            for (const Ingredient& ing : r.grid)
                if (!ing.isEmpty() && !validIngredient(ing)) clean = false;
        }
    }
    g_verified = clean;
    Glog("[recipe] loaded %d (shaped=%d shapeless=%d smelting=%d bad=%d) dir=%ls\n",
         (int)g_book.size(), shaped, shapeless, smelting, rejected, recipeDir.c_str());
}

int Count() { return (int)g_book.size(); }
const std::vector<Recipe>& All() { return g_book; }
bool SelfCheckOk() { return g_verified; }

const Recipe* FindCrafting(const ItemStack* grid, int w, int h) {
    if (!grid || w <= 0 || h <= 0 || w > 3 || h > 3) return nullptr;
    CraftWindow win;
    if (!CropCraftGrid(grid, w, h, win)) return nullptr;
    for (const Recipe& r : g_book) {
        if (r.kind == Kind::Shaped) {
            if (FitsShaped(r, win, false)) return &r;
            if (!r.symmetrical && FitsShaped(r, win, true)) return &r;
        } else if (r.kind == Kind::Shapeless) {
            if (FitsShapeless(r, win)) return &r;
        }
    }
    return nullptr;
}

const Recipe* FindSmelting(const ItemStack& input) {
    if (input.isEmpty()) return nullptr;
    for (const Recipe& r : g_book)
        if (r.kind == Kind::Smelting && r.input.matches(input)) return &r;
    return nullptr;
}

std::vector<const Recipe*> FindByResult(int itemId) {
    std::vector<const Recipe*> found;
    if (itemId < 0) return found;
    for (const Recipe& r : g_book)
        if (r.kind != Kind::Smelting && r.resultItem == itemId) found.push_back(&r);
    return found;
}

}   
