
#include <string>
#include "camp.h"
#include "globals.h"
#include "log.h"

namespace camp {
namespace {
std::wstring g_needs[PET_MAX];
}

void SetNeed(int slot, const std::wstring& text) {
    if (slot < 0 || slot >= PET_MAX) return;
    if (g_needs[slot] == text) return;
    g_needs[slot] = text;
    if (!text.empty()) Glog("[camp] need slot=%d\n", slot);
}

void ClearNeed(int slot) {
    if (slot < 0 || slot >= PET_MAX) return;
    g_needs[slot].clear();
}

const wchar_t* ItemZh(int itemId) {
    switch (itemId) {
    case 129: return L"原木";
    case 130: return L"剥皮橡木";
    case 4: return L"木板";
    case 2000: return L"木棍";
    case 3: return L"圆石";
    case 53: return L"铁矿石";
    case 2011: return L"粗铁";
    case 2012: return L"粗铜";
    case 2013: return L"粗金";
    case 2001: return L"煤炭";
    case 2002: return L"木炭";
    case 2003: return L"铁锭";
    case 2004: return L"金锭";
    case 2005: return L"铜锭";
    case 2006: return L"钻石";
    case 2007: return L"绿宝石";
    case 2008: return L"青金石";
    case 2009: return L"红石";
    case 2010: return L"下界石英";
    case 2014: return L"燧石";
    case 2015: return L"黏土球";
    case 2016: return L"红砖";
    case 2017: return L"书";
    case 2018: return L"荧石粉";
    case 2019: return L"雪球";
    case 2020: return L"西瓜片";
    case 75: return L"白色羊毛";
    case 89: return L"红色羊毛";
    case 2021: return L"小麦";
    case 2022: return L"面包";
    case 2023: return L"苹果";
    case 2024: return L"生牛肉";
    case 2025: return L"牛排";
    case 2026: return L"生猪排";
    case 2027: return L"熟猪排";
    case 2028: return L"生鸡肉";
    case 2029: return L"熟鸡肉";
    case 2030: return L"腐肉";
    case 2031: return L"海晶碎片";
    case 2032: return L"海晶砂粒";
    case 2033: return L"羽毛";
    case 2034: return L"皮革";
    case 2035: return L"火药";
    case 2036: return L"胡萝卜";
    case 2037: return L"马铃薯";
    case 1001: return L"木镐";
    case 1005: return L"石镐";
    case 1013: return L"铁镐";
    case 1028: return L"木剑";
    case 1029: return L"石剑";
    case 131: return L"红色床";
    case 133: return L"火把";
    case 123: return L"工作台";
    case 124: return L"熔炉";
    case 134: return L"箱子";
    default: return L"物品";
    }
}

std::wstring Describe() {
    std::wstring w = L"当前需求：\n";
    bool anyNeed = false;
    for (int i = 0; i < PET_MAX; ++i) {
        if (g_needs[i].empty()) continue;
        anyNeed = true;
        w += L"  ";
        w += g_needs[i];
        w += L"\n";
    }
    if (!anyNeed) w += L"  （暂无，小人都还过得去）\n";
    w += L"\n物资投放：点上方「进入玩家模式」，在世界里放置箱子，右键打开箱子放入物品；"
         L"小人会从世界箱子中领取需要的东西（不再有公共仓库/空投）。\n";
    return w;
}

}   
