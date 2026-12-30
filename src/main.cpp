

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <psapi.h>          
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <cstdio>
#include <string>
#include <thread>
#include <unordered_map>
#include <algorithm>
#include <chrono>
#include <random>
#include <mutex>
#include "renderer.h"
#include "skin.h"
#include "player.h"
#include "sound.h"
#include "ipc.h"
#include "globals.h"
#include "log.h"
#include "lighting.h"
#include "pick.h"
#include "particles.h"
#include "dropitems.h"
#include "arrows.h"
#include "mobs.h"
#include "brain.h"
#include "caps.h"
#include "skill.h"
#include "autobrain.h"
#include "llm.h"
#include "unifont.h"
#include "uia.h"
#include "overlay.h"
#include "mcchat.h"
#include "camp.h"
#include "skills_phase0.h"
#include "petcfg.h"
#include "recipe.h"
#include "furnace.h"
#include "chest.h"
#include "menu.h"
#include "container_view.h"
#include "session_codec.h"
#include "falling_blocks.h"
#include "skills_common.h"   

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002   
#endif



Pet      g_pets[PET_MAX];
int      g_petCount = 1;         
Pet*     g_cur = &g_pets[0];     
static HINSTANCE g_hInst = nullptr;

static Pet* PetById(int id) {
    for (int i = 0; i < PET_MAX; ++i) if (g_pets[i].alive && g_pets[i].id == id) return &g_pets[i];
    return nullptr;
}
static int PetSlot(Pet* pt) {
    int i = (int)(pt - g_pets);
    return (i >= 0 && i < PET_MAX) ? i : 0;
}
static void RecountPets() {
    int n = 0;
    for (int i = 0; i < PET_MAX; ++i) if (g_pets[i].alive) ++n;
    g_petCount = n;
}




struct PetMailItem {
    wchar_t argW[2048] = L"";
    char skill[16] = "";
    int sayDepth = 0;           
};
static std::vector<PetMailItem> g_mail[PET_MAX];   
static void BrainMailSetSlot(int slot, const char* skill, const wchar_t* arg, int sayDepth = 0) {
    if (slot < 0 || slot >= PET_MAX) slot = 0;
    PetMailItem it{};
    lstrcpynW(it.argW, arg ? arg : L"", 2048);
    lstrcpynA(it.skill, skill ? skill : "", 16);
    it.sayDepth = sayDepth;
    auto& q = g_mail[slot];
    if (skill && _stricmp(skill, "say") == 0) q.insert(q.begin(), it);   
    else q.push_back(it);
    if (q.size() > 64) q.erase(q.begin());             
}
static bool MailPopSlot(int slot, PetMailItem& out) {
    if (slot < 0 || slot >= PET_MAX) return false;
    auto& q = g_mail[slot];
    if (q.empty()) return false;
    out = q.front();
    q.erase(q.begin());
    return true;
}
static void BrainMailSet(const char* skill, const wchar_t* arg, int sayDepth = 0) {   
    BrainMailSetSlot(PetSlot(g_cur), skill, arg, sayDepth);
}

static void DispatchPetMailItem(Pet& pt, const PetMailItem& pm) {
    if (!_stricmp(pm.skill, "stop")) { pt.brain.clear(); return; }
    pt.sayNextDepth = pm.sayDepth;
    if (!SkillDispatch(pm.skill, pm.argW))
        Glog("[brain] pet%d dispatch FAILED '%s'\n", pt.id, pm.skill);
    pt.sayNextDepth = 0;
}
float    g_scale = 4.0f;         
RECT     g_workRC = {};          
HWND     g_ipcHwnd = nullptr;    
int      g_ipcHeading = 1;       





std::unordered_map<long long, int> g_world;   
std::unordered_map<long long, int> g_worldBg; 
float    g_worldOx = 0;          
float    g_worldGround = 0;      
                                        
bool     g_worldInit = false;
int      g_cw3d = 0, g_ch3d = 0;   
HWND     g_worldHwnd = nullptr;  
bool     g_worldReady = false;   
HWND     g_foreHwnd = nullptr;   
float    g_worldStripTop = 0;    
bool     g_foreReady = false;










static const unsigned char g_blkCat[135] = {
    1,                                  
    1, 1, 0,                            
    0, 0, 0, 0, 0, 0, 0, 0, 0,          
    0, 0,                               
    0, 0, 0,                            
    1, 0, 0, 0,                         
    1, 1, 0, 0,                         
    1, 1, 1, 0, 0,                      
    1, 1, 1, 0, 0,                      
    0, 1, 1, 0,                         
    0, 0, 0, 0, 0,                      
    0, 0, 0, 0, 0, 0, 0,                
    1, 1, 1, 1, 1, 1, 1, 1,             
    1, 1, 1, 0,                         
    1, 1, 1, 1, 1, 1,                   
    1, 1, 1, 1, 1,                      
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0, 0, 0, 0, 0,             
    0, 0, 0, 0,                         
    2, 2, 1, 1,                         
    0,                                  
                                        
                                        
                                        
    2,                                  
    0,                                  
    0,                                  
};






static int TabItems(int tab, int* out, int cap) {
    int n = 0;
    auto push = [&](int id) { if (n < cap) out[n++] = id; };
    if (tab == 4) { for (int i = 0; i < 5; ++i) push(Renderer::ITEM_BASE + 46 + i); return n; }
    if (tab == 5) {
        for (int i = 0; i < Renderer::N_NEW_ITEM_DEF; ++i) {
            const int id = Renderer::NEW_ITEM_BASE + i;
            if (mc::ItemById(id)) push(id);
        }
        return n;
    }
    if (tab <= 1) {
        
        static const int kFeatured[] = { 134, 123, 124, 133, 131 };
        if (tab == 0) {
            for (int id : kFeatured) if (g_blkCat[id] == 0) push(id);
        }
        for (int i = 0; i < 135; ++i) {
            if (g_blkCat[i] != tab) continue;
            if (tab == 0) {
                bool dup = false;
                for (int id : kFeatured) if (id == i) { dup = true; break; }
                if (dup) continue;
            }
            push(i);
        }
        return n;
    }
    if (tab == 2) { for (int i = 0; i < 28; ++i) push(Renderer::ITEM_BASE + i); return n; }
    for (int i = 28; i < 46; ++i) push(Renderer::ITEM_BASE + i);        
    for (int m = 0; m < 7; ++m) push(Renderer::ITEM_BASE + m * 4 + 2);  
    return n;
}

static bool IsBedId(int id) { return id == 131 || id == 132; }




static void DrawBedCell(Renderer& r, float x0, int col, int row, float z0, float z1,
                        int id, const float (*vc)[4][3]) {
    auto neighborId = [&](int c) -> int {
        long long k = CellKey(c, row);
        auto f = g_world.find(k);   if (f != g_world.end())   return f->second;
        auto b = g_worldBg.find(k); if (b != g_worldBg.end()) return b->second;
        return -1;
    };
    int facing;
    if (id == 132) facing = (neighborId(col - 1) == 131) ? 1 : -1;   
    else           facing = (neighborId(col + 1) == 132) ? 1 : -1;   
    r.PushWBedPiece(x0, (float)row, z0, z1, facing, id == 132, vc);
}



static bool IsItem(int id) { return id >= Renderer::ITEM_BASE; }
static int  ItemKind(int id) { return IsItem(id) ? (id - Renderer::ITEM_BASE) % 4 : -1; }   
static bool IsSwordLike(int id) {   
    int k = id - Renderer::ITEM_BASE;
    return k >= 28 && k <= 43;
}
static bool IsHoe(int id)  { return ItemKind(id) == 3 && (id - Renderer::ITEM_BASE) < 28; }
static bool IsShovel(int id){ return ItemKind(id) == 0 && (id - Renderer::ITEM_BASE) < 28; }
static bool IsAxe(int id)  { return ItemKind(id) == 2 && (id - Renderer::ITEM_BASE) < 28; }
static bool IsBow(int id)  { return id == Renderer::ITEM_BASE + 44; }
static bool IsTrident(int id){ return id == Renderer::ITEM_BASE + 43; }
static bool IsEgg(int id)  { return id >= Renderer::ITEM_BASE + 46 && id < Renderer::ITEM_BASE + 51; }





static float EatItemBobModelPx(int heldId) {
    if (!g_cur || !g_cur->surv.eating || g_cur->surv.eatRemaining <= 0) return 0.0f;
    if (g_cur->surv.eatItem != heldId) return 0.0f;
    const mc::ItemProps* fp = mc::ItemById(g_cur->surv.eatItem);
    const float dur = (float)((fp && fp->consumeTicks > 0) ? (int)fp->consumeTicks : 32);
    const float curr = (float)g_cur->surv.eatRemaining;
    const float scaled = curr / dur;
    if (scaled >= 0.8f) return 0.0f;
    const float offBlocks = std::fabs(std::cos(curr / 4.0f * 3.14159265f) * 0.1f);
    return offBlocks * 16.0f;   
}
static Mat4 EatApplyBob(const Mat4& hm, int heldId) {
    const float bob = EatItemBobModelPx(heldId);
    return bob == 0.0f ? hm : MatMul(hm, MatTranslation(0.0f, -bob, 0.0f));
}








static std::wstring PetSocialIniPath(int id) {
    return petcfg::PetDir(id) + L"\\social.ini";
}
static void PetRelLoad(Pet& pt) {
    pt.relScore[0] = 0;
    std::wstring p = PetSocialIniPath(pt.id);
    for (int k = 1; k <= PET_MAX; ++k) {
        if (k == pt.id) continue;
        wchar_t key[8];
        swprintf_s(key, L"%d", k);
        int v = (int)GetPrivateProfileIntW(L"rel", key, 0, p.c_str());
        pt.relScore[k] = std::clamp(v, 0, PET_REL_MAX);
    }
}
static void PetRelSave(const Pet& pt) {
    petcfg::EnsurePetDirs(pt.id);
    std::wstring p = PetSocialIniPath(pt.id);
    for (int k = 1; k <= PET_MAX; ++k) {
        if (k == pt.id) continue;
        wchar_t key[8], val[16];
        swprintf_s(key, L"%d", k);
        swprintf_s(val, L"%d", pt.relScore[k]);
        WritePrivateProfileStringW(L"rel", key, val, p.c_str());
    }
}

static void PetSocialLoad(Pet& pt) {
    std::wstring p = petcfg::ConfigPath(pt.id);
    auto rd = [&](const wchar_t* k, int def) {
        return (int)GetPrivateProfileIntW(L"social", k, def, p.c_str());
    };
    pt.socialEnable      = rd(L"enable", 1) != 0;
    pt.socialApproach    = rd(L"approach", 1) != 0;
    pt.socialNeedEnable  = rd(L"need", 1) != 0;
    pt.socialEventEnable = rd(L"events", 1) != 0;
    pt.socialEmoteEnable = rd(L"emote", 1) != 0;
    pt.socialMaxDepth    = std::clamp(rd(L"maxDepth", PET_SOCIAL_MAX_DEPTH), 0, 4);
    pt.socialRange       = std::clamp(rd(L"range", PET_SOCIAL_RANGE), 4, 64);
    Glog("[social] pet%d cfg enable=%d approach=%d need=%d events=%d emote=%d maxDepth=%d range=%d\n",
         pt.id, (int)pt.socialEnable, (int)pt.socialApproach, (int)pt.socialNeedEnable,
         (int)pt.socialEventEnable, (int)pt.socialEmoteEnable, pt.socialMaxDepth, pt.socialRange);
}
static int PetRelLevelOfScore(int s) {
    return s < 20 ? 0 : s < 60 ? 1 : s < 120 ? 2 : 3;
}
const wchar_t* PetRelLevelName(int level) {
    static const wchar_t* kNames[4] = { L"陌生", L"熟络", L"朋友", L"搭档" };
    return kNames[std::clamp(level, 0, 3)];
}
int PetRelScore(int selfId, int otherId) {
    if (selfId < 1 || selfId > PET_MAX || otherId < 1 || otherId > PET_MAX || selfId == otherId) return 0;
    Pet* self = PetById(selfId);
    return self ? self->relScore[otherId] : 0;
}
int PetRelLevel(int selfId, int otherId) { return PetRelLevelOfScore(PetRelScore(selfId, otherId)); }

void PetRelAdd(int idA, int idB, int delta, const char* why) {
    if (idA == idB || delta == 0) return;
    Pet* a = PetById(idA);
    Pet* b = PetById(idB);
    if (!a || !b) return;
    int base = std::max(a->relScore[idB], b->relScore[idA]);
    int nv = std::clamp(base + delta, 0, PET_REL_MAX);
    if (nv == a->relScore[idB] && nv == b->relScore[idA]) return;
    a->relScore[idB] = nv;
    b->relScore[idA] = nv;
    PetRelSave(*a);
    PetRelSave(*b);
    Glog("[rel] pet%d<->pet%d %+d (%s) -> %d lv=%d\n", idA, idB, delta, why ? why : "?",
         nv, PetRelLevelOfScore(nv));
}



struct PetEventRec {
    int kind = 0, actor = 0, target = 0, aux = 0;
    float x = 0, y = 0, age = 0.0f;
    unsigned seq = 0;
};
static std::vector<PetEventRec> g_petEvents;
static unsigned g_petEventSeq = 0;
void PetEventPush(int kind, int actor, int target, float x, float y, int aux) {
    PetEventRec e;
    e.kind = kind; e.actor = actor; e.target = target; e.aux = aux;
    e.x = x; e.y = y; e.age = 0.0f; e.seq = ++g_petEventSeq;
    g_petEvents.push_back(e);
    if (g_petEvents.size() > 48) g_petEvents.erase(g_petEvents.begin());
    Glog("[event] kind=%d actor=%d target=%d aux=%d pos=(%.0f,%.0f)\n",
         kind, actor, target, aux, (double)x, (double)y);
}












std::string SiblingContextUtf8(int petId, const char* facing) {
    Pet* self = nullptr;
    for (int i = 0; i < PET_MAX; ++i)
        if (g_pets[i].alive && g_pets[i].id == petId) { self = &g_pets[i]; break; }
    if (!self) return "";
    struct Sib { Pet* p; float d2; };
    std::vector<Sib> list;
    const float bs = BLOCK_PX * std::max(0.1f, self->p.pixelScale);
    const float RANGE = 16.0f;                      
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& o = g_pets[i];
        if (&o == self || !o.alive) continue;       
        float dx = (o.p.x - self->p.x) / bs;
        float dy = (o.p.y - self->p.y) / bs;
        float dz = o.p.z - self->p.z;
        if (std::fabs(dx) > RANGE || std::fabs(dy) > RANGE || std::fabs(dz) > RANGE) continue;
        list.push_back({ &o, dx * dx + dy * dy + dz * dz });
    }
    std::sort(list.begin(), list.end(), [](const Sib& a, const Sib& b) { return a.d2 < b.d2; });
    if (list.empty()) return "周围没有其他小人在场（你目前是唯一在场的小人）。\n";
    auto w2u = [](const std::wstring& w) {
        if (w.empty()) return std::string();
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string r((size_t)(n > 0 ? n : 0), '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), r.data(), n, nullptr, nullptr);
        return r;
    };
    std::string fac = facing ? facing : "";
    if (fac != "front" && fac != "back" && fac != "left" && fac != "right") fac = "back";
    std::string out;
    const int selfDeep = self->p.z >= 1.0f ? 1 : 0;   
    for (const auto& sb : list) {
        Pet& o = *sb.p;
        float dx = (o.p.x - self->p.x) / bs;
        float dy = (o.p.y - self->p.y) / bs;        
        char dirTxt[128], yTxt[80] = "", posTxt[160], bandTxt[160];
        const int oDeep = o.p.z >= 1.0f ? 1 : 0;
        if (oDeep == selfDeep)
            snprintf(bandTxt, sizeof(bandTxt), "深度带：%s（z=%.2f，和你同一条带）",
                     oDeep ? "背景/壁纸侧" : "前景/屏幕侧", (double)o.p.z);
        else if (oDeep)
            snprintf(bandTxt, sizeof(bandTxt), "深度带：背景/壁纸侧（z=%.2f，在你身后的壁纸那侧；可用 BAND back 或 COME_TO 找过去）",
                     (double)o.p.z);
        else
            snprintf(bandTxt, sizeof(bandTxt), "深度带：前景/屏幕侧（z=%.2f，在你面前的屏幕这侧；可用 BAND front 或 COME_TO 找过去）",
                     (double)o.p.z);
        if (std::fabs(dx) < 0.4f) snprintf(dirTxt, sizeof(dirTxt), "就在你身边（几乎同一水平位置）");
        else snprintf(dirTxt, sizeof(dirTxt), "在你%s %.1f 格（水平约 %.0f 像素）",
                      dx > 0 ? "右边" : "左边", std::fabs(dx), std::fabs(o.p.x - self->p.x));
        if (std::fabs(dy) >= 0.1f)
            snprintf(yTxt, sizeof(yTxt), "，%s %.1f 格", dy > 0 ? "比你低" : "比你高", std::fabs(dy));
        else snprintf(yTxt, sizeof(yTxt), "，和你差不多高");
        snprintf(posTxt, sizeof(posTxt), "屏幕坐标 x=%.0fpx, y=%.0fpx（你 x=%.0fpx, y=%.0fpx）",
                 o.p.x, o.p.y, self->p.x, self->p.y);
        const char* layerTxt = o.p.layer == 0 ? "任务栏/桌面层" : o.p.layer == 1 ? "窗口里" :
                               o.p.layer == 2 ? "窗口顶上" : "方块顶上";
        const char* state = "在附近闲逛";
        if (o.p.grabbed) state = "正被光标拎在空中";
        else if (o.p.sleeping) state = "正在睡觉";
        else if (o.userManual) state = "正被用户手动操控";
        else if (o.brain.busy()) state = "正在执行动作";
        else if (o.p.aiHold) state = "在AI模式下自己活动";
        int hs = std::clamp(o.hotbarSel, 0, 8);
        int hid = o.hotbarInv[hs];
        const char* held = hid < 0 ? "空手" :
                           (hid < Renderer::N_BLOCK_DEF && !IsItem(hid)) ? "手里拿着方块" :
                           "手里拿着工具/物品";
        std::string speech;
        if (o.sayT > 0.0f && !o.sayText.empty()) {
            std::wstring t = o.sayText;
            if (t.size() > 24) t = t.substr(0, 24) + L"…";
            speech = "；正在说：“" + w2u(t) + "”";
        }
        
        
        bool visible = false;
        if (fac == "back") visible = true;
        else if (fac == "left") visible = (std::fabs(dx) < 0.4f) || dx < 0.0f;
        else if (fac == "right") visible = (std::fabs(dx) < 0.4f) || dx > 0.0f;
        else visible = false;   
        std::string vis;
        if (fac == "front")
            vis = "当前朝向 front：视野外（你正面向屏幕外，它在屏幕内你身后；需 LOOK back/left/right 才能看到）";
        else if (visible)
            vis = "当前朝向 " + fac + "：可见";
        else
            vis = "当前朝向 " + fac + "：在你的视野外，需 LOOK " + (dx > 0 ? "right" : "left") + " 才能看到";
        char buf[1024];
        
        int relLv = PetRelLevel(self->id, o.id);
        int relSc = PetRelScore(self->id, o.id);
        const char* modeTxt = o.gameMode == GameMode::Survival
            ? "生存（会饿会困，需自己找食物/床/工具；会向创造兄弟索要）"
            : "创造（没有饥饿/睡眠等生存需求，可用丢弃物品的方式给予兄弟）";
        snprintf(buf, sizeof(buf),
                 "- 小人 %d·%s：%s；模式：%s%s；直线距离 %.1f 格；关系：%s(%d)；%s；层级：%s；%s；状态：%s；手持：%s%s；%s\n",
                 o.id, w2u(o.name).c_str(), modeTxt, dirTxt, yTxt, std::sqrt(sb.d2),
                 w2u(std::wstring(PetRelLevelName(relLv))).c_str(), relSc, posTxt, layerTxt, bandTxt, state,
                 held, speech.c_str(), vis.c_str());
        out += buf;
    }
    out += "（重要：兄弟小人不是窗口，不会出现在上面的窗口列表里！判断兄弟在不在/是否看得到，"
           "必须看本段每行末尾的「当前朝向 xxx：可见/视野外」标注，不要因为窗口列表里没有他们就以为兄弟不在。"
           "他们可能站在任务栏、窗口里/窗口顶、方块顶，也会在前景/屏幕侧与背景/壁纸侧两条深度带之间走动；"
           "即使当前朝向看不到，本段也给了他们的左右/高低/距离/深度带，"
           "可以 LOOK 对应方向、走过去找他们（跨带可用 BAND back/front 或 COME_TO）。他们听不到你的心理活动：想和他们说话要输出 SAY 动作行，"
           "定向说话用 SAY @编号 台词（@all 为全员）；他们开口时会自动看向说话的人。"
           "关系等级：陌生/熟络/朋友/搭档——越亲近越愿意回应、跟随、靠近和主动分享；陌生则客气有分寸。"
           "每行都标了兄弟的游戏模式：创造模式没有生存需求、物品无限，可以向它索要材料，它也会主动把物品丢成掉落物送给你；"
           "赠送与道谢会影响关系值。）\n";
    
    if (!self->heardMsgs.empty()) {
        std::string recent;
        size_t n = self->heardMsgs.size();
        size_t from = n > 8 ? n - 8 : 0;
        int shown = 0;
        for (size_t i = from; i < n; ++i) {
            const PetHeardMsg& hm = self->heardMsgs[i];
            if (hm.age > PET_SOCIAL_MSG_TTL) continue;
            std::wstring t = hm.text;
            if (t.size() > 48) t = t.substr(0, 48) + L"…";
            const char* tag = hm.toAll ? "（@全体）" : (hm.targeted ? "（点名你）" : "");
            char line[1024];
            snprintf(line, sizeof(line), "- %.0f 秒前 小人 %d·%s%s：“%s”\n",
                     hm.age, hm.fromId, w2u(hm.fromName).c_str(), tag, w2u(t).c_str());
            recent += line;
            ++shown;
        }
        if (shown > 0) {
            out += "【最近兄弟发言】（按时间从早到晚；回应用 SAY @编号 台词，也可以不回）：\n";
            out += recent;
        }
    }
    return out;
}





std::string SocialLogSnapshotUtf8(int petId) {
    Pet* self = nullptr;
    for (int i = 0; i < PET_MAX; ++i)
        if (g_pets[i].alive && g_pets[i].id == petId) { self = &g_pets[i]; break; }
    if (!self || self->socialLog.empty()) return "";
    auto w2u = [](const std::wstring& w) {
        if (w.empty()) return std::string();
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string r((size_t)(n > 0 ? n : 0), '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), r.data(), n, nullptr, nullptr);
        return r;
    };
    std::string out;
    int shown = 0;
    size_t n = self->socialLog.size();
    size_t from = n > 8 ? n - 8 : 0;
    for (size_t i = from; i < n; ++i) {
        const PetHeardMsg& m = self->socialLog[i];
        if (m.age > PET_SOCIAL_LOG_TTL) continue;
        std::wstring t = m.text;
        if (t.size() > 40) t = t.substr(0, 40) + L"…";
        char line[1024];
        if (m.fromId == self->id)
            snprintf(line, sizeof(line), "- 你（%.0f 秒前）：“%s”\n", m.age, w2u(t).c_str());
        else
            snprintf(line, sizeof(line), "- 小人 %d·%s（%.0f 秒前）：“%s”\n",
                     m.fromId, w2u(m.fromName).c_str(), m.age, w2u(t).c_str());
        out += line;
        ++shown;
    }
    if (shown == 0) return "";
    return "【最近对话/话题】（按时间从早到晚；接话/搭话时自然承接或延伸里面的话题，不要重复已经说过的句子）\n" + out;
}






Renderer g_wr;                   
Renderer g_fr;                   






static std::mt19937 g_prng{ 20261021 };












static bool     g_mining = false;       
static int      g_destroyDelay = 0;     
static bool     g_bedUseLatch = false;  
using MSample = GrabSample;             




static HWND g_petHwnd = nullptr;   

struct DisplayEnv {
    RECT  mon{};                 
    RECT  work{};                
    RECT  taskbarVisible{};      
    RECT  taskbarFull{};         
    bool  taskbarAutoHide = false;
    bool  taskbarBottomDocked = false;
    int   dpi = 96;
    float scale = 4.0f;          
    int   screenW = 0, screenH = 0;
    float groundY = 0, groundX0 = 0, groundX1 = 0;
};
static DisplayEnv g_disp{};      
static float g_taskbarBoxH = 0.0f;   
static DWORD g_taskbarBoxTick = 0;
static ULONGLONG g_guardSkipWinUntil = 0;   

static float ScaleFromDpi(UINT dpi) {
    if (!dpi) dpi = 96;
    return std::clamp(4.0f * (float)dpi / 96.0f, 3.0f, 16.0f);
}



static void QueryTaskbarInfo(const RECT& mon, bool& autohide, bool& bottomDocked,
                             RECT& visible, RECT& full) {
    autohide = false; bottomDocked = false; visible = {}; full = {};
    APPBARDATA st{ sizeof(st) };
    UINT state = (UINT)SHAppBarMessage(ABM_GETSTATE, &st);
    autohide = (state & ABS_AUTOHIDE) != 0;
    APPBARDATA pos{ sizeof(pos) };
    if (SHAppBarMessage(ABM_GETTASKBARPOS, &pos)) full = pos.rc;
    RECT wr{};
    HWND tb = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (tb && GetWindowRect(tb, &wr)) {
        RECT c = wr;
        c.left = std::max((LONG)c.left, mon.left); c.top = std::max((LONG)c.top, mon.top);
        c.right = std::min((LONG)c.right, mon.right); c.bottom = std::min((LONG)c.bottom, mon.bottom);
        if (c.right > c.left && c.bottom > c.top) visible = c;
        if (full.right <= full.left || full.bottom <= full.top) full = wr;
    } else if (full.right > full.left && full.bottom > full.top) {
        RECT c = full;
        c.left = std::max((LONG)c.left, mon.left); c.top = std::max((LONG)c.top, mon.top);
        c.right = std::min((LONG)c.right, mon.right); c.bottom = std::min((LONG)c.bottom, mon.bottom);
        if (c.right > c.left && c.bottom > c.top) visible = c;
    }
    int mh = mon.bottom - mon.top;
    bottomDocked = (pos.uEdge == ABE_BOTTOM) ||
                   (full.bottom > mon.top + mh / 2 &&
                    (full.right - full.left) > (full.bottom - full.top));
    if (autohide && (visible.bottom - visible.top) <= 2) visible = {};
}

static DisplayEnv QueryDisplayEnv() {
    DisplayEnv e{};
    MONITORINFO mi{ sizeof(mi) };
    HMONITOR hm = g_petHwnd ? MonitorFromWindow(g_petHwnd, MONITOR_DEFAULTTOPRIMARY)
                            : MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    if (!GetMonitorInfoW(hm, &mi)) {
        mi.rcMonitor = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        mi.rcWork = mi.rcMonitor;
    }
    e.mon = mi.rcMonitor;
    e.work = mi.rcWork;
    QueryTaskbarInfo(e.mon, e.taskbarAutoHide, e.taskbarBottomDocked,
                     e.taskbarVisible, e.taskbarFull);
    e.dpi = g_petHwnd ? GetDpiForWindow(g_petHwnd) : 96;
    if (!e.dpi) e.dpi = 96;
    e.scale = ScaleFromDpi(e.dpi);
    e.screenW = e.mon.right - e.mon.left;
    e.screenH = e.mon.bottom - e.mon.top;
    if (e.taskbarAutoHide) {
        
        e.groundY = (float)e.mon.bottom;
        e.groundX0 = (float)e.mon.left;
        e.groundX1 = (float)e.mon.right;
    } else if (e.taskbarBottomDocked) {
        e.groundY = (float)std::max((LONG)e.mon.top, e.taskbarFull.top);
        e.groundX0 = (float)std::max((LONG)e.mon.left, e.taskbarFull.left);
        e.groundX1 = (float)std::min((LONG)e.mon.right, e.taskbarFull.right);
        if (e.groundX1 <= e.groundX0) {
            e.groundX0 = (float)e.work.left;
            e.groundX1 = (float)e.work.right;
        }
    } else {
        e.groundY = (float)e.work.bottom;
        e.groundX0 = (float)e.work.left;
        e.groundX1 = (float)e.work.right;
    }
    return e;
}

static bool EnvLayoutEqual(const DisplayEnv& a, const DisplayEnv& b) {
    return a.dpi == b.dpi &&
           std::fabs(a.scale - b.scale) < 1e-4f &&
           EqualRect(&a.mon, &b.mon) && EqualRect(&a.work, &b.work) &&
           a.taskbarAutoHide == b.taskbarAutoHide &&
           a.taskbarBottomDocked == b.taskbarBottomDocked &&
           std::fabs(a.groundY - b.groundY) < 0.01f &&
           std::fabs(a.groundX0 - b.groundX0) < 0.01f &&
           std::fabs(a.groundX1 - b.groundX1) < 0.01f;
}


static float TaskbarVisiblePx(const DisplayEnv& e) {
    HWND tb = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT wr{};
    if (tb && GetWindowRect(tb, &wr)) {
        if (wr.right <= e.mon.left || wr.left >= e.mon.right) {
            if (e.taskbarAutoHide) return 0.0f;
        } else {
            int top = std::max((int)e.mon.top, std::min((int)e.mon.bottom, (int)wr.top));
            int h = (int)e.mon.bottom - top;
            if (e.taskbarAutoHide && h <= 2) return 0.0f;
            return (float)std::max(0, h);
        }
    }
    if (e.taskbarAutoHide) return 0.0f;
    int top = std::max((int)e.mon.top, std::min((int)e.mon.bottom, (int)e.taskbarFull.top));
    return (float)std::max(0, (int)e.mon.bottom - top);
}

static void QueryGround(float& gy, float& gx0, float& gx1) {
    DisplayEnv e = QueryDisplayEnv();
    g_workRC = e.work;   
    gy = e.groundY; gx0 = e.groundX0; gx1 = e.groundX1;
}

static void QueryGroundApplied(float& gy, float& gx0, float& gx1) {
    gy = g_disp.groundY; gx0 = g_disp.groundX0; gx1 = g_disp.groundX1;
    g_workRC = g_disp.work;
}








static BOOL CALLBACK WinBoxEnumProc(HWND h, LPARAM lp) {
    auto* list = (std::vector<Player::WinBox>*)lp;
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    int cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) return TRUE;
    if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"PET_WINDOW") || !wcscmp(cls, L"PET_CONTROL") ||
        !wcscmp(cls, L"PET_WORLD") || !wcscmp(cls, L"PET_FORE") ||
        !wcscmp(cls, L"PET_IPC") || !wcscmp(cls, L"PET_VIEW") || !wcscmp(cls, L"PET_USER") ||
        !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return TRUE;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
        GetWindowRect(h, &r);
    if (r.right - r.left < 120 || r.bottom - r.top < 40) return TRUE;   
    Player::WinBox w;
    w.l = (float)r.left; w.r = (float)r.right;
    w.sillY = (float)r.bottom; w.topY = (float)r.top;                   
    w.host = (void*)h;
    w.focused = GetForegroundWindow() == h;                             
    list->push_back(w);
    return TRUE;
}

static void BuildWinBoxes() {
    g_p.winBoxes.clear();
    EnumWindows(WinBoxEnumProc, (LPARAM)&g_p.winBoxes);
    int n = (int)g_p.winBoxes.size();
    if (n > 0) {
        for (int i = 0; i < n; ++i) {           
            g_p.winBoxes[i].z0 = 1.0f + (float)i / (float)n;
            g_p.winBoxes[i].z1 = 1.0f + (float)(i + 1) / (float)n;
        }
    }
}





static void EnsureModel() {
    int key = (g_skin.slim ? 1 : 0) | (g_skin.w << 2) | (g_skin.h << 12);
    if (key == g_modelKey) return;
    g_model = BuildPlayerModel(g_skin.slim, g_skin.w, g_skin.h);
    g_modelKey = key;
}






static constexpr int SP_LH = 32;       
static constexpr int SP_PANEL_SC = 4;  
static constexpr int SP_BORDER = 12;   
static constexpr int SP_PADX = 8;      
static constexpr int SP_PADY = 8;      
static constexpr int SP_LINEGAP = 8;   
static constexpr int SP_MAXLINES = 8;  
static constexpr int SP_PANEL_TILE = 6;   

struct SpeechGlyph {
    unsigned cp = '?';   
    int adv = 0;         
    bool ascii = false;  
};
struct SpeechLine {
    std::vector<SpeechGlyph> glyphs;
    int w = 0;
};
struct SpeechLayout {
    std::vector<SpeechLine> lines;
    int glyphCount = 0;   
    int textW = 0;        
    int boxW = 0;         
    int boardH = 0;       
    int fullH = 0;        
};
struct SpeechSlotCache {
    unsigned seq = 0xFFFFFFFFu;   
    float scale = -1.0f;
    int maxCanvasW = -1;
    std::wstring text;
    SpeechLayout layout;
    unsigned texSeq = 0xFFFFFFFFu;   
    int texVis = -1;
    float texScale = -1.0f;
    int texW = 0, texH = 0;
    std::vector<uint8_t> bits;
};
static SpeechSlotCache g_speechCache[PET_MAX];

static int SpeechSlotOfCur() {
    int slot = (int)(g_cur - g_pets);
    return (slot >= 0 && slot < PET_MAX) ? slot : 0;
}


static bool SpeechIsIgnorable(unsigned cp) {
    return cp == 0x00ADu || cp == 0x2060u || (cp >= 0x200Bu && cp <= 0x200Du) ||
           cp == 0xFE0Eu || cp == 0xFE0Fu;
}


static SpeechGlyph SpeechMakeGlyph(unsigned cp) {
    if (cp < 0x100u) {
        int adv = (int)(g_r.AsciiAdv((wchar_t)cp) * 4.0f);
        if (adv > 0) return { cp, adv, true };
    }
    int ua = UniFont::Adv(cp);
    if (ua > 0) return { cp, ua * 2, false };
    int adv = (int)(g_r.AsciiAdv(L'?') * 4.0f);
    if (adv <= 0) adv = 24;
    return { (unsigned)L'?', adv, true };
}



static SpeechLayout SpeechBuildLayout(const std::wstring& text, int maxCanvasW) {
    static const bool ufInit = UniFont::Init();
    (void)ufInit;
    SpeechLayout lay;
    lay.lines.emplace_back();
    int maxTextW = maxCanvasW - 2 * (SP_BORDER + SP_PADX);
    if (maxTextW < 64) maxTextW = 64;
    int curX = 0;
    int glyphSeq = 0;
    bool truncated = false;
    auto calcW = [](const SpeechLine& ln) {
        int w = 0;
        for (const auto& g : ln.glyphs) w += g.adv;
        return w;
    };
    for (size_t i = 0; i < text.size();) {
        wchar_t wc = text[i++];
        unsigned cp = (unsigned)wc;
        if (wc >= 0xD800 && wc <= 0xDBFF && i < text.size()) {   
            wchar_t lo = text[i];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                ++i;
                cp = 0x10000u + (((unsigned)wc - 0xD800u) << 10) + ((unsigned)lo - 0xDC00u);
            }
        }
        if (cp == L'\r') continue;
        if (cp == L'\n') {                                      
            if ((int)lay.lines.size() >= SP_MAXLINES) { truncated = true; break; }
            lay.lines.emplace_back();
            curX = 0;
            continue;
        }
        if (cp == L'\t') cp = L' ';
        if (cp < 0x20u || SpeechIsIgnorable(cp)) continue;
        SpeechGlyph g = SpeechMakeGlyph(cp);
        if (lay.lines.back().glyphs.empty() && g.ascii && g.cp == L' ') continue;   
        if (curX + g.adv > maxTextW && !lay.lines.back().glyphs.empty()) {
            bool movedWord = false;
            if (g.ascii && g.cp != L' ') {                      
                auto& cur = lay.lines.back().glyphs;
                int sp = -1;
                for (int k = (int)cur.size() - 1; k >= 0; --k)
                    if (cur[k].ascii && cur[k].cp == L' ') { sp = k; break; }
                if (sp > 0 && sp + 1 < (int)cur.size()) {
                    SpeechLine nl;
                    for (size_t k = (size_t)sp + 1; k < cur.size(); ++k) nl.glyphs.push_back(cur[k]);
                    cur.resize((size_t)sp);
                    while (!cur.empty() && cur.back().ascii && cur.back().cp == L' ') cur.pop_back();
                    lay.lines.back().w = calcW(lay.lines.back());
                    nl.w = calcW(nl);
                    if ((int)lay.lines.size() >= SP_MAXLINES) { truncated = true; break; }
                    lay.lines.push_back(std::move(nl));
                    curX = lay.lines.back().w;
                    movedWord = true;
                    if (curX + g.adv > maxTextW) {              
                        if ((int)lay.lines.size() >= SP_MAXLINES) { truncated = true; break; }
                        lay.lines.emplace_back();
                        curX = 0;
                    }
                }
            }
            if (!movedWord) {
                if ((int)lay.lines.size() >= SP_MAXLINES) { truncated = true; break; }
                lay.lines.emplace_back();
                curX = 0;
                if (g.ascii && g.cp == L' ') continue;
            }
        }
        lay.lines.back().glyphs.push_back(g);
        curX += g.adv;
        lay.lines.back().w = curX;
        ++glyphSeq;
    }
    if (truncated) {   
        SpeechGlyph ell = SpeechMakeGlyph(0x2026u);
        SpeechLine& last = lay.lines.back();
        int lw = calcW(last);
        while (!last.glyphs.empty() && lw + ell.adv > maxTextW) {
            lw -= last.glyphs.back().adv;
            last.glyphs.pop_back();
            --glyphSeq;
        }
        last.glyphs.push_back(ell);
        last.w = lw + ell.adv;
        ++glyphSeq;
    }
    while (lay.lines.size() > 1 && lay.lines.back().glyphs.empty()) lay.lines.pop_back();
    lay.glyphCount = glyphSeq;
    int textW = 0;
    for (const auto& ln : lay.lines) textW = std::max(textW, ln.w);
    lay.textW = textW;
    lay.boxW = std::max(64, textW + 2 * (SP_BORDER + SP_PADX));
    lay.boxW = ((lay.boxW + SP_PANEL_SC - 1) / SP_PANEL_SC) * SP_PANEL_SC;   
    int nL = (int)lay.lines.size();
    lay.boardH = 2 * SP_BORDER + 2 * SP_PADY + nL * SP_LH + (nL - 1) * SP_LINEGAP;
    lay.boardH = ((lay.boardH + SP_PANEL_SC - 1) / SP_PANEL_SC) * SP_PANEL_SC;
    lay.fullH = lay.boardH;   
    return lay;
}


static const SpeechLayout& SpeechGetLayout(int maxCanvasW) {
    SpeechSlotCache& c = g_speechCache[SpeechSlotOfCur()];
    unsigned seq = g_cur->saySeq;
    if (c.seq == seq && c.scale == g_scale && c.maxCanvasW == maxCanvasW && c.text == g_sayText)
        return c.layout;
    c.seq = seq;
    c.scale = g_scale;
    c.maxCanvasW = maxCanvasW;
    c.text = g_sayText;
    c.layout = SpeechBuildLayout(g_sayText, maxCanvasW);
    c.texSeq = 0xFFFFFFFFu;   
    c.texVis = -1;
    c.texScale = -1.0f;
    return c.layout;
}

static int SpeechMaxCanvasW(float canvasW, float k) {
    int m = (int)std::floor((canvasW - 16.0f) / k);
    return m < 200 ? 200 : m;
}


static void SpeechBlitGlyph(const SpeechGlyph& g, std::vector<uint8_t>& bits, int tw, int th,
                            int ox, int oy, uint8_t r, uint8_t gg, uint8_t b) {
    if (g.ascii) {   
        const uint8_t* asc = g_r.AsciiBits().data();
        int ascW = g_r.AsciiW();
        if (!asc || ascW <= 0) return;
        int adv = (int)g_r.AsciiAdv((wchar_t)g.cp);
        int gw = adv - 1;
        if (gw <= 0) return;
        int cell = ascW / 16;
        int gx = (int)(g.cp % 16) * cell, gy = (int)(g.cp / 16) * cell;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < gw; ++x) {
                uint8_t a = asc[((size_t)(gy + y) * ascW + gx + x) * 4 + 3];
                if (a <= 40) continue;
                for (int sy = 0; sy < 4; ++sy) {
                    int yy = oy + y * 4 + sy;
                    if (yy < 0 || yy >= th) continue;
                    for (int sx = 0; sx < 4; ++sx) {
                        int xx = ox + x * 4 + sx;
                        if (xx < 0 || xx >= tw) continue;
                        uint8_t* q = bits.data() + ((size_t)yy * tw + xx) * 4;
                        q[0] = b; q[1] = gg; q[2] = r; q[3] = 255;
                    }
                }
            }
    } else {         
        UniFont::Blit(g.cp, bits.data(), tw, ox, oy, 2, r, gg, b);
    }
}




struct SpeechPanelStyle {
    bool attempted = false;
    
    uint8_t tl[6][6][4]{}, tr[6][6][4]{}, bl[6][6][4]{}, br[6][6][4]{};
    uint8_t top[6][4]{}, bottom[6][4]{}, left[6][4]{}, right[6][4]{};
    uint8_t fill[4]   = {198, 198, 198, 255};   
    uint8_t outline[4]= {0, 0, 0, 255};         
    uint8_t hi[4]     = {255, 255, 255, 255};   
    uint8_t shadow[4] = {85, 85, 85, 255};      
};
static SpeechPanelStyle g_speechPanel;

static void SpeechSetClass(uint8_t dst[4], char c) {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    if (c == '.') { a = 0; }
    else if (c == 'W') { r = g = b = 255; }
    else if (c == 'S') { r = g = b = 85; }
    else if (c == 'F') { r = g = b = 198; }
    dst[0] = b; dst[1] = g; dst[2] = r; dst[3] = a;
}

static void SpeechInitPanel() {
    SpeechPanelStyle& ps = g_speechPanel;
    if (ps.attempted) return;
    ps.attempted = true;
    
    static const char* kTL[6] = { "..KKKK", ".KWWWW", "KWWWWW", "KWWWFF", "KWWFFF", "KWWFFF" };
    static const char* kTR[6] = { "KKK...", "WWWK..", "WWWFK.", "FFFSSK", "FFFSSK", "FFFSSK" };
    static const char* kBL[6] = { "KWWFFF", "KWWFFF", "KWWFFF", ".KFSSS", "..KSSS", "...KKK" };
    static const char* kBR[6] = { "FFFSSK", "FFFSSK", "FFSSSK", "SSSSSK", "SSSSK.", "KKKK.." };
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 6; ++x) {
            SpeechSetClass(ps.tl[y][x], kTL[y][x]);
            SpeechSetClass(ps.tr[y][x], kTR[y][x]);
            SpeechSetClass(ps.bl[y][x], kBL[y][x]);
            SpeechSetClass(ps.br[y][x], kBR[y][x]);
        }
    static const char* kTop[6] = { "K", "W", "W", "F", "F", "F" };
    static const char* kBot[6] = { "F", "F", "F", "S", "S", "K" };
    for (int i = 0; i < 6; ++i) {
        SpeechSetClass(ps.top[i], kTop[i][0]);
        SpeechSetClass(ps.bottom[i], kBot[i][0]);
        SpeechSetClass(ps.left[i], kTop[i][0]);
        SpeechSetClass(ps.right[i], kBot[i][0]);
    }
    SpeechSetClass(ps.fill, 'F');
    SpeechSetClass(ps.outline, 'K');
    SpeechSetClass(ps.hi, 'W');
    SpeechSetClass(ps.shadow, 'S');
    
    std::vector<uint8_t> img;
    int iw = 0, ih = 0;
    if (g_r.LoadJarTexture("assets/minecraft/textures/gui/container/inventory.png", img, iw, ih) &&
        iw >= 176 && ih >= 166) {
        auto cp = [&](int x, int y, uint8_t dst[4]) {
            const uint8_t* s = img.data() + ((size_t)y * iw + x) * 4;
            dst[0] = s[0]; dst[1] = s[1]; dst[2] = s[2]; dst[3] = s[3];
        };
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 6; ++x) {
                cp(x, y, ps.tl[y][x]);
                cp(170 + x, y, ps.tr[y][x]);
                cp(x, 160 + y, ps.bl[y][x]);
                cp(170 + x, 160 + y, ps.br[y][x]);
            }
        for (int i = 0; i < 6; ++i) {
            cp(88, i, ps.top[i]);
            cp(88, 160 + i, ps.bottom[i]);
            cp(i, 80, ps.left[i]);
            cp(170 + i, 80, ps.right[i]);
        }
        cp(4, 80, ps.fill);
        cp(0, 80, ps.outline);
        cp(1, 80, ps.hi);
        cp(174, 80, ps.shadow);
    }
}



static void SpeechPaintBubble(std::vector<uint8_t>& bits, int tw, int th,
                              const SpeechLayout& lay, int vis) {
    SpeechInitPanel();
    const SpeechPanelStyle& ps = g_speechPanel;
    const int boxW = lay.boxW, boardH = lay.boardH;
    const int sc = SP_PANEL_SC;
    const int srcW = boxW / sc, srcH = boardH / sc;   
    auto putSrc = [&](int sx, int sy, const uint8_t c[4]) {
        for (int oy = 0; oy < sc; ++oy) {
            int y = sy * sc + oy;
            if (y < 0 || y >= th) continue;
            for (int ox = 0; ox < sc; ++ox) {
                int x = sx * sc + ox;
                if (x < 0 || x >= tw) continue;
                uint8_t* q = bits.data() + ((size_t)y * tw + x) * 4;
                q[0] = c[0]; q[1] = c[1]; q[2] = c[2]; q[3] = c[3];
            }
        }
    };
    
    const int T = SP_PANEL_TILE;
    for (int sy = 0; sy < srcH; ++sy) {
        for (int sx = 0; sx < srcW; ++sx) {
            const uint8_t* c;
            if (sx < T && sy < T) c = ps.tl[sy][sx];
            else if (sx >= srcW - T && sy < T) c = ps.tr[sy][sx - (srcW - T)];
            else if (sx < T && sy >= srcH - T) c = ps.bl[sy - (srcH - T)][sx];
            else if (sx >= srcW - T && sy >= srcH - T) c = ps.br[sy - (srcH - T)][sx - (srcW - T)];
            else if (sy < T) c = ps.top[sy];
            else if (sy >= srcH - T) c = ps.bottom[sy - (srcH - T)];
            else if (sx < T) c = ps.left[sx];
            else if (sx >= srcW - T) c = ps.right[sx - (srcW - T)];
            else c = ps.fill;
            putSrc(sx, sy, c);
        }
    }
    
    const int tx0 = SP_BORDER + SP_PADX, ty0 = SP_BORDER + SP_PADY;
    int remaining = vis;
    for (int li = 0; li < (int)lay.lines.size() && remaining > 0; ++li) {
        int x = tx0;
        int y = ty0 + li * (SP_LH + SP_LINEGAP);
        for (const auto& g : lay.lines[li].glyphs) {
            if (remaining <= 0) break;
            SpeechBlitGlyph(g, bits, tw, th, x, y, 64, 64, 64);
            x += g.adv;
            --remaining;
        }
    }
}




struct EmoteGlyphDef { const wchar_t* key; int w; const char* rows[7]; float r, g, b; };
static const EmoteGlyphDef kEmoteGlyphs[] = {
    { L"!",   5,  { ".##..", ".##..", ".##..", ".##..", ".##..", ".....", ".##.." }, 1.00f, 0.86f, 0.25f },
    { L"?",   5,  { ".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.." }, 0.62f, 0.86f, 1.00f },
    { L"♪",   7,  { "....##.", "....###", "....#.#", "....#..", "..###..", ".#####.", "..###.." }, 0.55f, 1.00f, 0.74f },
    { L"♥",   7,  { ".##.##.", "#######", "#######", ".#####.", "..###..", "...#...", "......." }, 1.00f, 0.48f, 0.58f },
    { L"Zzz", 11, { "###........", "..#.###....", ".#....#.###", "#....#....#", "###..#...#.", "....###...#", "........###" }, 0.70f, 0.86f, 1.00f },
};
static void PushEmoteOverlay(float cx, float bottomY, const std::wstring& sym,
                             float dur, float rem, float scale) {
    const EmoteGlyphDef* eg = nullptr;
    for (const auto& e : kEmoteGlyphs) if (sym == e.key) { eg = &e; break; }
    if (!eg) return;
    const float k = scale / 4.0f;              
    const float cell = 2.4f * k, pad = 3.0f * k;
    const float w = eg->w * cell + pad * 2, h = 7 * cell + pad * 2;
    const float x0 = cx - w * 0.5f, y0 = bottomY - h, x1 = x0 + w, y1 = bottomY;
    float a = 1.0f;
    if (rem < 0.25f) a = std::min(a, rem / 0.25f);          
    float born = dur - rem;
    if (born < 0.12f) a = std::min(a, born / 0.12f + 0.25f); 
    a = std::clamp(a, 0.0f, 1.0f);
    const float b = 1.2f * k;
    g_r.PushQuad(x0, y0, x1, y0 + b, 0.06f, 1, 1, 1, 0.92f * a);
    g_r.PushQuad(x0, y1 - b, x1, y1, 0.06f, 1, 1, 1, 0.92f * a);
    g_r.PushQuad(x0, y0, x0 + b, y1, 0.06f, 1, 1, 1, 0.92f * a);
    g_r.PushQuad(x1 - b, y0, x1, y1, 0.06f, 1, 1, 1, 0.92f * a);
    g_r.PushQuad(x0 + b, y0 + b, x1 - b, y1 - b, 0.06f, 0.05f, 0.06f, 0.08f, 0.78f * a);
    const float gx0 = x0 + pad, gy0 = y0 + pad;
    for (int row = 0; row < 7; ++row) {
        const char* c = eg->rows[row];
        for (int col = 0; col < eg->w && c[col]; ++col) {
            if (c[col] != '#') continue;
            float px = gx0 + col * cell, py = gy0 + row * cell;
            g_r.PushQuad(px, py, px + cell, py + cell, 0.06f, eg->r, eg->g, eg->b, a);
        }
    }
}

static void ComputeCanvas() {
    float tagW = g_r.TagW(), tagH = g_r.TagH();
    UINT w = (UINT)std::ceil(std::max({ 44.0f * g_scale, tagW + 16.0f, 182.0f * 0.5f * g_scale + 16.0f }));
    
    
    float hs = 0.5f * g_scale;
    float fp = 3.2f * g_scale * g_tagScale / 8.0f;
    
    
    float speechReserve = 42.0f;
    if (g_sayT > 0.0f && !g_sayText.empty() && !g_invOpen) {
        float k = g_scale / 8.0f;   
        const SpeechLayout& sl = SpeechGetLayout(SpeechMaxCanvasW((float)w, k));
        float need = (float)sl.fullH * k + 8.0f + 4.0f;
        if (need > speechReserve) speechReserve = need;
    }
    
    if (g_cur && g_cur->emoteT > 0.0f && !g_cur->emoteText.empty()) {
        speechReserve += (7.0f * 2.4f + 6.0f) * (g_scale / 4.0f) + 8.0f;
    }
    float hTag = 32.0f * g_scale + 9.0f * g_scale + tagH + 10.0f + speechReserve;     
    float hHot = 32.0f * g_scale + 8.89f * g_scale + fp + 23.0f * hs - tagH + 8.0f;  
    UINT h = (UINT)std::ceil(std::max(hTag, hHot));
    if (g_invOpen) {   
        
        
        
        float hInv = 10.0f + (32.0f + 8.89f) * g_scale + 3.2f * g_scale / 8.0f + 168.0f * hs;
        if ((float)h < hInv) h = (UINT)std::ceil(hInv);
        
        
        float wInv = 195.0f * hs + 16.0f;
        if ((float)w < wInv) w = (UINT)std::ceil(wInv);
    }
    if (w != g_cw || h != g_ch) { g_cw = w; g_ch = h; g_sizeDirty = true; }
}









static void PetLightRGB(float out[3]) {
    
    
    int layer = g_p.z < 1.5f ? 0 : 1;
    CellLightRGB(g_p.x, g_p.y, layer, out);
}






static void ApplySurvivalPose(ModelPose& pose, const Pet& pt) {
    const survival::State& sv = pt.surv;
    if (sv.dead && sv.deathAnimT > 0.0f) {
        float fall = (sv.deathAnimT - 1.0f) / 20.0f * 1.6f;
        fall = (fall > 0.0f) ? std::sqrt(fall) : 0.0f;
        if (fall > 1.0f) fall = 1.0f;
        pose.deathRot = fall * 1.57079633f;   
    }
    pose.hurtRed = (sv.hurtFlash > 0.0f) || (sv.dead && sv.deathAnimT > 0.0f);
}

static void PushEntity(const ModelPose& pose, float fracX, float fracY,
                       float lr = 1.0f, float lg = 1.0f, float lb = 1.0f,
                       bool renderBody = true) {
    
    const float S = g_scale;
    const float cx = g_cw * 0.5f + fracX;
    const float feet = (float)g_ch - 6.0f + fracY;
    
    Mat4 base;
    if (pose.deathRot != 0.0f) {
        
        
        base = MatTranslation(cx, feet, 0.0f);
        base = MatMul(base, MatScale(S, S, S));
        base = MatMul(base, MatRotationY(pose.yRot));
        base = MatMul(base, MatScale(-1.0f, 1.0f, 1.0f));
        base = MatMul(base, MatRotationZ(pose.deathRot));
        base = MatMul(base, MatTranslation(0.0f, -24.0f + pose.sitDrop, 0.0f));
    } else {
        base = MatMul(MatTranslation(cx, feet - (24.0f - pose.sitDrop) * S, 0.0f),
                      MatScale(S, S, S));
        base = MatMul(base, MatRotationY(pose.yRot));
        
        
        base = MatMul(base, MatScale(-1.0f, 1.0f, 1.0f));
    }
    if (pose.lieRot != 0.0f) {
        
        
        
        
        
        const float f = (pose.lieRot >= 0.0f) ? 1.0f : -1.0f;
        base = MatMul(base, MatTranslation(-16.0f * f, -2.0f, 0.0f));
        base = MatMul(base, MatRotationZ(f * 1.5707963f));
        base = MatMul(base, MatRotationY(f * 1.5707963f));
        base = MatMul(base, MatTranslation(0.0f, -24.0f, 0.0f));
    }
    const float zScale = 1.0f / (64.0f * S);
    const float DEG = 3.14159265f / 180.0f;
    
    
    if (renderBody) {
    g_r.SetHurtOverlay(pose.hurtRed);   
    auto makePartMat = [&](float ppx, float ppy, float ppz, const PartPose& t) {
        Mat4 m = MatMul(base, MatTranslation(ppx + t.px, ppy + t.py, ppz + t.pz));
        m = MatMul(m, MatRotationZ(t.rz));
        m = MatMul(m, MatRotationY(t.ry));
        m = MatMul(m, MatRotationX(t.rx));
        return m;
    };
    auto part = [&](const PartMesh& mesh, float ppx, float ppy, float ppz, const PartPose& t) {
        g_r.PushBox(mesh, makePartMat(ppx, ppy, ppz, t), zScale, lr, lg, lb);
    };

    
    Mat4 bodyM = makePartMat(0, 0, 0, pose.body);
    g_r.PushBox(g_model.body, bodyM, zScale, lr, lg, lb);
    part(g_model.armR, -g_model.armPivotX, 2.0f, 0.0f, pose.armR);
    part(g_model.armL,  g_model.armPivotX, 2.0f, 0.0f, pose.armL);
    part(g_model.legR, -g_model.legPivotX, 12.0f, 0.0f, pose.legR);
    part(g_model.legL,  g_model.legPivotX, 12.0f, 0.0f, pose.legL);
    part(g_model.head, 0, 0, 0, pose.head);
    part(g_model.hat,  0, 0, 0, pose.head);
    if (!g_model.jacket.verts.empty()) {          
        part(g_model.jacket,  0, 0, 0, pose.body);
        part(g_model.sleeveR, -g_model.armPivotX, 2.0f, 0.0f, pose.armR);
        part(g_model.sleeveL,  g_model.armPivotX, 2.0f, 0.0f, pose.armL);
        part(g_model.pantsR, -g_model.legPivotX, 12.0f, 0.0f, pose.legR);
        part(g_model.pantsL,  g_model.legPivotX, 12.0f, 0.0f, pose.legL);
    }

    
    
    
    bool haveCape = g_capeOF ? !g_skin.ofCapeBgra.empty() : !g_skin.capeBgra.empty();
    if (g_showCape && haveCape && !g_capeMesh.verts.empty()) {
        float th = (6.0f + pose.capeLean * 0.5f + pose.capeFlap) * DEG;
        float ph = pose.capeLean2 * 0.5f * DEG;
        Mat4 m = MatMul(bodyM, MatTranslation(0.0f, 0.0f, 2.0f));
        m = MatMul(m, MatRotationX(th));
        m = MatMul(m, MatRotationZ(ph));
        m = MatMul(m, MatRotationY(3.14159265f - ph));
        g_r.PushCape(g_capeMesh, m, zScale, g_capeOF, lr, lg, lb);
    }

    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    int heldId = g_hotbarInv[g_hotbarSel];
    if (heldId >= 0) {
        const float D = 3.14159265f / 180.0f;
        Mat4 armRM = makePartMat(-g_model.armPivotX, 2.0f, 0.0f, pose.armR);
        if (heldId >= Renderer::NEW_ITEM_BASE && heldId < Renderer::NEW_ITEM_BASE + Renderer::N_NEW_ITEM_DEF) {
            
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, 0.0f));
            hm = MatMul(hm, MatScale(0.55f, 0.55f, 0.55f));
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
            g_r.PushItemHeld(heldId, hm, zScale, 1.0f, -1.0f, lr, lg, lb);
        } else if (heldId >= Renderer::ITEM_BASE) {
            struct HeldDisp { float rx, ry, rz, tx, ty, tz, sx, sy, sz; };
            int k = heldId - Renderer::ITEM_BASE;
            if (k == 43) {
                
                
                
                
                
                
                
                
                
                
                bool charging = (g_trCharge >= 0.0f);
                float drx = 0.0f, dry = charging ? 90.0f : 60.0f, drz = charging ? 180.0f : 0.0f;
                float dtx = charging ? 8.0f : 11.0f, dty = charging ? -17.0f : 17.0f, dtz = charging ? 9.0f : -2.0f;
                Mat4 hm = armRM;
                hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));                              
                hm = EatApplyBob(hm, heldId);
                hm = MatMul(hm, MatRotationX(-90.0f * D));                                    
                hm = MatMul(hm, MatRotationY(180.0f * D));                                    
                hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));  
                hm = MatMul(hm, MatTranslation(dtx / 16.0f, dty / 16.0f, dtz / 16.0f));       
                hm = MatMul(hm, MatRotationX(drx * D));                                       
                hm = MatMul(hm, MatRotationY(dry * D));                                       
                hm = MatMul(hm, MatRotationZ(drz * D));                                       
                hm = MatMul(hm, MatScale(1.0f, 1.0f, 1.0f));                                  
                hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));                         
                hm = MatMul(hm, MatScale(1.0f, -1.0f, -1.0f));                                
                hm = MatMul(hm, MatScale(1.0f / 16.0f, 1.0f / 16.0f, 1.0f / 16.0f));          
                g_r.PushTridentHeld(hm, zScale, 1.0f, lr, lg, lb);
            } else {
                HeldDisp d;
                if (k == 44)      d = { -80.0f, 260.0f, -40.0f, -1.0f, -2.0f, 2.5f, 0.9f, 0.9f, 0.9f };   
                else if (k == 42) d = { 0, -90.0f, 55.0f, 0, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f };              
                else if (k >= 35 && k <= 41)
                                  d = { 5.0f, 270.0f, -40.0f, 0, 2.0f, 2.0f, 1.7f, 1.7f, 0.85f };         
                else if (k == 45) d = { 0, 0.0f, 0.0f, 0, 3.0f, 1.0f, 0.55f, 0.55f, 0.55f };              
                else if (k >= 46) d = { 0, 0.0f, 0.0f, 0, 3.0f, 1.0f, 0.55f, 0.55f, 0.55f };              
                else              d = { 0, -90.0f, 55.0f, 0, 4.0f, 0.5f, 0.85f, 0.85f, 0.85f };           
                Mat4 hm = armRM;
                hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));                                 
                hm = EatApplyBob(hm, heldId);
                hm = MatMul(hm, MatRotationX(-90.0f * D));                
                hm = MatMul(hm, MatRotationY(180.0f * D));                
                hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));    
                hm = MatMul(hm, MatTranslation(d.tx / 16.0f, d.ty / 16.0f, d.tz / 16.0f));      
                hm = MatMul(hm, MatRotationX(d.rx * D));                  
                hm = MatMul(hm, MatRotationY(d.ry * D));                  
                hm = MatMul(hm, MatRotationZ(d.rz * D));                  
                hm = MatMul(hm, MatScale(d.sx, d.sy, d.sz));              
                hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));     
                
                g_r.PushItemHeld(heldId, hm, zScale, 1.0f,
                                 (k == 44 && g_p.holdingBow && g_bowCharge >= 0.0f) ? g_bowCharge : -1.0f,
                                 lr, lg, lb);
            }
        } else if (heldId == 133) {
            
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, 1.0f / 16.0f));
            hm = MatMul(hm, MatScale(0.55f, 0.55f, 0.55f));
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
            g_r.PushBlockHeld(133, hm, zScale, 1.0f, lr, lg, lb);
        } else if (heldId == 134) {
            
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 2.5f / 16.0f, 0.0f));
            hm = MatMul(hm, MatRotationX(75.0f * D));
            hm = MatMul(hm, MatRotationY(315.0f * D));
            hm = MatMul(hm, MatScale(0.375f, 0.375f, 0.375f));
            g_r.PushChestHeld(hm, zScale, 1.0f, lr, lg, lb);
        } else if (IsBedId(heldId)) {
            
            
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, -2.0f / 16.0f));
            hm = MatMul(hm, MatRotationX(30.0f * D));
            hm = MatMul(hm, MatRotationY(160.0f * D));
            hm = MatMul(hm, MatScale(0.23f, 0.23f, 0.23f));
            
            
            g_r.PushBedHeld(hm, zScale, 1.0f, lr, lg, lb);
        } else {
            
            
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));                                     
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));                
            hm = MatMul(hm, MatRotationY(180.0f * D));                
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));    
            hm = MatMul(hm, MatTranslation(0.0f, 2.5f / 16.0f, 0.0f));                      
            hm = MatMul(hm, MatRotationX(75.0f * D));                 
            hm = MatMul(hm, MatRotationY(45.0f * D));                 
            hm = MatMul(hm, MatScale(0.375f, 0.375f, 0.375f));        
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));     
            g_r.PushBlockHeld(heldId, hm, zScale, 1.0f, lr, lg, lb);
        }
    }
    g_r.SetHurtOverlay(false);
    }   

    
    float hoff = g_p.groundY - g_p.y;                       
    float shA = 0.6f * std::max(0.0f, 1.0f - hoff / (4.0f * 17.78f * S));
    g_r.PushShadow(cx, (float)g_ch - 6.0f + hoff, 17.78f * S, 17.78f * S * 0.22f, shA);

    
    
    float tagW = g_r.TagW(), tagH = g_r.TagH();
    float fp = 3.2f * S * g_tagScale / 8.0f;   
    float attach = feet - (pose.headTop + 8.89f) * S;
    if (tagH > 0 && !g_invOpen) {
        g_r.PushTag(cx, attach - fp + tagH * 0.5f, tagW, tagH,
                    (pose.sneaking ? 0.5f : 1.0f) * (1.0f - g_hotbarA));
    }

    
    
    float speechTopY = 0.0f;   
    if (g_sayT > 0.0f && !g_sayText.empty() && !g_invOpen) {
        const float k = g_scale / 8.0f;
        const SpeechLayout& lay = SpeechGetLayout(SpeechMaxCanvasW((float)g_cw, k));
        int vis = (int)std::floor(std::max(0.0f, g_sayDur - g_sayT) * 25.0f);   
        if (vis > lay.glyphCount) vis = lay.glyphCount;
        if (vis > 0 && lay.boxW > 0 && lay.fullH > 0) {
            SpeechSlotCache& sc = g_speechCache[SpeechSlotOfCur()];
            unsigned seq = g_cur->saySeq;
            bool needTex = (sc.texSeq != seq || sc.texScale != g_scale || sc.texVis != vis ||
                            sc.texW != lay.boxW || sc.texH != lay.fullH);
            if (needTex) {
                const int tw = lay.boxW, th = lay.fullH;
                sc.bits.resize((size_t)tw * th * 4);
                memset(sc.bits.data(), 0, sc.bits.size());
                SpeechPaintBubble(sc.bits, tw, th, lay, vis);
                if (g_r.UpdateSpeechTex(g_r.SpeechTexSlot(), sc.bits.data(), tw, th)) {
                    sc.texSeq = seq; sc.texScale = g_scale; sc.texVis = vis;
                    sc.texW = tw; sc.texH = th;
                }
            }
            float fullW = (float)lay.boxW * k, fullH = (float)lay.fullH * k;
            float top = attach - fp - tagH - 8.0f - fullH;
            speechTopY = top;
            static int dbgSay = 0;
            if (dbgSay++ < 2)
                Glog("[say] draw glyphs=%d/%d lines=%d box=%dx%d top=%.0f",
                     vis, lay.glyphCount, (int)lay.lines.size(), lay.boxW, lay.fullH, top);
            g_r.PushSpeechQuad(cx, top, fullW, fullH, g_r.SpeechTexSlot(),
                               (pose.sneaking ? 0.6f : 1.0f), 1.0f, 1.0f);
        }
    }

    
    if (g_cur->emoteT > 0.0f && !g_cur->emoteText.empty() && !g_invOpen) {
        float k4 = S / 4.0f;
        float eb = (speechTopY > 0.0f) ? (speechTopY - 4.0f * k4) : (attach - fp - 5.0f * k4);
        PushEmoteOverlay(cx, eb, g_cur->emoteText, g_cur->emoteDur, g_cur->emoteT, S);
    }

    
    
    
    
    float hs = 0.5f * S;   
    float hb = attach - fp + tagH;   
    if (g_hotbarA > 0.003f && !g_invOpen) {
        float hx0 = cx - 91.0f * hs, hy0 = hb - 22.0f * hs;
        g_r.PushUiSprite(hx0, hy0, hx0 + 182.0f * hs, hb, 0.045f,
                         0.0f, 0.0f, 1.0f, 1.0f, 0, g_hotbarA);
        
        for (int i = 0; i < 9; ++i) {
            if (g_hotbarInv[i] < 0) continue;
            g_r.PushItemIcon(g_hotbarInv[i], hx0 + (11.0f + i * 20.0f) * hs, hy0 + 11.0f * hs,
                             10.0f * hs, g_hotbarA);
            
            if (g_cur->gameMode == GameMode::Survival)
                containerview::DrawSlotDecor(g_r, g_cur->inv.slots[i], hx0 + (3.0f + i * 20.0f) * hs,
                              hy0 + 3.0f * hs, hs, g_hotbarA);
        }
        
        
        
        
        
        if (g_cur->gameMode == GameMode::Survival) {
            float A = g_hotbarA;
            float yh = hy0 - 17.0f * hs;
            survival::State& svm = g_cur->surv;
            int curHp = std::clamp((int)std::ceil(svm.health), 0, 20);   
            int food = std::clamp(svm.food, 0, 20);
            long long nowMs = (long long)GetTickCount64();
            uint32_t guiTick = (uint32_t)(nowMs / 50);                   
            
            
            
            
            if (curHp < svm.hudLastHealth && svm.invulnTicks > 0) {
                svm.hudLastHealthTime = nowMs;
                svm.hudBlinkUntil = (long long)guiTick + 20;
            } else if (curHp > svm.hudLastHealth && svm.invulnTicks > 0) {
                svm.hudLastHealthTime = nowMs;
                svm.hudBlinkUntil = (long long)guiTick + 10;
            }
            if (nowMs - svm.hudLastHealthTime > 1000LL) {
                svm.hudDisplayHealth = curHp;
                svm.hudLastHealthTime = nowMs;
            }
            svm.hudLastHealth = curHp;
            bool blink = svm.hudBlinkUntil > (long long)guiTick &&
                         (((svm.hudBlinkUntil - (long long)guiTick) / 3LL) % 2LL == 1LL);
            int oldHp = svm.hudDisplayHealth;   
            auto hudRnd = [](uint32_t a, uint32_t b) {
                uint32_t x = a * 1664525u + b * 1013904223u + 0x9E3779B9u;
                x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
                return x;
            };
            bool satEmpty = svm.saturation <= 0.0f;
            for (int i = 0; i < 10; ++i) {
                
                float hOff = (curHp <= 4) ? (float)(hudRnd(guiTick, 100u + (uint32_t)i) & 1u) : 0.0f;
                float hx = hx0 + i * 8.0f * hs;
                float hy = yh + hOff * hs;
                int halves = i * 2;
                
                g_r.PushUiTex(hx, hy, hx + 9.0f * hs, hy + 9.0f * hs, 0.0435f,
                              blink ? Renderer::GT_HEART_BG_BLINK : Renderer::GT_HEART_BG, 0, 0, 1, 1, A);
                
                if (blink && halves < oldHp) {
                    bool halfOld = (halves + 1 == oldHp);
                    g_r.PushUiTex(hx, hy, hx + 9.0f * hs, hy + 9.0f * hs, 0.0432f,
                                  halfOld ? Renderer::GT_HEART_HALF_BLINK : Renderer::GT_HEART_FULL_BLINK, 0, 0, 1, 1, A);
                }
                
                if (halves < curHp) {
                    bool half = (halves + 1 == curHp);
                    g_r.PushUiTex(hx, hy, hx + 9.0f * hs, hy + 9.0f * hs, 0.0430f,
                                  half ? Renderer::GT_HEART_HALF : Renderer::GT_HEART_FULL, 0, 0, 1, 1, A);
                }
                
                float fOff = 0.0f;
                if (satEmpty && (guiTick % (uint32_t)(food * 3 + 1)) == 0)
                    fOff = (float)((int)(hudRnd(guiTick, 200u + (uint32_t)i) % 3u) - 1);
                float fx = hx0 + (182.0f - 9.0f - i * 8.0f) * hs;
                float fy = yh + fOff * hs;
                g_r.PushUiTex(fx, fy, fx + 9.0f * hs, fy + 9.0f * hs, 0.0435f,
                              Renderer::GT_FOOD_EMPTY, 0, 0, 1, 1, A);
                int fh = i * 2;
                if (fh < food) {
                    bool half = (fh + 1 == food);
                    g_r.PushUiTex(fx, fy, fx + 9.0f * hs, fy + 9.0f * hs, 0.0430f,
                                  half ? Renderer::GT_FOOD_HALF : Renderer::GT_FOOD_FULL, 0, 0, 1, 1, A);
                }
            }
            
            
            
            
            g_r.PushUiTex(hx0, hy0 - 7.0f * hs, hx0 + 182.0f * hs, hy0 - 2.0f * hs, 0.0435f,
                          Renderer::GT_XP_BG, 0, 0, 1, 1, A);
        }
        
        g_r.PushUiSprite(hx0 + (-1.0f + g_hotbarSel * 20.0f) * hs, hy0 - hs,
                         hx0 + (23.0f + g_hotbarSel * 20.0f) * hs, hy0 - hs + 23.0f * hs,
                         0.035f, 0, 0, 1, 1, 1, g_hotbarA);
    }

    
    
    
    
    
    
    
    
    if (g_invOpen && g_hotbarA > 0.003f) {
        float A = g_hotbarA;
        if (g_cur->uiKind == 1 || g_cur->uiKind == 2 || g_cur->uiKind == 3) {
            
            float px0 = cx - 88.0f * hs;
            float py1 = hb;
            float panelH = 166.0f;
            if (g_cur->uiKind == 3) {
                const int rows = std::clamp(chest::SlotCountAt(g_cur->uiChestBand, g_cur->uiChestCol, g_cur->uiChestRow) / 9, 1, 6);
                panelH = 114.0f + (float)rows * 18.0f;
            }
            float py0 = py1 - panelH * hs;
            containerview::DrawContainerPanel(g_r, *g_cur, px0, py0, py1, hs, A);
        } else if (g_cur->gameMode == GameMode::Survival) {
            
            
            
            float px0 = cx - 88.0f * hs;
            float py1 = hb;
            float py0 = py1 - 166.0f * hs;
            g_cur->invPanelX = px0;
            g_cur->invPanelY = py0;
            g_invRect[0] = px0 - 2.0f * hs; g_invRect[1] = py0 - 2.0f * hs;
            g_invRect[2] = px0 + 178.0f * hs; g_invRect[3] = py1 + 2.0f * hs;
            
            
            
            
            
            g_r.PushUiTex(px0, py0, px0 + 176.0f * hs, py1, 0.048f, Renderer::GT_SURV_INV,
                          0.0f, 0.0f, 176.0f / 256.0f, 166.0f / 256.0f, A);
            
            InvMenuSlotPos pos[96];
            int npos = InvMenuSlotPositions(*g_cur, pos, 96);
            for (int k = 0; k < npos; ++k) {
                ItemStack* st = InvMenuStack(*g_cur, pos[k].menuSlot);
                if (!st || st->isEmpty()) continue;
                float boxX = px0 + pos[k].x * hs, boxY = py0 + pos[k].y * hs;
                g_r.PushItemIcon(st->item, boxX + 8.0f * hs, boxY + 8.0f * hs, 10.0f * hs, A);
                containerview::DrawSlotDecor(g_r, *st, boxX, boxY, hs, A);
            }
            
            const ItemStack& cd = g_cur->inv.carried;
            if (!cd.isEmpty()) {
                g_r.PushItemIcon(cd.item, g_mouseCX, g_mouseCY, 10.0f * hs, A, 0.03f);
                if (cd.count != 1) {
                    char num[16];
                    snprintf(num, sizeof(num), "%d", cd.count);
                    float tw = g_r.UiTextWidth(num, hs);
                    g_r.PushUiText(num, g_mouseCX + 9.0f * hs - tw, g_mouseCY + 1.0f * hs,
                                   hs, 0.025f, A, 1.0f, 1.0f, 1.0f, true);
                }
            }
        } else {
        float x0 = cx - 97.5f * hs, x1 = cx + 97.5f * hs;
        float y1 = hb;                          
        float y0 = y1 - 136.0f * hs;            
        g_invRect[0] = x0 - hs; g_invRect[1] = y0 - 29.0f * hs;
        g_invRect[2] = x1 + hs; g_invRect[3] = y1 + 29.0f * hs;   
        
        
        
        static const int g_tabIcon[6] = { 13, 0, 1021, 1033, 1046, 2022 };
        
        for (int t = 0; t < 2; ++t) {
            if (g_invTab == t) continue;
            float tx0 = x0 + (27.0f * t) * hs, ty0 = y0 - 28.0f * hs;
            g_invTabRects[t][0] = tx0; g_invTabRects[t][1] = ty0;
            g_invTabRects[t][2] = tx0 + 26.0f * hs; g_invTabRects[t][3] = ty0 + 32.0f * hs;
            g_r.PushUiTex(tx0, ty0, tx0 + 26.0f * hs, ty0 + 32.0f * hs, 0.050f,
                          Renderer::GT_TOP_UNSEL + t, 0, 0, 1, 1, A);
            
            
            g_r.PushItemIcon(g_tabIcon[t], tx0 + 13.0f * hs, ty0 + 17.0f * hs,
                             10.0f * hs, A, 0.0495f);
        }
        
        
        
        for (int t = 2; t < 6; ++t) {
            if (g_invTab == t) continue;
            int pos = (t == 3) ? 0 : (t == 2) ? 1 : (t == 4) ? 2 : 3;
            float tx0 = x1 - (26.0f + pos * 27.0f) * hs;
            float ty0 = y1 - 4.0f * hs;   
            g_invBotRects[t][0] = tx0; g_invBotRects[t][1] = ty0;
            g_invBotRects[t][2] = tx0 + 26.0f * hs; g_invBotRects[t][3] = ty0 + 32.0f * hs;
            g_r.PushUiTex(tx0, ty0, tx0 + 26.0f * hs, ty0 + 32.0f * hs, 0.050f,
                          Renderer::GT_BOT_UNSEL + (t - 2), 0, 0, 1, 1, A);
            
            g_r.PushItemIcon(g_tabIcon[t], tx0 + 13.0f * hs, ty0 + 15.0f * hs,
                             10.0f * hs, A, 0.0495f);
        }
        
        g_r.PushUiTex(x0, y0, x1, y1, 0.048f, Renderer::GT_ITEMS_BG,
                      0.0f, 0.0f, 195.0f / 256.0f, 136.0f / 256.0f, A);
        
        {
            if (g_invTab < 2) {
                float tx0 = x0 + (27.0f * g_invTab) * hs, ty0 = y0 - 28.0f * hs;
                g_invTabRects[g_invTab][0] = tx0; g_invTabRects[g_invTab][1] = ty0;
                g_invTabRects[g_invTab][2] = tx0 + 26.0f * hs; g_invTabRects[g_invTab][3] = ty0 + 32.0f * hs;
                g_r.PushUiTex(tx0, ty0, tx0 + 26.0f * hs, ty0 + 32.0f * hs, 0.047f,
                              Renderer::GT_TOP_SEL + g_invTab, 0, 0, 1, 1, A);
                g_r.PushItemIcon(g_tabIcon[g_invTab], tx0 + 13.0f * hs, ty0 + 17.0f * hs,
                                 10.0f * hs, A, 0.0465f);
            } else {
                int pos = (g_invTab == 3) ? 0 : (g_invTab == 2) ? 1 : (g_invTab == 4) ? 2 : 3;
                float tx0 = x1 - (26.0f + pos * 27.0f) * hs;
                float ty0 = y1 - 4.0f * hs;
                g_invBotRects[g_invTab][0] = tx0; g_invBotRects[g_invTab][1] = ty0;
                g_invBotRects[g_invTab][2] = tx0 + 26.0f * hs; g_invBotRects[g_invTab][3] = ty0 + 32.0f * hs;
                g_r.PushUiTex(tx0, ty0, tx0 + 26.0f * hs, ty0 + 32.0f * hs, 0.047f,
                              Renderer::GT_BOT_SEL + (g_invTab - 2), 0, 0, 1, 1, A);
                g_r.PushItemIcon(g_tabIcon[g_invTab], tx0 + 13.0f * hs, ty0 + 15.0f * hs,
                                 10.0f * hs, A, 0.0465f);
            }
        }
        
        int items[160]; int nItems = TabItems(g_invTab, items, 160);
        int maxScroll = std::max(0, (nItems + 8) / 9 - 5);
        if (g_invScroll[g_invTab] > maxScroll) g_invScroll[g_invTab] = maxScroll;
        if (maxScroll > 0) {
            float so = maxScroll ? (float)g_invScroll[g_invTab] / (float)maxScroll : 0.0f;
            g_r.PushUiTex(x0 + 175.0f * hs, y0 + (18.0f + 95.0f * so) * hs,
                          x0 + 187.0f * hs, y0 + (33.0f + 95.0f * so) * hs,
                          0.047f, Renderer::GT_SCROLLER, 0, 0, 1, 1, A);
        } else {
            g_r.PushUiTex(x0 + 175.0f * hs, y0 + 18.0f * hs,
                          x0 + 187.0f * hs, y0 + 33.0f * hs,
                          0.047f, Renderer::GT_SCROLLER_DIS, 0, 0, 1, 1, A);
        }
        
        
        for (int j = 0; j < 5; ++j) for (int i = 0; i < 9; ++i) {
            int k = (g_invScroll[g_invTab] + j) * 9 + i;
            if (k < 0 || k >= nItems) continue;
            
            
            g_r.PushItemIcon(items[k], x0 + (17.0f + i * 18.0f) * hs, y0 + (26.0f + j * 18.0f) * hs,
                             10.0f * hs, A);
        }
        
        for (int i = 0; i < 9; ++i)
            if (g_hotbarInv[i] >= 0)
                g_r.PushItemIcon(g_hotbarInv[i], x0 + (17.0f + i * 18.0f) * hs, y0 + 120.0f * hs,
                                 10.0f * hs, A);
        g_invHbRect[0] = x0 + 9.0f * hs; g_invHbRect[1] = y0 + 112.0f * hs;
        g_invHbRect[2] = g_invHbRect[0] + 162.0f * hs; g_invHbRect[3] = g_invHbRect[1] + 18.0f * hs;
        
        g_invMainRect[0] = x0 + 9.0f * hs;
        g_invMainRect[1] = y0 + 18.0f * hs;
        g_invMainRect[2] = g_invMainRect[0] + 162.0f * hs;
        g_invMainRect[3] = g_invMainRect[1] + 5 * 18.0f * hs;
        
        
        if (g_carried >= 0)
            g_r.PushItemIcon(g_carried, g_mouseCX, g_mouseCY, 10.0f * hs, A, 0.03f);
        }   
    }
}


HWND     g_viewHwnd = nullptr;
Renderer g_vr;
bool     g_viewReady = false;
bool     g_viewVisible = false;
bool     g_viewTexOn = true;     
                                        
static bool g_viewFpOn = false;   
static int  g_viewPetId = 1;      
static bool g_saveSessionOn = false;  
static bool g_mcChatOn = true;        
static bool g_overlayOn = false;        
                                        
static float    g_camYaw = 3.14159265f, g_camPitch = 0.5f, g_camDist = 30.0f;
                                
static bool     g_viewDrag = false;
static POINT    g_viewDragPt = {};





static void PushEntityView(Renderer& r, const ModelPose& pose, float wx, float wyUp, float wz,
                           float lr, float lg, float lb) {
    r.SetHurtOverlay(pose.hurtRed);   
    const float k = 1.8f / 32.0f;   
    Mat4 base = MatTranslation(wx, wyUp, wz);
    base = MatMul(base, MatScale(k, -k, -k));
    base = MatMul(base, MatRotationY(pose.yRot));
    base = MatMul(base, MatScale(-1.0f, 1.0f, 1.0f));
    if (pose.lieRot != 0.0f) {
        
        
        
        
        
        
        
        const float f = (pose.lieRot >= 0.0f) ? 1.0f : -1.0f;
        base = MatMul(base, MatTranslation(-(16.0f + 0.5f / k) * f, -2.0f, 0.0f));
        base = MatMul(base, MatRotationZ(f * 1.5707963f));
        base = MatMul(base, MatRotationY(f * 1.5707963f));
    }
    
    
    
    if (pose.deathRot != 0.0f) base = MatMul(base, MatRotationZ(pose.deathRot));
    
    base = MatMul(base, MatTranslation(0.0f, -24.0f + pose.sitDrop, 0.0f));
    const float DEG = 3.14159265f / 180.0f;

    auto makePartMat = [&](float ppx, float ppy, float ppz, const PartPose& t) {
        Mat4 m = MatMul(base, MatTranslation(ppx + t.px, ppy + t.py, ppz + t.pz));
        m = MatMul(m, MatRotationZ(t.rz));
        m = MatMul(m, MatRotationY(t.ry));
        m = MatMul(m, MatRotationX(t.rx));
        return m;
    };
    auto part = [&](const PartMesh& mesh, float ppx, float ppy, float ppz, const PartPose& t) {
        r.PushWBox(mesh, makePartMat(ppx, ppy, ppz, t), lr, lg, lb);
    };

    
    Mat4 bodyM = makePartMat(0, 0, 0, pose.body);
    r.PushWBox(g_model.body, bodyM, lr, lg, lb);
    part(g_model.armR, -g_model.armPivotX, 2.0f, 0.0f, pose.armR);
    part(g_model.armL,  g_model.armPivotX, 2.0f, 0.0f, pose.armL);
    part(g_model.legR, -g_model.legPivotX, 12.0f, 0.0f, pose.legR);
    part(g_model.legL,  g_model.legPivotX, 12.0f, 0.0f, pose.legL);
    part(g_model.head, 0, 0, 0, pose.head);
    part(g_model.hat,  0, 0, 0, pose.head);
    if (!g_model.jacket.verts.empty()) {          
        part(g_model.jacket,  0, 0, 0, pose.body);
        part(g_model.sleeveR, -g_model.armPivotX, 2.0f, 0.0f, pose.armR);
        part(g_model.sleeveL,  g_model.armPivotX, 2.0f, 0.0f, pose.armL);
        part(g_model.pantsR, -g_model.legPivotX, 12.0f, 0.0f, pose.legR);
        part(g_model.pantsL,  g_model.legPivotX, 12.0f, 0.0f, pose.legL);
    }

    
    bool haveCape = g_capeOF ? !g_skin.ofCapeBgra.empty() : !g_skin.capeBgra.empty();
    if (g_showCape && haveCape && !g_capeMesh.verts.empty()) {
        float th = (6.0f + pose.capeLean * 0.5f + pose.capeFlap) * DEG;
        float ph = pose.capeLean2 * 0.5f * DEG;
        Mat4 m = MatMul(bodyM, MatTranslation(0.0f, 0.0f, 2.0f));
        m = MatMul(m, MatRotationX(th));
        m = MatMul(m, MatRotationZ(ph));
        m = MatMul(m, MatRotationY(3.14159265f - ph));
        r.PushWCape(g_capeMesh, m, g_capeOF);
    }

    
    int heldId = g_hotbarInv[g_hotbarSel];
    if (heldId >= 0) {
        const float D = 3.14159265f / 180.0f;
        Mat4 armRM = makePartMat(-g_model.armPivotX, 2.0f, 0.0f, pose.armR);
        if (heldId >= Renderer::NEW_ITEM_BASE && heldId < Renderer::NEW_ITEM_BASE + Renderer::N_NEW_ITEM_DEF) {
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, 0.0f));
            hm = MatMul(hm, MatScale(0.55f, 0.55f, 0.55f));
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
            r.PushItemHeld(heldId, hm, 0.0f, 1.0f, -1.0f, lr, lg, lb);
        } else if (heldId >= Renderer::ITEM_BASE) {
            struct HeldDisp { float rx, ry, rz, tx, ty, tz, sx, sy, sz; };
            int kk = heldId - Renderer::ITEM_BASE;
            if (kk == 43) {
                bool charging = (g_trCharge >= 0.0f);
                float drx = 0.0f, dry = charging ? 90.0f : 60.0f, drz = charging ? 180.0f : 0.0f;
                float dtx = charging ? 8.0f : 11.0f, dty = charging ? -17.0f : 17.0f, dtz = charging ? 9.0f : -2.0f;
                Mat4 hm = armRM;
                hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
                hm = EatApplyBob(hm, heldId);
                hm = MatMul(hm, MatRotationX(-90.0f * D));
                hm = MatMul(hm, MatRotationY(180.0f * D));
                hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
                hm = MatMul(hm, MatTranslation(dtx / 16.0f, dty / 16.0f, dtz / 16.0f));
                hm = MatMul(hm, MatRotationX(drx * D));
                hm = MatMul(hm, MatRotationY(dry * D));
                hm = MatMul(hm, MatRotationZ(drz * D));
                hm = MatMul(hm, MatScale(1.0f, 1.0f, 1.0f));
                hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
                hm = MatMul(hm, MatScale(1.0f, -1.0f, -1.0f));
                hm = MatMul(hm, MatScale(1.0f / 16.0f, 1.0f / 16.0f, 1.0f / 16.0f));
                r.PushTridentHeld(hm, 0.0f, 1.0f, lr, lg, lb);
            } else {
                HeldDisp d;
                if (kk == 44)      d = { -80.0f, 260.0f, -40.0f, -1.0f, -2.0f, 2.5f, 0.9f, 0.9f, 0.9f };
                else if (kk == 42) d = { 0, -90.0f, 55.0f, 0, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f };
                else if (kk >= 35 && kk <= 41)
                                   d = { 5.0f, 270.0f, -40.0f, 0, 2.0f, 2.0f, 1.7f, 1.7f, 0.85f };
                else if (kk == 45 || kk >= 46)
                                   d = { 0, 0.0f, 0.0f, 0, 3.0f, 1.0f, 0.55f, 0.55f, 0.55f };
                else               d = { 0, -90.0f, 55.0f, 0, 4.0f, 0.5f, 0.85f, 0.85f, 0.85f };
                Mat4 hm = armRM;
                hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
                hm = EatApplyBob(hm, heldId);
                hm = MatMul(hm, MatRotationX(-90.0f * D));
                hm = MatMul(hm, MatRotationY(180.0f * D));
                hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
                hm = MatMul(hm, MatTranslation(d.tx / 16.0f, d.ty / 16.0f, d.tz / 16.0f));
                hm = MatMul(hm, MatRotationX(d.rx * D));
                hm = MatMul(hm, MatRotationY(d.ry * D));
                hm = MatMul(hm, MatRotationZ(d.rz * D));
                hm = MatMul(hm, MatScale(d.sx, d.sy, d.sz));
                hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
                r.PushItemHeld(heldId, hm, 0.0f, 1.0f,
                                  (kk == 44 && g_p.holdingBow && g_bowCharge >= 0.0f) ? g_bowCharge : -1.0f,
                                  lr, lg, lb);
            }
        } else if (heldId == 133) {
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, 1.0f / 16.0f));
            hm = MatMul(hm, MatScale(0.55f, 0.55f, 0.55f));
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
            r.PushBlockHeld(133, hm, 0.0f, 1.0f, lr, lg, lb);
        } else if (heldId == 134) {
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 2.5f / 16.0f, 0.0f));
            hm = MatMul(hm, MatRotationX(75.0f * D));
            hm = MatMul(hm, MatRotationY(315.0f * D));
            hm = MatMul(hm, MatScale(0.375f, 0.375f, 0.375f));
            r.PushChestHeld(hm, 0.0f, 1.0f, lr, lg, lb);
        } else if (IsBedId(heldId)) {
            
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 3.0f / 16.0f, -2.0f / 16.0f));
            hm = MatMul(hm, MatRotationX(30.0f * D));
            hm = MatMul(hm, MatRotationY(160.0f * D));
            hm = MatMul(hm, MatScale(0.23f, 0.23f, 0.23f));
            
            r.PushBedHeld(hm, 0.0f, 1.0f, lr, lg, lb);
        } else {
            Mat4 hm = armRM;
            hm = MatMul(hm, MatScale(16.0f, 16.0f, 16.0f));
            hm = EatApplyBob(hm, heldId);
            hm = MatMul(hm, MatRotationX(-90.0f * D));
            hm = MatMul(hm, MatRotationY(180.0f * D));
            hm = MatMul(hm, MatTranslation(1.0f / 16.0f, 2.0f / 16.0f, -10.0f / 16.0f));
            hm = MatMul(hm, MatTranslation(0.0f, 2.5f / 16.0f, 0.0f));
            hm = MatMul(hm, MatRotationX(75.0f * D));
            hm = MatMul(hm, MatRotationY(45.0f * D));
            hm = MatMul(hm, MatScale(0.375f, 0.375f, 0.375f));
            hm = MatMul(hm, MatTranslation(-0.5f, -0.5f, -0.5f));
            r.PushBlockHeld(heldId, hm, 0.0f, 1.0f, lr, lg, lb);
        }
    }
    r.SetHurtOverlay(false);
}









static void SaveSettings();   


static void UpdateViewTitle() {
    if (!g_viewHwnd) return;
    if (!g_viewFpOn) { SetWindowTextW(g_viewHwnd, L"WinCraft World View"); return; }
    const Pet* fp = nullptr;
    for (int i = 0; i < PET_MAX; ++i)
        if (g_pets[i].alive && g_pets[i].id == g_viewPetId) { fp = &g_pets[i]; break; }
    wchar_t t[160];
    if (fp && !fp->name.empty())
        swprintf_s(t, L"WinCraft World View - 第一人称 #%d·%ls", g_viewPetId, fp->name.c_str());
    else if (fp)
        swprintf_s(t, L"WinCraft World View - 第一人称 #%d", g_viewPetId);
    else
        swprintf_s(t, L"WinCraft World View - 第一人称 #%d（未在线，显示轨道视角）", g_viewPetId);
    SetWindowTextW(g_viewHwnd, t);
}

static LRESULT CALLBACK ViewWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == 'V') {   
            g_viewFpOn = !g_viewFpOn;
            SaveSettings();
            UpdateViewTitle();
            return 0;
        }
        return 0;
    case WM_LBUTTONDOWN:
        g_viewDrag = true;
        g_viewDragPt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP:
        g_viewDrag = false;
        if (GetCapture() == h) ReleaseCapture();
        return 0;
    case WM_MOUSEMOVE:
        if (g_viewDrag && (wp & MK_LBUTTON)) {
            int dx = GET_X_LPARAM(lp) - g_viewDragPt.x;
            int dy = GET_Y_LPARAM(lp) - g_viewDragPt.y;
            g_viewDragPt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            
            g_camYaw += dx * 0.008f;
            g_camPitch = std::clamp(g_camPitch + dy * 0.008f, 0.05f, 1.45f);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        float d = (float)(short)HIWORD(wp) / (float)WHEEL_DELTA;
        g_camDist = std::clamp(g_camDist * std::pow(0.85f, d), 8.0f, 120.0f);
        return 0;
    }
    case WM_SIZE:
        if (g_viewReady && wp != SIZE_MINIMIZED)
            g_vr.SetCanvasSize((UINT)LOWORD(lp), (UINT)HIWORD(lp));
        return 0;
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        g_viewVisible = false;
        SaveSettings();   
        return 0;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}


static void SyncViewSkin() {
    if (!g_viewReady) return;
    g_vr.SetSkin(g_skin);
    g_vr.SetCape(g_skin);
    g_vr.SetCapeOF(g_skin);
    
    if (g_worldReady) {
        g_wr.SetSkin(g_skin);
        g_wr.SetCape(g_skin);
        g_wr.SetCapeOF(g_skin);
    }
}

static void CreatePetView(HINSTANCE hInst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = ViewWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"PET_VIEW";
    RegisterClassExW(&wc);
    UINT dpi = GetDpiForSystem();
    int vw = (int)(780.0f * dpi / 96.0f), vh = (int)(500.0f * dpi / 96.0f);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int vx = wa.right - vw - 30, vy = wa.top + 40;
    g_viewHwnd = CreateWindowExW(0, L"PET_VIEW", L"WinCraft World View",
                                 WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                 vx, vy, vw, vh, nullptr, nullptr, hInst, nullptr);
    if (g_viewHwnd && g_vr.Init(g_viewHwnd, (UINT)vw, (UINT)vh)) {
        g_vr.LoadBlockTextures();   
        g_vr.LoadMobTextures();     
        g_vr.SetClearColor(0.05f, 0.06f, 0.09f, 1.0f);   
        g_viewReady = true;
        
        {
            RECT cr{}; GetClientRect(g_viewHwnd, &cr);
            if (cr.right > 0 && cr.bottom > 0) g_vr.SetCanvasSize((UINT)cr.right, (UINT)cr.bottom);
        }
        
        
        if (!g_viewVisible) ShowWindow(g_viewHwnd, SW_HIDE);
        UpdateViewTitle();   
    }
}



static bool CaptureWindowBGRA(HWND h, std::vector<uint8_t>& out, int& w, int& hgt) {
    if (!h || !IsWindow(h) || IsIconic(h)) return false;
    RECT rc; if (!GetWindowRect(h, &rc)) return false;
    w = rc.right - rc.left; hgt = rc.bottom - rc.top;
    if (w < 8 || hgt < 8 || w > 4096 || hgt > 4096) return false;
    HDC wdc = GetWindowDC(h);
    HDC mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hgt;   
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mdc, bmp);
        if (PrintWindow(h, mdc, 2)) {          
            out.resize((size_t)w * hgt * 4);
            memcpy(out.data(), bits, out.size());
            ok = true;
        }
        SelectObject(mdc, old);
        DeleteObject(bmp);
    }
    DeleteDC(mdc); ReleaseDC(h, wdc);
    return ok;
}


static bool CaptureScreenRect(int x, int y, int w, int hgt, std::vector<uint8_t>& out) {
    if (w < 8 || hgt < 8) return false;
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hgt;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mdc, bmp);
        if (BitBlt(mdc, 0, 0, w, hgt, sdc, x, y, SRCCOPY)) {
            out.resize((size_t)w * hgt * 4);
            memcpy(out.data(), bits, out.size());
            ok = true;
        }
        SelectObject(mdc, old);
        DeleteObject(bmp);
    }
    DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    return ok;
}






static void CaptureDesktopToView() {
    static DWORD capLast = 0, wallLast = 0;
    static int dbgCap = 0;
    static size_t winRot = 0;
    DWORD now = GetTickCount();
    
    
    if (now - capLast < 300) return;
    capLast = now;
    DWORD ct0 = GetTickCount();
    int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
    bool wallOK = false; wchar_t wp[MAX_PATH] = L"";
    if (!wallLast || now - wallLast >= 10000) {
        wallLast = now;
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wp, 0))
            wallOK = g_vr.LoadDynamicTex(0, wp);   
    }
    std::vector<uint8_t> bgra; int cw2, ch2;
    static DWORD taskLast = 0;
    if (now - taskLast >= 2000) {     
                                      
        taskLast = now;
        
        DisplayEnv qe = QueryDisplayEnv();
        RECT tv = qe.taskbarVisible;
        int capTop = qe.mon.bottom;
        if (qe.taskbarAutoHide) {
            if (tv.bottom > tv.top && (tv.bottom - tv.top) > 2) capTop = tv.top;
        } else {
            int tbTop = (tv.bottom > tv.top) ? (int)tv.top : (int)qe.taskbarFull.top;
            capTop = std::max((int)qe.mon.top, std::min((int)qe.mon.bottom, tbTop));
        }
        int capH = (int)qe.mon.bottom - capTop;
        int capW = (int)(qe.mon.right - qe.mon.left);
        if (capH >= 8 && CaptureScreenRect((int)qe.mon.left, capTop, capW, capH, bgra))
            g_vr.UpdateDynamicTex(1, bgra.data(), capW, capH);
    } else {                          
        
        
        
        
        static std::unordered_map<void*, int> slowSkip;
        if (!g_p.winBoxes.empty()) {
            size_t i = winRot++ % g_p.winBoxes.size();
            const Player::WinBox& w = g_p.winBoxes[i];
            auto sk = slowSkip.find(w.host);
            if (sk != slowSkip.end() && sk->second > 0) { --sk->second; }
            else if (CaptureWindowBGRA((HWND)w.host, bgra, cw2, ch2)) {
                double ms = (double)(GetTickCount() - ct0);
                slowSkip[w.host] = ms > 25.0 ? 30 : 0;
                g_vr.UpdateDynamicTex(2 + (int)i, bgra.data(), cw2, ch2);
            }
        }
    }
    if (dbgCap < 4) {   
        ++dbgCap;
        Glog("[viewcap] wall=%d '%ls' wins=%d\n", wallOK, wp, (int)g_p.winBoxes.size());
    }
}








struct DeskIcon {                       
    int slot = -1;
    float wx = 0, wy = 0, w = 0, h = 0;             
    std::wstring label;                             
    std::wstring path;                              
    bool virt = false;                              
    float scx = 0, scy = 0, scw = 0, sch = 0;       
};
static std::vector<DeskIcon> g_deskIcons;
static int g_iconSlotNext = 60;
static bool g_iconDirty = false;                            
static int g_curSlot = -1;                                  
struct IconCache { std::wstring key; int slot; int w, h; }; 
static std::vector<IconCache> g_iconCache;



static bool LvRemote(HWND list, int i, bool pos, void* out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(list, &pid);
    HANDLE p = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE |
                           PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!p) return false;
    SIZE_T nb = pos ? sizeof(POINT) : sizeof(LVITEMW) + 260 * sizeof(wchar_t);
    LPVOID rm = VirtualAllocEx(p, nullptr, nb, MEM_COMMIT, PAGE_READWRITE);
    bool ok = false;
    if (rm) {
        if (pos) {
            ok = SendMessageW(list, LVM_GETITEMPOSITION, (WPARAM)i, (LPARAM)rm) &&
                 ReadProcessMemory(p, rm, out, sizeof(POINT), nullptr);
        } else {
            LVITEMW lvi{};
            lvi.mask = LVIF_TEXT; lvi.iItem = i;
            lvi.pszText = (LPWSTR)((BYTE*)rm + sizeof(LVITEMW)); lvi.cchTextMax = 260;
            WriteProcessMemory(p, rm, &lvi, sizeof lvi, nullptr);
            int n = (int)SendMessageW(list, LVM_GETITEMTEXTW, (WPARAM)i, (LPARAM)rm);
            if (n > 0 && n < 260)
                ok = ReadProcessMemory(p, (BYTE*)rm + sizeof(LVITEMW), out,
                                       260 * sizeof(wchar_t), nullptr);
        }
        VirtualFreeEx(p, rm, 0, MEM_RELEASE);
    }
    CloseHandle(p);
    return ok;
}



static HWND FindDesktopList() {
    HWND dv = nullptr;
    HWND pm = FindWindowW(L"Progman", nullptr);
    if (pm) dv = FindWindowExW(pm, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!dv) {
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            HWND d = FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr);
            if (d) { *(HWND*)lp = d; return FALSE; }
            return TRUE;
        }, (LPARAM)&dv);
    }
    if (!dv) return nullptr;
    return FindWindowExW(dv, nullptr, L"SysListView32", nullptr);
}




static bool IconToBgra(HICON hc, int sz, std::vector<uint8_t>& out, int& w, int& hgt) {
    w = sz; hgt = sz;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hgt;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(nullptr);
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    void* bitsM = nullptr;
    HBITMAP bmpM = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bitsM, nullptr, 0);
    bool ok = false;
    if (bmp && bits && bmpM && bitsM) {
        HDC mdc = CreateCompatibleDC(dc);
        HGDIOBJ o1 = SelectObject(mdc, bmp);
        BOOL dr = DrawIconEx(mdc, 0, 0, hc, w, hgt, 0, nullptr, DI_NORMAL);
        SelectObject(mdc, bmpM);
        DrawIconEx(mdc, 0, 0, hc, w, hgt, 0, nullptr, DI_MASK);
        SelectObject(mdc, o1);
        DeleteDC(mdc);
        if (dr) {
            out.assign((size_t)w * hgt * 4, 0);
            memcpy(out.data(), bits, out.size());
            const uint8_t* mk = (const uint8_t*)bitsM;
            int alphaPix = 0;
            for (size_t i = 3; i < out.size(); i += 4) if (out[i]) ++alphaPix;
            bool trueColor = alphaPix > (int)(out.size() / 160);   
            for (size_t p = 3; p < out.size(); p += 4) {
                if (trueColor) continue;               
                size_t px = p - 3;
                bool opaque = (mk[px] == 0 && mk[px + 1] == 0 && mk[px + 2] == 0);
                out[p] = opaque ? 255 : 0;
                if (!opaque && out[p - 1] + out[p - 2] + out[p - 3] == 0)
                    out[p - 3] = out[p - 2] = out[p - 1] = 0;   
            }
            ok = true;
        }
    }
    if (bmp) DeleteObject(bmp);
    if (bmpM) DeleteObject(bmpM);
    ReleaseDC(nullptr, dc);
    return ok;
}




static bool GetIconBgra(const std::wstring& path, std::vector<uint8_t>& out, int& w, int& h) {
    SHFILEINFOW sfi{};
    SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof sfi, SHGFI_ICON | SHGFI_LARGEICON);
    HICON hc = sfi.hIcon;
    if (!hc) return false;
    bool ok = IconToBgra(hc, 48, out, w, h);
    DestroyIcon(hc);
    return ok;
}




static bool PidlToBgra(PCWSTR name, std::vector<uint8_t>& out, int& w, int& h) {
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (FAILED(SHParseDisplayName(name, nullptr, &pidl, 0, nullptr)) || !pidl) return false;
    SHFILEINFOW sfi{};
    SHGetFileInfoW((LPCWSTR)pidl, 0, &sfi, sizeof sfi, SHGFI_PIDL | SHGFI_ICON | SHGFI_LARGEICON);
    ILFree(pidl);
    HICON hc = sfi.hIcon;
    if (!hc) return false;
    bool ok = IconToBgra(hc, 48, out, w, h);
    DestroyIcon(hc);
    return ok;
}
static bool GetIconBgraPidl(const wchar_t* displayName, std::vector<uint8_t>& out, int& w, int& h) {
    if (PidlToBgra(displayName, out, w, h)) return true;
    static const struct { const wchar_t* name; const wchar_t* clsid; } kKnown[] = {
        { L"回收站",      L"::{645FF040-5081-101B-9F08-00AA002F954E}" },
        { L"Recycle Bin", L"::{645FF040-5081-101B-9F08-00AA002F954E}" },
        { L"此电脑",      L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}" },
        { L"计算机",      L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}" },
        { L"This PC",     L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}" },
        { L"控制面板",    L"::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
        { L"Control Panel", L"::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
        { L"网络",        L"::{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}" },
        { L"Network",     L"::{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}" },
    };
    for (const auto& k : kKnown)
        if (wcscmp(displayName, k.name) == 0) return PidlToBgra(k.clsid, out, w, h);
    return false;
}



struct VirtOpen { const wchar_t* name; const wchar_t* open; };
static const VirtOpen kVirtOpen[] = {
    { L"回收站",        L"shell:RecycleBinFolder" },
    { L"Recycle Bin",   L"shell:RecycleBinFolder" },
    { L"此电脑",        L"shell:MyComputerFolder" },
    { L"计算机",        L"shell:MyComputerFolder" },
    { L"This PC",       L"shell:MyComputerFolder" },
    { L"控制面板",      L"shell:::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
    { L"Control Panel", L"shell:::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
    { L"网络",          L"shell:NetworkPlacesFolder" },
    { L"Network",       L"shell:NetworkPlacesFolder" },
};
static std::wstring VirtOpenPath(const wchar_t* displayName) {
    for (const auto& k : kVirtOpen)
        if (wcscmp(displayName, k.name) == 0) return k.open;
    return std::wstring();
}


static struct IconListGuard {
    CRITICAL_SECTION cs;
    IconListGuard() { InitializeCriticalSection(&cs); }
    ~IconListGuard() { DeleteCriticalSection(&cs); }
} s_iconListGuard;
static std::string s_iconListUtf8;               
static void RebuildIconListUtf8() {              
    char lb[192]{};
    std::string out;
    for (const auto& ic : g_deskIcons) {
        WideCharToMultiByte(CP_UTF8, 0, ic.label.c_str(), -1, lb, sizeof lb, nullptr, nullptr);
        for (char* q = lb; *q; ++q) if (*q == '\n' || *q == '\t') *q = ' ';
        out += "- "; out += lb; out += "\n";
    }
    EnterCriticalSection(&s_iconListGuard.cs);
    s_iconListUtf8 = out;
    LeaveCriticalSection(&s_iconListGuard.cs);
}
std::string DeskIconListUtf8() {                 
    EnterCriticalSection(&s_iconListGuard.cs);
    std::string out = s_iconListUtf8;
    LeaveCriticalSection(&s_iconListGuard.cs);
    return out;
}


static void CollectDeskIcons(float bs) {
    static bool s_coInit = false;              
    if (!s_coInit) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        s_coInit = true;
    }
    g_deskIcons.clear();
    HWND list = FindDesktopList();
    if (!list) return;
    int count = (int)SendMessageW(list, LVM_GETITEMCOUNT, 0, 0);
    if (count <= 0) return;
    
    
    
    std::unordered_map<std::wstring, std::wstring> files;   
    auto addDeskFiles = [&files](int csidl) {
        wchar_t dp[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, dp))) return;
        WIN32_FIND_DATAW fd{};
        HANDLE fh = FindFirstFileW((std::wstring(dp) + L"\\*").c_str(), &fd);
        if (fh == INVALID_HANDLE_VALUE) return;
        do {
            if (fd.cFileName[0] == L'.') continue;
            std::wstring full = std::wstring(dp) + L"\\" + fd.cFileName;
            std::wstring low = fd.cFileName;
            std::transform(low.begin(), low.end(), low.begin(), ::towlower);
            if (!files.count(low)) files[low] = full;
            size_t dot = low.rfind(L'.');
            if (dot != std::wstring::npos && dot > 0 && !files.count(low.substr(0, dot)))
                files[low.substr(0, dot)] = full;
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    };
    addDeskFiles(CSIDL_DESKTOPDIRECTORY);
    addDeskFiles(CSIDL_COMMON_DESKTOPDIRECTORY);
    float dsc = (float)GetDpiForWindow(g_viewHwnd ? g_viewHwnd : GetDesktopWindow()) / 96.0f;
    static bool logged = false;
    static int diagItem = 0;
    for (int i = 0; i < count && i < 200; ++i) {   
        POINT pt{};
        wchar_t label[260]{};
        bool gotPos = LvRemote(list, i, true, &pt);
        bool gotLbl = gotPos && LvRemote(list, i, false, label);
        if (diagItem++ < 3)   
            Glog("[deskicon] i=%d pos=%d(%ld,%ld) lbl=%d'%ls' files=%zu\n",
                 i, (int)gotPos, (long)pt.x, (long)pt.y, (int)gotLbl, label, files.size());
        if (!gotPos) continue;
        if (!gotLbl) continue;
        wchar_t* s0 = label;                       
        while (*s0 == L' ' || *s0 == L'\t') ++s0;
        wchar_t* s1 = s0 + wcslen(s0);
        while (s1 > s0 && (s1[-1] == L' ' || s1[-1] == L'\t')) --s1;
        if (s1 == s0) continue;
        std::wstring low(s0, s1);
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        auto it = files.find(low);
        int slot = -1, tw = 0, th = 0;
        for (const auto& c : g_iconCache)
            if (c.key == low) { slot = c.slot; tw = c.w; th = c.h; break; }
        if (slot < 0) {
            std::vector<uint8_t> bgra;
            bool gotTex = false;
            if (it != files.end()) gotTex = GetIconBgra(it->second, bgra, tw, th);
            else gotTex = GetIconBgraPidl(s0, bgra, tw, th);
            if (!gotTex) {
                static int vdiag = 0;          
                                               
                if (vdiag++ < 6)
                    Glog("[deskicon] '%ls' icon fail（保留 name-only 条目）\n", s0);
            } else {
                if (g_iconSlotNext > 240) return; 
                slot = g_iconSlotNext++;
                if (!g_vr.UpdateSpeechTex(slot, bgra.data(), tw, th)) return;
                g_iconCache.push_back({ low, slot, tw, th });
            }
        }
        POINT sc = pt;                        
        MapWindowPoints(list, nullptr, &sc, 1);
        float wx = sc.x / bs, w = tw * dsc / bs, h = th * dsc / bs;
        float wyUp = (g_worldGround - sc.y) / bs - h;   
        g_deskIcons.push_back({ slot, wx, wyUp, w, h, std::wstring(s0, s1),
                                it != files.end() ? it->second : VirtOpenPath(s0),
                                it == files.end(),
                                (float)sc.x, (float)sc.y, (float)tw * dsc, (float)th * dsc });
        if (!logged) { Glog("[deskicon] n=%d '%ls' (%ld,%ld)\n", count, label, (long)sc.x, (long)sc.y); logged = true; }
    }
    if (g_deskIcons.empty()) {                     
        static int diag = 0;
        if (diag++ < 3)
            Glog("[deskicon] none matched: list=%p count=%d（标题↔文件未命中或图标读取失败）\n",
                 (void*)list, count);
    }
    RebuildIconListUtf8();
}



static bool FindDeskIconByLabel(const wchar_t* labelLower, DeskIconInfo* out) {
    for (const auto& ic : g_deskIcons) {
        std::wstring low = ic.label;
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        if (low != labelLower) continue;
        lstrcpynW(out->label, ic.label.c_str(), 96);
        lstrcpynW(out->path, ic.path.c_str(), 260);
        out->virt = ic.virt;
        out->scx = ic.scx; out->scy = ic.scy; out->scw = ic.scw; out->sch = ic.sch;
        out->wx = ic.wx; out->wy = ic.wy; out->w = ic.w; out->h = ic.h;
        return true;
    }
    return false;
}



std::vector<std::pair<RECT, std::wstring>> DeskIconBoxes() {
    std::vector<std::pair<RECT, std::wstring>> out;
    for (const auto& ic : g_deskIcons) {
        RECT rc{ (LONG)ic.scx, (LONG)ic.scy,
                 (LONG)(ic.scx + ic.scw), (LONG)(ic.scy + ic.sch) };   
        out.push_back({ rc, ic.label });
    }
    return out;
}





static int AiPillarStep(int col, int row, int deep);
static int AiPetCol();


static const char* kCursorArt[] = {
    "X...........",
    "XX..........",
    "X#X.........",
    "X##X........",
    "X###X.......",
    "X####X......",
    "X#####X.....",
    "X######X....",
    "X#######X...",
    "X########X..",
    "X#####XXXXX.",
    "X#X#X.......",
    "XX.X#X......",
    "X...X#X.....",
    "....X#X.....",
    ".....X......",
};



static Mat4 BuildThrownTridentMat(const Arrow& a, float bs) {
    const float wx = a.x / bs;
    const float wy = (g_worldGround - a.y) / bs;
    const float ca = std::cos(a.ang), sa = std::sin(a.ang);
    const float hz = (a.axisS < 1.0f) ? std::sqrt(1.0f - a.axisS * a.axisS) : 0.0f;
    const float sgn = a.dvel < 0.0f ? -1.0f : 1.0f;
    const float dx3 = ca * a.axisS;
    const float dy3 = -sa * a.axisS;
    const float dz3 = hz * sgn;
    const float yaw = std::atan2(dx3, dz3);
    const float pitch = std::atan2(dy3, std::sqrt(dx3 * dx3 + dz3 * dz3));
    const float D = 3.14159265f / 180.0f;
    Mat4 tm = MatTranslation(wx, wy, a.depth);
    tm = MatMul(tm, MatRotationY(yaw - 90.0f * D));
    tm = MatMul(tm, MatRotationZ(pitch + 90.0f * D));
    return MatMul(tm, MatScale(1.0f / 16.0f, 1.0f / 16.0f, 1.0f / 16.0f));
}


static void RenderPetView() {
    if (!g_viewReady || !g_viewVisible || !g_viewHwnd) return;
    if (IsIconic(g_viewHwnd)) return;
    UINT vw = g_vr.CanvasW(), vh = g_vr.CanvasH();
    if (!vw || !vh) return;
    if (g_viewTexOn) CaptureDesktopToView();   
    
    {
        static DWORD s_iconLast = 0;
        DWORD now = GetTickCount();
        if (now - s_iconLast >= 2000) { s_iconLast = now; g_iconDirty = true; }
    }
    float bs = BLOCK_PX * g_scale;
    if (g_iconDirty) { g_iconDirty = false; CollectDeskIcons(bs); }   
    
    float Wb = (float)GetSystemMetrics(SM_CXSCREEN) / bs;
    float gYb = g_worldGround / bs;
    float wallBot = gYb - (float)GetSystemMetrics(SM_CYSCREEN) / bs;   
    
    
    Pet* fpPet = nullptr;
    if (g_viewFpOn) {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == g_viewPetId) { fpPet = &g_pets[i]; break; }
    }
    Mat4 proj, view;
    if (fpPet) {
        Pet* oldCur = g_cur;
        g_cur = fpPet;
        ModelPose fpPose = g_p.GetPose();
        float vvx = 0, vvy = 0, vvz = 0;
        g_p.GetViewVec(vvx, vvy, vvz);
        float eyeH = fpPose.lieRot != 0.0f ? 0.55f : (fpPose.sneaking ? 1.27f : 1.62f);
        float pex = g_p.x / bs;
        float pey = (g_worldGround - g_p.y) / bs + eyeH;
        float pez = g_p.z;
        g_cur = oldCur;
        float dx = vvx, dy = -vvy, dz = vvz;
        float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dl < 1e-4f) { dx = 0; dy = 0; dz = 1; dl = 1; }
        dx /= dl; dy /= dl; dz /= dl;
        float ux = 0, uy = 1, uz = 0;
        if (std::fabs(dy) > 0.995f) { uy = 0; uz = -1.0f; }   
        proj = MatPerspectiveFovLH(70.0f * 3.14159265f / 180.0f, (float)vw / (float)vh, 0.05f, 400.0f);
        view = MatLookAtLH(pex, pey, pez, pex + dx, pey + dy, pez + dz, ux, uy, uz);
    } else {
        
        
        
        float cxw = Wb * 0.5f, cyw = -1.2f, czw = 1.0f;
        float cp = std::cos(g_camPitch), sp = std::sin(g_camPitch);
        float cy = std::cos(g_camYaw), sy = std::sin(g_camYaw);
        float ex = cxw + g_camDist * cp * sy;
        float ey = cyw + g_camDist * sp;
        float ez = czw + g_camDist * cp * cy;
        proj = MatPerspectiveFovLH(50.0f * 3.14159265f / 180.0f, (float)vw / (float)vh, 0.3f, 400.0f);
        view = MatLookAtLH(ex, ey, ez, cxw, cyw, czw, 0, 1, 0);
    }
    const bool fpActive = fpPet != nullptr;
    Mat4 vp = MatMul(proj, view);
    g_vr.SetViewProj(vp);
    g_vr.BeginFrame();
    if (g_lightDirty) ComputeLightField();
    float lt[3];
    PetLightRGB(lt);
    
    
    
    g_vr.PushWGlassBox(0, wallBot, 2.02f, Wb, gYb, 2.03f, 0.25f, 0.30f, 0.45f, 0.10f);
    if (g_viewTexOn) g_vr.PushWTexQuad(0, wallBot, 2.015f, Wb, gYb, 0, 1.0f, 1.0f);
    if (!g_disp.taskbarAutoHide) {
        
        g_vr.PushWSolidBox(-1.0f, wallBot, 0.0f, Wb + 1.0f, 0.0f, 2.0f, 0.42f, 0.44f, 0.48f, 1.0f);
        
        if (g_viewTexOn) g_vr.PushWTexQuad(0, wallBot, -0.004f, Wb, 0.0f, 1, 1.0f, 1.0f);
    } else {
        
        
        float targetPx = TaskbarVisiblePx(g_disp);
        DWORD nowTick = GetTickCount();
        float dtTb = g_taskbarBoxTick ? (float)(nowTick - g_taskbarBoxTick) / 1000.0f : 0.016f;
        dtTb = std::clamp(dtTb, 0.001f, 0.1f);
        g_taskbarBoxTick = nowTick;
        float kTb = 1.0f - std::exp(-dtTb * 14.0f);
        g_taskbarBoxH += (targetPx - g_taskbarBoxH) * kTb;
        if (std::fabs(targetPx - g_taskbarBoxH) < 0.5f) g_taskbarBoxH = targetPx;
        float tbH = g_taskbarBoxH / bs;
        float minH = 2.0f / bs;                       
        float boxH = std::max(tbH, minH);
        bool shown = tbH * bs > 3.0f;
        if (shown) {
            g_vr.PushWGlassBox(-1.0f, 0.0f, 0.0f, Wb + 1.0f, boxH, 2.0f, 0.30f, 0.33f, 0.40f, 0.55f);
            if (g_viewTexOn) g_vr.PushWTexQuad(0, 0.0f, -0.004f, Wb, boxH, 1, 1.0f, 1.0f);
        }
        
        g_vr.PushWBoxFrame(0, 0, 0, Wb, boxH, 2.0f, 0.85f, 0.90f, 1.0f, 0.85f, 0.035f, false, true);
        g_vr.PushWLine(0, 0.006f, 0.0f, Wb, 0.006f, 0.0f, 0.85f, 0.90f, 1.0f, 0.85f, 0.03f, true);
    }
    
    
    for (const auto& ic : g_deskIcons)
        if (ic.slot >= 0)   
            g_vr.PushWTexQuad(ic.wx, ic.wy, 2.010f, ic.wx + ic.w, ic.wy + ic.h, ic.slot, 1.0f, 1.0f);
    for (int z = 0; z <= 2; ++z)
        g_vr.PushWLine(0, 0.004f, (float)z, Wb, 0.004f, (float)z, 0.78f, 0.80f, 0.85f, 0.30f, 0.02f);
    for (int i = 0; i <= (int)Wb; ++i)
        g_vr.PushWLine((float)i, 0.004f, 0.0f, (float)i, 0.004f, 2.0f, 0.78f, 0.80f, 0.85f, 0.18f, 0.02f);
    
    
    
    
    for (const auto& kv : g_world) {
        int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
        float x0 = g_worldOx / bs + (float)col;
        if (IsBedId(kv.second)) {   
            auto lit = g_lightFg.find(kv.first);
            DrawBedCell(g_vr, x0, col, row, 0.0f, 1.0f, kv.second,
                        lit != g_lightFg.end() ? lit->second.vc : nullptr);
            continue;
        }
        if (kv.second == chest::kChestBlock) {   
            auto lit = g_lightFg.find(kv.first);
            g_vr.PushWChest(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f,
                            chest::RenderOpen(0, col, row), 1.0f, 1.0f, 1.0f,
                            lit != g_lightFg.end() ? lit->second.vc : nullptr);
            continue;
        }
        
        bool flit = (kv.second == 124 && furnace::IsLitAt(0, col, row));
        const int tatt = (kv.second == 133) ? falling::TorchAttachAt(col, row, 0) : 0;
        auto it = g_lightFg.find(kv.first);
        if (it != g_lightFg.end())
            g_vr.PushWBlockV(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f, kv.second, it->second.vc, flit, tatt);
        else
            g_vr.PushWBlock(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f, kv.second, 1.0f, 1.0f, 1.0f, flit, tatt);
    }
    for (const auto& kv : g_worldBg) {
        int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
        float x0 = g_worldOx / bs + (float)col;
        if (IsBedId(kv.second)) {
            auto lit = g_lightBg.find(kv.first);
            DrawBedCell(g_vr, x0, col, row, 1.0f, 2.0f, kv.second,
                        lit != g_lightBg.end() ? lit->second.vc : nullptr);
            continue;
        }
        if (kv.second == chest::kChestBlock) {   
            auto lit = g_lightBg.find(kv.first);
            g_vr.PushWChest(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f,
                            chest::RenderOpen(1, col, row), 1.0f, 1.0f, 1.0f,
                            lit != g_lightBg.end() ? lit->second.vc : nullptr);
            continue;
        }
        bool flit = (kv.second == 124 && furnace::IsLitAt(1, col, row));
        const int tatt = (kv.second == 133) ? falling::TorchAttachAt(col, row, 1) : 0;
        auto it = g_lightBg.find(kv.first);
        if (it != g_lightBg.end())
            g_vr.PushWBlockV(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f, kv.second, it->second.vc, flit, tatt);
        else
            g_vr.PushWBlock(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f, kv.second, 1.0f, 1.0f, 1.0f, flit, tatt);
    }
    falling::RenderWorld(g_vr, bs);   
    
    
    
    
    for (int pi = 0; pi < PET_MAX; ++pi) {
        const Pet& mp = g_pets[pi];
        if (!mp.alive) continue;
        const mining::MiningState& ms = mp.mining;
        if (!ms.active || ms.progress <= 0.0f) continue;
        long long key = CellKey(ms.col, ms.row);
        bool exists = ms.deep ? (g_worldBg.find(key) != g_worldBg.end())
                              : (g_world.find(key) != g_world.end());
        if (!exists) continue;
        int stage = (int)(ms.progress * 10.0f);
        if (stage < 0) stage = 0;
        if (stage > 9) stage = 9;
        float x0 = g_worldOx / bs + (float)ms.col;
        float zb = ms.deep ? 1.0f : 0.0f;   
        g_vr.PushWDestroyStageBox(x0, (float)ms.row, zb, x0 + 1.0f, (float)(ms.row + 1), zb + 1.0f, stage);
    }
    
    for (const auto& kv : g_world) {
        if (LightEmit(kv.second) <= 0) continue;
        int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
        float x0 = g_worldOx / bs + (float)col;
        g_vr.PushWBoxFrame(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f,
                           1.0f, 0.85f, 0.25f, 0.85f, 0.035f, true);
    }
    for (const auto& kv : g_worldBg) {
        if (LightEmit(kv.second) <= 0) continue;
        int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
        float x0 = g_worldOx / bs + (float)col;
        g_vr.PushWBoxFrame(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f,
                           1.0f, 0.85f, 0.25f, 0.85f, 0.035f, true);
    }
    
    
    
    for (size_t i = 0; i < g_p.winBoxes.size(); ++i) {
        const auto& w = g_p.winBoxes[i];
        
        
        
        float x0 = w.l / bs, x1 = w.r / bs;
        float y0 = (g_worldGround - w.sillY) / bs, y1 = (g_worldGround - w.topY) / bs;
        if (x1 - x0 < 0.01f || y1 - y0 < 0.01f) continue;
        
        
        
        float ga = w.focused ? 0.20f : 0.12f;
        float gr = w.focused ? 0.30f * 0.6f : 0.35f * 0.6f;
        
        
        
        g_vr.PushWGlassBox(x0, y0, w.z0 + 0.002f, x1, y1, w.z1 - 0.002f, gr, 0.55f * 0.6f, 0.95f * 0.6f, ga, 0x33u);
        
        
        if (g_viewTexOn) g_vr.PushWTexQuad(x0, y0, w.z1 + 0.004f, x1, y1, 2 + (int)i, 1.0f, 0.6f);
        
        
        if (g_showHitbox)
            g_vr.PushWBoxFrame(x0, y0, w.z0, x1, y1, w.z1, 0.85f, 0.90f, 1.0f, 0.70f, 0.03f,
                               false, true);
    }
    
    
    
    if (g_curSlot < 0) {
        std::vector<uint8_t> px((size_t)12 * 16 * 4, 0);
        for (int yy = 0; yy < 16; ++yy) {
            const char* row = kCursorArt[yy];
            for (int xx = 0; xx < 12 && row[xx]; ++xx) {
                uint8_t* p = &px[((size_t)yy * 12 + xx) * 4];
                if (row[xx] == 'X') { p[0] = p[1] = p[2] = 0; p[3] = 255; }
                else if (row[xx] == '#') { p[0] = p[1] = p[2] = 255; p[3] = 255; }
            }
        }
        if (g_vr.UpdateSpeechTex(59, px.data(), 12, 16)) g_curSlot = 59;
    }
    if (g_curSlot >= 0 && !fpActive) {   
        POINT c{};
        GetCursorPos(&c);
        float dsc = (float)GetDpiForWindow(g_viewHwnd ? g_viewHwnd : GetDesktopWindow()) / 96.0f;
        float s = 2.0f * dsc;
        float cx = c.x / bs, cyUp = (g_worldGround - c.y) / bs;
        float w = 12.0f * s / bs, h = 16.0f * s / bs;
        g_vr.PushWTexQuad(cx, cyUp - h, -0.006f, cx + w, cyUp, g_curSlot, 1.0f, 1.0f);
    }
    
    for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& vp = g_pets[pi];
        if (!vp.alive) continue;
        if (fpActive && &vp == fpPet) continue;   
        g_cur = &vp;
        g_vr.SetSkinSlotCur(pi);
        ModelPose pose = g_p.GetPose();
        ApplySurvivalPose(pose, *g_cur);
        float wx = g_p.x / bs;   
        float wyUp = (g_worldGround - g_p.y) / bs;
        float vlt[3];
        PetLightRGB(vlt);
        PushEntityView(g_vr, pose, wx, wyUp, g_p.z, vlt[0], vlt[1], vlt[2]);
        
        if (g_showHitbox) {
            float Hh = pose.sneaking ? 1.5f : 1.8f;
            float vvx, vvy, vvz;
            g_p.GetViewVec(vvx, vvy, vvz);
            g_vr.PushWBoxFrame(wx - 0.3f, wyUp, g_p.z - 0.3f, wx + 0.3f, wyUp + Hh, g_p.z + 0.3f,
                               1, 1, 1, 0.9f, 0.025f, false);
            float eyy = wyUp + (pose.sneaking ? 1.27f : 1.62f);
            g_vr.PushWDebugLine(wx, eyy, g_p.z,
                                wx + vvx * 2.0f, eyy - vvy * 2.0f, g_p.z + vvz * 2.0f,
                                0.0f, 1.0f, 1.0f, 1.0f, 1.5f, false);
        }
    }
    g_vr.SetSkinSlotCur(0);
    g_cur = &g_pets[0];
    
    
    for (const auto& a : g_arrows) {
        const float bsV = BLOCK_PX * g_scale;
        if (a.trident) {
            g_vr.PushTridentHeld(BuildThrownTridentMat(a, bsV), 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
            continue;
        }
        const float wxv = a.x / bsV, wyv = (g_worldGround - a.y) / bsV;
        const float ca = std::cos(a.ang), sa = std::sin(a.ang);
        const float hz = (a.axisS < 1.0f) ? std::sqrt(1.0f - a.axisS * a.axisS) : 0.0f;
        const float sgn = a.dvel < 0.0f ? -1.0f : 1.0f;
        const float dx3 = ca * a.axisS, dy3 = -sa * a.axisS, dz3 = hz * sgn;
        const float len = std::sqrt(dx3 * dx3 + dy3 * dy3 + dz3 * dz3);
        if (len < 1e-4f) continue;
        g_vr.PushWArrowView(wxv, wyv, a.depth, dx3 / len, dy3 / len, dz3 / len);
    }
    
    for (const auto& mb : g_mobs)
        PushMobEntityWorld(mb, g_vr, bs, mb.fgLayer ? 0.55f : 1.55f);
    
    PushItemEntsWorld(g_vr, bs);
    g_vr.EndFrame();
}





static bool InEntityCanvas(float mx, float my) {
    float cx = g_cw * 0.5f;
    float feet = (float)g_ch - 6.0f;
    float top = feet - 33.0f * g_scale;
    return mx > cx - 12.0f * g_scale && mx < cx + 12.0f * g_scale &&
           my > top && my < feet + 2.0f;
}





static std::wstring Utf8ToWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

static std::wstring ReadConfigName() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    size_t p = dir.find_last_of(L'\\');
    dir = dir.substr(0, p + 1) + L"config.txt";
    FILE* f = nullptr;
    if (_wfopen_s(&f, dir.c_str(), L"rb") || !f) return L"";
    std::string s;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    s.assign(buf, n);
    for (auto& c : s) if (c == '\r') c = '\n';
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        if (e == std::string::npos) e = s.size();
        std::string line = s.substr(pos, e - pos);
        pos = e + 1;
        auto t0 = line.find_first_not_of(" \t");
        if (t0 == std::string::npos) continue;
        auto t1 = line.find_last_not_of(" \t");
        line = line.substr(t0, t1 - t0 + 1);
        std::string val = line;
        if (line.rfind("name=", 0) == 0) val = line.substr(5);
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"')
            val = val.substr(1, val.size() - 2);
        if (!val.empty()) return Utf8ToWide(val);
    }
    return L"";
}






static UINT g_baseDpi = 0;
static int g_baseCx = 0, g_baseCy = 0;
static float g_baseGy = 0, g_baseG0 = 0, g_baseG1 = 0;




static int g_fpsMode = 2;
bool g_running = true;

static std::wstring g_mcPath;
bool g_mcReady = false;
bool g_loadingMc = false;    
bool g_manual = false;       
int g_ctrlSlot = -1;         


static bool g_userMode = false;
static bool g_userReady = false;
static HWND g_userHwnd = nullptr;
static Renderer g_ur;                 
static const int kUserW = 720, kUserH = 420;
static int g_userSelBlock = chest::kChestBlock;   
static ItemStack g_userCarried;                   
static bool g_userCarriedCreative = false;        
static int g_uContKind = 0;                       
static int g_uContBand = -1, g_uContCol = 0, g_uContRow = 0;
static std::vector<int> g_userPalette;            
static bool g_userPrevL = false, g_userPrevR = false, g_userPrevEsc = false;
static bool UserUiEnsure();
static void UserSetMode(bool on);
static void UserPollInput();
static void RenderUserUI();
static void UserCloseContainer();
static void UserOpenChest(int band, int col, int row);
static void UserOpenFurnace(int band, int col, int row);
static bool g_pet0AiManual = false;   
static Pet* UserCtrlPet() {
    return (g_ctrlSlot >= 0 && g_ctrlSlot < PET_MAX && g_pets[g_ctrlSlot].alive) ? &g_pets[g_ctrlSlot] : nullptr;
}

struct PendPlace {
    bool active = false;
    int col = 0, row = 0, kind = 0;
    bool isBg = false;
    int deep = 0;
    float hx = 0, hy = 0;
    int tcol = 0, trow = 0;
};
static PendPlace g_pp;
static bool  rbtnPrev = false;
static float useAcc = 0.2f;
static float mineAcc = 0.0f;
static float g_mobAtkCd = 0.0f;   
static bool  lbtnPrev = false;
static bool  aPrev = false, dPrev = false;
static bool  ePrev = false;
static bool  qPrev = false;   
static void ResetManualActions() {
    g_pp.active = false; g_pp.col = g_pp.row = g_pp.tcol = g_pp.trow = 0; g_pp.kind = 0;
    rbtnPrev = false; useAcc = 0.2f; mineAcc = 0.0f; lbtnPrev = false;
    aPrev = dPrev = ePrev = qPrev = false;
    g_mining = false; g_destroyDelay = 0; g_bedUseLatch = false;
    g_bowCharge = -1.0f; g_trCharge = -1.0f;
    if (g_cur) { mining::ResetMining(*g_cur); survival::StopEating(*g_cur); }   
}


static std::wstring SettingsPath() {
    wchar_t p[MAX_PATH]{};
    GetEnvironmentVariableW(L"APPDATA", p, MAX_PATH);
    size_t n = wcslen(p);
    lstrcpyW(p + n, L"\\WinCraft");
    CreateDirectoryW(p, nullptr);
    lstrcpyW(p + n + 9, L"\\settings.ini");
    return p;
}
static void SaveSettings() {   
    std::wstring p = SettingsPath();
    wchar_t buf[32];
    WritePrivateProfileStringW(L"pet", L"mcPath", g_mcPath.c_str(), p.c_str());
    WritePrivateProfileStringW(L"pet", L"viewWin", g_viewVisible ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"viewTex", g_viewTexOn ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"viewFp", g_viewFpOn ? L"1" : L"0", p.c_str());     
    WritePrivateProfileStringW(L"pet", L"saveSession", g_saveSessionOn ? L"1" : L"0", p.c_str());   
    WritePrivateProfileStringW(L"pet", L"overlay", g_overlayOn ? L"1" : L"0", p.c_str());   
    WritePrivateProfileStringW(L"pet", L"mcChat", g_mcChatOn ? L"1" : L"0", p.c_str());     
    swprintf_s(buf, L"%d", g_fpsMode);
    WritePrivateProfileStringW(L"pet", L"fpsMode", buf, p.c_str());   
}

static void SavePetConfig() {
    int id = g_cur->id;
    petcfg::EnsurePetDirs(id);
    std::wstring p = petcfg::ConfigPath(id);
    wchar_t buf[32];
    WritePrivateProfileStringW(L"pet", L"name", g_name.c_str(), p.c_str());
    WritePrivateProfileStringW(L"pet", L"cape", g_showCape ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"capeOF", g_capeOF ? L"1" : L"0", p.c_str());
    swprintf_s(buf, L"%.1f", g_tagScale);
    WritePrivateProfileStringW(L"pet", L"tagScale", buf, p.c_str());
    WritePrivateProfileStringW(L"pet", L"hitbox", g_showHitbox ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"grab", g_grabEnabled ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"pinTop", g_pinTop ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"pet", L"rbtnGlobal", g_rbtnGlobal ? L"1" : L"0", p.c_str());
}
static void LoadPetConfig() {   
    std::wstring p = petcfg::ConfigPath(g_cur->id);
    wchar_t buf[256]{};
    if (GetPrivateProfileStringW(L"pet", L"name", L"", buf, 256, p.c_str()) > 0) g_name = buf;
    g_showCape = GetPrivateProfileIntW(L"pet", L"cape", 0, p.c_str()) != 0;
    g_capeOF   = GetPrivateProfileIntW(L"pet", L"capeOF", 1, p.c_str()) != 0;
    
    
    wchar_t tb[16]{};
    GetPrivateProfileStringW(L"pet", L"tagScale", L"1.0", tb, 16, p.c_str());
    g_tagScale = std::clamp(wcstof(tb, nullptr), 0.5f, 4.0f);
    g_showHitbox = GetPrivateProfileIntW(L"pet", L"hitbox", 0, p.c_str()) != 0;
    g_grabEnabled = GetPrivateProfileIntW(L"pet", L"grab", 1, p.c_str()) != 0;
    g_pinTop = GetPrivateProfileIntW(L"pet", L"pinTop", 0, p.c_str()) != 0;
    g_rbtnGlobal = GetPrivateProfileIntW(L"pet", L"rbtnGlobal", 0, p.c_str()) != 0;
}
static void LoadSettings() {   
    std::wstring p = SettingsPath();
    wchar_t buf[256]{};
    if (GetPrivateProfileStringW(L"pet", L"mcPath", L"", buf, 256, p.c_str()) > 0)
        g_mcPath = buf;
    g_viewVisible = GetPrivateProfileIntW(L"pet", L"viewWin", 1, p.c_str()) != 0;
    g_viewTexOn = GetPrivateProfileIntW(L"pet", L"viewTex", 1, p.c_str()) != 0;
    g_viewFpOn = GetPrivateProfileIntW(L"pet", L"viewFp", 0, p.c_str()) != 0;     
    g_saveSessionOn = GetPrivateProfileIntW(L"pet", L"saveSession", 0, p.c_str()) != 0;  
    g_overlayOn = GetPrivateProfileIntW(L"pet", L"overlay", 0, p.c_str()) != 0;   
    g_mcChatOn = GetPrivateProfileIntW(L"pet", L"mcChat", 1, p.c_str()) != 0;     
    g_fpsMode = std::clamp((int)GetPrivateProfileIntW(L"pet", L"fpsMode", 2, p.c_str()), 0, 3);   
}

static void EnsureCapeModel() {
    if (g_capeOF) {
        if (!g_skin.ofCapeBgra.empty())
            g_capeMesh = BuildCapeMeshOF(g_skin.ofCapeW, g_skin.ofCapeH);
    } else {
        g_capeMesh = g_model.cape;   
    }
}


static bool TryLoadMc(const std::wstring& root) {
    if (root.empty()) return false;
    g_r.SetMcRoot(root);
    if (!g_r.LoadFontFromMc()) return false;   
    g_r.LoadBlockTextures();                   
    g_wr.SetMcRoot(root);                      
    g_wr.LoadBlockTextures();                  
    g_wr.LoadMobTextures();                    
    g_fr.SetMcRoot(root);                      
    g_fr.LoadBlockTextures();
    g_mcReady = true;
    Sound::Init(root);                         
    return true;
}

static void ApplyTagSize() {
    g_r.BuildNametag(g_name, 3.2f * g_scale * g_tagScale);
    g_sizeDirty = true;
    g_lastWx = INT_MIN;
}



static void UserWorldClick(int sx, int sy, bool rightBtn, bool shift);
static LRESULT CALLBACK WorldWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) {
        if (h == g_worldHwnd && g_userMode) return HTCLIENT;   
        return HTTRANSPARENT;
    }
    if (h == g_worldHwnd && g_userMode) {
        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
            POINT pt{};
            GetCursorPos(&pt);
            UserWorldClick(pt.x, pt.y, msg == WM_RBUTTONDOWN, (wp & MK_SHIFT) != 0);
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void TogglePet() {
    g_running = !g_running;
    if (g_petHwnd) ShowWindow(g_petHwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    for (int i = 1; i < PET_MAX; ++i)   
        if (g_pets[i].alive && g_pets[i].hwnd) ShowWindow(g_pets[i].hwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (g_worldHwnd && g_worldReady) ShowWindow(g_worldHwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (g_foreHwnd && g_foreReady) ShowWindow(g_foreHwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (g_viewHwnd && g_viewReady) ShowWindow(g_viewHwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (g_userHwnd && g_userMode) ShowWindow(g_userHwnd, g_running ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (g_running) {
        g_lastWx = INT_MIN;   
        float gy, g0, g1;
        QueryGroundApplied(gy, g0, g1);
        g_p.layer = 0;        
        g_p.topLayer = true;
        g_p.layerHwnd = nullptr;
        g_p.ClearAim();       
        g_p.SetGround(gy, g0, g1);
        g_p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
        g_p.Teleport((g0 + g1) * 0.5f, gy);
    }
}


static void PetCloseInventory(Pet& pt) {
    menu::Close(pt);
}


struct ConDebugReq { int kind; int petId; int id; int count; float val; };

static std::mutex g_conDbgMtx;
static std::vector<ConDebugReq> g_conDbgReqs;


static void ProcessConDebugReqs() {
    std::vector<ConDebugReq> reqs;
    {
        std::lock_guard<std::mutex> lk(g_conDbgMtx);
        reqs.swap(g_conDbgReqs);
    }
    if (reqs.empty()) return;
    Pet* prev = g_cur;
    for (const auto& r : reqs) {
        Pet* pt = PetById(r.petId);
        if (!pt) { Glog("[con] debug req %d: pet%d not alive\n", r.kind, r.petId); continue; }
        g_cur = pt;
        if (r.kind == 0) {
            
            GameMode want = (r.id == 1) ? GameMode::Survival : GameMode::Creative;
            if (pt->invOpen) PetCloseInventory(*pt);
            pt->gameMode = want;
            pt->hotbarA = 0.0f;
            Glog("[con] pet%d gameMode -> %s\n", pt->id,
                 want == GameMode::Survival ? "survival" : "creative");
        } else if (r.kind == 1) {
            int id = r.id;
            int count = std::max(1, r.count);
            if (pt->gameMode == GameMode::Survival) {
                
                
                int leftTotal = count;
                int addedTotal = 0;
                int stackMax = std::max(1, mc::MaxStackSize(id));
                for (int guard = 0; guard < 512 && leftTotal > 0; ++guard) {
                    int chunk = std::min(leftTotal, stackMax);
                    ItemStack st = MakeItemStack(id, chunk);
                    if (st.isEmpty()) break;
                    int before = st.count;
                    InvAddItem(*pt, st);
                    int added = before - (st.isEmpty() ? 0 : st.count);
                    if (added <= 0) break;
                    addedTotal += added;
                    leftTotal -= added;
                }
                Glog("[con] give survival pet%d id=%d x%d added=%d left=%d\n",
                     pt->id, id, count, addedTotal, leftTotal);
            } else {
                
                int sel = std::clamp(pt->hotbarSel, 0, 8);
                pt->inv.slots[sel] = MakeItemStack(id, count);
                Glog("[con] give creative pet%d hotbar[%d] = id=%d x%d\n",
                     pt->id, sel, id, pt->inv.slots[sel].count);
            }
        }
        if (r.kind == 2) {
            survival::SetHealth(*pt, r.val);
            Glog("[con] pet%d hp=%.1f\n", pt->id, (double)pt->surv.health);
        } else if (r.kind == 3) {
            survival::SetFood(*pt, (int)r.val);
            Glog("[con] pet%d food=%d sat=%.1f\n", pt->id, pt->surv.food, (double)pt->surv.saturation);
        } else if (r.kind == 4) {
            survival::SetSaturation(*pt, r.val);
            Glog("[con] pet%d sat=%.1f\n", pt->id, (double)pt->surv.saturation);
        } else if (r.kind == 5) {
            
            survival::Hurt(*pt, r.val, 0.0f);
            Glog("[con] pet%d hurt %.1f -> hp=%.1f dead=%d\n", pt->id, (double)r.val,
                 (double)pt->surv.health, (int)pt->surv.dead);
        } else if (r.kind == 6) {
            survival::AddExhaustion(*pt, r.val);
            Glog("[con] pet%d exh=%.2f\n", pt->id, (double)pt->surv.exhaustion);
        } else if (r.kind == 7) {
            
            int crafted = 0, crafts = 0;
            bool ok = menu::AiCraft(*pt, r.id, r.count, &crafted, &crafts);
            Glog("[con] pet%d craft item=%d x%d -> %s (crafts=%d got=%d)\n",
                 pt->id, r.id, r.count, ok ? "ok" : "fail", crafts, crafted);
        } else if (r.kind == 8) {
            
            int moved = 0;
            bool ok = menu::AiFurnaceDeposit(*pt, r.id, r.count, (int)std::lround(r.val), &moved);
            Glog("[con] pet%d furnace put slot=%d item=%d x%d -> %s (moved=%d)\n",
                 pt->id, r.id, r.count, (int)std::lround(r.val), ok ? "ok" : "fail", moved);
        } else if (r.kind == 9) {
            
            int taken = 0;
            bool ok = menu::AiFurnaceTake(*pt, r.id, &taken);
            Glog("[con] pet%d furnace take slot=%d -> %s (taken=%d)\n",
                 pt->id, r.id, ok ? "ok" : "fail", taken);
        } else if (r.kind == 10) {
            Glog("[con] %s", furnace::DebugInfo().c_str());
        } else if (r.kind == 11) {
            
            survival::SetSleepiness(*pt, r.val);
            Glog("[con] pet%d sleepiness=%.1f\n", pt->id, (double)pt->surv.sleepiness);
        }
    }
    g_cur = prev;
}



static void EnableUserManual(int slot) {
    if (slot < 0 || slot >= PET_MAX || !g_pets[slot].alive) return;
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& pp = g_pets[i];
        if (!pp.alive) continue;
        pp.p.manual = false;
        pp.userManual = false;
        pp.aiManual = false;
        pp.p.manualIn = ManualInput{};
        pp.p.aiHold = false;
        PetCloseInventory(pp);   
        pp.brain.clear();
        AutoBrainInterrupt(pp.id);
    }
    g_ctrlSlot = slot;
    g_manual = true;
    g_pet0AiManual = false;
    Pet& tp = g_pets[slot];
    tp.userManual = true;
    tp.p.manual = true;
    tp.p.ClearAim();
    ResetManualActions();
    Glog("[manual] user control -> pet%d (%ls)\n", tp.id, tp.name.c_str());
}

static void DisableUserManualIf(int slot) {
    if (g_ctrlSlot < 0) return;
    if (slot >= 0 && slot != g_ctrlSlot) return;
    Pet& tp = g_pets[g_ctrlSlot];
    tp.p.manual = false;
    tp.userManual = false;
    tp.p.manualIn = ManualInput{};
    tp.p.ClearAim();
    PetCloseInventory(tp);
    if (tp.alive) {           
        Pet* prev = g_cur;
        g_cur = &tp;
        float gy, g0, g1;
        QueryGroundApplied(gy, g0, g1);
        tp.p.layer = 0;
        tp.p.topLayer = true;
        tp.p.layerHwnd = nullptr;
        tp.p.blockAbove = false;
        tp.p.SetGround(gy, g0, g1);
        tp.p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
        g_cur = prev;
    }
    AutoBrainInterrupt(tp.id);
    Glog("[manual] user control released (pet%d)\n", tp.id);
    g_ctrlSlot = -1;
    g_manual = false;
    ResetManualActions();
}






DWORD g_mainTid = 0;             

static void ApplyNameIpc(const wchar_t* s) {
    if (!s || !*s) return;
    g_name = s;
    ApplyTagSize();
    StartSkinFetchFor(PetSlot(g_cur), g_name);   
    SavePetConfig();
}

static void StartMcLoad(const std::wstring& dir) {   
    if (g_loadingMc) return;
    g_loadingMc = true;
    std::wstring* p = new std::wstring(dir);
    std::thread([p] {
        bool ok = TryLoadMc(*p);
        if (ok) { g_mcPath = *p; SaveSettings(); SetSkinMcRoot(*p); }
        Glog("[mc] load %s: %ls\n", ok ? "ok" : "fail", p->c_str());
        g_loadingMc = false;
        delete p;
    }).detach();
}


static void IpcReadStr(const COPYDATASTRUCT* cds, wchar_t* out, size_t cap) {
    out[0] = 0;
    if (!cds->lpData) return;
    size_t n = std::min<size_t>(cds->cbData, (cap - 1) * sizeof(wchar_t));
    memcpy(out, cds->lpData, n & ~(size_t)1);
    out[n / sizeof(wchar_t)] = 0;
}








static float  g_dbgFps = 0, g_dbgFrameMs = 0;   
static double g_dbgAcc = 0;                     
static int    g_dbgFrames = 0;                  
static float  g_dbgCpuMs = 0;                   
static double g_dbgBusySum = 0;                 
static int    g_dbgBusyN = 0;                   
static float  g_dbgHist[300]{};                 
static int    g_dbgHistN = 0, g_dbgHistPos = 0; 
static float  g_dbgLow1 = 0;                    
static DWORD64 g_dbgRunStart = 0;               
static HWND   g_dbgHwnd = nullptr;              
static HWND   g_pstatHwnd = nullptr;            
static HWND   g_campHwnd = nullptr;             
static float  g_socialTickMs = 0.0f;            

static std::wstring CollectDebugInfo() {
    std::wstring s;
    wchar_t b[256];
    auto add = [&](const wchar_t* fmt, ...) {    
        va_list ap;
        va_start(ap, fmt);
        vswprintf_s(b, fmt, ap);
        va_end(ap);
        s += b;
        s += L"\r\n";
    };
    
    static const wchar_t* kFpsMode[4] = { L"30 FPS", L"60 FPS", L"垂直同步", L"无限制（不建议）" };
    int fm = (g_fpsMode >= 0 && g_fpsMode <= 3) ? g_fpsMode : 2;
    add(L"【渲染】");
    add(L"帧率: %.1f FPS    平均帧耗时: %.2f ms", g_dbgFps, g_dbgFrameMs);
    add(L"1%% Low: %.2f ms（最近 300 帧）    主循环忙时: %.2f ms", g_dbgLow1, g_dbgCpuMs);
    add(L"帧率限制: %s", kFpsMode[fm]);
    add(L"运行状态: %s    %s", g_running ? L"运行中" : L"已停止",
        g_manual ? L"手动/演出接管" : L"自动");
    DWORD64 runSec = g_dbgRunStart ? (GetTickCount64() - g_dbgRunStart) / 1000 : 0;
    add(L"运行时长: %02llu:%02llu:%02llu",
        runSec / 3600, (runSec / 60) % 60, runSec % 60);
    
    PROCESS_MEMORY_COUNTERS pmc{};
    double wsMb = 0, privMb = 0;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) {
        wsMb = (double)pmc.WorkingSetSize / 1048576.0;
        privMb = (double)pmc.PagefileUsage / 1048576.0;
    }
    DWORD nHandles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &nHandles);
    add(L"内存: 工作集 %.1f MB    提交 %.1f MB    句柄: %lu", wsMb, privMb, nHandles);
    
    int winX = g_lastWx == INT_MIN ? 0 : g_lastWx;
    int winY = g_lastWy == INT_MIN ? 0 : g_lastWy;
    float bsz = BLOCK_PX * std::max(0.1f, g_p.pixelScale);
    int pcol = (int)std::floor((g_p.x - g_worldOx) / bsz);
    int prow = (int)std::floor((g_worldGround - g_p.y) / bsz);
    static const wchar_t* kLayer[4] = { L"任务栏层", L"窗口内", L"窗口顶", L"方块顶" };
    static const wchar_t* kHead[4]  = { L"朝观众", L"朝壁纸", L"朝右", L"朝左" };
    add(L"【位置】");
    add(L"宠物窗: (%d, %d)    画布内: (%.1f, %.1f)", winX, winY,
        g_p.x - winX, g_p.y - winY);
    add(L"世界格: col=%d row=%d    深度: z=%.2f", pcol, prow, g_p.z);
    add(L"层: %d（%s）    站立面: y=%.1f", g_p.layer,
        kLayer[(g_p.layer >= 0 && g_p.layer <= 3) ? g_p.layer : 0], g_p.groundY);
    add(L"世界锚: originX=%.1f    groundY=%.1f", g_worldOx, g_worldGround);
    add(L"朝向: %s", kHead[(g_ipcHeading >= 0 && g_ipcHeading <= 3) ? g_ipcHeading : 1]);
    
    add(L"【画布】");
    add(L"宠物窗: %u × %u", g_cw, g_ch);
    add(L"世界窗: %d × %d    预览窗: %u × %u", g_cw3d, g_ch3d,
        g_vr.CanvasW(), g_vr.CanvasH());
    
    UINT dpi = g_petHwnd ? GetDpiForWindow(g_petHwnd) : g_baseDpi;
    add(L"【显示】");
    add(L"屏幕: %d × %d    虚拟屏: %d × %d @ (%d, %d)",
        GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
        GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN),
        GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN));
    
    static int refreshHz = 0;
    if (!refreshHz) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm))
            refreshHz = (int)dm.dmDisplayFrequency;
    }
    add(L"DPI: %u（缩放 %u%%）    刷新率: %d Hz", dpi, dpi * 100 / 96, refreshHz);
    
    add(L"【缩放】");
    add(L"渲染缩放: %.2f px/皮肤px    块大小: %.1f px    名牌: %.1fx",
        g_scale, bsz, g_tagScale);
    
    add(L"【物理】");
    add(L"速度: vx=%.1f vy=%.1f vz=%.2f px/s    着地: %s",
        g_p.vx, g_p.vy, g_p.vz, g_p.onGround ? L"是" : L"否");
    {
        std::wstring st;
        ModelPose dp = g_p.GetPose();
        if (dp.sneaking) st += L"潜行 ";
        if (g_p.sleeping) st += L"睡觉 ";
        if (g_p.grabbed) st += L"被抓取 ";
        if (g_p.usingItem) st += L"使用物品 ";
        add(L"动作: %s", st.empty() ? L"无" : st.c_str());
    }
    
    add(L"【状态】");
    {
        char goalN[64] = "";
        lstrcpynA(goalN, g_brain.curName() ? g_brain.curName() : "", 64);
        wchar_t gw[96] = L"空闲";
        if (goalN[0]) MultiByteToWideChar(CP_UTF8, 0, goalN, -1, gw, 96);
        add(L"AI: %s    透视层: %s    预览窗: %s", AutoBrainMode() ? L"开" : L"关",
            overlay::On() ? L"开" : L"关", g_viewVisible ? L"开" : L"关");
        add(L"Goal: %s    队列: %u", gw, (unsigned)g_brain.queued());
    }
    
    add(L"【社交】");
    add(L"SocialTick: %.3f ms    事件队列: %u", g_socialTickMs, (unsigned)g_petEvents.size());
    for (int i = 0; i < PET_MAX; ++i) {
        const Pet& sp = g_pets[i];
        if (!sp.alive) continue;
        char goalN[64] = "";
        lstrcpynA(goalN, sp.brain.curName() ? sp.brain.curName() : "", 64);
        wchar_t gw[96] = L"空闲";
        if (goalN[0]) MultiByteToWideChar(CP_UTF8, 0, goalN, -1, gw, 96);
        int topRel = 0;
        for (int k = 1; k <= PET_MAX; ++k) if (k != sp.id) topRel = std::max(topRel, sp.relScore[k]);
        add(L"pet%d: Goal=%s 需求=%.0f 冷却=%.1fs 最高关系=%d 开=%d%d%d%d%d 深度=%d 范围=%d",
            sp.id, gw, (double)sp.socialNeed, (double)sp.socialNeedCooldown, topRel,
            (int)sp.socialEnable, (int)sp.socialApproach, (int)sp.socialNeedEnable,
            (int)sp.socialEventEnable, (int)sp.socialEmoteEnable, sp.socialMaxDepth, sp.socialRange);
    }
    
    add(L"【世界】");
    add(L"前景方块: %u    背景方块: %u    生物: %u",
        (unsigned)g_world.size(), (unsigned)g_worldBg.size(), (unsigned)g_mobs.size());
    return s;
}




static std::wstring CollectPetStatus() {
    auto fmt = [](const wchar_t* f, ...) -> std::wstring {
        wchar_t b[256];
        va_list ap;
        va_start(ap, f);
        vswprintf_s(b, f, ap);
        va_end(ap);
        return b;
    };
    auto addF = [](std::wstring& line, const wchar_t* key, const std::wstring& val) {
        line += L"|";
        line += key;
        line += L"=";
        for (wchar_t c : val) {
            if (c == L'|') line += L'/';
            else if (c == L'\r' || c == L'\n') line += L' ';
            else line += c;
        }
    };
    auto itemLabel = [](int id) -> std::wstring {
        if (id < 0) return L"";
        const char* n = (id >= Renderer::ITEM_BASE) ? Renderer::ItemDefName(id) : Renderer::BlockDefName(id);
        if (!n || !*n) {   
            const mc::ItemProps* ip = mc::ItemById(id);
            n = ip ? ip->vanilla : nullptr;
        }
        if (!n || !*n) return L"?";
        wchar_t w[64]{};
        MultiByteToWideChar(CP_UTF8, 0, n, -1, w, 64);
        return w;
    };
    SYSTEMTIME tm{};
    GetLocalTime(&tm);
    int online = 0;
    for (int i = 0; i < PET_MAX; ++i) if (g_pets[i].alive) ++online;
    int ctrlId = (g_ctrlSlot >= 0 && g_ctrlSlot < PET_MAX) ? g_pets[g_ctrlSlot].id : 0;
    std::wstring out = L"PS1";
    addF(out, L"running", g_running ? L"1" : L"0");
    addF(out, L"online", fmt(L"%d", online));
    addF(out, L"fg", fmt(L"%u", (unsigned)g_world.size()));
    addF(out, L"bg", fmt(L"%u", (unsigned)g_worldBg.size()));
    addF(out, L"mobs", fmt(L"%u", (unsigned)g_mobs.size()));
    addF(out, L"ctrl", fmt(L"%d", ctrlId));
    addF(out, L"tick", fmt(L"%.3f", (double)g_socialTickMs));
    addF(out, L"time", fmt(L"%02d:%02d:%02d", tm.wHour, tm.wMinute, tm.wSecond));
    out += L"\n";
    static const wchar_t* kLayer[4] = { L"任务栏层", L"窗口内", L"窗口顶", L"方块顶" };
    static const wchar_t* kHead[4] = { L"朝观众", L"朝壁纸", L"朝右", L"朝左" };
    constexpr float PI = 3.14159265f;
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& sp = g_pets[i];
        if (!sp.alive) continue;   
        std::wstring line = L"P";
        
        
        
        addF(line, L"id", fmt(L"%d", sp.id));
        addF(line, L"alive", L"1");
        addF(line, L"name", sp.name);
        addF(line, L"main", i == 0 ? L"1" : L"0");
        addF(line, L"cur", g_ctrlSlot == i ? L"1" : L"0");
        addF(line, L"ai", AutoBrainMode(sp.id) ? L"1" : L"0");
        addF(line, L"think", AutoBrainThinking(sp.id) ? L"1" : L"0");
        addF(line, L"manual", sp.userManual ? L"1" : L"0");
        addF(line, L"inv", sp.invOpen ? L"1" : L"0");
        addF(line, L"autohold", sp.p.aiHold ? L"1" : L"0");
        
        float bsz = BLOCK_PX * std::max(0.1f, sp.p.pixelScale);
        int pcol = (int)std::floor((sp.p.x - g_worldOx) / bsz);
        int prow = (int)std::floor((g_worldGround - sp.p.y) / bsz);
        int heading = 0;
        ModelPose pose = sp.p.GetPose();
        {
            float yaw = pose.yRot - pose.head.ry;
            yaw = std::fmod(yaw + PI, 2.0f * PI);
            if (yaw < 0) yaw += 2.0f * PI;
            yaw -= PI;
            float a = std::fabs(yaw);
            if (a < 45.0f * PI / 180.0f) heading = 1;
            else if (a > 135.0f * PI / 180.0f) heading = 0;
            else heading = yaw < 0 ? 2 : 3;
        }
        int lyr = (sp.p.layer >= 0 && sp.p.layer <= 3) ? sp.p.layer : 0;
        addF(line, L"col", fmt(L"%d", pcol));
        addF(line, L"row", fmt(L"%d", prow));
        addF(line, L"z", fmt(L"%.2f", (double)sp.p.z));
        addF(line, L"layer", kLayer[lyr]);
        addF(line, L"head", kHead[heading]);
        addF(line, L"x", fmt(L"%.0f", (double)sp.p.x));
        addF(line, L"y", fmt(L"%.0f", (double)sp.p.y));
        addF(line, L"onGround", sp.p.onGround ? L"1" : L"0");
        addF(line, L"vx", fmt(L"%.1f", (double)sp.p.vx));
        addF(line, L"vy", fmt(L"%.1f", (double)sp.p.vy));
        
        {
            std::wstring st;
            if (sp.p.grabbed) st += L"被抓 ";
            if (sp.p.sleeping) st += L"睡觉 ";
            if (pose.sneaking) st += L"潜行 ";
            if (sp.p.usingItem) st += L"使用物品 ";
            if (st.empty()) st = L"正常";
            addF(line, L"posture", st);
        }
        
        {
            char goalN[64] = "";
            lstrcpynA(goalN, sp.brain.curName() ? sp.brain.curName() : "", 64);
            wchar_t gw[96] = L"空闲";
            if (goalN[0]) MultiByteToWideChar(CP_UTF8, 0, goalN, -1, gw, 96);
            addF(line, L"goal", gw);
            addF(line, L"queue", fmt(L"%u", (unsigned)sp.brain.queued()));
        }
        
        {
            int sel = std::clamp(sp.hotbarSel, 0, 8);
            const ItemStack& hand = sp.inv.slots[sel];
            addF(line, L"hand", itemLabel(hand.isEmpty() ? -1 : hand.item));
            addF(line, L"slot", fmt(L"%d", sel + 1));
            addF(line, L"handCnt", fmt(L"%d", hand.isEmpty() ? 0 : hand.count));
            int invSlots = 0, craftCnt = 0;
            for (int k = 0; k < 36; ++k) if (!sp.inv.slots[k].isEmpty()) ++invSlots;
            for (int k = 0; k < 4; ++k) if (!sp.inv.craft[k].isEmpty()) ++craftCnt;
            addF(line, L"invCnt", fmt(L"%d", invSlots));
            addF(line, L"craftCnt", fmt(L"%d", craftCnt));
            addF(line, L"gm", sp.gameMode == GameMode::Survival ? L"survival" : L"creative");
            addF(line, L"hp", fmt(L"%.1f", (double)sp.surv.health));
            addF(line, L"food", fmt(L"%d", sp.surv.food));
            addF(line, L"sat", fmt(L"%.1f", (double)sp.surv.saturation));
            addF(line, L"sleep", fmt(L"%.0f", (double)sp.surv.sleepiness));
            const ItemStack& cd = sp.inv.carried;
            addF(line, L"carried", cd.isEmpty() ? L"" : itemLabel(cd.item));
            addF(line, L"carriedCnt", fmt(L"%d", cd.isEmpty() ? 0 : cd.count));
        }
        
        {
            wchar_t gaze[48] = L"无";
            if (sp.gazeT > 0.0f) {
                if (sp.gazeId > 0) swprintf_s(gaze, L"兄弟%d号(%.1fs)", sp.gazeId, (double)sp.gazeT);
                else if (sp.gazeWorld) swprintf_s(gaze, L"世界点(%.1fs)", (double)sp.gazeT);
            }
            addF(line, L"need", fmt(L"%.0f", (double)sp.socialNeed));
            addF(line, L"needCd", fmt(L"%.1f", (double)sp.socialNeedCooldown));
            addF(line, L"replyCd", fmt(L"%.1f", (double)sp.socialCooldown));
            addF(line, L"eventCd", fmt(L"%.1f", (double)sp.eventReactCooldown));
            addF(line, L"gaze", gaze);
            addF(line, L"rel2", fmt(L"%d", sp.relScore[2]));
            addF(line, L"rel2n", PetRelLevelName(PetRelLevelOfScore(sp.relScore[2])));
            addF(line, L"rel3", fmt(L"%d", sp.relScore[3]));
            addF(line, L"rel3n", PetRelLevelName(PetRelLevelOfScore(sp.relScore[3])));
            addF(line, L"rel4", fmt(L"%d", sp.relScore[4]));
            addF(line, L"rel4n", PetRelLevelName(PetRelLevelOfScore(sp.relScore[4])));
            addF(line, L"en", sp.socialEnable ? L"1" : L"0");
            addF(line, L"ap", sp.socialApproach ? L"1" : L"0");
            addF(line, L"nd", sp.socialNeedEnable ? L"1" : L"0");
            addF(line, L"ev", sp.socialEventEnable ? L"1" : L"0");
            addF(line, L"em", sp.socialEmoteEnable ? L"1" : L"0");
            addF(line, L"depth", fmt(L"%d", sp.socialMaxDepth));
            addF(line, L"range", fmt(L"%d", sp.socialRange));
        }
        addF(line, L"say", (sp.sayT > 0.0f) ? sp.sayText : L"");
        addF(line, L"sayT", fmt(L"%.1f", sp.sayT > 0.0f ? (double)sp.sayT : 0.0));
        out += line;
        out += L"\n";
    }
    return out;
}




static void CreateDebugWindow(HINSTANCE hInst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PET_DBG";
    RegisterClassExW(&wc);
    g_dbgHwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PET_DBG",
                                L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    
    WNDCLASSEXW wc2{ sizeof(wc2) };
    wc2.lpfnWndProc = DefWindowProcW;
    wc2.hInstance = hInst;
    wc2.lpszClassName = L"PET_PSTAT";
    RegisterClassExW(&wc2);
    g_pstatHwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PET_PSTAT",
                                  L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    
    WNDCLASSEXW wc3{ sizeof(wc3) };
    wc3.lpfnWndProc = DefWindowProcW;
    wc3.hInstance = hInst;
    wc3.lpszClassName = L"PET_CAMP";
    RegisterClassExW(&wc3);
    g_campHwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PET_CAMP",
                                 L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
}




static void UpdateIpcStatus() {
    if (!g_ipcHwnd) return;
    {   
        static bool wasAlive = true;
        bool alive = IsWindow(g_ipcHwnd) != 0;
        if (!alive && wasAlive) Glog("[ipc] window LOST hwnd=%p err=%lu\n", (void*)g_ipcHwnd, GetLastError());
        wasAlive = alive;
        if (!alive) return;
    }
    wchar_t name[64];
    lstrcpynW(name, g_name.c_str(), 64);
    for (wchar_t* c = name; *c; ++c) if (*c == L'|') *c = L'/';
    
    
    {
        constexpr float PI = 3.14159265f;
        ModelPose hp = g_p.GetPose();
        float yaw = hp.yRot - hp.head.ry;
        yaw = std::fmod(yaw + PI, 2.0f * PI);
        if (yaw < 0) yaw += 2.0f * PI;
        yaw -= PI;
        int heading = 0;
        float a = std::fabs(yaw);
        if (a < 45.0f * PI / 180.0f) heading = 1;          
        else if (a > 135.0f * PI / 180.0f) heading = 0;    
        else heading = yaw < 0 ? 2 : 3;                    
        g_ipcHeading = heading;
    }
    wchar_t buf[256];
    
    
    swprintf_s(buf, L"WC1|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%u|%u|%u|%d|%d|%ld|%ld|%d|%d|%d|%ld|%d|%d|%ls",
               (int)g_mcReady, (int)g_running, (int)g_manual, (int)g_loadingMc,
               (int)g_showCape, (int)g_capeOF, (int)g_showHitbox, (int)g_grabEnabled,
               (int)g_pinTop, (int)g_rbtnGlobal, (int)(g_tagScale * 10.0f + 0.5f),
               (unsigned)g_world.size(), (unsigned)g_worldBg.size(), (unsigned)g_mobs.size(),
               (int)g_viewVisible, (int)g_viewTexOn, (long)g_p.x, (long)g_ipcHeading,
               (int)AutoBrainMode(), (int)g_overlayOn, (int)g_viewFpOn, (long)g_viewPetId,
               (int)g_saveSessionOn, (int)g_mcChatOn, name);
    static wchar_t last[256] = L"";
    if (wcscmp(buf, last)) {
        
        
        
        if (SetWindowTextW(g_ipcHwnd, buf)) lstrcpynW(last, buf, 256);
        else Glog("[ipc] SetWindowText failed err=%lu\n", GetLastError());
    }
}

static bool SummonPet(int wantId);   
static bool DespawnPet(int id);      
static std::string HoldIdName(int id);   

static bool SaveSessionSnapshot();
static bool LoadSessionSnapshot();

static LRESULT CALLBACK IpcWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg != WM_COPYDATA) return DefWindowProcW(h, msg, wp, lp);
    COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lp;
    
    DWORD cmd = (DWORD)(cds->dwData & 0xFFFFu);
    int petId = (int)((cds->dwData >> 16) & 0xFFFFu);
    if (petId <= 0) petId = 1;
    
    const bool isSummonCmd = (cmd == IPC_SUMMON || cmd == IPC_DESPAWN);
    const bool globalCmd = isSummonCmd || cmd == IPC_STATUS || cmd == IPC_MCPATH || cmd == IPC_START ||
                           cmd == IPC_STOP || cmd == IPC_QUIT || cmd == IPC_FPS || cmd == IPC_VIEW ||
                           cmd == IPC_VIEWTEX || cmd == IPC_OVERLAY || cmd == IPC_VIEWFP ||
                           cmd == IPC_VIEWPET || cmd == IPC_SESSION || cmd == IPC_SAVE ||
                           cmd == IPC_LOAD || cmd == IPC_ICONQ || cmd == IPC_MCCHAT || cmd == IPC_MCCHATTEXT ||
                           cmd == IPC_UIAQ || cmd == IPC_UIAR || cmd == IPC_SIBQ || cmd == IPC_HOTBARQ ||
                           cmd == IPC_USERMODE;
    Pet* tgt = PetById(petId);
    if (!globalCmd && !tgt) {   
        Glog("[ipc] cmd=%lu pet=%d not alive\n", (unsigned long)cmd, petId);
        return TRUE;
    }
    struct CurGuard {
        Pet* saved;
        explicit CurGuard(Pet* n) : saved(g_cur) { g_cur = n; }
        ~CurGuard() { g_cur = saved; }
    } curGuard(tgt ? tgt : &g_pets[0]);
    switch (cmd) {
    case IPC_STATUS: return TRUE;   
    case IPC_SUMMON: {              
        DWORD want = 0;
        if (cds->lpData && cds->cbData >= 4) want = *(const DWORD*)cds->lpData;
        return SummonPet((int)want) ? TRUE : FALSE;
    }
    case IPC_DESPAWN: {             
        DWORD id = 0;
        if (cds->lpData && cds->cbData >= 4) id = *(const DWORD*)cds->lpData;
        return DespawnPet((int)id) ? TRUE : FALSE;
    }
    case IPC_NAME: { wchar_t buf[64]{}; IpcReadStr(cds, buf, 64); ApplyNameIpc(buf); return TRUE; }
    case IPC_MCPATH: { wchar_t buf[MAX_PATH]{}; IpcReadStr(cds, buf, MAX_PATH); if (buf[0]) StartMcLoad(buf); return TRUE; }
    case IPC_MCCHATTEXT: {   
        wchar_t buf[1024]{};
        IpcReadStr(cds, buf, 1024);
        if (buf[0]) mcchat::PushRawText(buf);
        return TRUE;
    }
    case IPC_SAY: {   
        wchar_t buf[256]{};
        IpcReadStr(cds, buf, 256);
        if (buf[0]) BrainMailSet("say", buf);
        return TRUE;
    }
    case IPC_OPEN: {  
        wchar_t buf[256]{};
        IpcReadStr(cds, buf, 256);
        if (buf[0]) BrainMailSet("launch_app", buf);
        return TRUE;
    }
    case IPC_WALK: {  
        DWORD v = 0;
        if (cds->lpData && cds->cbData >= 4) v = *(const DWORD*)cds->lpData;
        wchar_t a[16];
        swprintf_s(a, 16, L"%u", (unsigned)v);
        BrainMailSet("walk", a);
        return TRUE;
    }
    case IPC_WAVE:  BrainMailSet("wave", L""); return TRUE;
    case IPC_BRAINSTOP: BrainMailSet("stop", L""); return TRUE;
    case IPC_LOOK: {  
        wchar_t buf[32]{};
        IpcReadStr(cds, buf, 32);
        if (buf[0]) BrainMailSet("look", buf);
        return TRUE;
    }
    case IPC_FOLLOW: {  
        DWORD v = 0;
        if (cds->lpData && cds->cbData >= 4) v = *(const DWORD*)cds->lpData;
        wchar_t a[16];
        swprintf_s(a, 16, L"%u", (unsigned)v);
        BrainMailSet("follow", a);
        return TRUE;
    }
    case IPC_JUMP: BrainMailSet("jump", L""); return TRUE;
    case IPC_AIMODE: {  
        DWORD v = 0;
        if (cds->lpData && cds->cbData >= 4) v = *(const DWORD*)cds->lpData;
        AutoBrainSetMode(v != 0, petId);   
        return TRUE;
    }
    case IPC_AIV: {        
        DWORD v = 30;
        if (cds->lpData && cds->cbData >= 4) v = *(const DWORD*)cds->lpData;
        petcfg::EnsurePetDirs(petId);
        char num[16];
        snprintf(num, 16, "%u", (unsigned)v);
        WritePrivateProfileStringA("ai", "interval", num, petcfg::ConfigPathA(petId).c_str());
        SetAutoInterval((float)v, petId);
        return TRUE;
    }
    case IPC_MODEL: {      
        wchar_t buf[64]{};
        IpcReadStr(cds, buf, 64);
        if (buf[0]) {
            char mb[128]{};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, 128, nullptr, nullptr);
            petcfg::EnsurePetDirs(petId);
            WritePrivateProfileStringA("chat", "model", mb, petcfg::ConfigPathA(petId).c_str());
        }
        return TRUE;
    }
    case IPC_KEY: {        
        wchar_t buf[256]{};
        IpcReadStr(cds, buf, 256);
        if (buf[0]) {
            char mb[512]{};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, 512, nullptr, nullptr);
            petcfg::EnsurePetDirs(petId);
            WritePrivateProfileStringA("chat", "apikey", mb, petcfg::ConfigPathA(petId).c_str());
        }
        return TRUE;
    }
    case IPC_THINK: {      
        DWORD v = 1;
        if (cds->lpData && cds->cbData >= 4) v = *(const DWORD*)cds->lpData;
        petcfg::EnsurePetDirs(petId);
        WritePrivateProfileStringA("chat", "thinking", v ? "1" : "0", petcfg::ConfigPathA(petId).c_str());
        return TRUE;
    }
    case IPC_BASE: {       
        wchar_t buf[256]{};
        IpcReadStr(cds, buf, 256);
        if (buf[0]) {
            char mb[512]{};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, 512, nullptr, nullptr);
            petcfg::EnsurePetDirs(petId);
            WritePrivateProfileStringA("chat", "base", mb, petcfg::ConfigPathA(petId).c_str());
        }
        return TRUE;
    }
    case IPC_CLEARMEM:     
        DeleteFileA((petcfg::ChatDirA(petId) + "\\memory.txt").c_str());
        return TRUE;
    case IPC_CLICKICON: {  
        wchar_t buf[96]{};
        IpcReadStr(cds, buf, 96);
        if (buf[0]) BrainMailSet("open_icon", buf);
        return TRUE;
    }
    case IPC_DIG: {        
        wchar_t buf[32]{};
        IpcReadStr(cds, buf, 32);
        BrainMailSet("dig", buf);
        return TRUE;
    }
    case IPC_PLACE: {      
        wchar_t buf[32]{};
        IpcReadStr(cds, buf, 32);
        BrainMailSet("place", buf);
        return TRUE;
    }
    case IPC_JUMPOON: {    
        wchar_t buf[32]{};
        IpcReadStr(cds, buf, 32);
        if (buf[0]) BrainMailSet("jump_on", buf);
        return TRUE;
    }
    case IPC_DANCE: BrainMailSet("dance", L""); return TRUE;
    case IPC_SLEEP: BrainMailSet("sleep", L""); return TRUE;
    case IPC_SIT: {        
        DWORD s = cds->cbData >= sizeof(DWORD) ? *(const DWORD*)cds->lpData : 0;
        wchar_t a[16];
        _snwprintf_s(a, 16, _TRUNCATE, L"%lu", (unsigned long)s);
        BrainMailSet("sit", a);
        return TRUE;
    }
    case IPC_PATROL: {     
        DWORD n = cds->cbData >= sizeof(DWORD) ? *(const DWORD*)cds->lpData : 0;
        wchar_t a[16];
        _snwprintf_s(a, 16, _TRUNCATE, L"%lu", (unsigned long)n);
        BrainMailSet("patrol", a);
        return TRUE;
    }
    case IPC_INTERRUPT:    
        g_brain.clear();
        AutoBrainInterrupt(petId);  
        return TRUE;
    case IPC_BUSYQ:        
        return (LRESULT)(g_brain.busy() ? 1 : 0);
    case IPC_SKILL: {      
                           
        const char* txt = cds->lpData ? (const char*)cds->lpData : "";
        if (cds->cbData < 1 || !txt[0]) return TRUE;
        char buf[4096]{};                               
        strncpy_s(buf, txt, cds->cbData < 4095 ? cds->cbData : 4095);
        buf[4095] = 0;
        if (char* nl = strchr(buf, '\n')) *nl = 0;      
        char* sp = strchr(buf, ' ');
        wchar_t argW[2048]{};
        if (sp) {
            *sp = 0;
            if (sp[1]) MultiByteToWideChar(CP_UTF8, 0, sp + 1, -1, argW, 2047);
        }
        Glog("[brain] ipc skill '%s' arglen=%u\n", buf, (unsigned)wcslen(argW));
        BrainMailSet(buf, argW);                        
        return TRUE;
    }
    case IPC_ICONQ: {      
        HWND req = nullptr;
        if (cds->lpData && cds->cbData >= sizeof(HWND)) req = *(const HWND*)cds->lpData;
        if (req) {
            std::string out;                   
            char lb[192]{}, pa[640]{};
            for (const auto& ic : g_deskIcons) {
                WideCharToMultiByte(CP_UTF8, 0, ic.label.c_str(), -1, lb, sizeof lb, nullptr, nullptr);
                WideCharToMultiByte(CP_UTF8, 0, ic.path.c_str(), -1, pa, sizeof pa, nullptr, nullptr);
                for (char* q = lb; *q; ++q) if (*q == '\t' || *q == '\n') *q = ' ';
                for (char* q = pa; *q; ++q) if (*q == '\t' || *q == '\n') *q = ' ';
                out += ic.virt ? "1\t" : "0\t";
                out += lb; out += '\t'; out += pa; out += '\n';
            }
            COPYDATASTRUCT r{ IPC_ICONQ, (DWORD)(out.size() + 1), (void*)out.c_str() };
            SendMessageW(req, WM_COPYDATA, (WPARAM)h, (LPARAM)&r);
        }
        return TRUE;
    }
    case IPC_UIAQ: {       
                           
                           
        if (!cds->lpData || cds->cbData < sizeof(uia::QReq)) return TRUE;
        uia::QReq q{};
        memcpy(&q, cds->lpData, cds->cbData < sizeof(q) ? cds->cbData : sizeof(q));
        if (!q.req) return TRUE;
        std::string out;
        HWND w = uia::FindWindowForUiA(q.exe, q.title);
        if (w) out = uia::Dump(w);
        else out = "（没找到这个窗口，视野里核对一下名字）";
        COPYDATASTRUCT r{ IPC_UIAQ, (DWORD)(out.size() + 1), (void*)out.c_str() };
        SendMessageW(q.req, WM_COPYDATA, (WPARAM)h, (LPARAM)&r);
        return TRUE;
    }
    case IPC_UIAA: {       
        wchar_t buf[2048]{};
        IpcReadStr(cds, buf, 2048);
        if (buf[0]) BrainMailSet("uia_act", buf);
        return TRUE;
    }
    case IPC_UIAR: {       
        std::string out = uia::LastResult();
        COPYDATASTRUCT r{ IPC_UIAR, (DWORD)(out.size() + 1), (void*)out.c_str() };
        SendMessageW((HWND)wp, WM_COPYDATA, (WPARAM)h, (LPARAM)&r);
        return TRUE;
    }
    case IPC_SIBQ: {       
                           
        SibQReq q{};
        if (cds->lpData && cds->cbData > 0) {
            DWORD n = cds->cbData < sizeof(q) ? cds->cbData : (DWORD)sizeof(q);
            memcpy(&q, cds->lpData, n);
            q.facing[sizeof(q.facing) - 1] = 0;
        }
        if (q.req) {
            std::string out = SiblingContextUtf8(petId, q.facing);
            COPYDATASTRUCT r{ IPC_SIBQ, (DWORD)(out.size() + 1), (void*)out.c_str() };
            SendMessageW((HWND)q.req, WM_COPYDATA, (WPARAM)h, (LPARAM)&r);
        }
        return TRUE;
    }
    case IPC_HOTBARQ: {    
        HWND req = nullptr;
        if (cds->lpData && cds->cbData >= (DWORD)sizeof(HWND)) req = *(const HWND*)cds->lpData;
        if (req) {
            Pet* pp = nullptr;
            for (int i = 0; i < PET_MAX; ++i)
                if (g_pets[i].alive && g_pets[i].id == petId) { pp = &g_pets[i]; break; }
            std::string out;
            if (!pp) {
                out = "（该小人不在场）\n";
            } else {
                int sel = std::clamp(pp->hotbarSel, 0, 8);
                if (pp->gameMode == GameMode::Survival) {
                    out = "模式=生存  生命=" + std::to_string((int)std::lround(pp->surv.health)) + "/20" +
                          "  饱食=" + std::to_string(pp->surv.food) + "/20" +
                          "  饱和度=" + std::to_string((int)std::lround(pp->surv.saturation)) +
                          "  睡眠度=" + std::to_string((int)std::lround(pp->surv.sleepiness)) + "/100" +
                          "  状态=" + std::string(pp->surv.eating ? "进食中" : (pp->surv.dead ? "死亡" : "正常")) + "\n";
                    std::vector<std::pair<int, int>> bag;
                    for (int k = 0; k < 36; ++k) {
                        const ItemStack& st = pp->inv.slots[k];
                        if (st.isEmpty()) continue;
                        bool merged = false;
                        for (auto& p : bag) if (p.first == st.item) { p.second += st.count; merged = true; break; }
                        if (!merged) bag.emplace_back(st.item, st.count);
                    }
                    out += "真实背包物品：";
                    if (bag.empty()) out += "（全部为空）";
                    else for (const auto& p : bag) out += HoldIdName(p.first) + " x" + std::to_string(p.second) + "  ";
                    out += "\n";
                } else {
                    out = "模式=创造\n";
                }
                int cur = pp->hotbarInv[sel];
                out += "当前选中第 " + std::to_string(sel + 1) + " 格，手持：" +
                       (cur >= 0 ? HoldIdName(cur) : std::string("空手")) + "\n";
                out += "物品栏槽位：";
                bool anyItem = false;
                for (int i = 0; i < 9; ++i) {
                    if (pp->hotbarInv[i] < 0) continue;
                    out += std::to_string(i + 1) + ":" + HoldIdName(pp->hotbarInv[i]) + "  ";
                    anyItem = true;
                }
                if (!anyItem) out += "（全部为空）";
                out += "\n（切换已取出的物品用 HOTBAR <1-9|next|prev|物品名>；创造模式从创造背包取新物品用 HOLD <物品名>；"
                       "生存模式用 CRAFT/SMELT/EAT/USE 静默合成/烧炼/进食/使用功能方块；HOLD 空手 / HOTBAR 空手 收起手持）\n";
            }
            COPYDATASTRUCT r{ IPC_HOTBARQ, (DWORD)(out.size() + 1), (void*)out.c_str() };
            SendMessageW(req, WM_COPYDATA, (WPARAM)h, (LPARAM)&r);
        }
        return TRUE;
    }
    case IPC_GAMEMODE: {   
        DWORD val = (cds->lpData && cds->cbData >= sizeof(DWORD)) ? *(const DWORD*)cds->lpData : 0u;
        int mode = (val != 0) ? 1 : 0;
        std::lock_guard<std::mutex> lk(g_conDbgMtx);
        g_conDbgReqs.push_back({ 0, petId, mode, 0, 0.0f });
        return TRUE;
    }
    case IPC_GAMEMODE_ALL: {   
        DWORD val = (cds->lpData && cds->cbData >= sizeof(DWORD)) ? *(const DWORD*)cds->lpData : 0u;
        int mode = (val != 0) ? 1 : 0;
        std::lock_guard<std::mutex> lk(g_conDbgMtx);
        int n = 0;
        for (int i = 0; i < PET_MAX; ++i) {
            if (!g_pets[i].alive) continue;
            g_conDbgReqs.push_back({ 0, g_pets[i].id, mode, 0, 0.0f });
            ++n;
        }
        Glog("[ctl] gamemode all -> %s (%d alive pets)\n", mode ? "survival" : "creative", n);
        return TRUE;
    }
    case IPC_SAVE:  return SaveSessionSnapshot() ? TRUE : FALSE;   
    case IPC_LOAD:  return LoadSessionSnapshot() ? TRUE : FALSE;   
    case IPC_START: if (g_mcReady && !g_running) TogglePet(); return TRUE;
    case IPC_STOP:  if (g_running) TogglePet(); return TRUE;
    case IPC_QUIT:  Glog("[ipc] quit\n"); PostThreadMessageW(g_mainTid, WM_QUIT, 0, 0); return TRUE;
    default: break;
    }
    if (cds->cbData < 4 || !cds->lpData) return TRUE;
    DWORD v = *(const DWORD*)cds->lpData;
    bool b = v != 0;
    switch (cmd) {
    case IPC_CAPE:   g_showCape = b; SavePetConfig(); break;
    case IPC_FPS:    g_fpsMode = std::clamp((int)v, 0, 3); SaveSettings(); break;   
    case IPC_CAPEOF: if (b != g_capeOF) { g_capeOF = b; EnsureCapeModel(); SavePetConfig(); } break;
    case IPC_TAGSCALE: g_tagScale = std::clamp((float)v / 10.0f, 0.5f, 4.0f); ApplyTagSize(); SavePetConfig(); break;
    case IPC_MANUAL: {   
        
        
        if (!tgt) break;
        int slot = (int)(tgt - g_pets);
        if (b) { UserSetMode(false); EnableUserManual(slot); }   
        else DisableUserManualIf(slot);
        break;
    }
    case IPC_HITBOX: g_showHitbox = b;
        Glog("[trail] hitbox toggle pet=%d -> %d\n", petId, (int)b);
        SavePetConfig(); break;
    case IPC_GRAB:   g_grabEnabled = b; SavePetConfig(); break;
    case IPC_PINTOP: g_pinTop = b; SavePetConfig(); break;
    case IPC_RBTN:   g_rbtnGlobal = b; SavePetConfig(); break;
    case IPC_VIEW:
        if (b != g_viewVisible) {   
            g_viewVisible = b;
            if (g_viewHwnd) ShowWindow(g_viewHwnd, b ? SW_SHOWNOACTIVATE : SW_HIDE);
            SaveSettings();
        }
        break;
    case IPC_VIEWTEX:
        if (b != g_viewTexOn) {     
            g_viewTexOn = b;
            SaveSettings();
        }
        break;
    case IPC_OVERLAY:
        if (b != g_overlayOn) {     
            g_overlayOn = b;
            overlay::Toggle(b);     
            SaveSettings();
        }
        break;
    case IPC_MCCHAT:
        if (b != g_mcChatOn) {      
            g_mcChatOn = b;
            mcchat::Toggle(b);
            SaveSettings();
        }
        break;
    case IPC_USERMODE:              
        UserSetMode(b != 0);
        break;
    case IPC_VIEWFP:
        if (b != g_viewFpOn) {      
            g_viewFpOn = b;
            UpdateViewTitle();
            SaveSettings();
        }
        break;
    case IPC_VIEWPET: {
        int id = (int)v;            
        if (id >= 1 && id <= PET_MAX && id != g_viewPetId) {
            g_viewPetId = id;
            UpdateViewTitle();
        }
        break;
    }
    case IPC_SESSION:
        if (b != g_saveSessionOn) { 
            g_saveSessionOn = b;
            SaveSettings();
        }
        break;
    }
    return TRUE;
}

static void CreateIpcWindow(HINSTANCE hInst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = IpcWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PET_IPC";
    ATOM a = RegisterClassExW(&wc);
    
    
    
    g_ipcHwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PET_IPC",
                                L"WinCraft IPC", WS_POPUP,
                                0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    Glog("[ipc] create atom=%d hwnd=%p err=%lu\n", (int)a, (void*)g_ipcHwnd, GetLastError());
}









FILE* g_conOut = nullptr;        
volatile long g_conClearFg = 0;  
volatile long g_conClearBg = 0;  
volatile long g_logVerbose = 0;  


static void ConHelp() {
    fprintf(g_conOut,
        "commands:\n"
        "  status            player/world state\n"
        "  gm <0|1> [pet]    game mode: 0 creative / 1 survival (default pet 1; S1 调试)\n"
        "  give <id> [cnt]   creative: put in selected hotbar slot; survival: add cnt to 36-slot inventory\n"
        "                    ids: blocks 0..131, tools/items 1000..1050, survival items 2000..2037\n"
        "  sel <0-8>         select hotbar slot\n"
        "  hp <0-20> [pet]   S3 debug: set health (survival; subcommand of sv)\n"
        "  food <0-20> [pet] S3 debug: set foodLevel (saturation clamped to food)\n"
        "  sat <0-20> [pet]  S3 debug: set saturation\n"
        "  hurt <n> [pet]    S3 debug: deal n damage (26.1 hurtServer; creative immune)\n"
        "  exh <n> [pet]     S3 debug: add exhaustion n (survival; creative immune)\n"
        "  sleepy <0-100> [pet]  Phase 0 debug: set sleepiness (survival AI sleeps at >=70; 0=awake)\n"
        "  craft <item> [n] [pet]  S4 AI silent craft: real materials from inventory; 3x3 needs crafting_table in 4.5 reach\n"
        "  furnace put <0|1> <item> [n] [pet]  S4 AI silent: put n items from pet inv into nearest furnace input(0)/fuel(1)\n"
        "  furnace take <0|1|2> [pet]          S4 AI silent: take furnace slot (2=result) into nearest pet inv\n"
        "  furnace info      S4 debug: list all furnace block entities (items/timers/LIT)\n"
        "  clear / clearbg   clear fg / bg blocks (next frame)\n"
        "  top 0|1           pin on top\n"
        "  rbtn 0|1          global right-click (legacy: desktop rbtn = pet input)\n"
        "  grab 0|1          cursor grab\n"
        "  hitbox 0|1        hitbox display\n"
        "  verbose 0|1       console log level (1 = all debug lines)\n"
        "  say <text>        speech bubble above nametag (utf-8)\n"
        "  walk <screen-x>   walk to screen x on taskbar layer\n"
        "  wave              wave hand 1.2s\n"
        "  look <dir>        turn head (front/back/left/right/up/down/cursor)\n"
        "  follow [sec]      follow cursor (default 8s)\n"
        "  jump              jump once\n"
        "  dig [c,r]         break block (default: cell in front)\n"
        "  place [c,r]       place held block (default: cell in front)\n"
        "  drop [petId]      throw 1 item from main hand (26.1 Player.drop)\n"
        "  jump_on <c[,r]>   jump onto block column top\n"
        "  dance             dance combo (~3.6s)\n"
        "  open <app>        find/launch app: pathfind -> wave -> activate\n"
        "  ai [0|1]          AI mode (LLM autonomous brain, replaces random stroll)\n"
        "  social [petId]    show social config/need/relations (default pet 1)\n"
        "  stop              clear brain goal queue\n"
        "  quit              exit app\n");
}

static void ConsoleThread() {
    SetConsoleCP(65001);            
    SetConsoleOutputCP(65001);
    char line[512];
    for (;;) {
        if (!fgets(line, sizeof line, stdin)) break;
        char cmd[32] = "", a1[32] = "", a2[32] = "", a3[32] = "", a4[32] = "", a5[32] = "";
        if (sscanf_s(line, "%31s %31s %31s %31s %31s %31s", cmd, (unsigned)sizeof(cmd),
                     a1, (unsigned)sizeof(a1), a2, (unsigned)sizeof(a2),
                     a3, (unsigned)sizeof(a3), a4, (unsigned)sizeof(a4),
                     a5, (unsigned)sizeof(a5)) < 1) continue;
        fprintf(g_conOut, "> %s", line);
        if (!_stricmp(cmd, "help")) {
            ConHelp();
        } else if (!_stricmp(cmd, "status")) {   
            Pet& p0 = g_pets[0];
            float bs = BLOCK_PX * g_scale;
            fprintf(g_conOut, "player px=(%.1f,%.1f) layer=%d scale=%.2f bs=%.1f | fg=%zu bg=%zu | sel=%d hotbar=[%d %d %d %d %d %d %d %d %d]\n",
                    p0.p.x, p0.p.y, p0.p.layer, g_scale, bs,
                    g_world.size(), g_worldBg.size(), p0.hotbarSel,
                    p0.hotbarInv[0], p0.hotbarInv[1], p0.hotbarInv[2], p0.hotbarInv[3], p0.hotbarInv[4],
                    p0.hotbarInv[5], p0.hotbarInv[6], p0.hotbarInv[7], p0.hotbarInv[8]);
            fprintf(g_conOut, "  surv hp=%.2f/20 food=%d/20 sat=%.2f exh=%.2f sleepy=%.1f/100 meterClock=%d fall=%.2f dead=%d deathTicks=%d\n",
                    (double)p0.surv.health, p0.surv.food, (double)p0.surv.saturation,
                    (double)p0.surv.exhaustion, (double)p0.surv.sleepiness, p0.surv.meterClock,
                    (double)p0.p.fallDistance, (int)p0.surv.dead, p0.surv.deathTicks);
        } else if (!_stricmp(cmd, "social")) {   
            int want = a1[0] ? atoi(a1) : 1;
            bool found = false;
            for (int i = 0; i < PET_MAX; ++i) {
                const Pet& sp = g_pets[i];
                if (!sp.alive || sp.id != want) continue;
                found = true;
                fprintf(g_conOut,
                    "pet%d social: enable=%d approach=%d need=%d events=%d emote=%d maxDepth=%d range=%d\n"
                    "  need=%.0f initCd=%.1fs eventCd=%.1fs tick=%.3fms events=%zu\n"
                    "  rel=[%d %d %d %d]\n",
                    sp.id, (int)sp.socialEnable, (int)sp.socialApproach, (int)sp.socialNeedEnable,
                    (int)sp.socialEventEnable, (int)sp.socialEmoteEnable, sp.socialMaxDepth, sp.socialRange,
                    (double)sp.socialNeed, (double)sp.socialNeedCooldown, (double)sp.eventReactCooldown,
                    (double)g_socialTickMs, g_petEvents.size(),
                    sp.relScore[1], sp.relScore[2], sp.relScore[3], sp.relScore[4]);
                break;
            }
            if (!found) fprintf(g_conOut, "pet%d not alive\n", want);
        } else if (!_stricmp(cmd, "gm")) {
            
            int mode = a1[0] ? atoi(a1) : -1;
            int petId = a2[0] ? atoi(a2) : 1;
            if (mode != 0 && mode != 1) {
                fprintf(g_conOut, "usage: gm <0 creative|1 survival> [petId]\n");
            } else {
                std::lock_guard<std::mutex> lk(g_conDbgMtx);
                g_conDbgReqs.push_back({ 0, petId, mode, 0, 0.0f });
                fprintf(g_conOut, "gm request: pet%d -> %s (next frame)\n", petId,
                        mode == 1 ? "survival" : "creative");
            }
        } else if (!_stricmp(cmd, "give")) {
            
            int id = atoi(a1);
            int cnt = a2[0] ? atoi(a2) : 1;
            int maxId = Renderer::ITEM_BASE + Renderer::N_ITEM_DEF - 1;   
            int newMax = MC_ITEM_BASE_NEW + 37;                          
            bool ok = (id >= 0 && id < 132) ||                           
                      (id >= Renderer::ITEM_BASE && id <= maxId) ||
                      (id >= MC_ITEM_BASE_NEW && id <= newMax && mc::ItemById(id));
            if (!ok) {
                fprintf(g_conOut, "bad id %s (0..131, 1000..%d, 2000..%d)\n",
                        a1, maxId, newMax);
            } else {
                if (cnt <= 0) cnt = 1;
                std::lock_guard<std::mutex> lk(g_conDbgMtx);
                g_conDbgReqs.push_back({ 1, 1, id, cnt, 0.0f });
                fprintf(g_conOut, "give request: id=%d x%d (next frame)\n", id, cnt);
            }
        } else if (!_stricmp(cmd, "hp") || !_stricmp(cmd, "food") || !_stricmp(cmd, "sat") ||
                   !_stricmp(cmd, "hurt") || !_stricmp(cmd, "exh") || !_stricmp(cmd, "sleepy")) {
            
            int kind = !_stricmp(cmd, "hp") ? 2 : !_stricmp(cmd, "food") ? 3 :
                       !_stricmp(cmd, "sat") ? 4 : !_stricmp(cmd, "hurt") ? 5 :
                       !_stricmp(cmd, "exh") ? 6 : 11;
            if (!a1[0]) {
                fprintf(g_conOut, "usage: %s <value> [petId]\n", cmd);
            } else {
                float val = (float)atof(a1);
                int petId = a2[0] ? atoi(a2) : 1;
                std::lock_guard<std::mutex> lk(g_conDbgMtx);
                g_conDbgReqs.push_back({ kind, petId, 0, 0, val });
                fprintf(g_conOut, "%s request: pet%d val=%.2f (next frame)\n", cmd, petId, (double)val);
            }
        } else if (!_stricmp(cmd, "craft")) {
            
            auto resolveItem = [](const char* s) -> int {
                if (!s || !*s) return -1;
                if ((s[0] >= '0' && s[0] <= '9') || s[0] == '-') return atoi(s);
                std::string nm = s;
                size_t cp = nm.find(':');
                if (cp != std::string::npos) nm = nm.substr(cp + 1);
                const mc::ItemProps* ip = mc::ItemByVanilla(nm.c_str());
                return ip ? ip->id : -1;
            };
            int item = resolveItem(a1);
            int cnt = a2[0] ? atoi(a2) : 1;
            int petId = a3[0] ? atoi(a3) : 1;
            if (item < 0 || !mc::ItemById(item)) {
                fprintf(g_conOut, "usage: craft <itemId|vanilla_name> [wantCount] [petId]\n");
            } else {
                if (cnt <= 0) cnt = 1;
                std::lock_guard<std::mutex> lk(g_conDbgMtx);
                g_conDbgReqs.push_back({ 7, petId, item, cnt, 0.0f });
                fprintf(g_conOut, "craft request: pet%d item=%d x%d (AI silent, next frame)\n",
                        petId, item, cnt);
            }
        } else if (!_stricmp(cmd, "furnace")) {
            
            auto resolveItem = [](const char* s) -> int {
                if (!s || !*s) return -1;
                if ((s[0] >= '0' && s[0] <= '9') || s[0] == '-') return atoi(s);
                std::string nm = s;
                size_t cp = nm.find(':');
                if (cp != std::string::npos) nm = nm.substr(cp + 1);
                const mc::ItemProps* ip = mc::ItemByVanilla(nm.c_str());
                return ip ? ip->id : -1;
            };
            if (!_stricmp(a1, "info")) {
                std::lock_guard<std::mutex> lk(g_conDbgMtx);
                g_conDbgReqs.push_back({ 10, 1, 0, 0, 0.0f });
                fprintf(g_conOut, "furnace info requested (next frame log)\n");
            } else if (!_stricmp(a1, "put")) {
                int slot = a2[0] ? atoi(a2) : -1;
                int item = resolveItem(a3);
                int cnt = a4[0] ? atoi(a4) : 1;
                int petId = a5[0] ? atoi(a5) : 1;
                if ((slot != 0 && slot != 1) || item < 0 || !mc::ItemById(item)) {
                    fprintf(g_conOut, "usage: furnace put <0 input|1 fuel> <itemId|name> [count] [petId]\n");
                } else {
                    if (cnt <= 0) cnt = 1;
                    std::lock_guard<std::mutex> lk(g_conDbgMtx);
                    g_conDbgReqs.push_back({ 8, petId, slot, item, (float)cnt });
                    fprintf(g_conOut, "furnace put request: pet%d slot=%d item=%d x%d (next frame)\n",
                            petId, slot, item, cnt);
                }
            } else if (!_stricmp(a1, "take")) {
                int slot = a2[0] ? atoi(a2) : -1;
                int petId = a3[0] ? atoi(a3) : 1;
                if (slot < 0 || slot > 2) {
                    fprintf(g_conOut, "usage: furnace take <0 input|1 fuel|2 result> [petId]\n");
                } else {
                    std::lock_guard<std::mutex> lk(g_conDbgMtx);
                    g_conDbgReqs.push_back({ 9, petId, slot, 0, 0.0f });
                    fprintf(g_conOut, "furnace take request: pet%d slot=%d (next frame)\n", petId, slot);
                }
            } else {
                fprintf(g_conOut, "usage: furnace <put 0|1 item [n] [pet] | take 0|1|2 [pet] | info>\n");
            }
        } else if (!_stricmp(cmd, "drop")) {
            
            int petId = a1[0] ? atoi(a1) : 1;
            int slot = 0;
            for (int i = 0; i < PET_MAX; ++i)
                if (g_pets[i].alive && g_pets[i].id == petId) { slot = i; break; }
            RequestPetDropSlot(slot);
            fprintf(g_conOut, "drop requested (pet%d main hand 1 item)\n", petId);
        } else if (!_stricmp(cmd, "sel")) {
            int s = atoi(a1);
            if (s < 0 || s > 8) fprintf(g_conOut, "bad slot %s\n", a1);
            else { g_pets[0].hotbarSel = s; fprintf(g_conOut, "sel = %d\n", s); }
        } else if (!_stricmp(cmd, "clear")) {
            InterlockedExchange(&g_conClearFg, 1);
            fprintf(g_conOut, "fg cleared next frame\n");
        } else if (!_stricmp(cmd, "clearbg")) {
            InterlockedExchange(&g_conClearBg, 1);
            fprintf(g_conOut, "bg cleared next frame\n");
        } else if (!_stricmp(cmd, "top")) {
            g_pinTop = atoi(a1) != 0;
            fprintf(g_conOut, "pinTop = %d\n", (int)g_pinTop);
        } else if (!_stricmp(cmd, "rbtn")) {
            g_rbtnGlobal = atoi(a1) != 0;
            fprintf(g_conOut, "rbtnGlobal = %d\n", (int)g_rbtnGlobal);
        } else if (!_stricmp(cmd, "grab")) {
            g_grabEnabled = atoi(a1) != 0;
            fprintf(g_conOut, "grab = %d\n", (int)g_grabEnabled);
        } else if (!_stricmp(cmd, "hitbox")) {
            g_showHitbox = atoi(a1) != 0;
            fprintf(g_conOut, "hitbox = %d\n", (int)g_showHitbox);
        } else if (!_stricmp(cmd, "verbose")) {
            InterlockedExchange(&g_logVerbose, atoi(a1) ? 1 : 0);
            fprintf(g_conOut, "verbose = %ld (debug lines %s)\n", g_logVerbose,
                    g_logVerbose ? "on" : "off");
        } else if (!_stricmp(cmd, "open")) {
            
            if (!a1[0]) { fprintf(g_conOut, "usage: open <app>\n"); }
            else {
                wchar_t w[256];
                MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 256);
                BrainMailSet("launch_app", w);
                fprintf(g_conOut, "queued: open %s\n", a1);
            }
        } else if (!_stricmp(cmd, "say")) {
            const char* msg = line + strlen(cmd);
            while (*msg == ' ' || *msg == '\t') ++msg;
            wchar_t w[256];
            MultiByteToWideChar(CP_UTF8, 0, msg, -1, w, 256);   
            BrainMailSet("say", w);
            fprintf(g_conOut, "queued: say\n");
        } else if (!_stricmp(cmd, "walk")) {
            
            if (!a1[0]) { fprintf(g_conOut, "usage: walk <screen-x>\n"); }
            else {
                wchar_t w[16];
                MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 16);
                BrainMailSet("walk", w);
                fprintf(g_conOut, "queued: walk %s\n", a1);
            }
        } else if (!_stricmp(cmd, "wave")) {
            BrainMailSet("wave", L"");
            fprintf(g_conOut, "queued: wave\n");
        } else if (!_stricmp(cmd, "look")) {
            
            if (!a1[0]) { fprintf(g_conOut, "usage: look <front|back|left|right|up|down|cursor>\n"); }
            else {
                wchar_t w[32];
                MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 32);
                BrainMailSet("look", w);
                fprintf(g_conOut, "queued: look %s\n", a1);
            }
        } else if (!_stricmp(cmd, "follow")) {
            
            wchar_t w[16];
            MultiByteToWideChar(CP_UTF8, 0, a1[0] ? a1 : "0", -1, w, 16);
            BrainMailSet("follow", w);
            fprintf(g_conOut, "queued: follow %ss\n", a1[0] ? a1 : "8");
        } else if (!_stricmp(cmd, "jump")) {
            BrainMailSet("jump", L"");
            fprintf(g_conOut, "queued: jump\n");
        } else if (!_stricmp(cmd, "dig")) {
            
            wchar_t w[32] = L"";
            if (a1[0]) MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 32);
            BrainMailSet("dig", w);
            fprintf(g_conOut, "queued: dig %s\n", a1[0] ? a1 : "(front)");
        } else if (!_stricmp(cmd, "place")) {
            
            wchar_t w[32] = L"";
            if (a1[0]) MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 32);
            BrainMailSet("place", w);
            fprintf(g_conOut, "queued: place %s\n", a1[0] ? a1 : "(front)");
        } else if (!_stricmp(cmd, "jump_on")) {
            
            if (!a1[0]) { fprintf(g_conOut, "usage: jump_on <col[,row]>\n"); }
            else {
                wchar_t w[32];
                MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 32);
                BrainMailSet("jump_on", w);
                fprintf(g_conOut, "queued: jump_on %s\n", a1);
            }
        } else if (!_stricmp(cmd, "dance")) {
            BrainMailSet("dance", L"");
            fprintf(g_conOut, "queued: dance\n");
        } else if (!_stricmp(cmd, "fallback")) {
            
            const char* p = line;
            while (*p && *p != ' ' && *p != '\t') ++p;       
            while (*p == ' ' || *p == '\t') ++p;             
            std::wstring w;
            if (*p) {
                int n = MultiByteToWideChar(CP_UTF8, 0, p, -1, nullptr, 0);
                w.resize((size_t)std::max(n, 1));
                MultiByteToWideChar(CP_UTF8, 0, p, -1, w.data(), n);
                if (!w.empty() && w.back() == L'\0') w.pop_back();
            }
            if (w.empty()) fprintf(g_conOut, "usage: fallback <任务描述>\n");
            else { BrainMailSet("fallback", w.c_str()); fprintf(g_conOut, "queued: fallback\n"); }
        } else if (!_stricmp(cmd, "type")) {
            
            const char* p = line;
            while (*p && *p != ' ' && *p != '\t') ++p;
            while (*p == ' ' || *p == '\t') ++p;
            std::wstring w;
            if (*p) {
                int n = MultiByteToWideChar(CP_UTF8, 0, p, -1, nullptr, 0);
                w.resize((size_t)std::max(n, 1));
                MultiByteToWideChar(CP_UTF8, 0, p, -1, w.data(), n);
                if (!w.empty() && w.back() == L'\0') w.pop_back();
            }
            if (w.empty()) fprintf(g_conOut, "usage: type <目标窗> <文本>\n");
            else { BrainMailSet("type", w.c_str()); fprintf(g_conOut, "queued: type\n"); }
        } else if (!_stricmp(cmd, "sleep")) {
            
            BrainMailSet("sleep", L"");
            fprintf(g_conOut, "queued: sleep\n");
        } else if (!_stricmp(cmd, "sit")) {
            
            wchar_t w[16];
            MultiByteToWideChar(CP_UTF8, 0, a1[0] ? a1 : "0", -1, w, 16);
            BrainMailSet("sit", w);
            fprintf(g_conOut, "queued: sit %ss\n", a1[0] ? a1 : "6");
        } else if (!_stricmp(cmd, "patrol")) {
            
            wchar_t w[16];
            MultiByteToWideChar(CP_UTF8, 0, a1[0] ? a1 : "0", -1, w, 16);
            BrainMailSet("patrol", w);
            fprintf(g_conOut, "queued: patrol %s\n", a1[0] ? a1 : "2");
        } else if (!_stricmp(cmd, "close_app") || !_stricmp(cmd, "max_app") || !_stricmp(cmd, "min_app")) {
            
            if (!a1[0]) { fprintf(g_conOut, "usage: %s <应用名>\n", cmd); }
            else {
                wchar_t w[128];
                MultiByteToWideChar(CP_UTF8, 0, a1, -1, w, 128);
                BrainMailSet(cmd, w);
                fprintf(g_conOut, "queued: %s %s\n", cmd, a1);
            }
        } else if (!_stricmp(cmd, "ai")) {
            
            int v = a1[0] ? atoi(a1) : (AutoBrainMode() ? 0 : 1);
            AutoBrainSetMode(v != 0);
            fprintf(g_conOut, "ai mode = %d\n", v ? 1 : 0);
        } else if (!_stricmp(cmd, "stop")) {
            BrainMailSet("stop", L"");
            fprintf(g_conOut, "brain cleared\n");
        } else if (!_stricmp(cmd, "quit") || !_stricmp(cmd, "exit")) {
            PostThreadMessageW(g_mainTid, WM_QUIT, 0, 0);
        } else {
            fprintf(g_conOut, "unknown '%s' (help for list)\n", cmd);
        }
        fflush(g_conOut);
    }
}

static void InitConsole() {
    if (!AllocConsole()) return;
    SetConsoleTitleW(L"WinCraft Console");
    SetConsoleOutputCP(CP_UTF8);
    FILE* f1 = nullptr, * f2 = nullptr;
    freopen_s(&f1, "CONOUT$", "w", stdout);
    freopen_s(&f2, "CONIN$", "r", stdin);
    g_conOut = stdout;
    std::thread(ConsoleThread).detach();
    Glog("[con] console attached\n");
}


static HHOOK g_mouseHook = nullptr;
static bool g_rbtnHook = false;   
static bool g_rbtnInvSwallow = false;   


static LRESULT CALLBACK PetWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    const bool isMain = (g_cur && g_cur->id == 1);   
    switch (msg) {
    case WM_NCHITTEST: {
        if (g_userMode) return HTTRANSPARENT;   
        RECT r;
        GetWindowRect(hwnd, &r);
        float mx = (float)(GET_X_LPARAM(lp) - r.left);
        float my = (float)(GET_Y_LPARAM(lp) - r.top);
        if (g_invOpen) {
            
            if (mx > g_invRect[0] && mx < g_invRect[2] &&
                my > g_invRect[1] && my < g_invRect[3]) return HTCLIENT;
            
            if (g_cur && (g_cur->uiKind != 0 || g_cur->gameMode == GameMode::Survival) &&
                !g_cur->inv.carried.isEmpty())
                return HTCLIENT;
        }
        return InEntityCanvas(mx, my) ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_LBUTTONDOWN: {
        if (g_invOpen) {   
            float mx = (float)(short)LOWORD(lp), my = (float)(short)HIWORD(lp);
            float hs = 0.5f * std::max(0.1f, g_p.pixelScale);   
            if (g_cur->uiKind != 0 || g_cur->gameMode == GameMode::Survival) {
                
                
                bool inPanel = mx > g_invRect[0] && mx < g_invRect[2] &&
                               my > g_invRect[1] && my < g_invRect[3];
                if (!inPanel) {
                    
                    if (!g_cur->inv.carried.isEmpty()) {
                        InvMenuClick(*g_cur, -999, 0, ContainerInput::Pickup);
                        return 0;
                    }
                } else {
                    float gx = (mx - g_cur->invPanelX) / hs;   
                    float gy = (my - g_cur->invPanelY) / hs;
                    InvMenuSlotPos pos[96];
                    int npos = InvMenuSlotPositions(*g_cur, pos, 96);
                    int hitSlot = -1;
                    for (int k = 0; k < npos; ++k) {
                        if (gx >= (float)pos[k].x - 1.0f && gx < (float)pos[k].x + 17.0f &&
                            gy >= (float)pos[k].y - 1.0f && gy < (float)pos[k].y + 17.0f) {
                            hitSlot = pos[k].menuSlot;
                            break;
                        }
                    }
                    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    if (hitSlot >= 0) {
                        if (shift) InvMenuClick(*g_cur, hitSlot, 0, ContainerInput::QuickMove);
                        else       InvMenuClick(*g_cur, hitSlot, 0, ContainerInput::Pickup);
                    }
                    return 0;   
                }
            } else {
            
            
            
            
            if (mx > g_invRect[0] && mx < g_invRect[2] &&
                my > g_invRect[1] && my < g_invRect[3]) {
                for (int t = 0; t < 2; ++t) {
                    const float* r = g_invTabRects[t];
                    if (mx > r[0] && mx < r[2] && my > r[1] && my < r[3]) {
                        g_invTab = t;
                        g_invScroll[t] = 0;   
                        return 0;
                    }
                }
                for (int t = 2; t < 6; ++t) {
                    const float* rb = g_invBotRects[t];
                    if (mx > rb[0] && mx < rb[2] && my > rb[1] && my < rb[3]) {
                        g_invTab = t;
                        g_invScroll[t] = 0;
                        return 0;
                    }
                }
                
                if (mx > g_invHbRect[0] && mx < g_invHbRect[2] &&
                    my > g_invHbRect[1] && my < g_invHbRect[3]) {
                    int i = (int)((mx - g_invHbRect[0]) / (18.0f * hs));
                    if (i >= 0 && i < 9) {
                        g_hotbarSel = i;
                        
                        std::swap(g_cur->inv.slots[i], g_cur->inv.carried);
                    }
                    return 0;
                }
                
                if (mx > g_invMainRect[0] && mx < g_invMainRect[2] &&
                    my > g_invMainRect[1] && my < g_invMainRect[3]) {
                    int i = (int)((mx - g_invMainRect[0]) / (18.0f * hs));
                    int j = (int)((my - g_invMainRect[1]) / (18.0f * hs));
                    int items[160];
                    int nItems = TabItems(g_invTab, items, 160);
                    int k = (g_invScroll[g_invTab] + j) * 9 + i;
                    int id = (k < nItems) ? items[k] : -1;
                    if (id >= 0) {   
                        g_cur->inv.carried = MakeItemStack(id, 1);
                    } else if (!g_cur->inv.carried.isEmpty()) { g_cur->inv.carried.clear(); }   
                    return 0;
                }
                return 0;   
            }
            }   
        }
        if (!g_grabEnabled) return 0;   
        SetCapture(hwnd);
        g_pendDown = true;
        g_grabbing = false;
        g_guardSkipWinUntil = GetTickCount64() + 800;
        g_downCX = (float)GET_X_LPARAM(lp);
        g_downCY = (float)GET_Y_LPARAM(lp);
        g_mhN = 0;
        return 0;
    }
    case WM_MOUSEMOVE: {
        
        g_mouseCX = (float)(short)LOWORD(lp);
        g_mouseCY = (float)(short)HIWORD(lp);
        if (g_pendDown || g_grabbing) {
            
            g_guardSkipWinUntil = GetTickCount64() + 800;
        }
        if (g_pendDown && !g_grabbing) {
            float dx = (float)GET_X_LPARAM(lp) - g_downCX;
            float dy = (float)GET_Y_LPARAM(lp) - g_downCY;
            if (dx * dx + dy * dy > 36.0f) {          
                g_grabbing = true;
                g_p.grabbed = true;
                g_guardSkipWinUntil = GetTickCount64() + 800;
                if (g_p.layer == 1 || g_p.layer == 2 || g_p.layer == 3) { 
                    g_p.layer = 0;                      
                    g_p.layerHwnd = nullptr;
                    g_p.hangTime = 0;
                    g_p.onGround = false;
                    
                    
                    float gy, g0, g1;
                    QueryGroundApplied(gy, g0, g1);
                    g_p.SetGround(gy, g0, g1);
                }
                g_pendDown = false;
                POINT mp;
                GetCursorPos(&mp);
                Glog("[grab] enter layer=%d groundY=%.1f onGround=%d y=%.1f\n",
                     g_p.layer, g_p.groundY, (int)g_p.onGround, g_p.y);
                g_grabDX = g_p.x - mp.x;
                g_grabDY = g_p.y - mp.y;
            }
        }
        return 0;
    }
    case WM_RBUTTONDOWN: {
        
        if (g_invOpen && (g_cur->uiKind != 0 || g_cur->gameMode == GameMode::Survival)) {
            float mx = (float)(short)LOWORD(lp), my = (float)(short)HIWORD(lp);
            float hs = 0.5f * std::max(0.1f, g_p.pixelScale);
            bool inPanel = mx > g_invRect[0] && mx < g_invRect[2] &&
                           my > g_invRect[1] && my < g_invRect[3];
            if (!inPanel) {
                if (!g_cur->inv.carried.isEmpty())
                    InvMenuClick(*g_cur, -999, 1, ContainerInput::Pickup);
                return 0;
            }
            float gx = (mx - g_cur->invPanelX) / hs, gy = (my - g_cur->invPanelY) / hs;
            InvMenuSlotPos pos[96];
            int npos = InvMenuSlotPositions(*g_cur, pos, 96);
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            for (int k = 0; k < npos; ++k) {
                if (gx >= (float)pos[k].x - 1.0f && gx < (float)pos[k].x + 17.0f &&
                    gy >= (float)pos[k].y - 1.0f && gy < (float)pos[k].y + 17.0f) {
                    InvMenuClick(*g_cur, pos[k].menuSlot, 1,
                                 shift ? ContainerInput::QuickMove : ContainerInput::Pickup);
                    break;
                }
            }
            return 0;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {   
        if (!g_invOpen) return 0;   
        if (g_cur->uiKind != 0) return 0;   
        if (g_cur->gameMode != GameMode::Creative) return 0;   
        POINT cp{ (short)LOWORD(lp), (short)HIWORD(lp) };   
        ScreenToClient(hwnd, &cp);
        float mx = (float)cp.x, my = (float)cp.y;
        if (mx < g_invRect[0] || mx > g_invRect[2] || my < g_invRect[1] || my > g_invRect[3]) return 0;
        float hs = 0.5f * std::max(0.1f, g_p.pixelScale);
        int rows = 5;   
        int items[160]; int nItems = TabItems(g_invTab, items, 160);
        int maxScroll = std::max(0, (nItems + 8) / 9 - rows);
        g_invScroll[g_invTab] -= GET_WHEEL_DELTA_WPARAM(wp) / 120;   
        g_invScroll[g_invTab] = std::max(0, std::min(maxScroll, g_invScroll[g_invTab]));
        return 0;
    }
    case WM_LBUTTONUP: {
        g_guardSkipWinUntil = GetTickCount64() + 800;
        if (g_grabbing) {   
            
            
            float vx = 0.0f, vy = 0.0f;
            if (g_mhN >= 2) {
                const MSample& a = g_mh[0];
                const MSample& b = g_mh[g_mhN - 1];
                float dt = b.t - a.t;
                if (dt > 0.02f) {
                    vx = (b.x - a.x) / dt;
                    vy = (b.y - a.y) / dt;
                }
            }
            float sp = std::sqrt(vx * vx + vy * vy);
            const float MAXV = 2400.0f;
            if (sp > MAXV) { vx *= MAXV / sp; vy *= MAXV / sp; }
            g_p.Throw(vx, vy);   
            g_grabbing = false;
            ReleaseCapture();
            return 0;
        }
        ReleaseCapture();
        
        float mx = (float)GET_X_LPARAM(lp);
        float my = (float)GET_Y_LPARAM(lp);
        g_pendDown = false;
        if (InEntityCanvas(mx, my)) g_p.Swing();   
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_guardSkipWinUntil = GetTickCount64() + 800;
        
        
        if (lp != 0) {
            Glog("[capture] lost to %p while grabbing=%d layer=%d\n",
                 (void*)lp, (int)g_grabbing, g_p.layer);
            g_pendDown = false;
            if (g_grabbing) { g_grabbing = false; g_p.grabbed = false; }
        }
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:   
    case WM_DPICHANGED:
        return 0;
    case WM_DESTROY:
        Glog("[life] WM_DESTROY hwnd=%p id=%d tid=%lu\n", (void*)hwnd, g_cur ? g_cur->id : 0, (unsigned long)GetCurrentThreadId());   
        if (!isMain) return 0;   
        if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Pet* pt = (Pet*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!pt || !pt->alive || pt->hwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    Pet* prev = g_cur;
    g_cur = pt;
    LRESULT r = PetWndProc(hwnd, msg, wp, lp);
    g_cur = prev;
    return r;
}




static bool AddPetRuntime(Pet& pt) {   
    const int slot = PetSlot(&pt);
    HWND h = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        L"PET_WINDOW", L"WinCraft", WS_POPUP,
        0, 0, (int)pt.cw, (int)pt.ch, nullptr, nullptr, g_hInst, nullptr);
    if (!h) { Glog("[pet] summon create window fail err=%lu\n", GetLastError()); return false; }
    pt.hwnd = h;
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&pt);
    pt.r = std::make_unique<Renderer>();
    if (!pt.r->Init(h, 8, 8)) {
        pt.hwnd = nullptr;
        pt.alive = false;
        pt.r.reset();
        DestroyWindow(h);
        return false;
    }
    pt.r->SetMcRoot(g_mcPath);
    pt.r->LoadFontFromMc();
    pt.r->LoadBlockTextures();
    pt.r->SetSkin(pt.skin);
    pt.r->SetCape(pt.skin);
    pt.r->SetCapeOF(pt.skin);
    EnsureModel();
    EnsureCapeModel();
    pt.r->BuildNametag(pt.name, 3.2f * g_scale * pt.tagScale);
    pt.r->BuildShadow();
    pt.cw = 128; pt.ch = 160;
    ComputeCanvas();
    pt.r->SetCanvasSize(pt.cw, pt.ch);
    pt.sizeDirty = false;
    
    float lt[3] = { 1.0f, 1.0f, 1.0f };
    CellLightRGB(pt.p.x, pt.p.y, 0, lt);
    pt.r->BeginFrame();
    PushEntity(pt.p.GetPose(), 0, 0, lt[0], lt[1], lt[2], false);
    pt.r->EndFrame();
    
    int wx = (int)std::floor(pt.p.x - pt.cw * 0.5f);
    int wy = (int)std::floor(pt.p.y - (pt.ch - 6.0f));
    pt.lastWx = wx; pt.lastWy = wy;
    pt.bandSync = -1;
    SetWindowPos(h, HWND_TOPMOST, wx, wy, (int)pt.cw, (int)pt.ch, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    
    if (g_worldReady) {
        g_wr.SetSkinSlot(slot, pt.skin);
        g_wr.SetCapeSlot(slot, pt.skin);
        g_wr.SetCapeOFSlot(slot, pt.skin);
    }
    if (g_viewReady) {
        g_vr.SetSkinSlot(slot, pt.skin);
        g_vr.SetCapeSlot(slot, pt.skin);
        g_vr.SetCapeOFSlot(slot, pt.skin);
    }
    StartSkinFetchFor(slot, pt.name);
    return true;
}

static bool SummonPet(int wantId) {
    if (!g_running || !g_mcReady) { Glog("[pet] summon refused: mc not ready\n"); return false; }
    int slot = -1;
    for (int i = 1; i < PET_MAX; ++i) if (!g_pets[i].alive) { slot = i; break; }
    if (slot < 0) { Glog("[pet] summon fail: full\n"); return false; }
    int id = (wantId >= 2 && wantId <= PET_MAX) ? wantId : 0;
    if (id == 0) { for (int k = 2; k <= PET_MAX; ++k) if (!PetById(k)) { id = k; break; } }
    if (id <= 0 || PetById(id)) { Glog("[pet] summon fail: id=%d in use\n", id); return false; }
    
    {
        wchar_t cfgName[128]{};
        GetPrivateProfileStringW(L"pet", L"name", L"", cfgName, 128, petcfg::ConfigPath(id).c_str());
        if (!cfgName[0]) {
            petcfg::SetActive(id, false);   
            Glog("[pet] summon refused: id=%d has no MC ID\n", id);
            return false;
        }
    }
    Pet& pt = g_pets[slot];
    Pet* prev = g_cur;
    g_cur = &pt;
    pt.id = id;
    pt.alive = true;
    pt.p = Player{};
    pt.brain.clear();
    pt.name.clear();   
    pt.sayText.clear(); pt.sayT = 0; pt.sayDur = 0; pt.saySeq = 0;
    pt.sayTarget = 0; pt.sayDepth = 0; pt.sayNextDepth = 0;
    pt.socialCooldown = 0.0f; pt.heardMsgs.clear(); pt.socialLog.clear();
    
    pt.approachCooldown = 0.0f; pt.approachTarget = 0; pt.approachDelay = 0.0f;
    pt.approachFaceDur = 3.0f; pt.approachFollowDur = 0.0f; pt.approachRel = 0;
    pt.gazeT = 0.0f; pt.gazeId = 0;
    pt.waveT = 0.0f; pt.waveNext = 0.0f; pt.hopCooldown = 0.0f;
    pt.emoteText.clear(); pt.emoteT = 0.0f; pt.emoteDur = 0.0f; pt.emoteSeq = 0;
    
    pt.socialNeed = 0.0f; pt.socialNeedCooldown = 0.0f;
    pt.lastEventSeq = g_petEventSeq; pt.eventReactCooldown = 0.0f; pt.eventSayCooldown = 0.0f;
    pt.gazeWorld = false; pt.gazeWX = pt.gazeWY = pt.gazeWZ = 0.0f;
    pt.placeSeq = 0; pt.lastPlaceCol = pt.lastPlaceRow = pt.lastPlaceDeep = 0; pt.lastPlaceId = -1;
    for (int k = 0; k <= PET_MAX; ++k) { pt.relScore[k] = 0; pt.pairGainCooldown[k] = 0.0f; }
    g_speechCache[slot] = SpeechSlotCache{};   
    for (int k = 0; k < PET_MAX; ++k) pt.heardSaySeq[k] = 0;
    g_mail[slot].clear();               
    pt.prevY = 0; pt.lastWx = INT_MIN; pt.lastWy = INT_MIN;
    pt.sizeDirty = true; pt.bandSync = -1; pt.aiManual = false; pt.modelKey = -1;
    pt.showCape = true; pt.capeOF = true; pt.tagScale = 1.0f;
    pt.showHitbox = false; pt.grabEnabled = true; pt.pinTop = false; pt.rbtnGlobal = false;
    pt.capeMesh = PartMesh{};
    
    if (!petcfg::PetConfigExists(id)) petcfg::WriteDefaultPetConfig(id, pt.name, true);
    else petcfg::SetActive(id, true);
    LoadPetConfig();                   
    PetRelLoad(pt);                    
    PetSocialLoad(pt);                 
    AutoBrainLoadPet(id);              
    SetSkinMcRoot(g_mcPath);           
    pt.skin = MakeDefaultSkin();       
    
    pt.p.pixelScale = g_scale;
    pt.p.manual = false;
    pt.p.aiHold = false;
    
    pt.userManual = false;
    pt.gameMode = GameMode::Creative;   
    pt.surv = survival::State{};        
    pt.hotbarSel = 0;
    pt.inv.clearAll();                  
    pt.invOpen = false;
    pt.aiUiOpen = false;
    pt.uiKind = 0;
    pt.uiFurnaceBand = 0; pt.uiFurnaceCol = 0; pt.uiFurnaceRow = 0;
    pt.uiChestBand = 0; pt.uiChestCol = 0; pt.uiChestRow = 0;
    pt.hotbarA = 0.0f;
    pt.invTab = 0;
    for (int k = 0; k < 6; ++k) pt.invScroll[k] = 0;
    float gy, g0, g1;
    QueryGroundApplied(gy, g0, g1);
    pt.p.SetGround(gy, g0, g1);
    pt.p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
    float bx = g_pets[0].p.x + 120.0f * (id - 1);
    bx = std::clamp(bx, g0 + 40.0f, g1 - 40.0f);
    if (g_workRC.right > g_workRC.left)   
        bx = std::clamp(bx, (float)g_workRC.left + 14.0f, (float)g_workRC.right - 14.0f);
    pt.p.Teleport(bx, gy);
    pt.p.layer = 0; pt.p.topLayer = true; pt.p.layerHwnd = nullptr;
    if (!AddPetRuntime(pt)) {
        pt.alive = false;
        pt.r.reset();
        g_cur = prev;
        return false;
    }
    g_cur = prev;
    RecountPets();
    Glog("[pet] summon id=%d slot=%d name=%ls\n", id, slot, pt.name.c_str());
    return true;
}



namespace survival {
void Respawn(Pet& pt) {
    State& s = pt.surv;
    Reset(s);
    pt.p.ResetFallState();
    pt.p.sleeping = false;
    pt.brain.clear();
    pt.p.manualIn = ManualInput{};
    pt.p.vx = pt.p.vy = pt.p.vz = 0.0f;
    pt.pendDown = false;
    pt.grabbing = false;
    float gy, g0, g1;
    QueryGroundApplied(gy, g0, g1);
    pt.p.SetGround(gy, g0, g1);
    pt.p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
    float bx = (g0 + g1) * 0.5f + 40.0f * (float)(pt.id - 1);
    if (g1 - 40.0f >= g0 + 40.0f) bx = std::clamp(bx, g0 + 40.0f, g1 - 40.0f);
    if (g_workRC.right > g_workRC.left)
        bx = std::clamp(bx, (float)g_workRC.left + 14.0f, (float)g_workRC.right - 14.0f);
    pt.p.Teleport(bx, gy);
    pt.p.layer = 0; pt.p.topLayer = true; pt.p.layerHwnd = nullptr;
    pt.p.z = 0.5f; pt.p.sillHost = nullptr; pt.p.depthHost = nullptr;
    Glog("[surv] pet%d respawn at x=%.1f hp=%.1f food=%d\n", pt.id, (double)bx,
         (double)s.health, s.food);
}
}   

static bool DespawnPet(int id) {
    if (id < 2) return false;
    Pet* pt = PetById(id);
    if (!pt) return false;
    int slot = (int)(pt - g_pets);
    if (g_ctrlSlot == slot) DisableUserManualIf(slot);   
    Pet* prev = g_cur;
    g_cur = pt;
    pt->brain.clear();
    pt->userManual = false;
    if (pt->invOpen && pt->uiKind == 3) chest::CloseAt(pt->uiChestBand, pt->uiChestCol, pt->uiChestRow);
    pt->invOpen = false;
    pt->aiUiOpen = false;
    pt->uiKind = 0;
    pt->uiFurnaceBand = pt->uiFurnaceCol = pt->uiFurnaceRow = 0;
    pt->uiChestBand = pt->uiChestCol = pt->uiChestRow = 0;
    pt->inv.clearAll();   

    AutoBrainStopPet(id);              
    petcfg::SetActive(id, false);      
    if (pt->hwnd) {
        HWND h = pt->hwnd;
        pt->hwnd = nullptr;
        pt->alive = false;
        DestroyWindow(h);              
    }
    pt->alive = false;
    pt->r.reset();
    g_cur = prev;
    RecountPets();
    Glog("[pet] despawn id=%d\n", id);
    return true;
}









static std::vector<std::string> SnapSplit(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t p = 0;
    while (true) {
        size_t e = s.find(sep, p);
        if (e == std::string::npos) { out.push_back(s.substr(p)); break; }
        out.push_back(s.substr(p, e - p));
        p = e + 1;
    }
    return out;
}
static int SnapI(const std::string& s) { return atoi(s.c_str()); }
static float SnapF(const std::string& s) { return (float)atof(s.c_str()); }
static std::string HexWide(const std::wstring& w) {
    static const char* h = "0123456789abcdef";
    std::string out;
    out.reserve(w.size() * 4);
    for (wchar_t ch : w) {
        unsigned v = (unsigned)(ch & 0xFFFF);
        out.push_back(h[(v >> 12) & 15]); out.push_back(h[(v >> 8) & 15]);
        out.push_back(h[(v >> 4) & 15]); out.push_back(h[v & 15]);
    }
    return out;
}
static std::wstring UnhexWide(const std::string& s) {
    auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    std::wstring out;
    for (size_t i = 0; i + 3 < s.size(); i += 4) {
        unsigned v = (unsigned)((hv(s[i]) << 12) | (hv(s[i + 1]) << 8) | (hv(s[i + 2]) << 4) | hv(s[i + 3]));
        out.push_back((wchar_t)v);
    }
    return out;
}
static std::wstring SnapPath() {
    return petcfg::AppDataWinCraft() + L"\\session.sav";
}

static bool SaveSessionSnapshot() {
    std::string out;
    out.reserve(65536);
    out += "SS2|2\n";   
    char buf[1024];
    snprintf(buf, sizeof(buf), "meta|%.3f|%.3f|%.4f\n", (double)g_worldOx, (double)g_worldGround, (double)g_scale);
    out += buf;
    
    for (const auto& kv : g_world) {
        int col = (int)(kv.first >> 32);
        int row = (int)(unsigned int)(kv.first & 0xffffffffULL);
        snprintf(buf, sizeof(buf), "fg|%d|%d|%d\n", col, row, kv.second);
        out += buf;
    }
    for (const auto& kv : g_worldBg) {
        int col = (int)(kv.first >> 32);
        int row = (int)(unsigned int)(kv.first & 0xffffffffULL);
        snprintf(buf, sizeof(buf), "bg|%d|%d|%d\n", col, row, kv.second);
        out += buf;
    }
    
    for (int i = 0; i < PET_MAX; ++i) {
        const Pet& sp = g_pets[i];
        if (!sp.alive) continue;
        const Player& p = sp.p;
        snprintf(buf, sizeof(buf),
                 "pet|%d|%.3f|%.3f|%.4f|%.4f|%.4f|%.4f|%d|%d|%d|%d|%d|%d|%.5f|%.5f|%u\n",
                 sp.id, (double)p.x, (double)p.y, (double)p.z, (double)p.vx, (double)p.vy, (double)p.vz,
                 p.facing, p.layer, p.onGround ? 1 : 0, p.sleeping ? 1 : 0,
                 p.SneakingDbg() ? 1 : 0, p.RidingDbg() ? 1 : 0,
                 (double)p.BodyYawDbg(), (double)p.HeadYawDbg(), sp.saySeq);
        out += buf;
        
        
        
        std::string invLine = "inv|" + std::to_string(sp.id) + "|" + std::to_string(sp.hotbarSel) + "|" +
                              std::to_string(sp.inv.carried.item) + "|" + std::to_string(sp.inv.carried.count);
        for (int k = 0; k < 36; ++k)
            invLine += "|" + std::to_string(sp.inv.slots[k].item) + "," +
                       std::to_string(sp.inv.slots[k].count) + "," + std::to_string(sp.inv.slots[k].damage);
        for (int k = 0; k < 4; ++k)
            invLine += "|" + std::to_string(sp.inv.craft[k].item) + "," +
                       std::to_string(sp.inv.craft[k].count) + "," + std::to_string(sp.inv.craft[k].damage);
        invLine += "|" + std::to_string(sp.inv.carried.damage);
        invLine += "\n";
        out += invLine;
        
        std::string c3Line = "c3|" + std::to_string(sp.id);
        for (int k = 0; k < 9; ++k)
            c3Line += "|" + std::to_string(sp.inv.craft3[k].item) + "," +
                      std::to_string(sp.inv.craft3[k].count) + "," + std::to_string(sp.inv.craft3[k].damage);
        c3Line += "\n";
        out += c3Line;
        
        snprintf(buf, sizeof(buf), "gm|%d|%d\n", sp.id,
                 sp.gameMode == GameMode::Survival ? 1 : 0);
        out += buf;
        
        
        snprintf(buf, sizeof(buf), "sv|%d|%.3f|%d|%.3f|%.3f|%.3f|%d|%d|%.3f\n", sp.id,
                 (double)sp.surv.health, sp.surv.food, (double)sp.surv.saturation,
                 (double)sp.surv.exhaustion, (double)sp.p.fallDistance,
                 sp.surv.dead ? 1 : 0, sp.surv.deathTicks, (double)sp.surv.sleepiness);
        out += buf;
        snprintf(buf, sizeof(buf), "soc|%d|%.3f|%.3f|%.3f|%.3f\n", sp.id,
                 (double)sp.socialNeed, (double)sp.socialNeedCooldown,
                 (double)sp.socialCooldown, (double)sp.approachCooldown);
        out += buf;
        for (const auto& m : sp.socialLog) {
            snprintf(buf, sizeof(buf), "slog|%d|%d|", sp.id, m.fromId);
            out += buf;
            out += HexWide(m.fromName);
            out += "|";
            snprintf(buf, sizeof(buf), "%.2f|", (double)m.age);
            out += buf;
            out += HexWide(m.text);
            out += "\n";
        }
    }
    
    for (const auto& m : g_mobs) {
        snprintf(buf, sizeof(buf),
                 "mob|%d,%.3f,%.3f,%.4f,%.4f,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%d,%d,%d,%.3f,%.3f,%.5f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f\n",
                 m.type, (double)m.x, (double)m.y, (double)m.vx, (double)m.vy, m.dir,
                 m.onGround ? 1 : 0, m.fgLayer ? 1 : 0, (double)m.yaw, (double)m.headYaw,
                 (double)m.headYawTgt, (double)m.headRx, (double)m.headRxTgt, (double)m.age,
                 (double)m.groundY, m.walking ? 1 : 0, (double)m.wanderT, (double)m.targetX,
                 (double)m.walkT, (double)m.panicT, m.panicDir, (double)m.swell, m.swellDir,
                 m.aggressive ? 1 : 0, m.hasTarget ? 1 : 0, (double)m.attackCd, (double)m.attackT,
                 (double)m.flap, (double)m.flapSpeed, (double)m.flapping, (double)m.ambientT,
                 (double)m.hurtT, (double)m.lookT, m.lookPlayer ? 1 : 0,
                 (double)m.health, (double)m.invulnT, (double)m.deathT);
        out += buf;
    }
    
    for (const auto& a : g_arrows) {
        int ownerId = (a.ownerPet >= 0 && a.ownerPet < PET_MAX && g_pets[a.ownerPet].alive)
                          ? g_pets[a.ownerPet].id : 0;
        snprintf(buf, sizeof(buf),
                 "arrow|%.3f,%.3f,%.3f,%.3f,%.5f,%.3f,%d,%d,%d,%d,%d,%.3f,%.3f,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                 (double)a.x, (double)a.y, (double)a.vx, (double)a.vy, (double)a.ang, (double)a.stuck,
                 a.bg ? 1 : 0, a.crit ? 1 : 0, a.trident ? 1 : 0, a.dealtDamage ? 1 : 0, ownerId,
                 (double)a.inGroundT, (double)a.lifeT, a.stuckOnBlock ? 1 : 0, a.stuckCol, a.stuckRow,
                 (double)a.depth, (double)a.dvel, (double)a.dEnd, (double)a.axisS, (double)a.shakeT);
        out += buf;
    }
    
    
    for (const auto& kv : furnace::All()) {
        int band, col, row;
        furnace::DecodeKey(kv.first, band, col, row);
        out += sessioncodec::EncodeFurnaceRow(band, col, row, kv.second);
    }
    
    {
        std::vector<std::string> chLines;
        chest::SaveRows(chLines);
        for (const auto& l : chLines) { out += l; out += "\n"; }
    }
    
    std::vector<std::string> drops;
    ItemEntsSaveLines(drops);
    for (const auto& d : drops) {
        out += "drop|";
        out += d;
        out += "\n";
    }
    
    {
        std::vector<std::string> fbLines;
        falling::SaveLines(fbLines);
        for (const auto& l : fbLines) out += l;
    }
    std::wstring finalPath = SnapPath();
    std::wstring tmpPath = finalPath + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmpPath.c_str(), L"wb") != 0 || !f) {
        Glog("[session] save failed: cannot open temp\n");
        return false;
    }
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    if (!MoveFileExW(tmpPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        Glog("[session] save failed: MoveFileEx err=%lu\n", GetLastError());
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    Glog("[session] saved bytes=%zu fg=%zu bg=%zu mobs=%zu arrows=%zu drops=%zu furnaces=%zu\n",
         out.size(), g_world.size(), g_worldBg.size(), g_mobs.size(), g_arrows.size(), drops.size(),
         furnace::All().size());
    return true;
}

static bool LoadSessionSnapshot() {
    std::wstring path = SnapPath();
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) {
        Glog("[session] load skipped: no session.sav\n");
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(f); return false; }
    std::string data;
    data.resize((size_t)sz);
    size_t rd = fread(data.data(), 1, (size_t)sz, f);
    fclose(f);
    data.resize(rd);
    
    const bool isSS2 = data.compare(0, 4, "SS2|") == 0;
    if (!isSS2 && data.compare(0, 4, "SS1|") != 0) {
        Glog("[session] load failed: bad header\n");
        return false;
    }
    if (g_userMode && g_uContKind != 0) UserCloseContainer();   
    bool savedAlive[PET_MAX + 1] = {};
    std::vector<std::string> fgLines, bgLines, mobLines, arrowLines, dropLines, petLines, invLines, c3Lines, fnLines, fbLines, socLines, slogLines, gmLines, svLines, chLines;
    float metaOx = g_worldOx, metaGround = g_worldGround;
    bool haveMeta = false;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t e = data.find('\n', pos);
        std::string line = data.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = (e == std::string::npos) ? data.size() : e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.compare(0, 5, "meta|") == 0) {
            auto t = SnapSplit(line, '|');
            if (t.size() >= 4) { metaOx = SnapF(t[1]); metaGround = SnapF(t[2]); haveMeta = true; }
        } else if (line.compare(0, 3, "fg|") == 0) fgLines.push_back(line);
        else if (line.compare(0, 3, "bg|") == 0) bgLines.push_back(line);
        else if (line.compare(0, 4, "mob|") == 0) mobLines.push_back(line.substr(4));
        else if (line.compare(0, 6, "arrow|") == 0) arrowLines.push_back(line.substr(6));
        else if (line.compare(0, 5, "drop|") == 0) dropLines.push_back(line.substr(5));
        else if (line.compare(0, 4, "pet|") == 0) {
            auto t = SnapSplit(line, '|');
            if (t.size() >= 3) { int id = SnapI(t[1]); if (id >= 1 && id <= PET_MAX) savedAlive[id] = true; }
            petLines.push_back(line);
        } else if (line.compare(0, 4, "inv|") == 0) invLines.push_back(line);
        else if (line.compare(0, 3, "c3|") == 0) c3Lines.push_back(line);
        else if (line.compare(0, 3, "fn|") == 0) fnLines.push_back(line);
        else if (line.compare(0, 3, "ch|") == 0) chLines.push_back(line);
        else if (line.compare(0, 3, "fb|") == 0 || line.compare(0, 3, "ta|") == 0) fbLines.push_back(line);
        else if (line.compare(0, 4, "soc|") == 0) socLines.push_back(line);
        else if (line.compare(0, 5, "slog|") == 0) slogLines.push_back(line);
        else if (line.compare(0, 3, "gm|") == 0) gmLines.push_back(line);
        else if (line.compare(0, 3, "sv|") == 0) svLines.push_back(line);
    }
    savedAlive[1] = true;
    
    if (g_mcReady) {
        for (int id = 2; id <= PET_MAX; ++id) {
            if (savedAlive[id] && !PetById(id)) SummonPet(id);
            else if (!savedAlive[id] && PetById(id)) DespawnPet(id);
        }
    }
    
    g_world.clear();
    g_worldBg.clear();
    for (const auto& l : fgLines) {
        auto t = SnapSplit(l, '|');
        if (t.size() >= 4) g_world[CellKey(SnapI(t[1]), SnapI(t[2]))] = SnapI(t[3]);
    }
    for (const auto& l : bgLines) {
        auto t = SnapSplit(l, '|');
        if (t.size() >= 4) g_worldBg[CellKey(SnapI(t[1]), SnapI(t[2]))] = SnapI(t[3]);
    }
    if (haveMeta) { g_worldOx = metaOx; g_worldGround = metaGround; }
    g_worldInit = true;
    
    furnace::ResetAll();
    chest::ResetAll();
    for (const auto& l : fnLines) {
        furnace::State fs;
        int band = 0, col = 0, row = 0;
        if (!sessioncodec::DecodeFurnaceRow(l, fs, band, col, row)) continue;
        furnace::GetOrCreate(band, col, row) = fs;
    }
    furnace::EnsureAll();
    
    for (const auto& l : chLines) chest::LoadRow(l);
    chest::EnsureAll();
    
    falling::ResetAll();
    falling::LoadLines(fbLines);
    MarkLightDirty();
    
    g_mobs.clear();
    for (const auto& b : mobLines) {
        auto f = SnapSplit(b, ',');
        if (f.size() < 34) continue;
        Mob m;
        m.type = SnapI(f[0]); m.x = SnapF(f[1]); m.y = SnapF(f[2]); m.vx = SnapF(f[3]); m.vy = SnapF(f[4]);
        m.dir = SnapI(f[5]); m.onGround = SnapI(f[6]) != 0; m.fgLayer = SnapI(f[7]) != 0;
        m.yaw = SnapF(f[8]); m.headYaw = SnapF(f[9]); m.headYawTgt = SnapF(f[10]);
        m.headRx = SnapF(f[11]); m.headRxTgt = SnapF(f[12]); m.age = SnapF(f[13]); m.groundY = SnapF(f[14]);
        m.walking = SnapI(f[15]) != 0; m.wanderT = SnapF(f[16]); m.targetX = SnapF(f[17]);
        m.walkT = SnapF(f[18]); m.panicT = SnapF(f[19]); m.panicDir = SnapI(f[20]);
        m.swell = SnapF(f[21]); m.swellDir = SnapI(f[22]); m.aggressive = SnapI(f[23]) != 0;
        m.hasTarget = SnapI(f[24]) != 0; m.attackCd = SnapF(f[25]); m.attackT = SnapF(f[26]);
        m.flap = SnapF(f[27]); m.flapSpeed = SnapF(f[28]); m.flapping = SnapF(f[29]);
        m.ambientT = SnapF(f[30]); m.hurtT = SnapF(f[31]); m.lookT = SnapF(f[32]);
        m.lookPlayer = SnapI(f[33]) != 0;
        
        if (m.type < 0 || m.type >= N_MOB_DEF) continue;
        const float maxHp = MobMaxHealth(m.type);
        m.health = (f.size() >= 35) ? SnapF(f[34]) : maxHp;
        m.invulnT = (f.size() >= 36) ? std::max(0.0f, SnapF(f[35])) : 0.0f;
        m.deathT = (f.size() >= 37) ? std::max(0.0f, SnapF(f[36])) : 0.0f;
        m.health = std::clamp(m.health, 0.0f, maxHp);
        if (m.health <= 0.0f && m.deathT <= 0.0f) m.health = maxHp;
        m.lastDamage = 0.0f;
        g_mobs.push_back(m);
    }
    
    g_arrows.clear();
    g_bowCharge = -1.0f;
    g_trCharge = -1.0f;
    for (const auto& b : arrowLines) {
        auto f = SnapSplit(b, ',');
        if (f.size() < 21) continue;
        Arrow a{};
        a.x = SnapF(f[0]); a.y = SnapF(f[1]); a.vx = SnapF(f[2]); a.vy = SnapF(f[3]); a.ang = SnapF(f[4]);
        a.stuck = SnapF(f[5]); a.bg = SnapI(f[6]) != 0; a.crit = SnapI(f[7]) != 0;
        a.trident = SnapI(f[8]) != 0; a.dealtDamage = SnapI(f[9]) != 0;
        int ownerId = SnapI(f[10]);
        a.ownerPet = -1;
        if (ownerId > 0)
            for (int i = 0; i < PET_MAX; ++i)
                if (g_pets[i].alive && g_pets[i].id == ownerId) { a.ownerPet = i; break; }
        a.inGroundT = SnapF(f[11]); a.lifeT = SnapF(f[12]); a.stuckOnBlock = SnapI(f[13]) != 0;
        a.stuckCol = SnapI(f[14]); a.stuckRow = SnapI(f[15]); a.depth = SnapF(f[16]);
        a.dvel = SnapF(f[17]); a.dEnd = SnapF(f[18]); a.axisS = SnapF(f[19]); a.shakeT = SnapF(f[20]);
        g_arrows.push_back(a);
    }
    
    ItemEntsLoadLines(dropLines);
    g_petEvents.clear();
    for (int i = 0; i < PET_MAX; ++i) g_mail[i].clear();
    g_manual = false;
    g_ctrlSlot = -1;
    {
        struct MainGuard {
            Pet* prev;
            MainGuard() : prev(g_cur) { g_cur = &g_pets[0]; }
            ~MainGuard() { g_cur = prev; }
        } mg;
        for (const auto& l : petLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 17) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            int layer = SnapI(t[9]);
            if (layer < 0 || layer > 3 || layer == 1 || layer == 2) layer = 0;   
            sp->p.RestoreSnapshot(SnapF(t[2]), SnapF(t[3]), SnapF(t[4]), SnapF(t[5]), SnapF(t[6]), SnapF(t[7]),
                                  SnapI(t[8]), SnapI(t[11]) != 0, SnapI(t[12]) != 0, SnapI(t[13]) != 0,
                                  SnapI(t[10]) != 0, SnapF(t[14]), SnapF(t[15]));
            sp->p.layer = layer;
            sp->p.topLayer = (layer == 0);
            sp->p.layerHwnd = nullptr;
            sp->p.depthHost = nullptr;
            sp->p.sillHost = nullptr;
            if (sp->p.maxX > sp->p.minX) sp->p.x = std::clamp(sp->p.x, sp->p.minX, sp->p.maxX);
            sp->brain.clear();
            sp->userManual = false; sp->aiManual = false;
            sp->grabbing = false; sp->pendDown = false;
            sp->invOpen = false; sp->aiUiOpen = false; sp->uiKind = 0; sp->hotbarA = 0.0f;
            sp->uiFurnaceBand = 0; sp->uiFurnaceCol = 0; sp->uiFurnaceRow = 0;
            sp->uiChestBand = 0; sp->uiChestCol = 0; sp->uiChestRow = 0;
            sp->gameMode = GameMode::Creative;   
            sp->surv = survival::State{};        
            sp->p.ResetFallState();
            sp->inv.clearAll();                  
            sp->sayText.clear(); sp->sayT = 0; sp->sayDur = 0;
            sp->saySeq = (unsigned)SnapI(t[16]);
            sp->emoteText.clear(); sp->emoteT = 0; sp->emoteDur = 0;
            sp->gazeT = 0; sp->gazeId = 0; sp->gazeWorld = false;
            sp->waveT = 0; sp->approachTarget = 0; sp->approachDelay = 0;
            sp->heardMsgs.clear(); sp->socialLog.clear();
            sp->lastEventSeq = g_petEventSeq;
            for (int k = 0; k < PET_MAX; ++k) sp->heardSaySeq[k] = 0;
        }
        for (const auto& l : invLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 5) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            sp->hotbarSel = std::clamp(SnapI(t[2]), 0, 8);
            sp->inv.clearAll();
            auto parseStack = [&](const std::string& s) -> ItemStack {
                auto pr = SnapSplit(s, ',');
                if (pr.size() < 2) return ItemStack{};
                int it = SnapI(pr[0]);
                int ct = SnapI(pr[1]);
                int dmg = pr.size() >= 3 ? SnapI(pr[2]) : 0;
                if (it < 0 || ct <= 0) return ItemStack{};
                return MakeItemStack(it, ct, dmg);
            };
            sp->inv.carried = parseStack(t[3] + "," + t[4]);
            if (t.size() >= 5 + 36 + 4) {
                
                for (int k = 0; k < 36; ++k) sp->inv.slots[k] = parseStack(t[5 + k]);
                for (int k = 0; k < 4; ++k) sp->inv.craft[k] = parseStack(t[5 + 36 + k]);
                if (t.size() > 5 + 36 + 4 && !sp->inv.carried.isEmpty()) {
                    int cd = SnapI(t[5 + 36 + 4]);
                    int md = sp->inv.carried.maxDamage();
                    if (md > 0) sp->inv.carried.damage = std::clamp(cd, 0, md - 1);
                }
            } else if (t.size() >= 5 + 9) {
                
                for (int k = 0; k < 9; ++k) sp->inv.slots[k] = parseStack(t[5 + k]);
            }
            InvUpdateCraftResult(*sp);
        }
        
        for (const auto& l : c3Lines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 2 + 9) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            for (int k = 0; k < 9; ++k) {
                auto pr = SnapSplit(t[2 + k], ',');
                if (pr.size() < 2) { sp->inv.craft3[k].clear(); continue; }
                int it = SnapI(pr[0]), ct = SnapI(pr[1]);
                int dmg = pr.size() >= 3 ? SnapI(pr[2]) : 0;
                if (it < 0 || ct <= 0) { sp->inv.craft3[k].clear(); continue; }
                sp->inv.craft3[k] = MakeItemStack(it, ct, dmg);
            }
            sp->inv.result3.clear();   
        }
        
        for (const auto& l : gmLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 3) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            sp->gameMode = SnapI(t[2]) == 1 ? GameMode::Survival : GameMode::Creative;
        }
        
        for (const auto& l : svLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 9) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            survival::State& s = sp->surv;
            s.health = std::clamp(SnapF(t[2]), 0.0f, survival::kMaxHealth);
            s.food = std::clamp(SnapI(t[3]), 0, survival::kMaxFood);
            s.saturation = std::clamp(SnapF(t[4]), 0.0f, (float)s.food);
            s.exhaustion = std::clamp(SnapF(t[5]), 0.0f, 40.0f);
            sp->p.fallDistance = std::clamp(SnapF(t[6]), 0.0f, 1024.0f);
            s.dead = SnapI(t[7]) != 0;
            s.deathTicks = std::clamp(SnapI(t[8]), 0, survival::kDeathTicks);
            s.sleepiness = (t.size() >= 10) ? std::clamp(SnapF(t[9]), 0.0f, survival::kMaxSleepiness) : 0.0f;
            s.sleepTicks = 0;
            if (s.dead) s.health = 0.0f;
            else if (s.health <= 0.0f) s.health = survival::kMaxHealth;
            
            s.hudLastHealth = s.hudDisplayHealth = (int)std::ceil(s.health);
            s.hudLastHealthTime = 0; s.hudBlinkUntil = 0;
        }
        
        
        for (int i = 0; i < PET_MAX; ++i) {
            Pet& pt = g_pets[i];
            if (!pt.alive || pt.inv.carried.isEmpty()) continue;
            ItemStack c = pt.inv.carried;
            pt.inv.carried.clear();
            InvAddItem(pt, c);
            if (!c.isEmpty()) pt.inv.carried = c;
        }
        for (const auto& l : socLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 6) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            sp->socialNeed = std::clamp(SnapF(t[2]), 0.0f, 100.0f);
            sp->socialNeedCooldown = std::max(0.0f, SnapF(t[3]));
            sp->socialCooldown = std::max(0.0f, SnapF(t[4]));
            sp->approachCooldown = std::max(0.0f, SnapF(t[5]));
        }
        for (const auto& l : slogLines) {
            auto t = SnapSplit(l, '|');
            if (t.size() < 6) continue;
            Pet* sp = PetById(SnapI(t[1]));
            if (!sp) continue;
            PetHeardMsg m;
            m.fromId = SnapI(t[2]);
            m.fromName = UnhexWide(t[3]);
            m.age = SnapF(t[4]);
            m.text = UnhexWide(t[5]);
            m.seq = 0; m.targeted = false; m.toAll = false; m.depth = 0; m.handled = true;
            sp->socialLog.push_back(m);
            if ((int)sp->socialLog.size() > PET_SOCIAL_LOG_MAX)
                sp->socialLog.erase(sp->socialLog.begin());
        }
    }
    RecountPets();
    
    
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& pt = g_pets[i];
        if (!pt.alive || !pt.hwnd) continue;
        int wx = (int)std::floor(pt.p.x - pt.cw * 0.5f);
        int wy = (int)std::floor(pt.p.y - (pt.ch - 6.0f));
        pt.lastWx = wx; pt.lastWy = wy;
        SetWindowPos(pt.hwnd, nullptr, wx, wy, (int)pt.cw, (int)pt.ch,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (g_pets[0].alive) {
        g_lastWx = (int)std::floor(g_pets[0].p.x - g_cw * 0.5f);
        g_lastWy = (int)std::floor(g_pets[0].p.y - (g_ch - 6.0f));
    }
    Glog("[session] loaded fg=%zu bg=%zu mobs=%zu arrows=%zu drops=%zu pets=%zu\n",
         g_world.size(), g_worldBg.size(), g_mobs.size(), g_arrows.size(), dropLines.size(), petLines.size());
    return true;
}













static bool PetCanActAtCursor(int sx, int sy) {
    
    Pet* cp = UserCtrlPet();
    if (!cp) return false;
    struct MainGuard {
        Pet* prev;
        explicit MainGuard(Pet* p) : prev(g_cur) { g_cur = p; }
        ~MainGuard() { g_cur = prev; }
    } mg(cp);
    if (!g_manual || g_grabbing || g_pendDown) return false;
    if (g_p.layer != 0 && g_p.layer != 3) return false;   
    float bs = BLOCK_PX * g_scale;
    float eyeH = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs;
    
    
    
    
    
    
    
    
    
    float ctz0 = CursorTargetDepth(sx, sy);
    float adz0 = (ctz0 > 0.0f) ? (g_p.z - ctz0) : 0.0f;
    float exB = g_p.x / bs, eyB = (g_worldGround - (g_p.y - eyeH)) / bs, ezB = g_p.z;
    float txB = (float)sx / bs, tyB = (g_worldGround - (float)sy) / bs, tzB = g_p.z - adz0;
    float vxB = txB - exB, vyB = tyB - eyB, vzB = tzB - ezB;
    float vlen = std::sqrt(vxB * vxB + vyB * vyB + vzB * vzB);
    float vvx, vvy, vvz;
    if (vlen > 1e-4f) {
        vvx = vxB / vlen; vvy = -vyB / vlen; vvz = vzB / vlen;   
    } else {
        g_p.GetViewVec(vvx, vvy, vvz);
    }
    
    PickHit ph = ClipView(g_p.x, g_p.y - eyeH, vvx, vvy, vvz,
                          (float)mining::BlockInteractionRange(*cp), bs, g_p.z);
    int held = g_hotbarInv[g_hotbarSel];
    if (held >= 0 && (IsBow(held) || IsTrident(held))) return true;
    if (!ph.hit) return false;
    if (held >= 0) {
        int pb = ph.ground ? (g_p.z >= 1.0f ? 1 : 0) : (ph.isBg ? 1 : 0) + ph.fdz;
        return pb >= 0 && pb <= 1;
    }
    return !ph.ground;   
}


static bool g_mobHookDown = false;        
static bool g_mobPending = false;         
static unsigned g_mobPendingUid = 0;
static POINT g_mobDownPt{};
static GrabSample g_mobMs[16];
static int g_mobMn = 0;

static bool PetGrabBusy() {
    for (int i = 0; i < PET_MAX; ++i) {
        if (g_pets[i].alive && (g_pets[i].grabbing || g_pets[i].pendDown)) return true;
    }
    return false;
}


static bool PointOnOwnUi(POINT pt) {
    HWND hw = WindowFromPoint(pt);
    if (!hw || hw == g_worldHwnd) return false;
    for (int i = 0; i < PET_MAX; ++i) {
        if (!g_pets[i].alive) continue;
        Pet& ptPet = g_pets[i];
        if (ptPet.invOpen) return true;   
        if (ptPet.hwnd && hw == ptPet.hwnd) {
            const float s = ptPet.p.pixelScale;
            const float cx = ptPet.p.x, feet = ptPet.p.y;
            const float top = feet - 33.0f * s;
            if (pt.x > (LONG)(cx - 12.0f * s) && pt.x < (LONG)(cx + 12.0f * s) &&
                pt.y > (LONG)top && pt.y < (LONG)(feet + 2.0f))
                return true;   
        }
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hw, &pid);
    return pid == GetCurrentProcessId();   
}

static void MobGrabPushSample(POINT pt) {
    GrabSample s{ (float)(GetTickCount64() / 1000.0), (float)pt.x, (float)pt.y };
    if (g_mobMn < 16) g_mobMs[g_mobMn++] = s;
    else {
        memmove(g_mobMs, g_mobMs + 1, sizeof(GrabSample) * 15);
        g_mobMs[15] = s;
    }
}

static LRESULT CALLBACK LLMouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const MSLLHOOKSTRUCT* m = (const MSLLHOOKSTRUCT*)lp;
        if (wp == WM_LBUTTONDOWN) {
            Pet* cp = UserCtrlPet();
            bool grabOn = cp ? cp->grabEnabled : false;
            if (!cp) {
                for (int i = 0; i < PET_MAX; ++i)
                    if (g_pets[i].alive) { grabOn = g_pets[i].grabEnabled; break; }
            }
            if (grabOn && g_worldReady && g_worldHwnd && IsWindowVisible(g_worldHwnd) &&
                !g_mobHookDown && !MobGrabActive() && !PetGrabBusy() &&
                !(cp && cp->invOpen) && !PointOnOwnUi(m->pt)) {
                const float bs = BLOCK_PX * std::max(0.1f, g_scale);
                unsigned uid = MobGrabHitAtCursor((float)m->pt.x, (float)m->pt.y, bs);
                if (uid) {
                    g_mobHookDown = true;
                    g_mobPending = true;
                    g_mobPendingUid = uid;
                    g_mobDownPt = m->pt;
                    g_mobMn = 0;
                    return 1;   
                }
            }
        } else if (wp == WM_MOUSEMOVE) {
            if (g_mobHookDown) {
                if (g_mobPending) {
                    float dx = (float)(m->pt.x - g_mobDownPt.x);
                    float dy = (float)(m->pt.y - g_mobDownPt.y);
                    if (dx * dx + dy * dy > 36.0f) {   
                        g_mobPending = false;
                        MobGrabStart(g_mobPendingUid, (float)m->pt.x, (float)m->pt.y);
                        if (MobGrabActive()) {
                            g_mobMn = 0;
                            MobGrabPushSample(m->pt);
                            MobGrabMove((float)m->pt.x, (float)m->pt.y);
                        }
                    }
                } else if (MobGrabActive()) {
                    MobGrabMove((float)m->pt.x, (float)m->pt.y);
                    MobGrabPushSample(m->pt);
                }
            }
        } else if (wp == WM_LBUTTONUP) {
            if (g_mobHookDown) {
                g_mobHookDown = false;
                if (g_mobPending) {
                    g_mobPending = false;   
                } else if (MobGrabActive()) {
                    float vx = 0.0f, vy = 0.0f;
                    if (g_mobMn >= 2) {
                        const GrabSample& a = g_mobMs[0];
                        const GrabSample& b = g_mobMs[g_mobMn - 1];
                        float dt = b.t - a.t;
                        if (dt > 0.02f) {
                            vx = (b.x - a.x) / dt;
                            vy = (b.y - a.y) / dt;
                        }
                    }
                    float sp = std::sqrt(vx * vx + vy * vy);
                    const float MAXV = 2400.0f;
                    if (sp > MAXV) { vx *= MAXV / sp; vy *= MAXV / sp; }
                    MobGrabRelease(vx, vy);   
                }
                g_mobMn = 0;
                return 1;
            }
        } else if (wp == WM_RBUTTONDOWN) {
            
            
            {
                Pet* cp = UserCtrlPet();
                if (cp && cp->invOpen && (cp->uiKind != 0 || cp->gameMode == GameMode::Survival) && cp->hwnd) {
                    RECT wr{};
                    if (GetWindowRect(cp->hwnd, &wr)) {
                        float cx = (float)(m->pt.x - wr.left), cy = (float)(m->pt.y - wr.top);
                        bool inPanel = cx > cp->invRect[0] && cx < cp->invRect[2] &&
                                       cy > cp->invRect[1] && cy < cp->invRect[3];
                        if (inPanel || !cp->inv.carried.isEmpty()) {
                            cp->mouseCX = cx; cp->mouseCY = cy;
                            PostMessageW(cp->hwnd, WM_RBUTTONDOWN, MK_RBUTTON,
                                         MAKELPARAM((short)cx, (short)cy));
                            g_rbtnInvSwallow = true;
                            g_rbtnHook = false;
                            return 1;
                        }
                    }
                }
            }
            bool sup = PetCanActAtCursor(m->pt.x, m->pt.y);
            
            
            
            g_rbtnHook = sup || g_rbtnGlobal;
            Pet* ucp = UserCtrlPet();
            GlogD("[hook] rdown suppress=%d manual=%d layer=%d sel=%d\n",
                 (int)sup, (int)g_manual, ucp ? ucp->p.layer : 0, ucp ? ucp->hotbarSel : 0);
            if (sup) return 1;   
        } else if (wp == WM_RBUTTONUP) {
            if (g_rbtnInvSwallow) {   
                g_rbtnInvSwallow = false;
                g_rbtnHook = false;
                return 1;
            }
            bool downOurs = g_rbtnHook;
            g_rbtnHook = false;
            bool inPet = PetCanActAtCursor(m->pt.x, m->pt.y);
            
            
            
            if (g_rbtnGlobal ? inPet : (downOurs && inPet)) return 1;
        } else if (wp == WM_MOUSEWHEEL) {
            
            
            
            
            Pet* cp = UserCtrlPet();
            if (!cp || !cp->invOpen || !cp->hwnd) return CallNextHookEx(g_mouseHook, code, wp, lp);
            if (cp->uiKind != 0) return CallNextHookEx(g_mouseHook, code, wp, lp);   
            RECT wr{};
            if (!GetWindowRect(cp->hwnd, &wr))
                return CallNextHookEx(g_mouseHook, code, wp, lp);
            float cx = (float)(m->pt.x - wr.left), cy = (float)(m->pt.y - wr.top);
            if (cx < cp->invRect[0] || cx > cp->invRect[2] || cy < cp->invRect[1] || cy > cp->invRect[3])
                return CallNextHookEx(g_mouseHook, code, wp, lp);
            int delta = GET_WHEEL_DELTA_WPARAM(m->mouseData);   
            PostMessageW(cp->hwnd, WM_MOUSEWHEEL, (WPARAM)((delta & 0xFFFF) << 16),
                         MAKELPARAM((short)m->pt.x, (short)m->pt.y));   
            return 1;   
        }
    }
    return CallNextHookEx(g_mouseHook, code, wp, lp);
}






















static void ApplyPetPetPush(float dt) {
    const float ticks = dt * 20.0f;          
    const float kv = 2.0f * ticks;           
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& a = g_pets[i];
        if (!a.alive) continue;              
        for (int j = i + 1; j < PET_MAX; ++j) {
            Pet& b = g_pets[j];
            if (!b.alive) continue;
            const float bsA = BLOCK_PX * std::max(0.1f, a.p.pixelScale);
            const float bsB = BLOCK_PX * std::max(0.1f, b.p.pixelScale);
            const float HA = (a.p.manualIn.sneak ? 1.5f : 1.8f) * bsA;   
            const float HB = (b.p.manualIn.sneak ? 1.5f : 1.8f) * bsB;
            
            
            if (!(std::fabs(b.p.x - a.p.x) < 0.3f * bsA + 0.3f * bsB)) continue;
            if (!(std::fabs(b.p.z - a.p.z) < 0.6f)) continue;
            if (!(a.p.y - HA < b.p.y && b.p.y - HB < a.p.y)) continue;
            
            float d = (b.p.x - a.p.x) / bsA;     
            float e = b.p.z - a.p.z;             
            float f = std::max(std::fabs(d), std::fabs(e));   
            if (!(f >= 0.01f)) continue;         
            f = std::sqrt(f);
            d /= f;
            e /= f;
            float g = 1.0f / f;
            if (g > 1.0f) g = 1.0f;
            d *= g;
            e *= g;
            d *= 0.05f;
            e *= 0.05f;
            
            const float dvx = d * bsA * 20.0f * kv;   
            const float dvz = e * 20.0f * kv;         
            a.p.vx -= dvx;
            b.p.vx += dvx;
            a.p.vz -= dvz;
            b.p.vz += dvz;
        }
    }
}





static void UpdateSiblingSocial() {
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& li = g_pets[i];
        if (!li.alive || !li.socialEnable) continue;
        for (int j = 0; j < PET_MAX; ++j) {
            if (i == j) continue;
            Pet& sp = g_pets[j];
            if (!sp.alive || !sp.socialEnable) continue;
            if (li.heardSaySeq[j] == sp.saySeq) continue;
            li.heardSaySeq[j] = sp.saySeq;
            if (sp.saySeq == 0 || sp.sayT <= 0.0f || sp.sayText.empty()) continue;
            if (li.p.grabbed || li.p.sleeping || li.userManual || li.invOpen || li.brain.busy()) continue;
            float bs = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
            float dxb = (sp.p.x - li.p.x) / bs;
            float dyb = (sp.p.y - li.p.y) / bs;
            {   
                float gazeLim = (float)std::min(li.socialRange, 14);
                if (std::fabs(dxb) > gazeLim || std::fabs(dyb) > 10.0f) continue;
            }
            li.p.facing = dxb >= 0.0f ? 1 : -1;
            li.p.BreakIdleLook();   
            
            
            li.gazeId = sp.id;
            li.gazeWorld = false;
            li.gazeT = 2.5f + (float)(rand() % 1500) / 1000.0f;
        }
    }
}









static bool PetSocialBlocked(const Pet& li) {
    if (li.p.grabbed || li.p.sleeping || li.userManual || li.invOpen) return true;
    if (li.brain.busy()) return true;
    if (li.p.manual && !li.aiManual) return true;   
    return false;
}



static std::wstring PetSocialLocalReply(const PetHeardMsg& m, int petId, int relLv) {
    const std::wstring& t = m.text;
    auto has = [&](const wchar_t* kw) { return t.find(kw) != std::wstring::npos; };
    if (has(L"你好") || has(L"嗨") || has(L"在吗") || has(L"早上好") || has(L"晚上好") ||
        has(L"hello") || has(L"Hello") || has(L"hi") || has(L"Hi"))
        return L"嗨，我在呢！";
    if (has(L"一起") || has(L"过来") || has(L"来玩") || has(L"跟上") || has(L"跟我"))
        return L"好呀，算我一个！";
    if (has(L"谢谢") || has(L"多谢")) return L"不客气～";
    if (has(L"晚安") || has(L"睡")) return L"晚安，好梦。";
    if (has(L"?") || has(L"？") || has(L"吗") || has(L"什么") || has(L"怎么") ||
        has(L"为啥") || has(L"为什么"))
        return L"嗯…让我想想。";
    if (relLv >= 2 && (m.seq % 2) == 0) {   
        static const wchar_t* kShare[] = {
            L"我跟你说，我刚才在桌面上溜达了一圈～",
            L"你呢，刚才在忙什么呀？",
            L"我有点想去找你玩呢。",
        };
        return kShare[(m.fromId + petId) % 3];
    }
    static const wchar_t* kLines[] = { L"嗯嗯，我听着呢。", L"哈哈，是呀。", L"收到～", L"我在呢。" };
    int idx = (m.fromId + petId + (int)(m.seq % 97)) % 4;
    if (idx < 0) idx += 4;
    return kLines[idx];
}


static void PetSocialEmote(Pet& pt, const wchar_t* sym, float dur) {
    if (!pt.socialEnable || !pt.socialEmoteEnable) return;   
    pt.emoteText = sym;
    pt.emoteT = dur;
    pt.emoteDur = dur;
    pt.emoteSeq++;
}
static void PetSocialWave(Pet& pt, float dur) {
    if (!pt.socialEnable || !pt.socialEmoteEnable) return;
    if (pt.p.grabbed || pt.p.sleeping) return;
    if (dur > pt.waveT) pt.waveT = dur;
}
static void PetSocialHop(Pet& pt) {
    if (!pt.socialEnable || !pt.socialEmoteEnable) return;
    if (pt.hopCooldown > 0.0f) return;
    if (pt.p.grabbed || pt.p.sleeping || pt.userManual || pt.p.manual) return;
    if (!pt.p.onGround || (pt.p.layer != 0 && pt.p.layer != 3)) return;
    float bs = BLOCK_PX * std::max(0.1f, pt.p.pixelScale);
    pt.p.vy = -8.4f * bs;            
    pt.p.onGround = false;
    pt.p.noCatch = true;
    pt.hopCooldown = 1.4f;
}

static void PetSocialSparkle(Pet& pt, int count) {
    if (!pt.socialEnable || !pt.socialEmoteEnable) return;
    float bs = BLOCK_PX * std::max(0.1f, pt.p.pixelScale);
    float cx = pt.p.x, cy = pt.p.y - 1.95f * bs;
    for (int i = 0; i < count; ++i) {
        MCPart p{};
        p.x = cx + (Pr01() - 0.5f) * 0.7f * bs;
        p.y = cy + (Pr01() - 0.5f) * 0.35f * bs;
        p.vx = (Pr01() - 0.5f) * 0.5f * bs;
        p.vy = -(0.25f + Pr01() * 0.35f) * bs;
        p.size = 0.075f * bs;
        p.life = (5.0f + Pr01() * 5.0f) / 20.0f;
        float col = 0.6f + Pr01() * 0.3f;
        p.r = col; p.g = col; p.b = col;
        p.win = 0;
        p.depth = pt.p.z;
        p.crit = true;
        g_parts.push_back(p);
    }
    PartCap();
}


void PetFxEmote(int petId, const wchar_t* sym, float dur) {
    if (Pet* pt = PetById(petId)) PetSocialEmote(*pt, sym, dur);
}
void PetFxWave(int petId, float dur) {
    if (Pet* pt = PetById(petId)) PetSocialWave(*pt, dur);
}
void PetFxSparkle(int petId, int count) {
    if (Pet* pt = PetById(petId)) PetSocialSparkle(*pt, count);
}
void PetFxHop(int petId) {
    if (Pet* pt = PetById(petId)) PetSocialHop(*pt);
}



static std::string SocialInitSceneUtf8(const Pet& li) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    const char* band = li.p.z >= 1.0f ? "背景/壁纸侧" : "前景/屏幕侧";
    const char* lay = li.p.layer == 0 ? "任务栏层" : li.p.layer == 1 ? "窗口里" :
                      li.p.layer == 2 ? "窗口顶上" : "方块顶上";
    int hid = li.hotbarInv[std::clamp(li.hotbarSel, 0, 8)];
    std::string held = hid >= 0 ? HoldIdName(hid) : "空手";
    char head[320];
    snprintf(head, sizeof(head), "时间 %02d:%02d；你在【%s】(%s)；手里拿着：%s。\n",
             st.wHour, st.wMinute, band, lay, held.c_str());
    std::string out = head;
    const float bs = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
    int n = 0;
    std::string evs;
    for (auto it = g_petEvents.rbegin(); it != g_petEvents.rend() && n < 3; ++it) {
        const PetEventRec& e = *it;
        if (e.actor == li.id) continue;   
        if (std::fabs(e.x - li.p.x) > 16.0f * bs || std::fabs(e.y - li.p.y) > 16.0f * bs) continue;
        const char* what = nullptr;
        switch (e.kind) {
        case PET_EV_BREAK: what = "有方块被破坏了"; break;
        case PET_EV_PLACE: what = "旁边有人放了方块"; break;
        case PET_EV_EXPLODE: what = "附近发生了爆炸"; break;
        case PET_EV_MOB_HIT: what = "有人打中了生物"; break;
        case PET_EV_PICKUP: what = "有人捡起了掉落物"; break;
        case PET_EV_SLEEP: what = "有人去睡觉了"; break;
        case PET_EV_GIFT: what = e.target == li.id ? "有人送了你礼物" : "有人在送礼物"; break;
        default: continue;
        }
        char buf[160];
        snprintf(buf, sizeof(buf), "- %.0f 秒前：%s\n", e.age, what);
        evs += buf;
        ++n;
    }
    if (!evs.empty()) out += "你刚注意到周围发生的事：\n" + evs;
    return out;
}

static void SocialTick(float dt) {
    static float s_socialInitGate = 0.0f;   
    LARGE_INTEGER perf0{};
    QueryPerformanceCounter(&perf0);        
    if (s_socialInitGate > 0.0f) s_socialInitGate = std::max(0.0f, s_socialInitGate - dt);
    for (auto& e : g_petEvents) e.age += dt;
    g_petEvents.erase(std::remove_if(g_petEvents.begin(), g_petEvents.end(),
        [](const PetEventRec& e) { return e.age > 6.0f; }), g_petEvents.end());
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& li = g_pets[i];
        if (!li.alive) continue;
        if (li.socialCooldown > 0.0f) li.socialCooldown = std::max(0.0f, li.socialCooldown - dt);
        if (li.approachCooldown > 0.0f) li.approachCooldown = std::max(0.0f, li.approachCooldown - dt);
        if (li.hopCooldown > 0.0f) li.hopCooldown = std::max(0.0f, li.hopCooldown - dt);
        if (li.socialNeedCooldown > 0.0f) li.socialNeedCooldown = std::max(0.0f, li.socialNeedCooldown - dt);
        if (li.eventReactCooldown > 0.0f) li.eventReactCooldown = std::max(0.0f, li.eventReactCooldown - dt);
        if (li.eventSayCooldown > 0.0f) li.eventSayCooldown = std::max(0.0f, li.eventSayCooldown - dt);
        
        if (li.approachDelay > 0.0f) {
            li.approachDelay -= dt;
            if (li.approachDelay <= 0.0f) {
                int tid = li.approachTarget;
                li.approachTarget = 0;
                Pet* tg = tid > 0 ? PetById(tid) : nullptr;
                if (tg && tg != &li && g_ctrlSlot < 0 && li.socialEnable && li.socialApproach &&
                    li.approachCooldown <= 0.0f && !PetSocialBlocked(li)) {
                    wchar_t arg[64];
                    swprintf_s(arg, L"%d,%.1f,%.1f,%d", tid, li.approachFaceDur, li.approachFollowDur, li.approachRel);
                    BrainMailSetSlot(i, "approach", arg);
                    li.approachCooldown = 7.0f;
                    Glog("[social] pet%d approach -> pet%d (scheduled face=%.1fs follow=%.1fs)\n",
                         li.id, tid, (double)li.approachFaceDur, (double)li.approachFollowDur);
                }
            }
        }
        for (int k = 0; k <= PET_MAX; ++k)
            if (li.pairGainCooldown[k] > 0.0f) li.pairGainCooldown[k] = std::max(0.0f, li.pairGainCooldown[k] - dt);
        
        if (li.emoteT > 0.0f) {
            li.emoteT -= dt;
            if (li.emoteT <= 0.0f) { li.emoteT = 0.0f; li.emoteText.clear(); }
        }
        if (li.waveT > 0.0f) {
            li.waveT -= dt;
            if (li.waveNext > 0.0f) li.waveNext -= dt;
            if (li.waveT > 0.0f && li.waveNext <= 0.0f && !li.p.grabbed && !li.p.sleeping) {
                li.p.Swing();
                li.waveNext = 0.34f;
            }
        }
        
        
        li.p.gazeHold = false;
        if (li.gazeT > 0.0f) {
            li.gazeT = std::max(0.0f, li.gazeT - dt);
            bool canGaze = g_ctrlSlot < 0 && !li.p.grabbed && !li.p.sleeping &&
                           !li.userManual && !li.invOpen && !li.brain.busy();
            if (li.gazeId == 0 && li.gazeWorld) {
                if (li.gazeT > 0.0f && canGaze)
                    li.p.SocialGaze(li.gazeWX, li.gazeWY, li.gazeWZ);
                if (li.gazeT <= 0.0f) li.gazeWorld = false;
            } else {
                Pet* gz = PetById(li.gazeId);
                if (!gz || gz == &li) {
                    li.gazeT = 0.0f;
                } else if (li.gazeT > 0.0f && canGaze) {
                    float bs = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
                    li.p.SocialGaze(gz->p.x, gz->p.y - 1.62f * bs, gz->p.z);
                }
            }
        }
        if (li.p.sleeping && li.emoteT <= 0.0f) PetSocialEmote(li, L"Zzz", 4.0f);
        for (auto& m : li.heardMsgs) m.age += dt;
        
        li.heardMsgs.erase(
            std::remove_if(li.heardMsgs.begin(), li.heardMsgs.end(),
                           [](const PetHeardMsg& m) { return m.age > PET_SOCIAL_MSG_TTL; }),
            li.heardMsgs.end());
        if ((int)li.heardMsgs.size() > PET_SOCIAL_MAX_MSGS)
            li.heardMsgs.erase(li.heardMsgs.begin(),
                               li.heardMsgs.begin() + ((int)li.heardMsgs.size() - PET_SOCIAL_MAX_MSGS));
        
        for (auto& m : li.socialLog) m.age += dt;
        li.socialLog.erase(
            std::remove_if(li.socialLog.begin(), li.socialLog.end(),
                           [](const PetHeardMsg& m) { return m.age > PET_SOCIAL_LOG_TTL; }),
            li.socialLog.end());
        if ((int)li.socialLog.size() > PET_SOCIAL_LOG_MAX)
            li.socialLog.erase(li.socialLog.begin(),
                               li.socialLog.begin() + ((int)li.socialLog.size() - PET_SOCIAL_LOG_MAX));
        
        if (!li.p.grabbed && !li.p.sleeping && !li.userManual && !li.invOpen) {
            if (li.socialEnable && li.socialNeedEnable) {
            const float bsN = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
            bool nearSib = false;
            Pet* bestSib = nullptr;
            float bestD = 1e30f;
            for (int j = 0; j < PET_MAX; ++j) {
                Pet& sp = g_pets[j];
                if (!sp.alive || &sp == &li) continue;
                if (sp.p.grabbed || sp.p.sleeping) continue;
                float dx = std::fabs(sp.p.x - li.p.x), dy = std::fabs(sp.p.y - li.p.y);
                if (dx <= 6.0f * bsN && dy <= 5.0f * bsN) nearSib = true;
                float d = dx + dy * 0.5f;
                if (d < bestD) { bestD = d; bestSib = &sp; }
            }
            
            bool interacting = nearSib && (li.waveT > 0.0f || li.emoteT > 0.0f || li.gazeT > 0.0f ||
                                           li.approachTarget > 0 || li.approachDelay > 0.0f);
            if (interacting) li.socialNeed = std::max(0.0f, li.socialNeed - 3.5f * dt);
            else li.socialNeed = std::min(100.0f, li.socialNeed + (nearSib ? 0.5f : 1.1f) * dt);
            if (li.socialNeed >= 70.0f && li.socialNeedCooldown <= 0.0f && g_ctrlSlot < 0 &&
                s_socialInitGate <= 0.0f && bestSib && !PetSocialBlocked(li) && !AutoBrainThinking(li.id)) {
                float dxb = std::fabs(bestSib->p.x - li.p.x) / bsN;
                float dyb = std::fabs(bestSib->p.y - li.p.y) / bsN;
                if (dxb <= (float)li.socialRange && dyb <= 12.0f) {
                    const int relLv = PetRelLevel(li.id, bestSib->id);
                    const int roll = rand() % 100;
                    wchar_t arg[96];
                    const char* what = "say";
                    if (roll < 30) {                                   
                        swprintf_s(arg, L"%d,%.1f,%.1f,%d", bestSib->id, 3.0f + 0.4f * relLv, 0.0f, relLv);
                        BrainMailSetSlot(i, "approach", arg);
                        PetSocialEmote(li, L"♪", 1.6f);
                        PetSocialWave(li, 1.0f);
                        what = "approach";
                    } else if (roll < 52 && relLv >= 1) {              
                        swprintf_s(arg, L"%d,%.0f", bestSib->id, 6.0f + 2.0f * relLv);
                        BrainMailSetSlot(i, "follow_pet", arg);
                        what = "follow_pet";
                    } else if (roll < 70 && relLv >= 1) {              
                        static const wchar_t* kItems[] = { L"钻石剑", L"铁镐", L"弓", L"三叉戟" };
                        swprintf_s(arg, L"%ls,%d", kItems[(li.id + (rand() % 4)) % 4], bestSib->id);
                        BrainMailSetSlot(i, "show_item", arg);
                        what = "show_item";
                    } else {
                        
                        
                        int nearCount = 0;
                        for (int j = 0; j < PET_MAX; ++j) {
                            const Pet& sp = g_pets[j];
                            if (&sp == &li || !sp.alive || !sp.socialEnable || sp.p.grabbed || sp.p.sleeping) continue;
                            if (std::fabs(sp.p.x - li.p.x) <= (float)li.socialRange * bsN &&
                                std::fabs(sp.p.y - li.p.y) <= 12.0f * bsN) ++nearCount;
                        }
                        bool toAll = nearCount >= 2 && relLv >= 1 && (rand() % 100) < 35;
                        bool started = false;
                        if (AutoBrainMode(li.id))
                            started = AutoBrainSocialInitiate(li.id, bestSib->id, toAll, SocialInitSceneUtf8(li));
                        if (started) {
                            PetSocialEmote(li, L"♪", 1.8f);
                            PetSocialWave(li, 1.1f);
                            PetSocialSparkle(li, 2);
                            what = toAll ? "llm_say_all" : "llm_say";
                        } else {
                            static const wchar_t* kCall[] = {
                                L"在干嘛呢？", L"要不要一起玩？", L"陪我说说话嘛～", L"看我一下！",
                                L"有点无聊，一起走走？", L"你在忙吗？",
                            };
                            std::wstring say = L"@" + std::to_wstring(bestSib->id) + L" " + kCall[rand() % 6];
                            BrainMailSetSlot(i, "say", say.c_str(), 0);
                            PetSocialEmote(li, L"♪", 1.8f);
                            PetSocialWave(li, 1.1f);
                            PetSocialSparkle(li, 2);
                            what = "say";
                        }
                    }
                    li.socialNeed = 12.0f;
                    li.socialNeedCooldown = 22.0f + (float)(rand() % 16000) / 1000.0f;   
                    s_socialInitGate = 6.0f;
                    Glog("[social] pet%d social initiative -> pet%d (%s rel=%d)\n",
                         li.id, bestSib->id, what, relLv);
                }
            }
            }   
            
            if (li.socialEnable && li.socialEventEnable && g_ctrlSlot < 0 && !li.userManual) {
                for (const auto& e : g_petEvents) {
                    if (e.seq <= li.lastEventSeq) continue;
                    li.lastEventSeq = e.seq;
                    if (e.actor == li.id) continue;                 
                    if (e.kind == PET_EV_GIFT) {
                        if (e.target != li.id) continue;            
                        if (e.actor > 0) PetRelAdd(e.actor, li.id, 5, "gift");   
                        bool idle = !li.brain.busy();
                        if (li.emoteT <= 0.0f) PetSocialEmote(li, L"♥", 2.2f);
                        PetSocialHop(li);
                        PetSocialSparkle(li, 5);
                        if (e.actor > 0) {
                            li.gazeId = e.actor;
                            li.gazeWorld = false;
                            li.gazeT = 2.4f;
                            li.p.facing = e.x >= li.p.x ? 1 : -1;
                            li.p.BreakIdleLook();
                        }
                        if (idle) {
                            if (li.eventSayCooldown <= 0.0f && e.actor > 0 && (rand() % 100) < 80) {
                                std::wstring say = L"@" + std::to_wstring(e.actor) + L" 谢谢！";
                                BrainMailSetSlot(i, "say", say.c_str(), 1);   
                                li.eventSayCooldown = 12.0f;
                            }
                            if (e.actor > 0 && li.approachCooldown <= 0.0f) {   
                                wchar_t a[32];
                                swprintf_s(a, L"%d", e.actor);
                                BrainMailSetSlot(i, "come_to", a);
                                li.approachCooldown = 6.0f;
                            }
                        }
                        continue;
                    }
                    float bsE = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
                    float dxb = std::fabs(e.x - li.p.x) / bsE;
                    float dyb = std::fabs(e.y - li.p.y) / bsE;
                    float range = e.kind == PET_EV_EXPLODE ? 20.0f : 12.0f;
                    if (dxb > range || dyb > range) continue;
                    if (li.eventReactCooldown > 0.0f && e.kind != PET_EV_EXPLODE) continue;
                    auto LookEvent = [&](float dur) {
                        li.gazeId = 0; li.gazeWorld = true;
                        li.gazeWX = e.x; li.gazeWY = e.y; li.gazeWZ = li.p.z;
                        li.gazeT = dur;
                        li.p.facing = e.x >= li.p.x ? 1 : -1;
                        li.p.BreakIdleLook();
                    };
                    auto EventSay = [&](const wchar_t* line, float cd, int depth) {
                        if (li.eventSayCooldown > 0.0f) return;
                        BrainMailSetSlot(i, "say", line, depth);
                        li.eventSayCooldown = cd;
                    };
                    switch (e.kind) {
                    case PET_EV_BREAK:
                        LookEvent(1.6f);
                        if (li.emoteT <= 0.0f && (rand() % 100) < 55) PetSocialEmote(li, L"?", 1.4f);
                        li.eventReactCooldown = 1.8f;
                        break;
                    case PET_EV_PLACE:
                        LookEvent(1.6f);
                        if (e.actor > 0 && PetRelLevel(li.id, e.actor) >= 2 && (rand() % 100) < 30) {
                            PetSocialEmote(li, L"♪", 1.5f);
                            PetSocialWave(li, 0.9f);
                        } else if (li.emoteT <= 0.0f && (rand() % 100) < 40) {
                            PetSocialEmote(li, L"!", 1.2f);
                        }
                        li.eventReactCooldown = 1.8f;
                        break;
                    case PET_EV_EXPLODE:
                        LookEvent(2.6f);
                        if (li.emoteT <= 0.0f) PetSocialEmote(li, L"!", 2.0f);
                        PetSocialHop(li);
                        PetSocialSparkle(li, 4);
                        if (li.eventSayCooldown <= 0.0f) {
                            static const wchar_t* kLines[] = { L"哇！什么东西炸了？！", L"吓我一跳！", L"大家小心爆炸呀！" };
                            EventSay(kLines[rand() % 3], 25.0f, li.socialMaxDepth);
                        }
                        li.eventReactCooldown = 1.2f;
                        break;
                    case PET_EV_MOB_HIT:
                        LookEvent(1.8f);
                        if (e.actor > 0 && PetRelLevel(li.id, e.actor) >= 1) {
                            if (li.emoteT <= 0.0f) PetSocialEmote(li, L"♥", 1.6f);
                            PetSocialHop(li);
                            PetSocialSparkle(li, 2);
                            if ((rand() % 100) < 25) EventSay(L"加油！", 18.0f, li.socialMaxDepth);
                        } else if (li.emoteT <= 0.0f) {
                            PetSocialEmote(li, L"!", 1.4f);
                        }
                        li.eventReactCooldown = 2.0f;
                        break;
                    case PET_EV_PICKUP:
                        LookEvent(1.2f);
                        if (li.emoteT <= 0.0f && (rand() % 100) < 35) PetSocialEmote(li, L"♪", 1.4f);
                        PetSocialSparkle(li, 2);
                        li.eventReactCooldown = 2.0f;
                        break;
                    case PET_EV_SLEEP:
                        if (e.actor > 0 && PetRelLevel(li.id, e.actor) >= 1 && li.emoteT <= 0.0f) {
                            LookEvent(1.5f);
                            PetSocialEmote(li, L"♪", 1.6f);
                        }
                        li.eventReactCooldown = 3.0f;
                        break;
                    default: break;
                    }
                }
            }
        }
    }
    
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& a = g_pets[i];
        if (!a.alive) continue;
        if (!a.socialEnable || !a.socialEmoteEnable) continue;
        if (!(a.waveT > 0.0f || a.emoteT > 0.0f)) continue;
        for (int j = i + 1; j < PET_MAX; ++j) {
            Pet& b = g_pets[j];
            if (!b.alive) continue;
            if (!b.socialEnable || !b.socialEmoteEnable) continue;
            if (!(b.waveT > 0.0f || b.emoteT > 0.0f)) continue;
            float bs = BLOCK_PX * std::max(0.1f, a.p.pixelScale);
            if (std::fabs(a.p.x - b.p.x) > 3.5f * bs || std::fabs(a.p.y - b.p.y) > 2.5f * bs) continue;
            if (a.pairGainCooldown[b.id] > 0.0f) continue;
            a.pairGainCooldown[b.id] = 18.0f;
            b.pairGainCooldown[a.id] = 18.0f;
            PetRelAdd(a.id, b.id, 1, "together");
        }
    }
    if (g_ctrlSlot >= 0) return;   
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& li = g_pets[i];
        if (!li.alive || li.heardMsgs.empty()) continue;
        const int slot = i;
        for (auto& m : li.heardMsgs) {
            if (m.handled) continue;
            m.handled = true;
            if (m.age > 2.5f) continue;                                  
            li.socialNeed = std::max(0.0f, li.socialNeed - 20.0f);       
            Pet* sp = PetById(m.fromId);
            if (!sp || sp == &li) continue;
            const int relLv = PetRelLevel(li.id, m.fromId);
            const bool blocked = PetSocialBlocked(li) || !li.socialEnable;
            const std::wstring& txt = m.text;
            auto has = [&](const wchar_t* kw) { return txt.find(kw) != std::wstring::npos; };
            const bool named = m.targeted && !m.toAll;
            const bool greet = has(L"你好") || has(L"嗨") || has(L"早上好") || has(L"早安") || has(L"晚上好") ||
                               has(L"晚安") || has(L"hello") || has(L"Hello") || has(L"hi") || has(L"Hi");
            const bool call = has(L"过来") || has(L"一起") || has(L"来玩") || has(L"跟上") || has(L"跟我") ||
                              has(L"集合") || has(L"到我身边") || has(L"来吧");
            const bool question = has(L"?") || has(L"？") || has(L"吗") || has(L"什么") || has(L"怎么") ||
                                  has(L"为啥") || has(L"为什么");
            const bool praise = has(L"谢谢") || has(L"多谢") || has(L"厉害") || has(L"棒") || has(L"可爱") ||
                                has(L"喜欢") || has(L"加油");
            
            if (named && m.depth == 0) PetRelAdd(m.fromId, li.id, 1, "call");
            
            if (!blocked && li.socialApproach && li.approachCooldown <= 0.0f && sp->p.layer == 0) {
                float bs = BLOCK_PX * std::max(0.1f, li.p.pixelScale);
                float dx = sp->p.x - li.p.x, dy = sp->p.y - li.p.y;
                float distB = std::fabs(dx) / bs;
                bool want = false;
                if (named) want = true;                                        
                else if (call) want = ((rand() % 1000) < (450 + 150 * relLv));
                else if (m.toAll) want = ((rand() % 1000) < (250 + 120 * relLv));
                if (want && std::fabs(dy) <= 12.0f * bs && distB <= (float)li.socialRange) {
                    float faceDur = 3.0f + 0.4f * relLv;                       
                    
                    float followDur = (call && relLv >= 1) ? (3.0f + 2.0f * relLv) : 0.0f;
                    if (named && relLv >= 2) followDur = std::max(followDur, 2.5f);
                    
                    li.approachTarget = m.fromId;
                    li.approachDelay = named ? 1.8f : 1.2f;
                    li.approachFaceDur = faceDur;
                    li.approachFollowDur = followDur;
                    li.approachRel = relLv;
                    Glog("[social] pet%d approach scheduled -> pet%d named=%d call=%d rel=%d follow=%.1fs\n",
                         li.id, m.fromId, (int)named, (int)call, relLv, followDur);
                }
            }
            
            if (!blocked) {
                if (named) {                                                   
                    if (li.emoteT <= 0.0f) PetSocialEmote(li, L"!", 1.6f);
                    PetSocialHop(li);
                    PetSocialSparkle(li, 4);
                    if (greet || praise || relLv >= 2) PetSocialWave(li, 1.25f);
                } else if (greet) {                                            
                    if (relLv >= 1 || (rand() % 100) < 45) {
                        PetSocialEmote(li, L"♪", 1.8f);
                        PetSocialWave(li, 1.1f);
                        PetSocialSparkle(li, 3);
                    }
                } else if (praise) {                                           
                    PetSocialEmote(li, L"♥", 2.0f);
                    PetSocialHop(li);
                    PetSocialSparkle(li, 5);
                } else if (question) {                                         
                    if (li.emoteT <= 0.0f) PetSocialEmote(li, L"?", 1.6f);
                } else if (m.toAll && li.emoteT <= 0.0f) {
                    PetSocialEmote(li, L"!", 1.2f);
                    PetSocialSparkle(li, 2);
                }
            }
            
            if (m.depth >= li.socialMaxDepth) {                           
                if (m.targeted) Glog("[social] pet%d skip chain depth=%d from pet%d\n", li.id, m.depth, m.fromId);
                continue;
            }
            if (blocked) {
                if (m.targeted) Glog("[social] pet%d skip blocked from pet%d\n", li.id, m.fromId);
                continue;
            }
            if (li.socialCooldown > 0.0f) {
                if (m.targeted) Glog("[social] pet%d skip cooldown=%.1fs from pet%d\n", li.id, (double)li.socialCooldown, m.fromId);
                continue;
            }
            bool wantReply = false;
            if (named) {
                wantReply = true;                                         
            } else {
                
                const int p1000 = m.toAll ? 550 : 220;
                const int factor = relLv == 0 ? 75 : relLv == 1 ? 100 : relLv == 2 ? 130 : 160;
                wantReply = ((rand() % 1000) < (p1000 * factor / 100));
            }
            if (!wantReply) {
                Glog("[social] pet%d skip random from pet%d (rel=%d)\n", li.id, m.fromId, relLv);
                continue;
            }
            
            const float cdMul = relLv == 0 ? 1.15f : relLv == 1 ? 1.0f : relLv == 2 ? 0.85f : 0.70f;
            li.socialCooldown = (7.0f + (float)(rand() % 4000) / 1000.0f) * cdMul;
            bool llmStarted = false;
            if (AutoBrainMode(li.id)) {
                if (AutoBrainThinking(li.id)) {
                    li.socialCooldown = 0.0f;                            
                    Glog("[social] pet%d skip thinking from pet%d\n", li.id, m.fromId);
                    continue;
                }
                llmStarted = AutoBrainSocialReply(li.id, m.fromId, m.fromName, m.text, m.targeted, m.depth);
            }
            const int newDepth = m.depth + 1;
            if (llmStarted) {
                Glog("[social] pet%d llm reply start -> pet%d depth=%d rel=%d\n", li.id, m.fromId, newDepth, relLv);
            } else {
                std::wstring body = PetSocialLocalReply(m, li.id, relLv);
                std::wstring line = L"@" + std::to_wstring(m.fromId) + L" " + body;
                BrainMailSetSlot(slot, "say", line.c_str(), newDepth);
                Glog("[social] pet%d local reply -> pet%d depth=%d rel=%d\n", li.id, m.fromId, newDepth, relLv);
            }
        }
    }
    
    {
        LARGE_INTEGER perf1{}, freq{};
        QueryPerformanceCounter(&perf1);
        QueryPerformanceFrequency(&freq);
        if (freq.QuadPart > 0) {
            float ms = (float)(perf1.QuadPart - perf0.QuadPart) * 1000.0f / (float)freq.QuadPart;
            g_socialTickMs = g_socialTickMs * 0.95f + ms * 0.05f;
            if (ms > 8.0f) {
                static ULONGLONG s_lastSlowMs = 0;
                ULONGLONG now = GetTickCount64();
                if (now - s_lastSlowMs >= 5000) {
                    s_lastSlowMs = now;
                    Glog("[guard] SocialTick slow %.2fms events=%d\n", (double)ms, (int)g_petEvents.size());
                }
            }
        }
    }
}






static bool g_userActing = false;   
static bool CanPlaceGate(int col, int row, int deep, bool skipGate, int placeId = -1);
static bool CanPlaceAt(int col, int row, int deep) { return CanPlaceGate(col, row, deep, false); }

static bool SolidSupportCell(int col, int row) {
    for (int band = 0; band < 2; ++band) {
        const auto& w = band ? g_worldBg : g_world;
        auto it = w.find(CellKey(col, row));
        if (it == w.end()) continue;
        const mc::BlockProps* bp = mc::BlockById(it->second);
        if (bp && bp->noCollision) continue;
        return true;
    }
    return false;
}

static bool CanPlaceGate(int col, int row, int deep, bool skipGate, int placeId) {
    if (!skipGate && !(g_p.layer == 0 || g_p.layer == 3)) return false;   
    long long k = CellKey(col, row);
    
    
    if ((deep ? g_worldBg : g_world).count(k)) return false;
    bool sup;
    if (placeId == 133) {
        
        sup = falling::TorchSupported(col, row, deep);
    } else {
        sup = row == 0 || SolidSupportCell(col, row - 1) || SolidSupportCell(col, row + 1) ||
              SolidSupportCell(col - 1, row) || SolidSupportCell(col + 1, row);
    }
    if (!sup) return false;                                     
    const mc::BlockProps* pb = placeId >= 0 ? mc::BlockById(placeId) : nullptr;
    const bool noCollide = pb && pb->noCollision;               
    float bs2 = BLOCK_PX * g_scale;
    float halfP = 0.3f * bs2;
    float bx0 = g_worldOx + col * bs2;
    float byT = g_worldGround - (row + 1) * bs2;
    float zb0 = (float)deep, zb1 = zb0 + 1.0f;
    bool hitPet = false;   
    for (int pi = 0; pi < PET_MAX && !hitPet && !noCollide; ++pi) {
        if (!g_pets[pi].alive) continue;
        Player& op = g_pets[pi].p;
        float opH = (op.manualIn.sneak ? 1.5f : 1.8f) * bs2;
        if (op.x + halfP > bx0 && op.x - halfP < bx0 + bs2 &&
            op.y > byT && op.y - opH < byT + bs2 &&
            op.z + 0.3f > zb0 && op.z - 0.3f < zb1) hitPet = true;
    }
    return !hitPet;                                             
}


static void ConsumeHeldOneInSurvival() {
    if (!g_cur || g_cur->gameMode != GameMode::Survival) return;
    int sel = std::clamp(g_hotbarSel, 0, 8);
    ItemStack& st = g_cur->inv.slots[sel];
    if (!st.isEmpty()) ShrinkStack(st, 1);
}
static bool PlaceBlockGate(int col, int row, int deep, int id, bool skipGate, int torchAttach = -1);
static bool PlaceBlockAt(int col, int row, int deep, int id, int torchAttach = -1) {
    return PlaceBlockGate(col, row, deep, id, false, torchAttach);
}

static bool PlaceBlockGate(int col, int row, int deep, int id, bool skipGate, int torchAttach) {
    int attach = torchAttach;
    if (id == 133) {
        
        if (attach < 0) attach = falling::TorchAttachForPlacement(col, row, deep);
        if (attach < 0 || !falling::TorchAttachSupported(col, row, deep, attach)) return false;
    }
    if (!CanPlaceGate(col, row, deep, skipGate, id)) return false;
    (deep ? g_worldBg : g_world).emplace(CellKey(col, row), id);
    if (id == 133) falling::SetTorchAttach(col, row, deep, attach);   
    if (id == 124) furnace::GetOrCreate(deep, col, row);   
    if (id == chest::kChestBlock) chest::GetOrCreate(deep, col, row);   
    MarkLightDirty();
    Sound::PlayBlockSound(id, false);
    
    falling::NotifyCellChanged(col, row, deep);
    Glog("[%s] place %s cell=(%d,%d) id=%d\n", g_userActing ? "user" : "place",
         deep ? "bg" : "fg", col, row, id);
    if (!g_userActing) {
        ConsumeHeldOneInSurvival();   
        
        if (g_cur) {
            g_cur->placeSeq++;
            g_cur->lastPlaceCol = col; g_cur->lastPlaceRow = row;
            g_cur->lastPlaceDeep = deep; g_cur->lastPlaceId = id;
        }
        {
            float bsE = BLOCK_PX * g_scale;
            PetEventPush(PET_EV_PLACE, (g_cur && g_cur->alive) ? g_cur->id : 0, 0,
                         g_worldOx + (col + 0.5f) * bsE, g_worldGround - (row + 0.5f) * bsE, id);
        }
        g_p.Swing();   
    }
    return true;
}
static bool BreakBlockAt(int col, int row, bool isBg);
static bool g_noBlockDrops = false;   

static bool BreakBlockAt(int col, int row, bool isBg) {
    long long kk = CellKey(col, row);
    auto& w = isBg ? g_worldBg : g_world;
    auto it = w.find(kk);
    if (it == w.end()) return false;
    int kind = it->second;
    w.erase(it);
    
    
    
    if (kind == 124) furnace::OnBlockBroken(isBg ? 1 : 0, col, row, !g_noBlockDrops || g_userActing);
    if (kind == chest::kChestBlock) chest::OnBlockBroken(isBg ? 1 : 0, col, row, !g_noBlockDrops || g_userActing);
    MarkLightDirty();
    float bs2 = BLOCK_PX * g_scale;
    SpawnBreakBurst(g_worldOx + col * bs2, g_worldGround - row * bs2, bs2, kind, isBg ? 0 : 1);
    if (!g_userActing) g_p.Swing();   
    Sound::PlayBlockSound(kind, true);
    Glog("[%s] break %s cell=(%d,%d) id=%d\n", g_userActing ? "user" : "dig",
         isBg ? "bg" : "fg", col, row, kind);
    
    if (!g_noBlockDrops && !g_userActing)
        PetEventPush(PET_EV_BREAK, (g_cur && g_cur->alive) ? g_cur->id : 0, 0,
                     g_worldOx + (col + 0.5f) * bs2, g_worldGround - (row + 0.5f) * bs2, kind);
    
    
    
    
    
    
    
    
    
    bool survMode = g_cur && g_cur->alive && g_cur->gameMode == GameMode::Survival;
    if (!g_noBlockDrops && survMode) {
        const mc::BlockProps* bp = mc::BlockById(kind);
        int sel = std::clamp(g_hotbarSel, 0, 8);
        ItemStack destroyedWith = g_cur->inv.slots[sel];     
        bool canDestroy = mining::CorrectToolForHarvest(bp, destroyedWith);
        mining::ApplyToolWear(*g_cur, sel, bp);
        if (canDestroy) {
            
            
            survival::AddExhaustion(*g_cur, 0.005F);
            bool headPart = (kind == 131 || kind == 132);
            SpawnBlockLoot(col, row, kind, isBg, 0.0f, headPart);
        } else {
            Glog("[mine] no drop: id=%d(%s) requires correct tool; held=%d\n",
                 kind, bp && bp->vanilla ? bp->vanilla : "?", destroyedWith.item);
        }
    }
    
    if (IsBedId(kind)) {
        int want = (kind == 131) ? 132 : 131;
        for (int dc = -1; dc <= 1; dc += 2) {
            auto pit = w.find(CellKey(col + dc, row));
            if (pit != w.end() && pit->second == want) {
                int pk = pit->second;
                w.erase(pit);
                MarkLightDirty();
                SpawnBreakBurst(g_worldOx + (col + dc) * bs2, g_worldGround - row * bs2, bs2, pk, isBg ? 0 : 1);
                Sound::PlayBlockSound(pk, true);
                Glog("[dig] bed partner %s cell=(%d,%d) id=%d\n", isBg ? "bg" : "fg", col + dc, row, pk);
                falling::NotifyCellChanged(col + dc, row, isBg ? 1 : 0);
                break;
            }
        }
    }
    
    falling::NotifyCellChanged(col, row, isBg ? 1 : 0);
    return true;
}





static void DestroyAllWorldBlocksFull() {
    g_cur = &g_pets[0];
    g_noBlockDrops = true;   
    falling::SetSimulationEnabled(false);   
    std::vector<std::pair<int, int>> keys;
    keys.reserve(g_world.size() + g_worldBg.size());
    for (const auto& kv : g_world)
        keys.push_back({ (int)(kv.first >> 32), (int)(kv.first & 0xffffffff) });
    for (const auto& ck : keys) BreakBlockAt(ck.first, ck.second, false);
    keys.clear();
    for (const auto& kv : g_worldBg)
        keys.push_back({ (int)(kv.first >> 32), (int)(kv.first & 0xffffffff) });
    for (const auto& ck : keys) BreakBlockAt(ck.first, ck.second, true);
    g_noBlockDrops = false;
    
    g_world.clear();
    g_worldBg.clear();
    falling::ResetAll();     
    g_worldInit = false;
    MarkLightDirty();
}





static const int kUserPaletteIds[] = {
    chest::kChestBlock,                 
    124, 123, 133,                      
    129, 130, 4,                        
    3, 1, 2,                            
    52, 53,                             
    89, 75,                             
    2022, 2023, 2024, 2025, 2026, 2027, 2028, 2029,   
    2021, 2036, 2037,                   
    2000, 2001, 2002, 2003, 2011,       
    1001, 1005, 1013                    
};

struct UserLayout {
    float W, H, ox, oy;
    float chestPanelX, chestPanelY, chestPanelW, chestPanelH;
    float chestX, chestY, chestCell;
    float furX, furY;                  
    float palPanelX, palPanelY, palPanelW, palPanelH;
    float palX, palY, palCell;
};

static const int kUserFurnSlotX[3] = { 56, 56, 116 };
static const int kUserFurnSlotY[3] = { 17, 53, 35 };
static UserLayout UserUiLayout() {
    UserLayout L{};
    L.W = (float)(g_userReady ? g_ur.CanvasW() : (UINT)kUserW);
    L.H = (float)(g_userReady ? g_ur.CanvasH() : (UINT)kUserH);
    if (L.W < 100.0f) L.W = (float)kUserW;
    if (L.H < 100.0f) L.H = (float)kUserH;
    L.ox = std::floor((L.W - 720.0f) * 0.5f);
    L.oy = std::floor((L.H - 420.0f) * 0.5f);
    L.chestPanelX = L.ox + 22.0f;  L.chestPanelY = L.oy + 58.0f;
    L.chestPanelW = 366.0f;        L.chestPanelH = 286.0f;
    L.chestCell = 36.0f;
    L.chestX = L.chestPanelX + (L.chestPanelW - 9.0f * L.chestCell) * 0.5f;
    L.chestY = L.chestPanelY + 44.0f;
    L.furX = L.chestPanelX + (L.chestPanelW - 176.0f) * 0.5f;
    L.furY = L.chestPanelY + 44.0f;
    L.palPanelX = L.ox + 402.0f;   L.palPanelY = L.oy + 58.0f;
    L.palPanelW = 296.0f;          L.palPanelH = 286.0f;
    L.palCell = 40.0f;
    L.palX = L.palPanelX + (L.palPanelW - 7.0f * L.palCell) * 0.5f;
    L.palY = L.palPanelY + 44.0f;
    return L;
}
static void EnsureUserPalette() {
    if (!g_userPalette.empty()) return;
    g_userPalette.assign(std::begin(kUserPaletteIds), std::end(kUserPaletteIds));
}
static const char* UserItemName(int id) {
    if (id < 0) return "-";
    if (const mc::BlockProps* b = mc::BlockById(id)) return b->vanilla;
    if (const mc::ItemProps* it = mc::ItemById(id)) return it->vanilla;
    return "?";
}

static void UserUiClick(int px, int py, bool rightBtn);
static LRESULT CALLBACK UserWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_LBUTTONDOWN:
        if (g_userMode) UserUiClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), false);
        return 0;
    case WM_RBUTTONDOWN:
        if (g_userMode) UserUiClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), true);
        return 0;
    case WM_SIZE:
        if (g_userReady && wp != SIZE_MINIMIZED) {
            UINT cw = (UINT)LOWORD(lp), ch = (UINT)HIWORD(lp);
            if (cw >= 320 && ch >= 240) g_ur.SetCanvasSize(cw, ch);
        }
        return 0;
    case WM_CLOSE:
        UserSetMode(false);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static bool UserUiEnsure() {
    EnsureUserPalette();
    if (g_userReady && g_userHwnd) return true;
    if (!g_worldReady) return false;   
    static bool s_reg = false;
    if (!s_reg) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = UserWndProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"PET_USER";
        RegisterClassExW(&wc);
        s_reg = true;
    }
    RECT rc{ 0, 0, kUserW, kUserH };
    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    DWORD ex = WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int wx = wa.left + 30, wy = wa.top + 60;
    g_userHwnd = CreateWindowExW(ex, L"PET_USER", L"WinCraft 玩家模式 - 放方块 / 开箱子", style,
                                 wx, wy, rc.right - rc.left, rc.bottom - rc.top,
                                 nullptr, nullptr, g_hInst, nullptr);
    if (!g_userHwnd) { Glog("[user] CreateWindow failed err=%lu\n", GetLastError()); return false; }
    if (!g_ur.Init(g_userHwnd, (UINT)kUserW, (UINT)kUserH)) {
        Glog("[user] UI renderer init failed\n");
        DestroyWindow(g_userHwnd);
        g_userHwnd = nullptr;
        return false;
    }
    if (!g_mcPath.empty()) g_ur.SetMcRoot(g_mcPath);   
    g_ur.LoadFontFromMc();
    g_ur.LoadBlockTextures();
    g_ur.SetClearColor(0.045f, 0.050f, 0.065f, 1.0f);
    RECT cr{};
    GetClientRect(g_userHwnd, &cr);
    if (cr.right >= 320 && cr.bottom >= 240) g_ur.SetCanvasSize((UINT)cr.right, (UINT)cr.bottom);
    g_userReady = true;
    Glog("[user] UI window ready canvas=%ux%u\n", g_ur.CanvasW(), g_ur.CanvasH());
    return true;
}

static void UserSetMode(bool on) {
    if (on == g_userMode) return;
    if (on) {
        if (!g_worldReady) { Glog("[user] enter ignored: world not ready\n"); return; }
        if (g_ctrlSlot >= 0) DisableUserManualIf(g_ctrlSlot);   
        g_userMode = true;
        for (int i = 0; i < PET_MAX; ++i) g_pets[i].bandSync = -1;   
        bool escNow = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
        g_userPrevEsc = escNow;
        g_userPrevL = g_userPrevR = false;
        if (g_worldHwnd) {   
            LONG_PTR s = GetWindowLongPtrW(g_worldHwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(g_worldHwnd, GWL_EXSTYLE, s & ~WS_EX_TRANSPARENT);
            SetWindowPos(g_worldHwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        if (g_userReady && g_userHwnd)
            SetWindowPos(g_userHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        Glog("[user] enter player mode sel=%d\n", g_userSelBlock);
    } else {
        if (g_uContKind != 0) UserCloseContainer();
        chest::CloseAllOpened();
        g_userCarried.clear();
        g_userCarriedCreative = false;
        g_userMode = false;
        for (int i = 0; i < PET_MAX; ++i) g_pets[i].bandSync = -1;   
        if (g_worldHwnd) {   
            LONG_PTR s = GetWindowLongPtrW(g_worldHwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(g_worldHwnd, GWL_EXSTYLE, s | WS_EX_TRANSPARENT);
            SetWindowPos(g_worldHwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        if (g_userHwnd) ShowWindow(g_userHwnd, SW_HIDE);
        Glog("[user] leave player mode\n");
    }
}


static ItemStack* UserContSlotPtr(int idx) {
    if (g_uContKind == 1) return chest::SlotPtr(g_uContBand, g_uContCol, g_uContRow, idx);
    if (g_uContKind == 2) {
        furnace::State* st = furnace::Find(g_uContBand, g_uContCol, g_uContRow);
        if (!st) st = &furnace::GetOrCreate(g_uContBand, g_uContCol, g_uContRow);
        return (st && idx >= 0 && idx < 3) ? &st->items[idx] : nullptr;
    }
    return nullptr;
}
static int UserWorldBlockAt(int band, int col, int row) {
    const auto& m = (band == 0) ? g_world : g_worldBg;
    auto it = m.find(CellKey(col, row));
    return it != m.end() ? it->second : -1;
}

static void UserOpenChest(int band, int col, int row) {
    if (!chest::IsChestBlockAt(band, col, row)) return;
    if (g_uContKind != 0) UserCloseContainer();
    chest::OpenAt(band, col, row);
    g_uContKind = 1; g_uContBand = band; g_uContCol = col; g_uContRow = row;
    g_userCarried.clear();
    g_userCarriedCreative = false;
    Glog("[user] open chest band=%d cell=(%d,%d) slots=%d\n",
         band, col, row, chest::SlotCountAt(band, col, row));
}

static void UserOpenFurnace(int band, int col, int row) {
    if (UserWorldBlockAt(band, col, row) != 124) return;
    if (g_uContKind != 0) UserCloseContainer();
    furnace::GetOrCreate(band, col, row);
    g_uContKind = 2; g_uContBand = band; g_uContCol = col; g_uContRow = row;
    g_userCarried.clear();
    g_userCarriedCreative = false;
    Glog("[user] open furnace band=%d cell=(%d,%d)\n", band, col, row);
}

static void UserCloseContainer() {
    if (g_uContKind == 0) { g_userCarried.clear(); return; }
    const int kind = g_uContKind, b = g_uContBand, c = g_uContCol, r = g_uContRow;
    if (g_userCarriedCreative) {   
        g_userCarried.clear();
        g_userCarriedCreative = false;
    }
    ItemStack beforeIn;
    furnace::Ref fr{ b, c, r };
    if (kind == 2) {
        if (ItemStack* s0 = UserContSlotPtr(0)) beforeIn = *s0;
    }
    if (!g_userCarried.isEmpty()) {
        
        ItemStack left = g_userCarried;
        const int n = (kind == 1) ? chest::SlotCountAt(b, c, r) : 3;
        for (int pass = 0; pass < 2 && !left.isEmpty(); ++pass) {
            for (int i = 0; i < n && !left.isEmpty(); ++i) {
                if (kind == 2 && !furnace::CanPlaceItem(i, left)) continue;   
                ItemStack* s = UserContSlotPtr(i);
                if (!s) continue;
                if (pass == 0) {
                    if (s->isEmpty() || s->item != left.item || s->damage != left.damage) continue;
                    const int maxS = std::max(1, mc::MaxStackSize(left.item));
                    const int room = maxS - s->count;
                    if (room <= 0) continue;
                    const int mv = std::min(room, left.count);
                    s->count += mv;
                    left.count -= mv;
                    if (left.count <= 0) left.clear();
                } else if (s->isEmpty()) {
                    *s = left;
                    left.clear();
                }
            }
        }
        if (kind == 2) furnace::NotifyInputChanged(fr, beforeIn);
        if (!left.isEmpty()) DropStackAtCell(c, r, b, left.item, left.count);
        g_userCarried.clear();
    }
    if (kind == 1) chest::CloseAt(b, c, r);
    g_uContKind = 0; g_uContBand = -1; g_uContCol = g_uContRow = 0;
    Glog("[user] close %s band=%d cell=(%d,%d)\n", kind == 1 ? "chest" : "furnace", b, c, r);
}

static void UserSlotClick(int idx, bool rightBtn) {
    if (g_uContKind == 0) return;
    ItemStack* s = UserContSlotPtr(idx);
    if (!s) return;
    const bool furn = (g_uContKind == 2);
    const furnace::Ref fr{ g_uContBand, g_uContCol, g_uContRow };
    ItemStack beforeIn;
    if (furn && idx == 0) beforeIn = *s;
    auto mayPlace = [&](const ItemStack& st) { return !furn || furnace::CanPlaceItem(idx, st); };
    ItemStack& C = g_userCarried;
    if (!rightBtn) {
        
        if (C.isEmpty()) {
            if (!s->isEmpty()) { C = *s; s->clear(); g_userCarriedCreative = false; }
        } else if (s->isEmpty()) {
            if (mayPlace(C)) { *s = C; C.clear(); g_userCarriedCreative = false; }
        } else if (s->item == C.item && s->damage == C.damage) {
            const int maxS = std::max(1, mc::MaxStackSize(s->item));
            const int mv = std::min(std::max(0, maxS - s->count), C.count);
            if (mv > 0 && mayPlace(C)) {
                s->count += mv; C.count -= mv;
                if (C.count <= 0) { C.clear(); g_userCarriedCreative = false; }
            }
        } else if (mayPlace(C)) {
            std::swap(*s, C);
            g_userCarriedCreative = false;   
        }
    } else {
        
        if (C.isEmpty()) {
            if (!s->isEmpty()) {
                const int take = (s->count + 1) / 2;
                C = *s; C.count = take;
                s->count -= take;
                if (s->count <= 0) s->clear();
                g_userCarriedCreative = false;
            }
        } else if (!s->isEmpty() && s->item == C.item && s->damage == C.damage) {
            const int maxS = std::max(1, mc::MaxStackSize(s->item));
            if (s->count < maxS && mayPlace(C)) {
                s->count += 1; C.count -= 1;
                if (C.count <= 0) { C.clear(); g_userCarriedCreative = false; }
            }
        } else if (s->isEmpty()) {
            if (mayPlace(C)) {
                *s = C; s->count = 1; C.count -= 1;
                if (C.count <= 0) { C.clear(); g_userCarriedCreative = false; }
            }
        }
    }
    if (furn && idx == 0) furnace::NotifyInputChanged(fr, beforeIn);   
    Glog("[user] %s slot=%d -> slot(id=%d x%d) carried(id=%d x%d)\n",
         furn ? "furnace" : "chest", idx, s->isEmpty() ? -1 : s->item, s->isEmpty() ? 0 : s->count,
         C.isEmpty() ? -1 : C.item, C.isEmpty() ? 0 : C.count);
}

static void UserUiClick(int px, int py, bool rightBtn) {
    if (!g_userMode) return;
    EnsureUserPalette();
    const UserLayout L = UserUiLayout();
    const float fx = (float)px, fy = (float)py;
    
    const int pcols = 7, pcnt = (int)g_userPalette.size();
    for (int i = 0; i < pcnt; ++i) {
        const int ix = i % pcols, iy = i / pcols;
        const float x0 = L.palX + ix * L.palCell, y0 = L.palY + iy * L.palCell;
        if (fx >= x0 && fx < x0 + L.palCell && fy >= y0 && fy < y0 + L.palCell) {
            const int id = g_userPalette[i];
            g_userSelBlock = IsItem(id) ? -1 : id;
            if (g_uContKind != 0) {   
                const int n = rightBtn ? 1 : std::max(1, mc::MaxStackSize(id));
                g_userCarried = MakeItemStack(id, n);
                g_userCarriedCreative = true;
                Glog("[user] palette pick id=%d x%d sel=%d\n", id, g_userCarried.count, g_userSelBlock);
            } else {                     
                g_userCarried.clear();
                g_userCarriedCreative = false;
                Glog("[user] palette select id=%d sel=%d\n", id, g_userSelBlock);
            }
            return;
        }
    }
    
    if (g_uContKind == 1) {
        const int n = chest::SlotCountAt(g_uContBand, g_uContCol, g_uContRow);
        for (int i = 0; i < n; ++i) {
            const int ix = i % 9, iy = i / 9;
            const float x0 = L.chestX + ix * L.chestCell, y0 = L.chestY + iy * L.chestCell;
            if (fx >= x0 && fx < x0 + L.chestCell && fy >= y0 && fy < y0 + L.chestCell) {
                UserSlotClick(i, rightBtn);
                return;
            }
        }
    } else if (g_uContKind == 2) {
        for (int i = 0; i < 3; ++i) {
            const float x0 = L.furX + kUserFurnSlotX[i], y0 = L.furY + kUserFurnSlotY[i];
            if (fx >= x0 - 1 && fx < x0 + 17 && fy >= y0 - 1 && fy < y0 + 17) {
                UserSlotClick(i, rightBtn);
                return;
            }
        }
    }
}

static void UserWorldClick(int sx, int sy, bool rightBtn, bool shift) {
    if (!g_userMode) return;
    if (g_uContKind != 0) { UserCloseContainer(); return; }   
    const float bs = BLOCK_PX * g_scale;
    if (bs <= 0.1f) return;
    const int col = (int)std::floor(((float)sx - g_worldOx) / bs);
    const int row = (int)std::floor((g_worldGround - (float)sy) / bs);
    if (row < 0) return;   
    const long long key = CellKey(col, row);
    auto fgIt = g_world.find(key);
    auto bgIt = g_worldBg.find(key);
    const bool fgE = fgIt != g_world.end();
    const bool bgE = bgIt != g_worldBg.end();
    const int fgId = fgE ? fgIt->second : -1;
    const int bgId = bgE ? bgIt->second : -1;
    if (!rightBtn) {
        
        if (!fgE && !bgE) return;
        const bool isBg = !fgE;
        const int brokenId = isBg ? bgId : fgId;
        const bool prevDrops = g_noBlockDrops;
        g_userActing = true;
        g_noBlockDrops = true;   
        BreakBlockAt(col, row, isBg);
        g_noBlockDrops = prevDrops;
        g_userActing = false;
        Glog("[user] break id=%d at (%d,%d) band=%d\n", brokenId, col, row, isBg ? 1 : 0);
        return;
    }
    
    if (!shift) {
        auto contKind = [](int id) -> int {
            return id == chest::kChestBlock ? 1 : (id == 124 ? 2 : 0);
        };
        if (fgE) {   
            if (contKind(fgId)) {
                if (contKind(fgId) == 1) UserOpenChest(0, col, row);
                else UserOpenFurnace(0, col, row);
                return;
            }
        } else if (bgE && contKind(bgId)) {   
            if (contKind(bgId) == 1) UserOpenChest(1, col, row);
            else UserOpenFurnace(1, col, row);
            return;
        }
    }
    
    const int id = g_userSelBlock;
    if (id < 0 || IsItem(id)) return;
    int band = -1;
    if (!bgE) band = 1;
    else if (!fgE) band = 0;
    if (band < 0) { Glog("[user] place blocked: cell full (%d,%d)\n", col, row); return; }
    g_userActing = true;
    const bool ok = PlaceBlockGate(col, row, band, id, true);
    g_userActing = false;
    if (ok) Glog("[user] placed id=%d at (%d,%d) band=%d\n", id, col, row, band);
}

static void UserPollInput() {
    if (!g_userMode) return;
    const bool esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (esc && !g_userPrevEsc) {
        if (g_uContKind != 0) UserCloseContainer();
        else UserSetMode(false);
    }
    g_userPrevEsc = esc;
    
    if (g_uContKind == 1 && !chest::IsChestBlockAt(g_uContBand, g_uContCol, g_uContRow))
        UserCloseContainer();
    else if (g_uContKind == 2 && UserWorldBlockAt(g_uContBand, g_uContCol, g_uContRow) != 124)
        UserCloseContainer();
}

static void RenderUserUI() {
    if (!g_userMode) {
        if (g_userHwnd && IsWindowVisible(g_userHwnd)) ShowWindow(g_userHwnd, SW_HIDE);
        return;
    }
    if (!UserUiEnsure()) return;
    EnsureUserPalette();
    if (g_userHwnd && !IsWindowVisible(g_userHwnd))
        SetWindowPos(g_userHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    else if (g_userHwnd && GetWindow(g_userHwnd, GW_HWNDPREV))   
        SetWindowPos(g_userHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    const UserLayout L = UserUiLayout();
    g_ur.BeginFrame();
    auto quad = [&](float x0, float y0, float x1, float y1, float z,
                    float r, float g, float b, float a) {
        g_ur.PushUiTexCol(x0, y0, x1, y1, z, Renderer::GT_WHITE, 0.0f, 0.0f, 1.0f, 1.0f, a, r, g, b);
    };
    auto panel = [&](float x0, float y0, float w, float h) {
        quad(x0 - 2, y0 - 2, x0 + w + 2, y0 + h + 2, 0.158f, 0.33f, 0.37f, 0.45f, 1.0f);
        quad(x0, y0, x0 + w, y0 + h, 0.150f, 0.115f, 0.130f, 0.170f, 1.0f);
    };
    
    quad(0, 0, L.W, L.H, 0.20f, 0.045f, 0.050f, 0.065f, 1.0f);
    quad(0, 0, L.W, 36, 0.19f, 0.10f, 0.13f, 0.19f, 1.0f);
    quad(0, 34, L.W, 36, 0.185f, 0.32f, 0.45f, 0.72f, 1.0f);
    g_ur.PushUiText("PLAYER MODE", L.ox + 18, L.oy + 11, 1.5f, 0.03f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    g_ur.PushUiText("ESC: close container / exit", L.ox + 720 - 214, L.oy + 14, 1.0f, 0.03f, 0.72f, 0.78f, 0.90f, 1.0f, true);

    POINT cp{};
    GetCursorPos(&cp);
    if (g_userHwnd) ScreenToClient(g_userHwnd, &cp);
    const float mx = (float)cp.x, my = (float)cp.y;

    
    panel(L.chestPanelX, L.chestPanelY, L.chestPanelW, L.chestPanelH);
    const bool contOpen = (g_uContKind != 0);
    const int chestSlots = (g_uContKind == 1) ? chest::SlotCountAt(g_uContBand, g_uContCol, g_uContRow) : 0;
    char buf[256];
    auto drawSlotCount = [&](const ItemStack& st, float x0, float y0, float cell) {
        if (st.count <= 1) return;
        snprintf(buf, sizeof(buf), "%d", st.count);
        const float tw = g_ur.UiTextWidth(buf, 1.0f);
        g_ur.PushUiText(buf, x0 + cell - 3 - tw, y0 + cell - 11, 1.0f, 0.03f,
                        1.0f, 1.0f, 1.0f, 1.0f, true);
    };
    auto drawVanillaSlot = [&](const ItemStack* s, float x0, float y0) {
        const bool hover = mx >= x0 - 1 && mx < x0 + 17 && my >= y0 - 1 && my < y0 + 17;
        if (hover) quad(x0 - 1, y0 - 1, x0 + 17, y0 + 17, 0.070f, 0.50f, 0.72f, 1.0f, 0.85f);
        if (!s || s->isEmpty()) return;
        g_ur.PushItemIcon(s->item, x0 + 8.0f, y0 + 8.0f, 10.0f, 1.0f, 0.04f);
        if (s->count > 1) {
            snprintf(buf, sizeof(buf), "%d", s->count);
            const float tw = g_ur.UiTextWidth(buf, 1.0f);
            g_ur.PushUiText(buf, x0 + 16 - tw, y0 + 7, 1.0f, 0.03f, 1.0f, 1.0f, 1.0f, 1.0f, true);
        }
    };
    if (g_uContKind == 1) {
        snprintf(buf, sizeof(buf), "CHEST  %d SLOTS%s", chestSlots, chestSlots > 27 ? "  (DOUBLE)" : "");
        g_ur.PushUiText(buf, L.chestPanelX + 10, L.chestPanelY + 11, 1.25f, 0.03f, 1.0f, 0.86f, 0.42f, 1.0f, true);
        for (int i = 0; i < chestSlots; ++i) {
            const int ix = i % 9, iy = i / 9;
            const float x0 = L.chestX + ix * L.chestCell, y0 = L.chestY + iy * L.chestCell;
            const bool hover = mx >= x0 && mx < x0 + L.chestCell && my >= y0 && my < y0 + L.chestCell;
            if (hover) quad(x0 - 2, y0 - 2, x0 + L.chestCell + 2, y0 + L.chestCell + 2, 0.119f, 0.50f, 0.72f, 1.0f, 1.0f);
            quad(x0, y0, x0 + L.chestCell, y0 + L.chestCell, 0.120f, 0.30f, 0.33f, 0.40f, 1.0f);
            quad(x0 + 1, y0 + 1, x0 + L.chestCell - 1, y0 + L.chestCell - 1, 0.116f, 0.135f, 0.150f, 0.190f, 1.0f);
            ItemStack* s = chest::SlotPtr(g_uContBand, g_uContCol, g_uContRow, i);
            if (s && !s->isEmpty()) {
                g_ur.PushItemIcon(s->item, x0 + L.chestCell * 0.5f, y0 + L.chestCell * 0.5f,
                                  L.chestCell * 0.52f, 1.0f, 0.04f);
                drawSlotCount(*s, x0, y0, L.chestCell);
            }
        }
    } else if (g_uContKind == 2) {
        g_ur.PushUiText("FURNACE  (input / fuel / output)", L.chestPanelX + 10, L.chestPanelY + 11, 1.25f, 0.03f,
                        1.0f, 0.60f, 0.34f, 1.0f, true);
        
        g_ur.PushUiTex(L.furX, L.furY, L.furX + 176.0f, L.furY + 166.0f, 0.090f, Renderer::GT_FURNACE,
                       0.0f, 0.0f, 176.0f / 256.0f, 166.0f / 256.0f, 1.0f);
        furnace::State* st = furnace::Find(g_uContBand, g_uContCol, g_uContRow);
        if (st && st->fuelLeft > 0) {
            const int litSpan = st->fuelSpan == 0 ? 200 : st->fuelSpan;
            const float litRatio = std::clamp((float)st->fuelLeft / (float)litSpan, 0.0f, 1.0f);
            int flameHeight = std::clamp((int)std::ceil(litRatio * 13.0f) + 1, 0, 14);
            if (flameHeight > 0) {
                const float top = L.furY + 36.0f + (14.0f - (float)flameHeight);
                const float bot = L.furY + 36.0f + 14.0f;
                g_ur.PushUiTex(L.furX + 56.0f, top, L.furX + 70.0f, bot, 0.085f, Renderer::GT_FURNACE_LIT,
                               0.0f, (14.0f - (float)flameHeight) / 14.0f, 1.0f, 1.0f, 1.0f);
            }
        }
        const float burnRatio = (st && st->cookSpan != 0 && st->cookDone != 0)
                                    ? std::clamp((float)st->cookDone / (float)st->cookSpan, 0.0f, 1.0f)
                                    : 0.0f;
        const int arrowWidth = std::clamp((int)std::ceil(burnRatio * 24.0f), 0, 24);
        if (arrowWidth > 0) {
            g_ur.PushUiTex(L.furX + 79.0f, L.furY + 34.0f, L.furX + 79.0f + (float)arrowWidth, L.furY + 50.0f,
                           0.085f, Renderer::GT_FURNACE_BURN, 0.0f, 0.0f, (float)arrowWidth / 24.0f, 1.0f, 1.0f);
        }
        for (int i = 0; i < 3; ++i)
            drawVanillaSlot(UserContSlotPtr(i), L.furX + kUserFurnSlotX[i], L.furY + kUserFurnSlotY[i]);
        g_ur.PushUiText("Pick items from the palette on the right, then click slots.",
                        L.chestPanelX + 10, L.chestPanelY + 232, 1.0f, 0.03f, 0.70f, 0.75f, 0.84f, 1.0f, true);
        g_ur.PushUiText("Input: raw iron / ore / food   Fuel: coal / planks / sticks",
                        L.chestPanelX + 10, L.chestPanelY + 246, 1.0f, 0.03f, 0.70f, 0.75f, 0.84f, 1.0f, true);
    } else {
        g_ur.PushUiText("CONTAINER", L.chestPanelX + 10, L.chestPanelY + 11, 1.25f, 0.03f, 0.62f, 0.66f, 0.76f, 1.0f, true);
        g_ur.PushUiText("Right-click a chest or furnace in the world", L.chestPanelX + 10, L.chestPanelY + 46, 1.0f,
                        0.03f, 0.72f, 0.76f, 0.86f, 1.0f, true);
        g_ur.PushUiText("LMB breaks the block (foreground first).", L.chestPanelX + 10, L.chestPanelY + 66, 1.0f,
                        0.03f, 0.62f, 0.66f, 0.76f, 1.0f, true);
        g_ur.PushUiText("RMB places the selected block: wallpaper layer first,", L.chestPanelX + 10, L.chestPanelY + 86, 1.0f,
                        0.03f, 0.62f, 0.66f, 0.76f, 1.0f, true);
        g_ur.PushUiText("then RMB again on the same cell places a foreground layer.", L.chestPanelX + 10, L.chestPanelY + 102, 1.0f,
                        0.03f, 0.62f, 0.66f, 0.76f, 1.0f, true);
    }

    
    panel(L.palPanelX, L.palPanelY, L.palPanelW, L.palPanelH);
    g_ur.PushUiText("CREATIVE PALETTE", L.palPanelX + 10, L.palPanelY + 11, 1.25f, 0.03f,
                    0.55f, 0.88f, 0.62f, 1.0f, true);
    const int pcols = 7, pcnt = (int)g_userPalette.size();
    for (int i = 0; i < pcnt; ++i) {
        const int ix = i % pcols, iy = i / pcols;
        const float x0 = L.palX + ix * L.palCell, y0 = L.palY + iy * L.palCell;
        const int id = g_userPalette[i];
        const bool hover = mx >= x0 && mx < x0 + L.palCell && my >= y0 && my < y0 + L.palCell;
        const bool carried = (!g_userCarried.isEmpty() && g_userCarried.item == id);
        const bool selected = (g_userSelBlock == id);
        if (hover) quad(x0 - 2, y0 - 2, x0 + L.palCell + 2, y0 + L.palCell + 2, 0.119f, 0.50f, 0.72f, 1.0f, 1.0f);
        else if (carried) quad(x0 - 2, y0 - 2, x0 + L.palCell + 2, y0 + L.palCell + 2, 0.119f, 0.92f, 0.94f, 0.98f, 1.0f);
        else if (selected) quad(x0 - 2, y0 - 2, x0 + L.palCell + 2, y0 + L.palCell + 2, 0.119f, 1.0f, 0.82f, 0.25f, 1.0f);
        quad(x0, y0, x0 + L.palCell, y0 + L.palCell, 0.120f, 0.30f, 0.33f, 0.40f, 1.0f);
        quad(x0 + 1, y0 + 1, x0 + L.palCell - 1, y0 + L.palCell - 1, 0.116f, 0.155f, 0.170f, 0.215f, 1.0f);
        g_ur.PushItemIcon(id, x0 + L.palCell * 0.5f, y0 + L.palCell * 0.5f, L.palCell * 0.52f, 1.0f, 0.04f);
    }

    
    const float ty = L.oy + 344.0f;
    g_ur.PushUiText("WORLD  LMB: break block (foreground first)   RMB: open container / place selected block   Shift+RMB: force place",
                    L.ox + 16, ty, 1.0f, 0.03f, 0.86f, 0.90f, 0.96f, 1.0f, true);
    g_ur.PushUiText("PLACE  first RMB = wallpaper layer (behind pets); RMB again on that cell = foreground layer on top",
                    L.ox + 16, ty + 12, 1.0f, 0.03f, 0.86f, 0.90f, 0.96f, 1.0f, true);
    g_ur.PushUiText("PANEL  LMB: take / deposit stack   RMB: take half / place one   ESC: close container / exit mode",
                    L.ox + 16, ty + 24, 1.0f, 0.03f, 0.86f, 0.90f, 0.96f, 1.0f, true);
    const char* selName = g_userSelBlock >= 0 ? UserItemName(g_userSelBlock) : "(none)";
    if (g_userCarried.isEmpty())
        snprintf(buf, sizeof(buf), "Selected: %s (#%d)   Hand: empty   Put items into a chest; AI pets will withdraw what they need.",
                 selName, g_userSelBlock);
    else
        snprintf(buf, sizeof(buf), "Selected: %s (#%d)   Hand: %s x%d   Put items into a chest/furnace; AI pets withdraw what they need.",
                 selName, g_userSelBlock, UserItemName(g_userCarried.item), g_userCarried.count);
    g_ur.PushUiText(buf, L.ox + 16, ty + 38, 1.0f, 0.03f, 1.0f, 0.86f, 0.42f, 1.0f, true);

    
    if (!g_userCarried.isEmpty()) {
        g_ur.PushItemIcon(g_userCarried.item, mx, my, 22.0f, 1.0f, 0.025f);
        if (g_userCarried.count > 1) {
            snprintf(buf, sizeof(buf), "%d", g_userCarried.count);
            const float tw = g_ur.UiTextWidth(buf, 1.0f);
            g_ur.PushUiText(buf, mx + 15 - tw, my + 4, 1.0f, 0.02f, 1.0f, 1.0f, 1.0f, 1.0f, true);
        }
    }
    g_ur.EndFrame();
}

static bool g_guardFailed = false;
static void GuardFail(const char* why) {
    if (g_guardFailed) return;
    g_guardFailed = true;
    Glog("[guard] display invariant failed: %s -> exit main process\n", why);
    PostQuitMessage(0);
}



static bool GuardDisplayInvariants(const DisplayEnv& expect, bool afterApply) {
    if (!EnvLayoutEqual(g_disp, expect)) { GuardFail("applied env mismatch"); return false; }
    if (std::fabs(g_scale - ScaleFromDpi(expect.dpi)) > 1e-3f) { GuardFail("scale != dpi formula"); return false; }
    if (afterApply && (!g_world.empty() || !g_worldBg.empty())) { GuardFail("blocks remain after change"); return false; }
    if (!std::isfinite(g_worldGround) || std::fabs(g_worldGround - expect.groundY) > 0.5f) {
        GuardFail("world ground anchor mismatch"); return false;
    }
    if (!std::isfinite(g_worldOx)) { GuardFail("world ox not finite"); return false; }
    int sw = expect.screenW, sh = expect.screenH;
    int stripTop = (int)g_worldStripTop;
    if (g_worldReady && g_worldHwnd) {
        if (g_cw3d != sw || g_ch3d != sh - stripTop) { GuardFail("world canvas size mismatch"); return false; }
        if (g_wr.CanvasW() != (UINT)sw || g_wr.CanvasH() != (UINT)(sh - stripTop)) {
            GuardFail("world renderer size mismatch"); return false;
        }
        RECT wr{}; GetWindowRect(g_worldHwnd, &wr);
        if (wr.top != stripTop || wr.right - wr.left != sw || wr.bottom - wr.top != sh - stripTop) {
            GuardFail("world window rect mismatch"); return false;
        }
    }
    if (g_foreReady && g_foreHwnd) {
        if (g_fr.CanvasW() != (UINT)sw || g_fr.CanvasH() != (UINT)(sh - stripTop)) {
            GuardFail("fore renderer size mismatch"); return false;
        }
    }
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& pt = g_pets[i];
        if (!pt.alive) continue;
        Player& p = pt.p;
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) { GuardFail("pet position not finite"); return false; }
        if (!pt.r) { GuardFail("pet renderer missing"); return false; }
        if (pt.cw != pt.r->CanvasW() || pt.ch != pt.r->CanvasH()) {
            GuardFail("pet canvas mismatch"); return false;
        }
        if (std::fabs(p.pixelScale - g_scale) > 1e-3f) { GuardFail("pet pixelScale mismatch"); return false; }
        if (p.layer == 0 && std::fabs(p.groundY - expect.groundY) > 0.5f) {
            GuardFail("pet ground mismatch"); return false;
        }
        if (p.layer == 0 && !pt.grabbing && !p.grabbed && !pt.pendDown) {
            if (p.x < (float)expect.work.left - 1.0f || p.x > (float)expect.work.right + 1.0f) {
                GuardFail("pet x outside work area"); return false;
            }
            if (p.y > expect.groundY + 2.0f) { GuardFail("pet below ground"); return false; }
        }
        int expWx = (int)std::floor(p.x - pt.cw * 0.5f);
        int expWy = (int)std::floor(p.y - (pt.ch - 6.0f));
        if (afterApply && pt.hwnd) {
            if (pt.lastWx != expWx || pt.lastWy != expWy) { GuardFail("pet window anchor offset"); return false; }
        }
        
        if (!pt.grabbing && !p.grabbed && !pt.pendDown && pt.hwnd && IsWindow(pt.hwnd) &&
            IsWindowVisible(pt.hwnd) && GetTickCount64() >= g_guardSkipWinUntil) {
            RECT wr{};
            if (GetWindowRect(pt.hwnd, &wr)) {
                if (std::abs((int)(wr.right - wr.left) - (int)pt.cw) > 1 ||
                    std::abs((int)(wr.bottom - wr.top) - (int)pt.ch) > 1 ||
                    std::abs((int)wr.left - expWx) > 1 || std::abs((int)wr.top - expWy) > 1) {
                    GuardFail("pet window offset/mismatch"); return false;
                }
            }
        }
    }
    if (g_viewReady && g_viewHwnd && IsWindow(g_viewHwnd) && IsWindowVisible(g_viewHwnd)) {
        RECT cr{}; GetClientRect(g_viewHwnd, &cr);
        if (cr.right > 0 && cr.bottom > 0 &&
            (g_vr.CanvasW() != (UINT)cr.right || g_vr.CanvasH() != (UINT)cr.bottom)) {
            GuardFail("view renderer size mismatch"); return false;
        }
    }
    return true;
}


static bool ApplyDisplayChange(const DisplayEnv& ne) {
    DisplayEnv oe = g_disp;
    if (EnvLayoutEqual(oe, ne)) return true;
    float ratio = (oe.scale > 0.01f) ? ne.scale / oe.scale : 1.0f;
    Glog("[struct] adapt display: dpi %u->%u scale %.2f->%.2f screen %dx%d->%dx%d ground %.0f->%.0f autohide %d->%d\n",
         oe.dpi, ne.dpi, oe.scale, ne.scale, oe.screenW, oe.screenH, ne.screenW, ne.screenH,
         oe.groundY, ne.groundY, (int)oe.taskbarAutoHide, (int)ne.taskbarAutoHide);
    g_cur = &g_pets[0];
    
    DestroyAllWorldBlocksFull();
    ItemEntsClear();   
    
    auto mapX = [&](float x) { return (float)ne.mon.left + (x - (float)oe.mon.left) * ratio; };
    auto mapY = [&](float y) { return ne.groundY - (oe.groundY - y) * ratio; };
    
    g_workRC = ne.work;
    g_scale = ne.scale;
    g_disp = ne;
    g_worldStripTop = 2.0f;
    g_worldInit = false;            
    g_worldGround = ne.groundY;     
    g_cw3d = ne.screenW; g_ch3d = ne.screenH - (int)g_worldStripTop;
    int sw = ne.screenW, sh = ne.screenH - (int)g_worldStripTop;
    
    if (g_worldHwnd) {
        SetWindowPos(g_worldHwnd, nullptr, 0, (int)g_worldStripTop, sw, sh,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (g_worldReady && !g_wr.SetCanvasSize((UINT)sw, (UINT)sh)) {
            GuardFail("world swapchain resize failed"); return false;
        }
    }
    if (g_foreHwnd) {
        SetWindowPos(g_foreHwnd, nullptr, 0, (int)g_worldStripTop, sw, sh,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (g_foreReady && !g_fr.SetCanvasSize((UINT)sw, (UINT)sh)) {
            GuardFail("fore swapchain resize failed"); return false;
        }
    }
    
    float bsNew = BLOCK_PX * g_scale;
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& pt = g_pets[i];
        if (!pt.alive) continue;
        g_cur = &pt;
        Player& p = pt.p;
        p.x = mapX(p.x);
        p.y = mapY(p.y);
        p.vx *= ratio; p.vy *= ratio;
        p.pixelScale = g_scale;
        
        pt.pendDown = false;
        pt.grabbing = false;
        pt.mhN = 0;
        p.grabbed = false;
        
        p.layer = 0;
        p.layerHwnd = nullptr;
        p.topLayer = true;
        p.depthHost = nullptr;
        p.sillHost = nullptr;
        p.sillHostL = 0;
        p.layerLeft = 0;
        p.hangTime = 0;
        p.fgHwndPrev = nullptr;
        p.fgTopPrev = p.fgBotPrev = 0;
        p.noCatch = false;
        p.noCatchBlockCol = INT_MIN;
        p.noCatchBlockRow = INT_MIN;
        p.blockAbove = false;
        p.blockCol = -1;
        p.occluded = false;
        p.z = 0.5f; p.vz = 0;
        p.sleeping = false;
        p.bodyYawBias = 0.0f;
        p.headOnlyAim = false;
        p.SetGround(ne.groundY, ne.groundX0, ne.groundX1);
        p.SetBounds((float)ne.work.left, (float)ne.work.top, (float)ne.work.right);
        float minX = std::max((float)ne.work.left + 14.0f, ne.groundX0 + 14.0f);
        float maxX = std::min((float)ne.work.right - 14.0f, ne.groundX1 - 14.0f);
        if (maxX < minX) { minX = (float)ne.work.left + 14.0f; maxX = (float)ne.work.right - 14.0f; }
        if (p.x < minX) p.x = minX;
        if (p.x > maxX) p.x = maxX;
        if (p.y >= ne.groundY - 0.5f) {
            p.y = ne.groundY; p.vy = 0; p.onGround = true;
        } else {
            p.onGround = false;     
        }
        p.ClearAim();
        p.collBoxes.clear();
        p.winBoxes.clear();
        pt.prevY = p.y;
        
        
        if (pt.invOpen) {
            int ukClose = pt.uiKind;
            pt.invOpen = false;
            pt.hotbarA = 0.0f;
            if (ukClose != 0 || pt.gameMode == GameMode::Survival) {
                InvReleaseMenu(pt);   
            } else if (!pt.inv.carried.isEmpty()) {
                bool placed = false;
                for (int h = 0; h < 9; ++h) {
                    if (pt.inv.slots[h].isEmpty()) {
                        pt.inv.slots[h] = pt.inv.carried;
                        pt.inv.carried.clear();
                        placed = true;
                        break;
                    }
                }
                if (!placed) pt.inv.carried.clear();
            }
            if (ukClose == 3) chest::CloseAt(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow);
            pt.aiUiOpen = false;
            pt.uiKind = 0;
            pt.uiFurnaceBand = 0; pt.uiFurnaceCol = 0; pt.uiFurnaceRow = 0;
            pt.uiChestBand = 0; pt.uiChestCol = 0; pt.uiChestRow = 0;
        }
        pt.brain.clear();
        
        if (pt.r) {
            pt.r->BuildNametag(pt.name, 3.2f * g_scale * pt.tagScale);
            ComputeCanvas();
            if (!pt.r->SetCanvasSize(pt.cw, pt.ch)) {
                GuardFail("pet swapchain resize failed"); return false;
            }
        } else {
            ComputeCanvas();
        }
        pt.sizeDirty = false;
        pt.bandSync = -1;
        if (pt.hwnd) {
            int wx = (int)std::floor(p.x - pt.cw * 0.5f);
            int wy = (int)std::floor(p.y - (pt.ch - 6.0f));
            pt.lastWx = wx; pt.lastWy = wy;
            SetWindowPos(pt.hwnd, nullptr, wx, wy, (int)pt.cw, (int)pt.ch,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    for (int i = 0; i < PET_MAX; ++i) g_mail[i].clear();   
    
    for (Mob& mb : g_mobs) {
        mb.x = mapX(mb.x);
        mb.y = mapY(mb.y);
        mb.vx *= ratio; mb.vy *= ratio;
        mb.targetX = mb.x;
        mb.groundY = ne.groundY;
        mb.walking = false; mb.walkT = 0; mb.wanderT = 2.0f;
        float minX = (float)ne.work.left + 16.0f, maxX = (float)ne.work.right - 16.0f;
        if (mb.x < minX) mb.x = minX;
        if (mb.x > maxX) mb.x = maxX;
        if (mb.y >= ne.groundY) { mb.y = ne.groundY; mb.vy = 0; mb.onGround = true; }
        else mb.onGround = false;
    }
    for (Arrow& a : g_arrows) {
        a.x = mapX(a.x);
        a.y = mapY(a.y);
        a.vx *= ratio; a.vy *= ratio;
        for (size_t ti = 0; ti + 1 < a.trail.size(); ti += 2) {
            a.trail[ti] = mapX(a.trail[ti]);
            a.trail[ti + 1] = mapY(a.trail[ti + 1]);
        }
        if (a.y > ne.groundY) a.y = ne.groundY;
    }
    for (MCPart& pa : g_parts) {
        pa.x = mapX(pa.x);
        pa.y = mapY(pa.y);
        pa.vx *= ratio; pa.vy *= ratio;
        pa.size *= ratio; pa.half *= ratio;
        if (pa.y > ne.groundY) pa.y = ne.groundY;
    }
    
    if (g_viewHwnd && IsWindow(g_viewHwnd)) {
        RECT vr{}; GetWindowRect(g_viewHwnd, &vr);
        int vw = vr.right - vr.left, vh = vr.bottom - vr.top;
        int maxW = std::max(320, (int)(ne.work.right - ne.work.left));
        int maxH = std::max(220, (int)(ne.work.bottom - ne.work.top));
        if (vw > maxW) vw = maxW;
        if (vh > maxH) vh = maxH;
        int vx = std::clamp((int)vr.left, (int)ne.work.left, std::max((int)ne.work.left, (int)ne.work.right - vw));
        int vy = std::clamp((int)vr.top, (int)ne.work.top, std::max((int)ne.work.top, (int)ne.work.bottom - vh));
        SetWindowPos(g_viewHwnd, nullptr, vx, vy, vw, vh, SWP_NOZORDER | SWP_NOACTIVATE);
        if (g_viewReady) {
            RECT cr{}; GetClientRect(g_viewHwnd, &cr);
            if (cr.right > 0 && cr.bottom > 0) g_vr.SetCanvasSize((UINT)cr.right, (UINT)cr.bottom);
        }
    }
    
    g_cur = &g_pets[0];
    ResetManualActions();
    g_iconDirty = true;
    g_taskbarBoxH = TaskbarVisiblePx(ne);
    g_taskbarBoxTick = 0;
    g_worldOx = g_pets[0].p.x - 0.5f * bsNew;
    g_worldInit = true;             
    g_baseDpi = ne.dpi; g_baseCx = ne.screenW; g_baseCy = ne.screenH;
    g_baseGy = ne.groundY; g_baseG0 = ne.groundX0; g_baseG1 = ne.groundX1;
    
    return GuardDisplayInvariants(ne, true);
}





static bool WindowIsBelow(HWND h, HWND ref) {
    for (HWND w = h; w; w = GetWindow(w, GW_HWNDPREV))
        if (w == ref) return true;
    return false;
}
static void KeepWorldBelowTaskbar() {
    if (!g_disp.taskbarAutoHide) return;
    static HWND tbCache = nullptr;
    if (!tbCache || !IsWindow(tbCache)) tbCache = FindWindowW(L"Shell_TrayWnd", nullptr);
    HWND tb = tbCache;
    if (!tb) return;
    if (!(GetWindowLongPtrW(tb, GWL_EXSTYLE) & WS_EX_TOPMOST)) return;   
    HWND wins[PET_MAX + 2];
    int n = 0;
    
    if (g_worldHwnd && IsWindow(g_worldHwnd) &&
        (GetWindowLongPtrW(g_worldHwnd, GWL_EXSTYLE) & WS_EX_TOPMOST))
        wins[n++] = g_worldHwnd;
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& pt = g_pets[i];
        if (!pt.alive || !pt.hwnd || !IsWindow(pt.hwnd)) continue;
        if (GetWindowLongPtrW(pt.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)
            wins[n++] = pt.hwnd;
    }
    if (g_foreHwnd && IsWindow(g_foreHwnd) &&
        (GetWindowLongPtrW(g_foreHwnd, GWL_EXSTYLE) & WS_EX_TOPMOST))
        wins[n++] = g_foreHwnd;
    if (n == 0) return;
    bool allBelow = true;
    for (int i = 0; i < n; ++i) {
        if (!WindowIsBelow(wins[i], tb)) { allBelow = false; break; }
    }
    if (allBelow) return;
    
    for (int i = 0; i < n; ++i)
        SetWindowPos(wins[i], tb, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}




static int FavoriteBlockForPet(const Pet& pt) {
    static const int kFav[] = {
        0,   
        4,   
        13,  
        14,  
        1,   
        3,   
        2,   
        22,  
        24,  
        41,  
        42,  
        44,  
        75,  
        91,  
        107, 
        36,  
        40,  
        51,  
    };
    unsigned h = 2166136261u;
    for (wchar_t c : pt.name) h = (h ^ (unsigned)c) * 16777619u;
    h ^= (unsigned)pt.id * 2654435761u;
    int id = kFav[h % (sizeof(kFav) / sizeof(kFav[0]))];
    if (id < 0 || id >= Renderer::N_BLOCK_DEF || g_blkCat[id] == 2) id = 0;
    return id;
}







static int PetSurvivalPickItem(int id) {
    if (!g_cur || id < 0) return -1;
    int idx = InvFindItemSlot(*g_cur, id, false);
    if (idx < 0) return -1;
    if (idx < 9) { g_hotbarSel = idx; return idx; }
    int sel = std::clamp(g_hotbarSel, 0, 8);
    std::swap(g_cur->inv.slots[idx], g_cur->inv.slots[sel]);
    return sel;
}
static int PetTakeBlockFromBackpack(int wantId = -1) {
    if (!g_cur) return -1;
    int id = -1;
    if (wantId >= 0) {
        if (wantId < Renderer::N_BLOCK_DEF && g_blkCat[wantId] != 2 && !IsItem(wantId)) id = wantId;
    } else {
        id = FavoriteBlockForPet(*g_cur);
    }
    if (id < 0) return -1;
    if (g_cur->gameMode == GameMode::Survival) {
        
        int slot = PetSurvivalPickItem(id);
        if (slot < 0) {
            Glog("[pack] pet%d survival take block failed: id=%d not in inventory\n", g_cur->id, id);
            return -1;
        }
        g_hotbarSel = slot;
        Glog("[pack] pet%d survival take block id=%d slot=%d\n", g_cur->id, id, slot);
        return slot;
    }
    
    for (int i = 0; i < 9; ++i)
        if (g_hotbarInv[i] == id) { g_hotbarSel = i; return i; }
    
    int slot = g_hotbarSel;
    if (g_hotbarInv[slot] >= 0) {
        for (int i = 0; i < 9; ++i)
            if (g_hotbarInv[i] < 0) { slot = i; break; }
    }
    g_cur->inv.slots[slot] = MakeItemStack(id, 1);   
    g_hotbarSel = slot;
    Glog("[pack] pet%d take block id=%d slot=%d from creative backpack\n", g_cur->id, id, slot);
    return slot;
}



static bool ValidHoldId(int id) {
    if (id >= Renderer::ITEM_BASE)
        return id < Renderer::ITEM_BASE + Renderer::N_ITEM_DEF ||
               (id >= MC_ITEM_BASE_NEW && id < MC_ITEM_BASE_NEW + 38 && mc::ItemById(id) != nullptr);
    return id >= 0 && id < Renderer::N_BLOCK_DEF && g_blkCat[id] != 2 && !IsItem(id);   
}
static int ResolveHoldItemId(const std::wstring& raw, bool& unhold) {
    unhold = false;
    std::wstring w;
    for (wchar_t c : raw) {   
        if (c == L'"' || c == L'\'' || c == L'「' || c == L'」' || c == L'『' || c == L'』') continue;
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') {
            if (!w.empty() && w.back() != L' ') w += L' ';
            continue;
        }
        w += c;
    }
    while (!w.empty() && w.back() == L' ') w.pop_back();
    if (w.empty()) return -1;
    if (w == L"空手" || w == L"放下" || w == L"收起" || w == L"收起来" || w == L"徒手" ||
        w == L"空" || w == L"无" || w == L"不用") { unhold = true; return -1; }
    
    struct MatDef { const wchar_t* zh; int mat; };   
    static const MatDef kMats[] = {
        { L"下界合金", 6 }, { L"钻石", 5 }, { L"黄金", 4 }, { L"金", 4 }, { L"铁", 3 },
        { L"铜", 2 }, { L"石头", 1 }, { L"石", 1 }, { L"木头", 0 }, { L"木", 0 },
    };
    struct KindDef { const wchar_t* zh; int kind; };   
    static const KindDef kKinds[] = {
        { L"宝剑", 10 }, { L"剑", 10 }, { L"长矛", 11 }, { L"矛", 11 },
        { L"铲子", 0 }, { L"锹子", 0 }, { L"铲", 0 }, { L"锹", 0 },
        { L"镐子", 1 }, { L"镐", 1 }, { L"斧头", 2 }, { L"斧", 2 }, { L"锄头", 3 }, { L"锄", 3 },
    };
    for (const auto& m : kMats) {
        size_t ml = wcslen(m.zh);
        if (w.size() <= ml || w.compare(0, ml, m.zh) != 0) continue;
        std::wstring rest = w.substr(ml);
        for (const auto& k : kKinds) {
            if (rest != k.zh) continue;
            int idx = k.kind <= 3 ? m.mat * 4 + k.kind :
                      k.kind == 10 ? 28 + m.mat : 35 + m.mat;
            return Renderer::ITEM_BASE + idx;
        }
    }
    
    if (w == L"弓" || w == L"弓箭") return Renderer::ITEM_BASE + 44;
    if (w == L"箭" || w == L"箭矢") return Renderer::ITEM_BASE + 45;
    if (w == L"三叉戟") return Renderer::ITEM_BASE + 43;
    if (w == L"重锤" || w == L"锤" || w == L"锤子") return Renderer::ITEM_BASE + 42;
    
    struct ColDef { const wchar_t* zh; int idx; };
    static const ColDef kCols[] = {
        { L"白色", 0 }, { L"橙色", 1 }, { L"品红色", 2 }, { L"淡蓝色", 3 }, { L"黄色", 4 },
        { L"黄绿色", 5 }, { L"粉色", 6 }, { L"灰色", 7 }, { L"浅灰色", 8 }, { L"青色", 9 },
        { L"紫色", 10 }, { L"蓝色", 11 }, { L"棕色", 12 }, { L"绿色", 13 }, { L"红色", 14 }, { L"黑色", 15 },
        { L"白", 0 }, { L"橙", 1 }, { L"品红", 2 }, { L"淡蓝", 3 }, { L"黄", 4 }, { L"黄绿", 5 },
        { L"粉", 6 }, { L"灰", 7 }, { L"浅灰", 8 }, { L"青", 9 }, { L"紫", 10 }, { L"蓝", 11 },
        { L"棕", 12 }, { L"绿", 13 }, { L"红", 14 }, { L"黑", 15 },
    };
    struct DyeDef { const wchar_t* zh; int base; };
    static const DyeDef kDyes[] = { { L"羊毛", 75 }, { L"混凝土", 91 }, { L"陶瓦", 107 } };
    for (const auto& d : kDyes)
        for (const auto& c : kCols)
            if (w == std::wstring(c.zh) + d.zh) return d.base + c.idx;
    
    struct ZhId { const wchar_t* zh; int id; };
    static const ZhId kZh[] = {
        { L"草方块", 0 }, { L"草块", 0 }, { L"草", 0 }, { L"石头", 1 }, { L"泥土", 2 }, { L"圆石", 3 },
        { L"橡木木板", 4 }, { L"木板", 4 }, { L"云杉木板", 5 }, { L"白桦木板", 6 }, { L"丛林木板", 7 },
        { L"金合欢木板", 8 }, { L"深色橡木木板", 9 }, { L"红树木板", 10 }, { L"樱花木板", 11 }, { L"竹木板", 12 },
        { L"砖块", 13 }, { L"红砖", 13 }, { L"石砖", 14 }, { L"花岗岩", 15 }, { L"闪长岩", 16 }, { L"安山岩", 17 },
        { L"深板岩", 18 }, { L"沙子", 22 }, { L"红沙", 23 }, { L"沙岩", 24 }, { L"砂岩", 24 },
        { L"红沙岩", 25 }, { L"红砂岩", 25 }, { L"沙砾", 26 }, { L"粘土", 27 }, { L"泥巴", 28 }, { L"泥砖", 30 },
        { L"黑曜石", 31 }, { L"基岩", 32 }, { L"下界岩", 33 }, { L"下界砖", 34 }, { L"红色下界砖", 35 },
        { L"黑石", 36 }, { L"玄武岩", 37 }, { L"末地石", 38 }, { L"末地石砖", 39 },
        { L"紫珀块", 40 }, { L"紫珀", 40 }, { L"石英块", 41 }, { L"海晶石", 42 }, { L"暗海晶石", 43 },
        { L"铜块", 44 }, { L"煤矿块", 45 }, { L"铁块", 46 }, { L"金块", 47 }, { L"钻石块", 48 },
        { L"绿宝石块", 49 }, { L"青金石块", 50 }, { L"红石块", 51 },
        { L"干草块", 65 }, { L"干草", 65 }, { L"西瓜", 66 }, { L"南瓜", 67 }, { L"雪块", 68 }, { L"雪", 68 },
        { L"荧石", 72 }, { L"海晶灯", 73 }, { L"菌光体", 74 },
        { L"工作台", 123 }, { L"熔炉", 124 }, { L"书架", 125 }, { L"TNT", 126 }, { L"tnt", 126 },
        { L"床", 131 }, { L"红床", 131 }, { L"红色床", 131 },
        { L"羊毛", 75 }, { L"混凝土", 91 }, { L"陶瓦", 107 },
        
        { L"木棍", 2000 }, { L"煤炭", 2001 }, { L"煤", 2001 }, { L"木炭", 2002 },
        { L"铁锭", 2003 }, { L"金锭", 2004 }, { L"铜锭", 2005 }, { L"钻石", 2006 },
        { L"绿宝石", 2007 }, { L"青金石", 2008 }, { L"红石", 2009 }, { L"下界石英", 2010 },
        { L"粗铁", 2011 }, { L"铁矿石", 2011 }, { L"铁矿", 2011 },
        { L"粗铜", 2012 }, { L"铜矿石", 2012 }, { L"铜矿", 2012 },
        { L"粗金", 2013 }, { L"金矿石", 2013 }, { L"金矿", 2013 },
        { L"燧石", 2014 }, { L"火把", 133 },
        { L"粘土球", 2015 }, { L"红砖", 2016 }, { L"书", 2017 }, { L"荧石粉", 2018 },
        { L"雪球", 2019 }, { L"西瓜片", 2020 }, { L"小麦", 2021 }, { L"面包", 2022 },
        { L"苹果", 2023 }, { L"生牛肉", 2024 }, { L"牛肉", 2024 }, { L"熟牛肉", 2025 },
        { L"牛排", 2025 }, { L"生猪排", 2026 }, { L"猪肉", 2026 }, { L"生猪肉", 2026 },
        { L"熟猪排", 2027 }, { L"熟猪肉", 2027 }, { L"生鸡肉", 2028 }, { L"鸡肉", 2028 },
        { L"熟鸡肉", 2029 }, { L"腐肉", 2030 }, { L"海晶碎片", 2031 }, { L"海晶砂粒", 2032 },
        { L"羽毛", 2033 }, { L"皮革", 2034 }, { L"火药", 2035 }, { L"胡萝卜", 2036 },
        { L"马铃薯", 2037 }, { L"土豆", 2037 },
    };
    for (const auto& z : kZh)
        if (w == z.zh) { int id = z.id; return ValidHoldId(id) ? id : -1; }
    
    std::string a;
    bool ascii = true;
    for (wchar_t c : w) {
        if (c >= 128) { ascii = false; break; }
        char lc = (char)c;
        if (lc >= 'A' && lc <= 'Z') lc = (char)(lc - 'A' + 'a');
        if (lc == ' ' || lc == '-') lc = '_';
        a += lc;
    }
    if (ascii && !a.empty()) {
        if (a.rfind("minecraft:", 0) == 0) a = a.substr(10);
        if (a == "air" || a == "empty" || a == "none" || a == "hand" || a == "unhold") { unhold = true; return -1; }
        bool digits = true;
        for (char c : a) if (c < '0' || c > '9') { digits = false; break; }
        if (digits) { int id = atoi(a.c_str()); return ValidHoldId(id) ? id : -1; }
        for (int i = 0; i < Renderer::N_ITEM_DEF; ++i) {
            const char* nm = Renderer::ItemDefName(Renderer::ITEM_BASE + i);
            if (nm && a == nm) return Renderer::ITEM_BASE + i;
        }
        
        for (int i = MC_ITEM_BASE_NEW; i < MC_ITEM_BASE_NEW + 38; ++i) {
            const mc::ItemProps* ip = mc::ItemById(i);
            if (ip && a == ip->vanilla) return i;
        }
        if (a == "bed" || a == "red_bed") return 131;
        for (int i = 0; i < Renderer::N_BLOCK_DEF; ++i) {
            if (g_blkCat[i] == 2) continue;
            const char* nm = Renderer::BlockDefName(i);
            if (nm && a == nm) return i;
        }
    }
    return -1;
}
bool PetHoldFromBackpack(const std::wstring& spec) {
    if (!g_cur) return false;
    bool unhold = false;
    int id = ResolveHoldItemId(spec, unhold);
    if (unhold) {   
        if (g_cur->gameMode == GameMode::Survival) {
            int sel = std::clamp(g_hotbarSel, 0, 8);
            if (g_cur->inv.slots[sel].isEmpty()) return true;
            for (int i = 0; i < 9; ++i)
                if (g_cur->inv.slots[i].isEmpty()) {
                    g_hotbarSel = i;
                    Glog("[pack] pet%d survival hold none -> empty hotbar slot=%d\n", g_cur->id, i + 1);
                    return true;
                }
            Glog("[pack] pet%d survival hold none failed: hotbar full (item not destroyed)\n", g_cur->id);
            return false;
        }
        int old = g_hotbarInv[g_hotbarSel];
        g_cur->inv.slots[g_hotbarSel].clear();
        Glog("[pack] pet%d hold none (slot=%d old=%d)\n", g_cur->id, g_hotbarSel, old);
        return true;
    }
    if (id < 0) {
        Glog("[pack] pet%d hold failed: unknown/unavailable item (nameLen=%u)\n",
             g_cur->id, (unsigned)spec.size());
        return false;
    }
    if (id < Renderer::ITEM_BASE) {   
        return PetTakeBlockFromBackpack(id) >= 0;
    }
    if (g_cur->gameMode == GameMode::Survival) {
        
        int slot = PetSurvivalPickItem(id);
        if (slot < 0) {
            Glog("[pack] pet%d survival hold failed: id=%d not in inventory\n", g_cur->id, id);
            return false;
        }
        g_hotbarSel = slot;
        Glog("[pack] pet%d survival hold item id=%d slot=%d\n", g_cur->id, id, slot);
        return true;
    }
    
    for (int i = 0; i < 9; ++i)
        if (g_hotbarInv[i] == id) {
            g_hotbarSel = i;
            Glog("[pack] pet%d hold item id=%d existing slot=%d\n", g_cur->id, id, i);
            return true;
        }
    int slot = g_hotbarSel;
    if (g_hotbarInv[slot] >= 0) {
        for (int i = 0; i < 9; ++i)
            if (g_hotbarInv[i] < 0) { slot = i; break; }
    }
    g_cur->inv.slots[slot] = MakeItemStack(id, 1);   
    g_hotbarSel = slot;
    Glog("[pack] pet%d hold item id=%d slot=%d from creative backpack\n", g_cur->id, id, slot);
    return true;
}

static std::string HoldIdName(int id) {
    if (id >= Renderer::ITEM_BASE) {
        const char* n = Renderer::ItemDefName(id);
        if (!n || !*n) {
            const mc::ItemProps* ip = mc::ItemById(id);
            n = ip ? ip->vanilla : "item";
        }
        return n ? n : "item";
    }
    const char* n = Renderer::BlockDefName(id);
    return n ? n : "block";
}


bool PetHotbarCmd(const std::wstring& raw) {
    if (!g_cur) return false;
    std::wstring w;
    for (wchar_t c : raw) {
        if (c == L'"' || c == L'\'' || c == L'「' || c == L'」' || c == L'『' || c == L'』') continue;
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') continue;   
        w += c;
    }
    if (w.empty()) return false;
    
    std::wstring lw = w;
    for (auto& c : lw) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    auto logSel = [&](const char* how) {
        int id = g_hotbarInv[std::clamp(g_hotbarSel, 0, 8)];
        Glog("[hotbar] pet%d %s -> slot=%d id=%d\n", g_cur->id, how, g_hotbarSel + 1, id);
    };
    
    if (lw == L"next" || lw == L"下一个" || lw == L"下一格" || lw == L"下一件" ||
        lw == L"换下一个" || lw == L"换下一件" || lw == L"切下一个" || lw == L"下一栏") {
        for (int k = 1; k <= 9; ++k) {
            int i = (g_hotbarSel + k) % 9;
            if (g_hotbarInv[i] >= 0) { g_hotbarSel = i; logSel("next"); return true; }
        }
        return false;
    }
    if (lw == L"prev" || lw == L"previous" || lw == L"上一个" || lw == L"上一格" || lw == L"上一件" ||
        lw == L"换上一个" || lw == L"换上一件" || lw == L"切上一个" || lw == L"上一栏") {
        for (int k = 1; k <= 9; ++k) {
            int i = (g_hotbarSel - k + 18) % 9;
            if (g_hotbarInv[i] >= 0) { g_hotbarSel = i; logSel("prev"); return true; }
        }
        return false;
    }
    
    std::wstring num;
    if (lw.size() >= 3 && lw[0] == L'第' && (lw.back() == L'格' || lw.back() == L'栏' || lw.back() == L'槽'))
        num = lw.substr(1, lw.size() - 2);
    else if (lw.size() >= 2 && (lw.back() == L'格' || lw.back() == L'栏' || lw.back() == L'槽'))
        num = lw.substr(0, lw.size() - 1);
    else num = lw;
    bool allDigit = !num.empty();
    for (wchar_t c : num) if (c < L'0' || c > L'9') { allDigit = false; break; }
    if (allDigit) {
        int n = _wtoi(num.c_str());
        if (n >= 1 && n <= 9) { g_hotbarSel = n - 1; logSel("slot"); return true; }
        return false;   
    }
    
    bool unhold = false;
    int id = ResolveHoldItemId(w, unhold);
    if (unhold) {
        for (int i = 0; i < 9; ++i)
            if (g_hotbarInv[i] < 0) { g_hotbarSel = i; logSel("empty-slot"); return true; }
        if (g_cur->gameMode == GameMode::Survival) {
            
            Glog("[hotbar] pet%d survival unhold failed: hotbar full (item not destroyed)\n", g_cur->id);
            return false;
        }
        int old = g_hotbarInv[g_hotbarSel];
        g_cur->inv.slots[g_hotbarSel].clear();
        Glog("[hotbar] pet%d unhold slot=%d old=%d\n", g_cur->id, g_hotbarSel + 1, old);
        return true;
    }
    if (id >= 0) {
        
        for (int i = 0; i < 9; ++i)
            if (g_hotbarInv[i] == id) { g_hotbarSel = i; logSel("item-existing"); return true; }
        
        return PetHoldFromBackpack(w);
    }
    Glog("[hotbar] pet%d hotbar cmd not recognized (len=%u)\n", g_cur->id, (unsigned)raw.size());
    return false;
}


static int PickPlaceableSlot() {
    for (int i = 0; i < 9; ++i) {
        int id = g_hotbarInv[i];
        if (id >= 0 && id < Renderer::N_BLOCK_DEF && g_blkCat[id] != 2 && !IsItem(id) && !IsBedId(id))
            return i;
    }
    if (g_cur && g_cur->gameMode == GameMode::Survival) {
        for (int i = 9; i < 36; ++i) {
            int id = g_cur->inv.slots[i].item;
            if (id >= 0 && id < Renderer::N_BLOCK_DEF && g_blkCat[id] != 2 && !IsItem(id) && !IsBedId(id)) {
                int sel = std::clamp(g_hotbarSel, 0, 8);
                std::swap(g_cur->inv.slots[i], g_cur->inv.slots[sel]);
                return sel;
            }
        }
    }
    return -1;
}



static bool AiInReachB(int col, int row, int deep) {
    if (!g_cur) return false;
    return mining::InBlockInteractionRange(*g_cur, col, row, deep);
}


static int AiPlaceAt(int col, int row, int deep) {
    if (row < 0 || row > 24 || col < -4096 || col > 4096) return 0;   
    if (!AiInReachB(col, row, deep)) {                
        Glog("[place] out of reach cell=(%d,%d) deep=%d\n", col, row, deep);
        return 0;
    }
    int slot = PickPlaceableSlot();
    if (slot < 0) slot = PetTakeBlockFromBackpack();   
    if (slot < 0) return -2;
    g_hotbarSel = slot;                           
    return PlaceBlockGate(col, row, deep, g_hotbarInv[slot], true) ? 1 : 0;
}

static int AiBlockAt(int col, int row, int deep) {
    auto& w = deep ? g_worldBg : g_world;
    auto it = w.find(CellKey(col, row));
    return it == w.end() ? -1 : it->second;
}
static int AiPillarStep(int col, int row, int deep) {
    if (row < 0 || row > 24 || col < -4096 || col > 4096) return -1;   
    float bs = BLOCK_PX * g_scale;
    float byT = g_worldGround - (row + 1) * bs;
    if (g_p.y > byT) return 0;                    
                                                  
    int r = AiPlaceAt(col, row, deep);
    if (r != 1 && r != 0) {                       
        bool occF = AiBlockAt(col, row, 0) >= 0, occB = AiBlockAt(col, row, 1) >= 0;
        bool sup = row == 0 || AiBlockAt(col, row - 1, 0) >= 0 || AiBlockAt(col, row - 1, 1) >= 0;
        Glog("[pillar] FAIL col=%d row=%d deep=%d r=%d y=%.1f byT=%.1f layer=%d occF=%d occB=%d sup=%d\n",
             col, row, deep, r, g_p.y, byT, g_p.layer, (int)occF, (int)occB, (int)sup);
    }
    return r == 1 ? 1 : (r == -2 ? -2 : -1);
}
static int AiPetCol() {                           
    return (int)std::floor((g_p.x - g_worldOx) / (BLOCK_PX * g_scale));
}




static int AiPillarPop(int col, int row, int deep) {
    if (row < 0 || row > 24 || col < -4096 || col > 4096) return -1;
    int blockId = AiBlockAt(col, row, deep);
    if (blockId < 0) return -1;
    if (!AiInReachB(col, row, deep)) return -1;       
    if (!g_p.onGround) return 0;                      
    if (g_cur && g_cur->gameMode == GameMode::Survival) {
        
        int r = mining::AiMineRequest(*g_cur, col, row, deep, blockId);
        if (r == 1) {
            bool ok = BreakBlockAt(col, row, deep != 0);   
            g_cur->mining.delay = 5;
            Glog("[pillar] pop col=%d row=%d deep=%d y=%.1f ok=%d (survival insta)\n",
                 col, row, deep, g_p.y, (int)ok);
            return ok ? 1 : -1;
        }
        return r < 0 ? -1 : 0;                            
    }
    bool ok = BreakBlockAt(col, row, deep != 0);      
    Glog("[pillar] pop col=%d row=%d deep=%d y=%.1f ok=%d\n", col, row, deep, g_p.y, (int)ok);
    return ok ? 1 : -1;
}




static void AiPillarClear(int col, int rows) {
    if (g_cur && g_cur->gameMode == GameMode::Survival) {
        
        
        Glog("[pillar] survival: skip instant clear col=%d rows=%d\n", col, rows);
        return;
    }
    for (int r = 0; r <= rows + 6; ++r) {
        if (AiInReachB(col, r, 1)) BreakBlockAt(col, r, true);
        if (AiInReachB(col, r, 0)) BreakBlockAt(col, r, false);
    }
}


static bool BedFindAt(int* headCol, int* headRow, int* deep) {
    bool found = false;
    float best = 1e9f;
    for (int d = 0; d <= 1; ++d) {
        auto& m = d ? g_worldBg : g_world;
        for (const auto& kv : m) {
            if (kv.second != 132) continue;                    
            int c = (int)(kv.first >> 32), r = (int)(unsigned int)kv.first;
            float cx = g_worldOx + (c + 0.5f) * BLOCK_PX * g_scale;
            float dist = std::fabs(cx - g_p.x);
            if (dist < best) { best = dist; *headCol = c; *headRow = r; *deep = d; found = true; }
        }
    }
    return found;
}




static int AiPlaceBed(int col, int row, int deep, int facing) {
    int slot = -1;                                  
    for (int i = 0; i < 9; ++i)
        if (g_hotbarInv[i] == 131) { slot = i; break; }
    if (slot < 0) slot = PetTakeBlockFromBackpack(131);   
    if (slot < 0) return -2;
    if (row < 0 || row > 24 || col < -4096 || col > 4095) return 0;
    int hc = col + facing;
    if (!AiInReachB(col, row, deep) || !AiInReachB(hc, row, deep)) {   
        Glog("[place] bed out of reach cell=(%d,%d) deep=%d\n", col, row, deep);
        return 0;
    }
    if (!CanPlaceAt(col, row, deep) || !CanPlaceAt(hc, row, deep)) return 0;
    g_hotbarSel = slot;                             
    (deep ? g_worldBg : g_world).emplace(CellKey(col, row), 131);
    (deep ? g_worldBg : g_world).emplace(CellKey(hc, row), 132);
    MarkLightDirty();
    Sound::PlayBlockSound(131, false);
    ConsumeHeldOneInSurvival();                     
    g_p.Swing();                                    
    Glog("[place] bed %s cells=(%d,%d)+(%d,%d) facing=%d\n",
         deep ? "bg" : "fg", col, row, hc, row, facing);
    return 1;
}


static bool AiBreakAt(int col, int row, bool isBg) {
    if (!g_cur) return BreakBlockAt(col, row, isBg);
    if (g_cur->gameMode != GameMode::Survival) return BreakBlockAt(col, row, isBg);
    int deep = isBg ? 1 : 0;
    int blockId = AiBlockAt(col, row, deep);
    if (blockId < 0) {
        if (g_cur->mining.active && g_cur->mining.ai) mining::ResetMining(*g_cur);
        return false;
    }
    int r = mining::AiMineRequest(*g_cur, col, row, deep, blockId);
    if (r == 1) {
        
        bool ok = BreakBlockAt(col, row, isBg);   
        g_cur->mining.delay = 5;                  
        return ok;
    }
    return false;
}

static void AiSurvivalMineTick20(Pet& pt) {
    Pet* prev = g_cur;
    g_cur = &pt;
    mining::MiningState& ms = pt.mining;
    if (ms.delay > 0) ms.delay--;   
    if (ms.active && ms.ai) {
        unsigned long long now = GetTickCount64();
        if (now - ms.lastReqMs > 500) {
            
            Glog("[mine] ai stop (no request 500ms) cell=(%d,%d,%d)\n", ms.col, ms.row, ms.deep);
            mining::ResetMining(pt);
        } else {
            int tc = ms.col, tr = ms.row, td = ms.deep;
            int r = mining::AiMineTick20(pt);
            if (r == 1) {
                
                BreakBlockAt(tc, tr, td != 0);
                pt.mining.delay = 5;
            } else if (r == 0 && pt.mining.active && pt.mining.ai && pt.mining.ticks % 4 == 1) {
                
                
                Sound::PlayBlockHitSound(ms.blockId);
                float bs = BLOCK_PX * g_scale;
                SpawnHitChip(g_worldOx + ms.col * bs, g_worldGround - ms.row * bs, bs, ms.blockId, td ? 0 : 1);
                pt.p.Swing();   
            } else if (r == 0) {
                pt.p.Swing();
            }
        }
    }
    g_cur = prev;
}

static int AiResolveItemCb(const wchar_t* name) {
    if (!name || !name[0]) return -1;
    bool unhold = false;
    const std::wstring raw(name);
    int id = ResolveHoldItemId(raw, unhold);
    if (id >= 0) return id;
    
    
    std::wstring t;
    for (wchar_t c : raw)
        if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') t += c;
    if (!t.empty()) {
        bool digits = true;
        for (wchar_t c : t) if (c < L'0' || c > L'9') { digits = false; break; }
        if (digits) {
            const int n = _wtoi(t.c_str());
            if (ValidHoldId(n)) return n;
            if (n == 129 || n == 130) return n;   
        }
    }
    return -1;
}

static int AiCraftCb(int itemId, int wantCount, int* craftedOut, int* craftsOut) {
    if (!g_cur) return 0;
    if (wantCount <= 0) wantCount = 1;
    int crafted = 0, crafts = 0;
    bool ok = menu::AiCraft(*g_cur, itemId, wantCount, &crafted, &crafts);
    if (craftedOut) *craftedOut = crafted;
    if (craftsOut) *craftsOut = crafts;
    Glog("[ai][craft] pet%d item=%d want=%d -> %s (crafted=%d crafts=%d, source=AI silent)\n",
         g_cur->id, itemId, wantCount, ok ? "ok" : "fail", crafted, crafts);
    return crafted;
}

struct AiSmeltCtx {
    bool active = false;
    int petId = 0;
    furnace::Ref ref{};
    int item = -1;          
    int want = 0;
};
static AiSmeltCtx g_aiSmelt;

static Pet* FindPetById(int id) {
    for (int i = 0; i < PET_MAX; ++i)
        if (g_pets[i].alive && g_pets[i].id == id) return &g_pets[i];
    return nullptr;
}

static int CountPetItem(const Pet& pt, int itemId) {
    int n = 0;
    for (int k = 0; k < 36; ++k)
        if (!pt.inv.slots[k].isEmpty() && pt.inv.slots[k].item == itemId) n += pt.inv.slots[k].count;
    return n;
}

static int AiSmeltBeginCb(int itemId, int wantCount) {
    g_aiSmelt = AiSmeltCtx{};
    if (!g_cur || !g_cur->alive || g_cur->surv.dead) return -1;
    Pet& pt = *g_cur;
    if (pt.invOpen) { Glog("[ai][smelt] pet%d blocked: UI open\n", pt.id); return -1; }
    if (wantCount <= 0) wantCount = 1;
    const recipe::Recipe* srec = recipe::FindSmelting(MakeItemStack(itemId, 1));
    if (!srec || !furnace::CanSmelt(MakeItemStack(itemId, 1))) {
        Glog("[ai][smelt] pet%d item=%d cannot smelt\n", pt.id, itemId);
        return -3;
    }
    const int avail = CountPetItem(pt, itemId);
    if (avail <= 0) {
        Glog("[ai][smelt] pet%d missing input item=%d\n", pt.id, itemId);
        return -2;
    }
    furnace::Ref ref;
    if (!furnace::FindNearby(pt, ref)) {
        Glog("[ai][smelt] pet%d no furnace within reach 4.5\n", pt.id);
        return -1;
    }
    furnace::State* st = furnace::Find(ref.band, ref.col, ref.row);
    if (!st) return -1;
    const int want = std::min({ wantCount, avail, 64 });
    const int cookTicks = furnace::TotalCookTime(MakeItemStack(itemId, 1)) * want;
    auto fuelTicksInFurnace = [](const furnace::State* s) -> long long {
        if (!s) return 0;
        long long t = s->fuelLeft;
        if (furnace::IsFuelItem(s->items[1]))
            t += (long long)s->items[1].count * furnace::BurnDuration(s->items[1]);
        return t;
    };
    
    auto bagTypeTicks = [&](int typeId) -> long long {
        long long t = 0;
        int rem = (typeId == itemId) ? want : 0;
        for (int k = 0; k < 36; ++k) {
            const ItemStack& s = pt.inv.slots[k];
            if (s.isEmpty() || s.item != typeId || !furnace::IsFuelId(s.item)) continue;
            int cnt = s.count;
            if (rem > 0) {
                int use = std::min(cnt, rem);
                cnt -= use;
                rem -= use;
            }
            if (cnt > 0) t += (long long)cnt * furnace::BurnDuration(s);
        }
        return t;
    };
    const long long furnaceTicks = fuelTicksInFurnace(st);
    const int slotFuelId = st->items[1].isEmpty() ? -1 : st->items[1].item;
    long long bagBest = 0;
    for (int k = 0; k < 36; ++k) {
        const ItemStack& s = pt.inv.slots[k];
        if (s.isEmpty() || !furnace::IsFuelId(s.item)) continue;
        if (slotFuelId >= 0 && s.item != slotFuelId) continue;
        bagBest = std::max(bagBest, bagTypeTicks(s.item));
    }
    if (furnaceTicks + bagBest < cookTicks) {
        Glog("[ai][smelt] pet%d insufficient fuel: have=%lld need=%d ticks\n", pt.id, furnaceTicks + bagBest, cookTicks);
        return -4;
    }
    const int putIn = furnace::InsertFromInventory(pt, ref, 0, itemId, want);
    if (putIn <= 0) return -2;
    
    int guard = 0;
    while (guard++ < 64) {
        st = furnace::Find(ref.band, ref.col, ref.row);
        if (!st) return -1;
        const long long cur = fuelTicksInFurnace(st);
        if (cur >= cookTicks) break;
        const long long remainTicks = cookTicks - cur;
        const int fuelSlotItem = st->items[1].isEmpty() ? -1 : st->items[1].item;
        int pick = -1;
        if (fuelSlotItem >= 0) {
            for (int k = 0; k < 36; ++k) {
                const ItemStack& s = pt.inv.slots[k];
                if (!s.isEmpty() && s.item == fuelSlotItem && furnace::IsFuelId(s.item)) { pick = k; break; }
            }
        } else {
            struct FuelType { int id; long long total; int burn; };
            FuelType types[16];
            int nt = 0;
            for (int k = 0; k < 36; ++k) {
                const ItemStack& s = pt.inv.slots[k];
                if (s.isEmpty() || !furnace::IsFuelId(s.item)) continue;
                int idx = -1;
                for (int i = 0; i < nt; ++i) if (types[i].id == s.item) { idx = i; break; }
                if (idx < 0 && nt < 16) {
                    idx = nt++;
                    types[idx] = { s.item, 0, furnace::BurnDuration(s) };
                }
                if (idx >= 0) types[idx].total += (long long)s.count * furnace::BurnDuration(s);
            }
            int bestIdx = -1;
            
            for (int i = 0; i < nt; ++i) {
                if (types[i].total < remainTicks) continue;
                if (bestIdx < 0 || types[i].total < types[bestIdx].total) bestIdx = i;
            }
            if (bestIdx < 0) {
                for (int i = 0; i < nt; ++i)
                    if (bestIdx < 0 || types[i].total > types[bestIdx].total) bestIdx = i;
            }
            if (bestIdx >= 0) {
                const int pickId = types[bestIdx].id;
                for (int k = 0; k < 36; ++k) {
                    const ItemStack& s = pt.inv.slots[k];
                    if (!s.isEmpty() && s.item == pickId) { pick = k; break; }
                }
            }
        }
        if (pick < 0) break;
        const int fuelId = pt.inv.slots[pick].item;
        if (furnace::InsertFromInventory(pt, ref, 1, fuelId, 1) <= 0) break;
    }
    g_aiSmelt.active = true;
    g_aiSmelt.petId = pt.id;
    g_aiSmelt.ref = ref;
    g_aiSmelt.item = srec->resultItem;   
    g_aiSmelt.want = putIn;
    furnace::SetAiSlow(ref, true);       
    Glog("[ai][smelt] pet%d start input=%d result=%d x%d furnace=(band=%d,%d,%d) aiSlow=1 source=AI\n",
         pt.id, itemId, srec->resultItem, putIn, ref.band, ref.col, ref.row);
    return 1;
}

static void AiSmeltDeactivate() {
    if (g_aiSmelt.active) furnace::SetAiSlow(g_aiSmelt.ref, false);
    g_aiSmelt.active = false;
}

static int AiSmeltPollCb() {
    if (!g_aiSmelt.active) return -1;
    Pet* pt = FindPetById(g_aiSmelt.petId);
    if (!pt || !pt->alive || pt->surv.dead) { AiSmeltDeactivate(); return -1; }
    furnace::State* st = furnace::Find(g_aiSmelt.ref.band, g_aiSmelt.ref.col, g_aiSmelt.ref.row);
    if (!st) { AiSmeltDeactivate(); return -1; }
    const bool resultReady = !st->items[2].isEmpty() && st->items[2].item == g_aiSmelt.item &&
                             st->items[2].count >= g_aiSmelt.want;
    const bool finishedPartial = st->items[0].isEmpty() && st->fuelLeft <= 0 &&
                                 st->cookDone == 0 && !st->items[2].isEmpty() &&
                                 st->items[2].item == g_aiSmelt.item;
    if (!resultReady && !finishedPartial) return 0;
    int taken = 0;
    furnace::TakeSlotToInventory(*pt, g_aiSmelt.ref, 2, &taken);
    const bool full = taken >= g_aiSmelt.want;
    Glog("[ai][smelt] pet%d done item=%d want=%d taken=%d -> %s (source=AI)\n",
         pt->id, g_aiSmelt.item, g_aiSmelt.want, taken, full ? "ok" : "partial");
    AiSmeltDeactivate();
    return taken > 0 ? 1 : -1;
}

static void AiSmeltCancelCb() { AiSmeltDeactivate(); }

static int StartAiEat(Pet& pt, int wantId) {
    if (!pt.alive || pt.surv.dead) return -1;
    if (pt.surv.eating) return 1;
    if (pt.gameMode == GameMode::Survival && !survival::CanEat(pt)) return -3;
    int pickId = -1;
    if (wantId >= 0) {
        if (!survival::IsFoodItem(wantId)) return -2;
        if (CountPetItem(pt, wantId) <= 0) return -2;
        pickId = wantId;
    } else {
        int bestNut = -1;
        for (int k = 0; k < 36; ++k) {
            const ItemStack& s = pt.inv.slots[k];
            if (s.isEmpty()) continue;
            const mc::ItemProps* ip = mc::ItemById(s.item);
            if (!ip || (ip->foodNutrition == 0 && !ip->foodAlwaysEat)) continue;
            if (!ip->foodAlwaysEat && pt.gameMode == GameMode::Survival && !survival::CanEat(pt)) continue;
            if ((int)ip->foodNutrition > bestNut) { bestNut = (int)ip->foodNutrition; pickId = s.item; }
        }
        if (pickId < 0) return -2;
    }
    Pet* prev = g_cur;
    g_cur = &pt;
    const int slot = PetSurvivalPickItem(pickId);
    if (slot < 0) { g_cur = prev; return -2; }
    pt.hotbarSel = slot;
    const bool ok = survival::StartEating(pt);   
    g_cur = prev;
    if (!ok) return -1;
    Glog("[ai][eat] pet%d start item=%d slot=%d food=%d/%d sat=%.1f (source=AI silent)\n",
         pt.id, pickId, slot, pt.surv.food, survival::kMaxFood, (double)pt.surv.saturation);
    return 1;
}

static int AiEatCb(int itemId) { return g_cur ? StartAiEat(*g_cur, itemId) : -1; }

static int AiUseBlockCb(int kind) {
    if (!g_cur || !g_cur->alive || g_cur->surv.dead) return 0;
    const int blockId = kind == 1 ? 124 : 123;   
    for (int band = 0; band <= 1; ++band) {
        const auto& world = band ? g_worldBg : g_world;
        for (const auto& cell : world) {
            if (cell.second != blockId) continue;
            const int c = (int)(cell.first >> 32);
            const int r = (int)(unsigned)(cell.first & 0xffffffffULL);
            if (!mining::InBlockInteractionRange(*g_cur, c, r, band)) continue;
            Glog("[ai][use] pet%d %s at (%d,%d,band=%d) silent ready (no UI, source=AI)\n",
                 g_cur->id, kind == 1 ? "furnace" : "crafting_table", c, r, band);
            return 1;
        }
    }
    Glog("[ai][use] pet%d %s not within 4.5 reach\n",
         g_cur->id, kind == 1 ? "furnace" : "crafting_table");
    return 0;
}


static void AutoEatTick20(Pet& mp) {
    if (!mp.alive || mp.gameMode != GameMode::Survival) return;
    if (mp.surv.dead || mp.surv.eating) return;
    if (!AutoBrainMode(mp.id)) return;              
    if (mp.userManual || mp.grabbing || mp.pendDown || mp.invOpen || mp.p.sleeping) return;
    if (mp.brain.busy()) return;                    
    if (mp.surv.food > 14) return;                  
    Pet* prev = g_cur;
    g_cur = &mp;
    const int r = StartAiEat(mp, -1);
    g_cur = prev;
    if (r == 1) Glog("[ai][eat] pet%d autonomous hungry food=%d\n", mp.id, mp.surv.food);
}





struct P1BadCell { int c = 0, r = 0, d = 0; unsigned long long until = 0; };

struct Phase0SlotState {
    unsigned long long nextEatNeedT = 0, nextSleepNeedT = 0, nextToolNeedT = 0;   
    unsigned long long nextEatTryT = 0, nextSleepTryT = 0, nextToolTryT = 0;       
    int needKind = 0;   
    
    bool digPending = false;                      
    int digCol = 0, digRow = 0, digDeep = 0, digBlock = 0;
    bool smeltPending = false;                    
    int smeltResultItem = 0, smeltWant = 0, smeltHaveBefore = 0;
    unsigned long long nextSmeltTryT = 0;         
    bool chestPending = false;                    
    int chestItem = 0, chestHaveBefore = 0, chestJustTook = 0;
    unsigned long long nextChestTryT = 0;         
    bool craftPending = false;                    
    int craftItem = 0, craftHaveBefore = 0;
    unsigned long long nextCraftTryT = 0;         
    unsigned long long pickupCooldownUntil = 0;   
    float pickupLastPx = -1e9f;                   
    int pickupAttempts = 0;
    P1BadCell bad[8] = {};                        
};
static Phase0SlotState g_p0State[PET_MAX];
static constexpr unsigned long long kP0NeedCooldownMs = 45000;   
static constexpr unsigned long long kP0ReqTtlMs = 30000;        
static constexpr unsigned long long kP0GiveReserveMs = 15000;   
static int g_p1SmeltPetId = 0;                                  


struct Phase0HelpReq {
    bool active = false;
    int requesterId = 0, giverId = 0, itemId = 0, needKind = 0;   
    unsigned long long expireT = 0;
};
static Phase0HelpReq g_p0Req[PET_MAX];                
static unsigned long long g_p0GiveReserveT[PET_MAX];  

static bool Phase0HasPickaxe(const Pet& pt) {
    for (int k = 0; k < 36; ++k) {
        int id = pt.inv.slots[k].item;
        if (id <= 0) continue;
        const mc::ItemProps* ip = mc::ItemById(id);
        if (ip && ip->toolClass == ToolClass::Pickaxe) return true;
    }
    return false;
}

static bool Phase0HasEdibleInBag(const Pet& pt) {
    for (int k = 0; k < 36; ++k) {
        const ItemStack& st = pt.inv.slots[k];
        if (!st.isEmpty() && survival::IsFoodItem(st.item)) return true;
    }
    return false;
}


static int Phase0FindCreativeGiver(const Pet& asker, int* slotOut = nullptr) {
    int bestId = 0, bestSlot = -1;
    float bestScore = 1e30f;
    for (int i = 0; i < PET_MAX; ++i) {
        Pet& o = g_pets[i];
        if (!o.alive || &o == &asker) continue;
        if (o.gameMode != GameMode::Creative) continue;
        if (o.p.grabbed || o.p.sleeping || o.userManual || o.invOpen) continue;
        float d = std::fabs(o.p.x - asker.p.x) * 0.001f + std::fabs(o.p.y - asker.p.y) * 0.0005f;
        if (!AutoBrainMode(o.id)) d += 1e6f;   
        if (d < bestScore) { bestScore = d; bestSlot = i; bestId = o.id; }
    }
    if (slotOut) *slotOut = bestSlot;
    return bestId;
}

static void Phase0ClearReq(int slot) {
    if (slot >= 0 && slot < PET_MAX) g_p0Req[slot] = Phase0HelpReq{};
}


static void Phase0NeedDone(int pi, int kind) {
    if (pi < 0 || pi >= PET_MAX) return;
    if (g_p0State[pi].needKind == kind) {
        camp::ClearNeed(pi);
        g_p0State[pi].needKind = 0;
    }
    if (g_p0Req[pi].active && g_p0Req[pi].needKind == kind) Phase0ClearReq(pi);
}


static bool Phase0AskCreative(int pi, Pet& mp, int needKind, int itemId, const wchar_t* askLine) {
    int gslot = -1;
    const int gid = Phase0FindCreativeGiver(mp, &gslot);
    if (gid <= 0 || gslot < 0) return false;
    Phase0HelpReq& r = g_p0Req[pi];
    r.active = true;
    r.requesterId = mp.id;
    r.giverId = gid;
    r.itemId = itemId;
    r.needKind = needKind;
    r.expireT = GetTickCount64() + kP0ReqTtlMs;
    const std::wstring nm = mp.name.empty() ? L"Steve" : mp.name;
    const std::wstring gname = g_pets[gslot].name.empty() ? L"Steve" : g_pets[gslot].name;
    camp::SetNeed(pi, nm + L"：向 " + gname + L" 索要 " + camp::ItemZh(itemId));
    std::wstring say = L"@" + std::to_wstring(gid) + L" " + askLine;
    BrainSay(say, 3.0f);
    Glog("[phase0] pet%d asks pet%d (creative) for item=%d kind=%d\n", mp.id, gid, itemId, needKind);
    return true;
}




enum class P1Res { Done, Busy, Fail };

static bool P1BlockInReach(const Pet& mp, int col, int row, int deep) {
    return mining::InBlockInteractionRange(mp, col, row, deep);
}

static int P1DecodeCol(long long key) { return (int)(key >> 32); }
static int P1DecodeRow(long long key) { return (int)(key & 0xffffffffu); }

static bool P1IsBad(Phase0SlotState& cs, int c, int r, int d, unsigned long long now) {
    for (const P1BadCell& b : cs.bad)
        if (b.until > now && b.c == c && b.r == r && b.d == d) return true;
    return false;
}

static void P1AddBad(Phase0SlotState& cs, int c, int r, int d, unsigned long long until) {
    int slot = 0;
    unsigned long long oldest = ~0ULL;
    for (int i = 0; i < 8; ++i) {
        if (cs.bad[i].c == c && cs.bad[i].r == r && cs.bad[i].d == d) { cs.bad[i].until = until; return; }
        if (cs.bad[i].until < oldest) { oldest = cs.bad[i].until; slot = i; }
    }
    cs.bad[slot] = { c, r, d, until };
}


static int P1BestPickaxeTier(const Pet& mp, int* itemOut = nullptr) {
    int bestTier = -1, bestItem = 0;
    float bestSpeed = -1.0f;
    for (int k = 0; k < 36; ++k) {
        const ItemStack& st = mp.inv.slots[k];
        if (st.isEmpty()) continue;
        const mc::ItemProps* ip = mc::ItemById(st.item);
        if (!ip || ip->toolClass != ToolClass::Pickaxe) continue;
        const int tier = (int)ip->toolTier;
        if (tier > bestTier || (tier == bestTier && ip->toolSpeed > bestSpeed)) {
            bestTier = tier;
            bestItem = st.item;
            bestSpeed = ip->toolSpeed;
        }
    }
    if (itemOut) *itemOut = bestItem;
    return bestTier;
}


static int P1BestToolForBlock(const Pet& mp, int blockId) {
    const mc::BlockProps* bp = mc::BlockById(blockId);
    if (!bp) return 0;
    int best = 0;
    float bestSpeed = -1.0f;
    for (int k = 0; k < 36; ++k) {
        const ItemStack& st = mp.inv.slots[k];
        if (st.isEmpty()) continue;
        const mc::ItemProps* ip = mc::ItemById(st.item);
        if (!ip) continue;
        if (ip->toolClass == ToolClass::None || ip->toolClass == ToolClass::Sword || ip->toolClass == ToolClass::Spear) continue;
        if (!mc::ToolMatchesBlock(ip, bp)) continue;
        if (bp->requiresCorrectTool && !mining::CorrectToolForHarvest(bp, MakeItemStack(st.item, 1))) continue;
        if (ip->toolSpeed > bestSpeed) { bestSpeed = ip->toolSpeed; best = st.item; }
    }
    return best;
}


static int P1GatherBlocksFor(int itemId, int blocks[2]) {
    blocks[0] = 0;
    blocks[1] = 0;
    switch (itemId) {
    case 129: blocks[0] = 129; return 1;   
    case 3:   blocks[0] = 1; blocks[1] = 3; return 2;   
    case 2001: blocks[0] = 52; return 1;  
    case 2011: blocks[0] = 53; return 1;  
    default: return 0;
    }
}

static bool P1WorldHasBlock(int blockId) {
    for (const auto& kv : g_world) if (kv.second == blockId) return true;
    for (const auto& kv : g_worldBg) if (kv.second == blockId) return true;
    return false;
}


static bool P1FindNearestBlock(const Pet& mp, const int* blockIds, int nIds, bool inReachOnly,
                               Phase0SlotState* cs, int* oc, int* orow, int* odeep, int* obid) {
    const float bs = BLOCK_PX * g_scale;
    if (bs < 0.01f) return false;
    const float pc = (mp.p.x - g_worldOx) / bs;
    const unsigned long long now = GetTickCount64();
    bool found = false;
    float bestDist = 1e30f;
    int bc = 0, br = 0, bd = 0, bid = 0;
    for (int d = 0; d < 2; ++d) {
        const auto& w = d ? g_worldBg : g_world;
        for (const auto& kv : w) {
            const int id = kv.second;
            bool match = false;
            for (int i = 0; i < nIds; ++i) if (blockIds[i] == id) { match = true; break; }
            if (!match) continue;
            const int c = P1DecodeCol(kv.first);
            const int r = P1DecodeRow(kv.first);
            if (cs && P1IsBad(*cs, c, r, d, now)) continue;
            if (inReachOnly && !P1BlockInReach(mp, c, r, d)) continue;
            const float dist = std::fabs((c + 0.5f) - pc) + std::fabs((float)r - 0.5f) * 0.2f + (d ? 0.1f : 0.0f);
            if (dist < bestDist) { bestDist = dist; found = true; bc = c; br = r; bd = d; bid = id; }
        }
    }
    if (!found) return false;
    if (oc) *oc = bc;
    if (orow) *orow = br;
    if (odeep) *odeep = bd;
    if (obid) *obid = bid;
    return true;
}

static bool P1FindBlock(const Pet& mp, int blockId, bool inReachOnly, Phase0SlotState* cs,
                        int* oc, int* orow, int* odeep) {
    return P1FindNearestBlock(mp, &blockId, 1, inReachOnly, cs, oc, orow, odeep, nullptr);
}


struct P1PlaceCand { int col = 0, row = 0, deep = 0; };
static bool P1PlaceCandidates(const Pet& mp, int itemId, std::vector<P1PlaceCand>& out) {
    out.clear();
    if (CountPetItem(mp, itemId) <= 0) return false;
    const float bs = BLOCK_PX * g_scale;
    if (bs < 0.01f) return false;
    const int pcol = (int)std::floor((mp.p.x - g_worldOx) / bs);
    static const int kOffs[] = { 1, -1, 2, -2 };
    for (int d : { 1, 0 }) {
        for (int off : kOffs) {
            const int c = pcol + off;
            for (int r = 0; r <= 1; ++r) {
                if (!P1BlockInReach(mp, c, r, d)) continue;
                if (!CanPlaceGate(c, r, d, true, itemId)) continue;
                out.push_back(P1PlaceCand{ c, r, d });
            }
        }
    }
    return !out.empty();
}

static bool P1CanPlaceNear(Pet& mp, int itemId) {
    std::vector<P1PlaceCand> cands;
    return P1PlaceCandidates(mp, itemId, cands);
}


class P1PlaceGoal : public Goal {
public:
    P1PlaceGoal(int item, std::wstring say) : item_(item), say_(std::move(say)) {}
    const char* name() const override { return "p1_place"; }
    void start() override {
        t_ = 0.0f; idx_ = 0; st_ = St::Aim;
        cands_.clear();
        if (g_cur) P1PlaceCandidates(*g_cur, item_, cands_);
        Glog("[p1] pet%d place begin item=%d cands=%d\n",
             g_cur ? g_cur->id : 0, item_, (int)cands_.size());
    }
    bool tick(float dt) override {
        Pet* mp = g_cur;
        if (!mp) return false;
        if (idx_ >= (int)cands_.size()) {
            Glog("[p1] pet%d place failed item=%d\n", mp->id, item_);
            return false;
        }
        const P1PlaceCand tgt = cands_[idx_];
        t_ += dt;
        auto aim = [&]() {
            g_p.AimAt(BlockX0(tgt.col) + PetBS() * 0.5f,
                      BlockTopY(tgt.row) + PetBS() * 0.5f,
                      g_p.z - (tgt.deep ? 1.5f : 0.5f));
        };
        if (st_ == St::Aim) {
            aim();
            if (g_p.AimReady() || t_ > 2.2f) {
                g_p.Swing();
                t_ = 0.0f;
                st_ = St::Act;
            }
            return true;
        }
        aim();
        if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.5f) {
            if (CanPlaceGate(tgt.col, tgt.row, tgt.deep, true, item_)) {
                const int slot = PetSurvivalPickItem(item_);
                if (slot >= 0) {
                    mp->hotbarSel = slot;
                    g_hotbarSel = slot;
                }
                if (PlaceBlockGate(tgt.col, tgt.row, tgt.deep, item_, true)) {
                    Glog("[p1] pet%d placed item=%d at col=%d row=%d deep=%d\n",
                         mp->id, item_, tgt.col, tgt.row, tgt.deep);
                    if (!say_.empty()) BrainSay(say_, 2.5f);
                    return false;
                }
            }
            ++idx_;      
            t_ = 0.0f;
            st_ = St::Aim;
        }
        return true;
    }
private:
    enum class St { Aim, Act };
    int item_;
    std::wstring say_;
    std::vector<P1PlaceCand> cands_;
    int idx_ = 0;
    St st_ = St::Aim;
    float t_ = 0.0f;
};




static bool P1StartAction(Pet& mp, int kind, int item, int want, int times, bool bag2x2, float dur, const std::wstring& say) {
    (void)times; (void)bag2x2; (void)dur;
    if (!g_cur || g_cur != &mp) return false;
    if (kind == 0) {
        const std::wstring arg = std::to_wstring(item) + L" " + std::to_wstring(std::max(1, want));
        return SkillDispatch("craft", arg.c_str());
    }
    if (!P1CanPlaceNear(mp, item)) return false;
    g_brain.enqueue(new P1PlaceGoal(item, say));
    return true;
}

static const recipe::Recipe* P1FindCraftRecipe(int itemId) {
    
    switch (itemId) {
    case 4: case 2000: case 123: case 124: case 131: case 133:
    case 1001: case 1005: case 1013: case 2022:
        break;
    default:
        return nullptr;
    }
    for (const recipe::Recipe* r : recipe::FindByResult(itemId)) {
        if (r && r->kind != recipe::Kind::Smelting && r->resultCount > 0) return r;
    }
    return nullptr;
}

static long long P1ItemScore(const Pet& mp, int id) {
    long long sc = (long long)CountPetItem(mp, id) * 1000000LL + (long long)chest::CountItem(id) * 100000LL;
    static const int kPref[] = { 4, 2000, 129, 3, 2011, 2001, 2002, 89, 75, 2021, 2024, 2026 };
    for (int i = 0; i < (int)(sizeof(kPref) / sizeof(kPref[0])); ++i) {
        if (id == kPref[i]) { sc += 90000 - i * 1000; break; }
    }
    int blk[2] = { 0, 0 };
    if (P1GatherBlocksFor(id, blk) > 0) sc += 50000;
    return sc;
}

static P1Res P1Ensure(Pet& mp, int itemId, int want, int depth, Phase0SlotState& cs);
static P1Res P1EnsureFuel(Pet& mp, long long needTicks, int inputItem, int inputCount, int depth, Phase0SlotState& cs);


static P1Res P1EnsureIngredient(Pet& mp, const recipe::Ingredient& ing, int needCount, int depth, Phase0SlotState& cs) {
    for (int id : ing.items) if (CountPetItem(mp, id) >= needCount) return P1Res::Done;
    std::vector<std::pair<long long, int>> cand;
    cand.reserve(ing.items.size());
    for (int id : ing.items) cand.push_back({ P1ItemScore(mp, id), id });
    std::sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    int tried = 0;
    for (const auto& kv : cand) {
        if (tried++ >= 4) break;
        P1Res r = P1Ensure(mp, kv.second, needCount, depth + 1, cs);
        if (r == P1Res::Done) return P1Res::Done;
        if (r == P1Res::Busy) return P1Res::Busy;
    }
    return P1Res::Fail;
}


static long long P1BagFuelTicks(const Pet& mp, int excludeItem, int excludeCount) {
    long long best = 0;
    for (int k = 0; k < 36; ++k) {
        const ItemStack& s = mp.inv.slots[k];
        if (s.isEmpty() || !furnace::IsFuelId(s.item)) continue;
        const int id = s.item;
        long long total = 0;
        int rem = (id == excludeItem) ? excludeCount : 0;
        for (int j = 0; j < 36; ++j) {
            const ItemStack& t = mp.inv.slots[j];
            if (t.isEmpty() || t.item != id) continue;
            int cnt = t.count;
            if (rem > 0) {
                const int use = std::min(cnt, rem);
                cnt -= use;
                rem -= use;
            }
            if (cnt > 0) total += (long long)cnt * furnace::BurnDuration(t);
        }
        if (total > best) best = total;
    }
    return best;
}

static P1Res P1EnsureFuel(Pet& mp, long long needTicks, int inputItem, int inputCount, int depth, Phase0SlotState& cs) {
    auto ok = [&]() { return P1BagFuelTicks(mp, inputItem, inputCount) >= needTicks; };
    if (ok()) return P1Res::Done;
    
    if (inputItem == 129) {
        const int units = (int)((needTicks + 299) / 300);
        P1Res r = P1Ensure(mp, 129, inputCount + units, depth + 1, cs);
        if (r == P1Res::Busy) return P1Res::Busy;
        return ok() ? P1Res::Done : P1Res::Fail;
    }
    
    if (chest::CountItem(2001) > 0 || P1WorldHasBlock(52)) {
        const int units = (int)((needTicks + 1599) / 1600);
        P1Res r = P1Ensure(mp, 2001, units, depth + 1, cs);
        if (r == P1Res::Busy) return P1Res::Busy;
    }
    if (ok()) return P1Res::Done;
    
    {
        const int units = (int)((needTicks + 299) / 300);
        const int target = units + (inputItem == 4 ? inputCount : 0);
        P1Res r = P1Ensure(mp, 4, target, depth + 1, cs);
        if (r == P1Res::Busy) return P1Res::Busy;
    }
    if (ok()) return P1Res::Done;
    {
        const int units = (int)((needTicks + 299) / 300);
        const int target = units + (inputItem == 129 ? inputCount : 0);
        P1Res r = P1Ensure(mp, 129, target, depth + 1, cs);
        if (r == P1Res::Busy) return P1Res::Busy;
    }
    if (ok()) return P1Res::Done;
    {
        const int units = (int)((needTicks + 99) / 100);
        const int target = units + (inputItem == 2000 ? inputCount : 0);
        P1Res r = P1Ensure(mp, 2000, target, depth + 1, cs);
        if (r == P1Res::Busy) return P1Res::Busy;
    }
    return ok() ? P1Res::Done : P1Res::Fail;
}



static bool P1DispatchChestTake(Pet& mp, Phase0SlotState& cs, int itemId, int count, unsigned long long now) {
    if (count <= 0 || itemId < 0) return false;
    if (now < cs.nextChestTryT) return false;
    if (chest::CountItem(itemId) <= 0) return false;
    if (!g_cur || g_cur != &mp) return false;
    const std::wstring arg = std::to_wstring(itemId) + L" " + std::to_wstring(count);
    if (!SkillDispatch("chest_take", arg.c_str())) return false;
    cs.chestPending = true;
    cs.chestItem = itemId;
    cs.chestHaveBefore = CountPetItem(mp, itemId);
    cs.chestJustTook = 0;
    Glog("[p1] pet%d chest_take dispatch item=%d x%d (walk/open/take)\n", mp.id, itemId, count);
    return true;
}


static P1Res P1Ensure(Pet& mp, int itemId, int want, int depth, Phase0SlotState& cs) {
    if (want <= 0) return P1Res::Done;
    if (depth > 8) return P1Res::Fail;
    int have = CountPetItem(mp, itemId);
    if (have >= want) return P1Res::Done;
    const unsigned long long now = GetTickCount64();

    
    if (now >= cs.nextChestTryT && chest::CountItem(itemId) > 0) {
        const int take = std::min(want - have, chest::CountItem(itemId));
        if (take > 0 && P1DispatchChestTake(mp, cs, itemId, take, now)) return P1Res::Busy;
    }

    
    const recipe::Recipe* cr = P1FindCraftRecipe(itemId);
    if (cr) {
        const int times = (want - have + cr->resultCount - 1) / cr->resultCount;
        if (!cr->fits2x2()) {
            
            int wc = 0, wr = 0, wd = 0;
            if (!P1FindBlock(mp, 123, false, nullptr, &wc, &wr, &wd)) {
                P1Res tab = P1Ensure(mp, 123, 1, depth + 1, cs);
                if (tab != P1Res::Done) return tab;
                if (P1StartAction(mp, 1, 123, 1, 1, false, 1.8f, L"先放张工作台，做东西方便多啦！")) {   
                    Glog("[p1] pet%d crafted & placing crafting_table\n", mp.id);
                    return P1Res::Busy;
                }
                return P1Res::Fail;
            }
        }
        struct Req { const recipe::Ingredient* ing; int qty; };
        std::vector<Req> reqs;
        auto addReq = [&](const recipe::Ingredient& ing) {
            if (ing.isEmpty()) return;
            const int q = times;
            for (Req& rq : reqs) if (rq.ing->sameAs(ing)) { rq.qty += q; return; }
            reqs.push_back({ &ing, q });
        };
        if (cr->kind == recipe::Kind::Shaped) {
            for (const recipe::Ingredient& ing : cr->grid) addReq(ing);
        } else {
            for (const recipe::Ingredient& ing : cr->ingredients) addReq(ing);
        }
        if (reqs.empty()) return P1Res::Fail;
        
        for (int pass = 0; pass < 6; ++pass) {
            bool lacking = false;
            for (const Req& q : reqs) {
                bool has = false;
                for (int id : q.ing->items) if (CountPetItem(mp, id) >= q.qty) { has = true; break; }
                if (has) continue;
                P1Res rr = P1EnsureIngredient(mp, *q.ing, q.qty, depth, cs);
                if (rr != P1Res::Done) return rr == P1Res::Fail ? P1Res::Fail : P1Res::Busy;
                lacking = true;
                break;
            }
            if (!lacking) break;
        }
        for (const Req& q : reqs) {
            bool has = false;
            for (int id : q.ing->items) if (CountPetItem(mp, id) >= q.qty) { has = true; break; }
            if (!has) return P1Res::Fail;
        }
        
        
        if (now < cs.nextCraftTryT) return P1Res::Fail;   
        if (P1StartAction(mp, 0, itemId, want - have, times, cr->fits2x2(), 2.0f, L"")) {
            cs.craftPending = true;
            cs.craftItem = itemId;
            cs.craftHaveBefore = have;
            return P1Res::Busy;
        }
        Glog("[p1] pet%d craft action unavailable item=%d want=%d have=%d\n", mp.id, itemId, want, have);
        return P1Res::Fail;
    }

    
    int gblocks[2] = { 0, 0 };
    if (P1GatherBlocksFor(itemId, gblocks) > 0) {
        int bc = 0, br = 0, bd = 0, bid = 0;
        if (P1FindNearestBlock(mp, gblocks, 2, false, &cs, &bc, &br, &bd, &bid)) {
            const mc::BlockProps* bp = mc::BlockById(bid);
            if (bp && bp->requiresCorrectTool) {
                const int tier = P1BestPickaxeTier(mp);
                if (tier < (int)bp->toolTierReq || tier < 0) {
                    const int reqTier = (int)bp->toolTierReq;
                    const int needPick = reqTier >= 2 ? 1013 : (reqTier == 1 ? 1005 : 1001);
                    if (tier < reqTier || tier < 0) {
                        P1Res pr = P1Ensure(mp, needPick, 1, depth + 1, cs);
                        if (pr != P1Res::Done) return pr;
                        return P1Res::Busy;   
                    }
                }
            }
            const int tool = P1BestToolForBlock(mp, bid);
            if (tool > 0) {
                const int slot = PetSurvivalPickItem(tool);
                if (slot >= 0) { mp.hotbarSel = slot; g_hotbarSel = slot; }
            }
            const std::wstring arg = std::to_wstring(bc) + L"," + std::to_wstring(br) + L"," + std::to_wstring(bd);
            if (SkillDispatch("dig", arg.c_str())) {
                cs.digPending = true; cs.digCol = bc; cs.digRow = br; cs.digDeep = bd; cs.digBlock = bid;
                Glog("[p1] pet%d dig block=%d col=%d row=%d deep=%d tool=%d\n", mp.id, bid, bc, br, bd, tool);
                return P1Res::Busy;
            }
            return P1Res::Fail;
        }
    }

    
    if (now < cs.nextSmeltTryT) return P1Res::Busy;   
    const recipe::Recipe* sr = nullptr;
    int inItem = 0;
    long long bestScore = -1;
    for (const recipe::Recipe& r : recipe::All()) {
        if (r.kind != recipe::Kind::Smelting || r.resultItem != itemId || r.input.isEmpty()) continue;
        for (int id : r.input.items) {
            const long long sc = P1ItemScore(mp, id);
            if (sc > bestScore) { bestScore = sc; sr = &r; inItem = id; }
        }
    }
    if (!sr || inItem <= 0) return P1Res::Fail;
    const int need = want - have;
    P1Res ir = P1Ensure(mp, inItem, need, depth + 1, cs);
    if (ir != P1Res::Done) return ir;
    int fc = 0, fr = 0, fd = 0;
    if (!P1FindBlock(mp, 124, false, nullptr, &fc, &fr, &fd)) {
        P1Res furn = P1Ensure(mp, 124, 1, depth + 1, cs);
        if (furn != P1Res::Done) return furn;
        if (P1StartAction(mp, 1, 124, 1, 1, false, 1.8f, L"造好熔炉并放好啦，可以烧东西啦！")) {
            Glog("[p1] pet%d crafted & placing furnace\n", mp.id);
            return P1Res::Busy;
        }
        return P1Res::Fail;
    }
    
    const long long cookTicks = (long long)furnace::TotalCookTime(MakeItemStack(inItem, 1)) * need;
    P1Res fuel = P1EnsureFuel(mp, cookTicks, inItem, need, depth + 1, cs);
    if (fuel != P1Res::Done) return fuel;
    if (g_p1SmeltPetId != 0 && !g_aiSmelt.active) {
        
        Pet* op = FindPetById(g_p1SmeltPetId);
        if (!op || !op->alive || op->surv.dead || !op->brain.busy()) g_p1SmeltPetId = 0;
    }
    if (g_aiSmelt.active || g_p1SmeltPetId != 0) return P1Res::Busy;   
    const std::wstring arg = std::to_wstring(inItem) + L" " + std::to_wstring(need);
    if (!SkillDispatch("smelt", arg.c_str())) {
        cs.nextSmeltTryT = GetTickCount64() + 5000;
        return P1Res::Fail;
    }
    g_p1SmeltPetId = mp.id;
    cs.smeltPending = true;
    cs.smeltResultItem = itemId;
    cs.smeltWant = need;
    cs.smeltHaveBefore = CountPetItem(mp, itemId);
    Glog("[p1] pet%d smelt dispatch %d x%d -> %d (bagFuelTicks=%lld)\n", mp.id, inItem, need, itemId,
         P1BagFuelTicks(mp, inItem, need));
    return P1Res::Busy;
}


static void Phase1ProductionTick20(int pi, Pet& mp) {
    if (pi < 0 || pi >= PET_MAX) return;
    if (!mp.alive || mp.gameMode != GameMode::Survival || mp.surv.dead) return;
    if (mp.userManual || mp.grabbing || mp.pendDown || mp.invOpen || mp.p.sleeping || mp.surv.eating) return;
    if (!AutoBrainMode(mp.id) || mp.brain.busy()) return;
    Phase0SlotState& cs = g_p0State[pi];
    if (g_p1SmeltPetId != 0 && !g_aiSmelt.active) {
        
        Pet* op = FindPetById(g_p1SmeltPetId);
        if (!op || !op->alive || op->surv.dead || !op->brain.busy()) g_p1SmeltPetId = 0;
    }

    
    if (!P1WorldHasBlock(123)) {
        P1Res r = P1Ensure(mp, 123, 1, 0, cs);
        if (r == P1Res::Busy) return;
        if (r == P1Res::Done && CountPetItem(mp, 123) > 0) {
            P1StartAction(mp, 1, 123, 1, 1, false, 1.8f, L"先放张工作台，做东西方便多啦！");
            return;
        }
    }

    
    const int bestTier = P1BestPickaxeTier(mp);
    if (bestTier >= 0 && bestTier < 1) {
        P1Res r = P1Ensure(mp, 1005, 1, 0, cs);
        if (r == P1Res::Busy) return;
        if (r == P1Res::Done) {
            if (P1BestPickaxeTier(mp) >= 1) {
                BrainSay(L"用工作台做了把石镐！", 2.5f);
                Glog("[p1] pet%d upgraded pickaxe to stone\n", mp.id);
            }
            return;
        }
        
    }

    
    if (!P1WorldHasBlock(124)) {
        P1Res r = P1Ensure(mp, 124, 1, 0, cs);
        if (r == P1Res::Busy) return;
        if (r == P1Res::Done && CountPetItem(mp, 124) > 0) {
            P1StartAction(mp, 1, 124, 1, 1, false, 1.8f, L"造好熔炉并放好啦，可以烧东西啦！");
            return;
        }
    }

    
    static const int kCookPairs[][2] = { { 2024, 2025 }, { 2026, 2027 }, { 2028, 2029 } };
    for (const auto& pr : kCookPairs) {
        const int raw = pr[0], cooked = pr[1];
        if (CountPetItem(mp, raw) + chest::CountItem(raw) <= 0) continue;
        if (CountPetItem(mp, cooked) >= 4) continue;
        P1Res r = P1Ensure(mp, cooked, CountPetItem(mp, cooked) + 1, 0, cs);
        if (r == P1Res::Busy || r == P1Res::Done) return;
    }

    
    if (CountPetItem(mp, 2002) <= 0 && chest::CountItem(2002) <= 0) {
        const bool hasLog = CountPetItem(mp, 129) + chest::CountItem(129) > 0 || P1WorldHasBlock(129);
        if (hasLog) {
            P1Res r = P1Ensure(mp, 2002, 1, 0, cs);
            if (r == P1Res::Busy) return;
        }
    }

    
    if (CountPetItem(mp, 133) <= 0) {
        P1Res r = P1Ensure(mp, 133, 1, 0, cs);
        if (r == P1Res::Busy) return;
        if (r == P1Res::Done && CountPetItem(mp, 133) > 0) {
            BrainSay(L"做了几根火把！", 2.5f);
            P1StartAction(mp, 1, 133, 1, 1, false, 1.8f, L"插根火把，亮堂多啦！");
            return;
        }
    }

    
    if (bestTier == 1) {
        const bool ironAvail = CountPetItem(mp, 2003) + CountPetItem(mp, 2011) + chest::CountItem(2003) + chest::CountItem(2011) > 0 ||
                               P1WorldHasBlock(53);
        if (!ironAvail) return;
        P1Res r = P1Ensure(mp, 1013, 1, 0, cs);
        if (r == P1Res::Busy) return;
        if (r == P1Res::Done && P1BestPickaxeTier(mp) >= 2) {
            BrainSay(L"用工作台做了把铁镐！", 2.5f);
            Glog("[p1] pet%d upgraded pickaxe to iron\n", mp.id);
        }
        return;
    }
}



static bool Phase0PickupTick20(Pet& mp, Phase0SlotState& cs, unsigned long long now) {
    const float bs = BLOCK_PX * g_scale;
    if (bs < 1.0f) return false;
    float tx = 0.0f;
    int band = 0, item = -1, cnt = 0;
    if (!ItemEntsFindNearestPickup(mp, 24.0f, &tx, &band, &item, &cnt)) {
        cs.pickupAttempts = 0;
        cs.pickupLastPx = -1e9f;
        return false;
    }
    if (now < cs.pickupCooldownUntil) return false;
    if (std::fabs(tx - cs.pickupLastPx) > 0.6f * bs) {
        cs.pickupAttempts = 0;
        cs.pickupLastPx = tx;
    }
    if (cs.pickupAttempts >= 2) {
        cs.pickupCooldownUntil = now + 8000;
        cs.pickupAttempts = 0;
        Glog("[pickup] pet%d drop item=%d at px=%.0f unreachable, cool down 8s\n", mp.id, item, (double)tx);
        return false;
    }
    if (tx < 20.0f) tx = 20.0f;
    if (g_workRC.right > g_workRC.left + 40 && tx > (float)g_workRC.right - 20.0f)
        tx = (float)g_workRC.right - 20.0f;
    const int arg = (int)std::lround(tx);
    const std::wstring s = std::to_wstring(arg) + (band ? L",back" : L",front");
    if (!SkillDispatch("walk", s.c_str())) return false;
    ++cs.pickupAttempts;
    Glog("[pickup] pet%d go drop item=%d x%d at px=%d band=%d (try %d)\n",
         mp.id, item, cnt, arg, band, cs.pickupAttempts);
    return true;
}

static void Phase0SurvivalTick20(int pi, Pet& mp) {
    if (pi < 0 || pi >= PET_MAX) return;
    if (!mp.alive || mp.gameMode != GameMode::Survival) return;   
    if (mp.surv.dead || mp.userManual || mp.grabbing || mp.pendDown || mp.invOpen) return;
    if (!AutoBrainMode(mp.id)) return;
    Phase0SlotState& cs = g_p0State[pi];
    const unsigned long long now = GetTickCount64();
    const std::wstring nm = mp.name.empty() ? L"Steve" : mp.name;

    
    int hType = -1;
    float hDx = 0.0f;
    if (Phase0NearestHostile(mp.p.x, mp.p.y, BLOCK_PX * g_scale, &hType, &hDx)) {
        const char* curGoal = mp.brain.curName();
        if (curGoal && std::string(curGoal) == "flee") return;
        if (mp.surv.eating) survival::StopEating(mp);
        mp.brain.clear();   
        SkillDispatch("flee", L"");
        return;
    }
    if (mp.p.sleeping || mp.surv.eating) return;   
    if (mp.brain.busy()) return;                   

    
    if (cs.digPending) {
        if (AiBlockAt(cs.digCol, cs.digRow, cs.digDeep) == cs.digBlock) {
            P1AddBad(cs, cs.digCol, cs.digRow, cs.digDeep, now + 15000);
            Glog("[p1] pet%d dig failed block=%d (%d,%d,%d), blacklist 15s\n", mp.id,
                 cs.digBlock, cs.digCol, cs.digRow, cs.digDeep);
        }
        cs.digPending = false;
    }
    if (g_p1SmeltPetId == mp.id && !g_aiSmelt.active) {
        if (cs.smeltPending) {
            const int nowHave = CountPetItem(mp, cs.smeltResultItem);
            if (nowHave <= cs.smeltHaveBefore) {
                cs.nextSmeltTryT = now + 5000;   
                Glog("[p1] pet%d smelt no result item=%d -> backoff 5s\n", mp.id, cs.smeltResultItem);
            }
            cs.smeltPending = false;
        }
        g_p1SmeltPetId = 0;
    }
    
    if (cs.chestPending) {
        cs.chestPending = false;
        const int nowHave = CountPetItem(mp, cs.chestItem);
        if (nowHave > cs.chestHaveBefore) {
            cs.chestJustTook = cs.chestItem;
        } else {
            cs.nextChestTryT = now + 6000;
            Glog("[p1] pet%d chest_take no gain item=%d -> backoff 6s\n", mp.id, cs.chestItem);
        }
    }
    if (cs.craftPending) {
        cs.craftPending = false;
        if (CountPetItem(mp, cs.craftItem) <= cs.craftHaveBefore) {
            cs.nextCraftTryT = now + 5000;
            Glog("[p1] pet%d craft no gain item=%d -> backoff 5s\n", mp.id, cs.craftItem);
        }
    }

    
    if (cs.needKind == 1 && mp.surv.food > 14) Phase0NeedDone(pi, 1);
    if (cs.needKind == 2 && mp.surv.sleepiness < survival::kSleepThreshold) Phase0NeedDone(pi, 2);

    
    if (mp.surv.food <= 14) {
        static const int kFoods[] = { 2025, 2027, 2029, 2022, 2023, 2036, 2024, 2026, 2037 };
        if (now >= cs.nextEatTryT) {
            cs.nextEatTryT = now + 600;
            int gotId = -1;
            for (int foodId : kFoods) {
                if (chest::CountItem(foodId) <= 0) continue;
                if (P1DispatchChestTake(mp, cs, foodId, 1, now)) return;   
            }
            if (gotId < 0 && CountPetItem(mp, 2022) > 0) gotId = 2022;   
            if (gotId < 0) {
                P1Res br = P1Ensure(mp, 2022, 1, 0, cs);   
                if (br == P1Res::Busy) return;
                if (CountPetItem(mp, 2022) > 0) gotId = 2022;
            }
            if (gotId >= 0) {
                const int r = StartAiEat(mp, gotId);
                if (r == 1) {
                    Phase0NeedDone(pi, 1);
                    cs.nextEatNeedT = 0;
                    Glog("[phase0] pet%d ate item=%d (source=storage/real craft)\n", mp.id, gotId);
                    return;
                }
            }
        }
        if (now >= cs.nextEatNeedT) {
            cs.nextEatNeedT = now + kP0NeedCooldownMs;
            cs.needKind = 1;
            if (!Phase0AskCreative(pi, mp, 1, 2022, L"我饿了，能给我点面包吗？")) {
                camp::SetNeed(pi, nm + L"：饿了，箱子里没有能吃的（玩家模式放箱子并放入食物）");
                BrainSay(L"饿了！箱子里没吃的，能放点食物吗？", 3.0f);
                Glog("[phase0] pet%d hungry need food\n", mp.id);
            }
        }
    }

    
    if (mp.surv.sleepiness >= survival::kSleepThreshold) {
        int hc = 0, hr = 0, hd = 0;
        if (BedFindAt(&hc, &hr, &hd)) {
            Phase0NeedDone(pi, 2);
            cs.nextSleepNeedT = 0;
            Glog("[phase0] pet%d sleepy=%.0f -> sleep at bed (%d,%d,band=%d)\n", mp.id,
                 (double)mp.surv.sleepiness, hc, hr, hd);
            SkillDispatch("sleep", L"");
            return;
        }
        if (now >= cs.nextSleepTryT) {
            cs.nextSleepTryT = now + 1200;
            if (InvCountItem(mp, 131) > 0) {
                Phase0NeedDone(pi, 2);
                cs.nextSleepNeedT = 0;
                if (cs.chestJustTook == 131) {
                    cs.chestJustTook = 0;
                    BrainSay(L"从箱子拿到床啦，睡觉～", 2.5f);
                }
                Glog("[phase0] pet%d sleepy=%.0f -> place own bed and sleep\n", mp.id, (double)mp.surv.sleepiness);
                SkillDispatch("sleep", L"");
                return;
            }
            if (chest::CountItem(131) > 0 && P1DispatchChestTake(mp, cs, 131, 1, now)) {
                Glog("[phase0] pet%d going to chest for bed (walk/open/take)\n", mp.id);
                return;
            }
            P1Res br = P1Ensure(mp, 131, 1, 0, cs);
            if (br == P1Res::Busy) return;
            if (br == P1Res::Done && InvCountItem(mp, 131) > 0) {
                Phase0NeedDone(pi, 2);
                cs.nextSleepNeedT = 0;
                BrainSay(L"用工作台做了张床，睡觉啦～", 2.5f);
                Glog("[p1] pet%d crafted bed via real workbench -> sleep\n", mp.id);
                SkillDispatch("sleep", L"");
                return;
            }
            if (br == P1Res::Fail && now >= cs.nextSleepNeedT) {
                cs.nextSleepNeedT = now + kP0NeedCooldownMs;
                cs.needKind = 2;
                if (!Phase0AskCreative(pi, mp, 2, 131, L"好困…能给我张红色床吗？")) {
                    camp::SetNeed(pi, nm + L"：困了，做床还缺 红色羊毛或木板（需工作台）");
                    BrainSay(L"好困…材料不够做床，能给我点红色羊毛吗？", 3.0f);
                    Glog("[phase0] pet%d sleepy need bed (real craft unavailable)\n", mp.id);
                }
            }
        }
    }

    
    if (mp.surv.food > 14 && mp.surv.sleepiness < survival::kSleepThreshold &&
        Phase0PickupTick20(mp, cs, now)) {
        return;
    }

    
    if (!Phase0HasPickaxe(mp)) {
        if (now >= cs.nextToolTryT) {
            cs.nextToolTryT = now + 1500;
            const int target = (CountPetItem(mp, 3) + chest::CountItem(3) >= 3) ? 1005 : 1001;
            P1Res tr = P1Ensure(mp, target, 1, 0, cs);
            if (tr == P1Res::Fail && target == 1005) tr = P1Ensure(mp, 1001, 1, 0, cs);
            if (tr == P1Res::Busy) return;
            if (tr == P1Res::Done) {
                int bestItem = 0;
                P1BestPickaxeTier(mp, &bestItem);
                Phase0NeedDone(pi, 3);
                cs.nextToolNeedT = 0;
                if (bestItem > 0) BrainSay(L"现在有" + std::wstring(camp::ItemZh(bestItem)) + L"啦！", 2.5f);
                Glog("[p1] pet%d obtained pickaxe=%d (real craft/storage)\n", mp.id, bestItem);
                return;
            }
            
            const bool campNonEmpty = !chest::IsEmptyAll();
            const bool hasCreative = Phase0FindCreativeGiver(mp) > 0;
            if (now >= cs.nextToolNeedT && (campNonEmpty || hasCreative)) {
                cs.nextToolNeedT = now + kP0NeedCooldownMs;
                cs.needKind = 3;
                if (!Phase0AskCreative(pi, mp, 3, 1005, L"我没有镐，能给我把石镐吗？")) {
                    camp::SetNeed(pi, nm + L"：没有镐，做镐还缺 原木或圆石");
                    BrainSay(L"缺原木或圆石，还做不了镐…", 3.0f);
                    Glog("[phase0] pet%d need pickaxe (real craft unavailable)\n", mp.id);
                }
            }
        }
        return;
    } else if (cs.needKind == 3) {
        Phase0NeedDone(pi, 3);
    }

    
    Phase1ProductionTick20(pi, mp);
}





static void Phase0CreativeTick20(int pi, Pet& mp) {
    if (pi < 0 || pi >= PET_MAX) return;
    if (!mp.alive || mp.gameMode != GameMode::Creative) return;
    if (mp.surv.dead || mp.userManual || mp.grabbing || mp.pendDown || mp.invOpen || mp.p.sleeping) return;
    if (!AutoBrainMode(mp.id)) return;
    if (mp.brain.busy()) return;
    const unsigned long long now = GetTickCount64();

    auto validNeed = [](const Pet& t, int kind) -> bool {
        if (!t.alive || t.gameMode != GameMode::Survival || t.surv.dead) return false;
        if (t.p.sleeping || t.p.grabbed || t.userManual || t.invOpen) return false;
        if (kind == 1) return t.surv.food <= 14;
        if (kind == 2) return t.surv.sleepiness >= survival::kSleepThreshold;
        if (kind == 3) return !Phase0HasPickaxe(t);
        return false;
    };
    auto give = [&](int targetSlot, int targetId, int itemId, bool proactive) -> bool {
        std::wstring itemZh = camp::ItemZh(itemId);
        std::wstring say = L"@" + std::to_wstring(targetId) + L" ";
        if (proactive) say += L"看你缺" + itemZh + L"，给你一个！";
        else say += L"给，接着" + itemZh + L"！";
        BrainSay(say, 2.5f);
        std::wstring arg = std::to_wstring(itemId) + L"," + std::to_wstring(targetId);
        if (!SkillDispatch("give_item", arg.c_str())) return false;
        g_p0GiveReserveT[targetSlot] = now + kP0GiveReserveMs;
        if (g_p0Req[targetSlot].active && g_p0Req[targetSlot].requesterId == targetId)
            Phase0ClearReq(targetSlot);   
        Glog("[phase0] pet%d (creative) give item=%d -> pet%d proactive=%d\n",
             mp.id, itemId, targetId, proactive ? 1 : 0);
        return true;
    };

    
    for (int ti = 0; ti < PET_MAX; ++ti) {
        Phase0HelpReq& r = g_p0Req[ti];
        if (!r.active) continue;
        if (now >= r.expireT) { r = Phase0HelpReq{}; continue; }
        if (r.giverId != mp.id) continue;
        Pet& t = g_pets[ti];
        if (t.id != r.requesterId || !validNeed(t, r.needKind)) { r = Phase0HelpReq{}; continue; }
        if (give(ti, t.id, r.itemId, false)) return;
    }

    
    if (!chest::IsEmptyAll()) return;
    for (int ti = 0; ti < PET_MAX; ++ti) {
        Pet& t = g_pets[ti];
        if (&t == &mp || !t.alive || t.gameMode != GameMode::Survival || t.surv.dead) continue;
        if (t.p.sleeping || t.p.grabbed || t.userManual || t.invOpen) continue;
        if (g_p0Req[ti].active) continue;
        if (now < g_p0GiveReserveT[ti]) continue;
        int itemId = 0;
        if (t.surv.food <= 14 && !t.surv.eating && !Phase0HasEdibleInBag(t)) {
            itemId = 2022;   
        } else if (t.surv.sleepiness >= survival::kSleepThreshold && InvCountItem(t, 131) <= 0) {
            int hc = 0, hr = 0, hd = 0;
            if (!BedFindAt(&hc, &hr, &hd)) itemId = 131;   
        } else if (!Phase0HasPickaxe(t)) {
            itemId = 1005;   
        }
        if (itemId <= 0) continue;
        if (give(ti, t.id, itemId, true)) return;
    }
}


PetCaps g_caps = {
    &AiBlockAt, &CanPlaceAt, &AiPlaceAt, &AiBreakAt, &AiPetCol, &PickPlaceableSlot,
    &FindDeskIconByLabel, &DeskIconListUtf8,
    &AiPillarStep, &AiPillarClear, &AiPillarPop,
    &BedFindAt, &AiPlaceBed,
    &AiResolveItemCb, &AiCraftCb, &AiSmeltBeginCb, &AiSmeltPollCb, &AiSmeltCancelCb,
    &AiEatCb, &AiUseBlockCb,
};



static void SyncHeldPoseFlags() {
    for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& pt = g_pets[pi];
        if (!pt.alive) continue;
        Player& pl = pt.p;
        const bool ctrl = (g_ctrlSlot == pi);
        const int hi = pt.inv.slots[pt.hotbarSel].item;
        const int hk = hi - Renderer::ITEM_BASE;
        pl.holdingMainHand = (hi != -1);
        pl.holdingSpear = (hi >= Renderer::ITEM_BASE && hk >= 35 && hk <= 41);
        pl.holdingBow = ctrl && (hi >= Renderer::ITEM_BASE && hk == 44 && g_bowCharge >= 0.0f);
        pl.holdingTrident = ctrl && (hi >= Renderer::ITEM_BASE && hk == 43 && g_trCharge >= 0.0f);
        pl.usingItem = ctrl && (g_bowCharge >= 0.0f || g_trCharge >= 0.0f || pt.surv.eating);
    }
}



static bool g_mcPresent[PET_MAX] = {};
static std::wstring g_mcPresentName[PET_MAX];
static void SyncMcChatPresence() {
    for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& pt = g_pets[pi];
        const bool present = pt.alive && g_running;
        if (present) {
            const std::wstring nm = pt.name.empty() ? L"Steve" : pt.name;
            if (!g_mcPresent[pi]) mcchat::PushJoin(nm);
            g_mcPresentName[pi] = nm;
        } else if (g_mcPresent[pi]) {
            mcchat::PushLeave(g_mcPresentName[pi], false);
        }
        g_mcPresent[pi] = present;
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    g_dbgRunStart = GetTickCount64();   
    
    
    
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* ep) -> LONG {
        Glog("[life] unhandled exception code=0x%08lX addr=%p tid=%lu\n",
             (unsigned long)ep->ExceptionRecord->ExceptionCode,
             ep->ExceptionRecord->ExceptionAddress,
             (unsigned long)GetCurrentThreadId());
        return EXCEPTION_CONTINUE_SEARCH;
    });
    atexit([] { Glog("[life] atexit tid=%lu\n", (unsigned long)GetCurrentThreadId()); });
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring name;
    bool wantCon = false;
    for (int i = 1; argv && i < argc; ++i) {   
        if (argv[i][0] == L'-' || argv[i][0] == L'/') {
            if (!_wcsicmp(argv[i] + 1, L"console")) wantCon = true;
        } else if (name.empty()) name = argv[i];
    }
    if (argv) LocalFree(argv);
    g_mainTid = GetCurrentThreadId();
    if (wantCon) InitConsole();

    
    const bool freshInstall = !petcfg::PetConfigExists(1) &&
        GetFileAttributesW(petcfg::SettingsPath().c_str()) == INVALID_FILE_ATTRIBUTES;
    petcfg::MigrateLegacy();
    if (!petcfg::PetConfigExists(1)) petcfg::WriteDefaultPetConfig(1, L"Steve", true);
    g_hInst = hInst;
    
    mc::McRegistryInit();
    
    mining::SelfCheck();
    recipe::Init();   
    g_cur = &g_pets[0];
    g_pets[0].id = 1;
    g_pets[0].alive = true;
    g_pets[0].r = std::make_unique<Renderer>();
    RecountPets();
    LoadSettings();
    LoadPetConfig();
    PetRelLoad(g_pets[0]);             
    PetSocialLoad(g_pets[0]);          
    if (g_overlayOn) overlay::Toggle(true);   
    AutoBrainInit();   
    if (!name.empty()) g_name = name;         
    else if (freshInstall) {                  
        std::wstring cn = ReadConfigName();
        if (!cn.empty()) { g_name = cn; SavePetConfig(); }
    }
    if (g_name.empty()) g_name = L"Steve";

    
    g_running = TryLoadMc(g_mcPath);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PET_WINDOW";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        wc.lpszClassName, L"WinCraft", WS_POPUP,
        0, 0, 128, 160, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;
    g_petHwnd = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)&g_pets[0]);   
    g_pets[0].hwnd = hwnd;

    UINT dpi = GetDpiForWindow(hwnd);
    if (!dpi) dpi = 96;
    g_scale = ScaleFromDpi(dpi);
    g_p.pixelScale = g_scale;
    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, LLMouseProc, GetModuleHandleW(nullptr), 0);
    Plog("[hook] install=%p err=%lu\n", (void*)g_mouseHook, GetLastError());

    
    
    Player::s_blockQuery = [](float l, float t, float r, float b) {
        float bs = BLOCK_PX * g_scale;
        
        
        const float eps = 0.5f / bs;
        int c0 = (int)std::floor((l - g_worldOx) / bs + eps);
        int c1 = (int)std::floor((r - g_worldOx) / bs - eps);
        int r0 = (int)std::floor((g_worldGround - b) / bs + eps);
        int r1 = (int)std::floor((g_worldGround - t) / bs - eps);
        float best = FLT_MAX;
        for (int c = c0; c <= c1; c++)
            for (int rr = r0; rr <= r1; rr++) {
                long long kk = CellKey(c, rr);
                auto solidCollide = [&](const std::unordered_map<long long, int>& wm) -> bool {
                    auto it = wm.find(kk);
                    if (it == wm.end()) return false;
                    const mc::BlockProps* bp = mc::BlockById(it->second);
                    return !(bp && bp->noCollision);   
                };
                if (!solidCollide(g_world) && !solidCollide(g_worldBg)) continue;
                float top = g_worldGround - (rr + 1) * bs;
                if (top < best) best = top;
            }
        return best;
    };

    if (!g_r.Init(hwnd, 8, 8)) {
        MessageBoxW(nullptr, L"渲染器初始化失败（需要 D3D11 + DirectComposition）", L"PET", MB_ICONERROR);
        return 1;
    }
    g_r.LoadBlockTextures();   

    
    
    
    
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = WorldWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);   
        wc.hIconSm = nullptr;
        wc.lpszClassName = L"PET_WORLD";
        RegisterClassExW(&wc);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &mi);
        int sw = mi.rcMonitor.right - mi.rcMonitor.left;
        int sh = mi.rcMonitor.bottom - mi.rcMonitor.top;
        float gy0, gx0, gx1;
        QueryGround(gy0, gx0, gx1);   
        
        
        
        
        float stripTopF = 2.0f;
        g_worldStripTop = stripTopF;
        int stripTop = (int)stripTopF;
        g_worldHwnd = CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED,
            L"PET_WORLD", nullptr, WS_POPUP,
            0, stripTop, sw, sh - stripTop, nullptr, nullptr, hInst, nullptr);
        if (g_worldHwnd) {
            
            
            SetLayeredWindowAttributes(g_worldHwnd, 0, 255, LWA_ALPHA);
        }
        if (g_worldHwnd && g_wr.Init(g_worldHwnd, (UINT)sw, (UINT)(sh - stripTop))) {
            g_worldReady = true;
            g_cw3d = sw; g_ch3d = sh - stripTop;
            g_wr.LoadBlockTextures();   
            g_wr.LoadMobTextures();     
            ShowWindow(g_worldHwnd, SW_SHOWNOACTIVATE);
        }
    }

    
    
    
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = WorldWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIconSm = nullptr;
        wc.lpszClassName = L"PET_FORE";
        RegisterClassExW(&wc);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &mi);
        int sw = mi.rcMonitor.right - mi.rcMonitor.left;
        int sh = mi.rcMonitor.bottom - mi.rcMonitor.top;
        int stripTop = (int)g_worldStripTop;   
        g_foreHwnd = CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED,
            L"PET_FORE", nullptr, WS_POPUP,
            0, stripTop, sw, sh - stripTop, nullptr, nullptr, hInst, nullptr);
        if (g_foreHwnd) SetLayeredWindowAttributes(g_foreHwnd, 0, 255, LWA_ALPHA);
        if (g_foreHwnd && g_fr.Init(g_foreHwnd, (UINT)sw, (UINT)(sh - stripTop))) {
            g_foreReady = true;
            g_fr.LoadBlockTextures();
            g_fr.LoadMobTextures();   
            ShowWindow(g_foreHwnd, SW_SHOWNOACTIVATE);
        }
        
        if (g_foreHwnd) SetWindowPos(hwnd, g_foreHwnd, 0, 0, 0, 0,
                                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (g_worldHwnd) SetWindowPos(g_worldHwnd, hwnd, 0, 0, 0, 0,
                                      SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    size_t sp = dir.find_last_of(L'\\');
    dir = dir.substr(0, sp + 1);
    Skin local;
    SetSkinMcRoot(g_mcPath);
    if (LoadSkinFromPngFile((dir + L"skin.png").c_str(), local)) g_skin = std::move(local);
    else g_skin = MakeDefaultSkin();
    if (!g_name.empty()) StartSkinFetchFor(0, g_name);

    g_r.SetSkin(g_skin);
    g_r.SetCape(g_skin);
    g_r.SetCapeOF(g_skin);
    EnsureModel();
    EnsureCapeModel();
    g_r.BuildNametag(g_name, 3.2f * g_scale * g_tagScale);   
    g_r.BuildShadow();
    ComputeCanvas();
    g_r.SetCanvasSize(g_cw, g_ch);

    g_disp = QueryDisplayEnv();   
    g_workRC = g_disp.work;
    float gy = g_disp.groundY, g0 = g_disp.groundX0, g1 = g_disp.groundX1;
    g_scale = g_disp.scale;
    g_p.pixelScale = g_scale;
    g_worldGround = gy;
    g_p.SetGround(gy, g0, g1);
    g_baseDpi = g_disp.dpi;
    g_baseCx = g_disp.screenW;
    g_baseCy = g_disp.screenH;
    g_baseGy = gy; g_baseG0 = g0; g_baseG1 = g1;
    g_p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
    g_p.Teleport((g0 + g1) * 0.5f, gy);

    
    g_r.BeginFrame();
    g_p.holdingMainHand = (g_hotbarInv[g_hotbarSel] != -1);
    int hi0 = g_hotbarInv[g_hotbarSel], hk0 = hi0 - Renderer::ITEM_BASE;
    g_p.holdingSpear = (hi0 >= Renderer::ITEM_BASE && hk0 >= 35 && hk0 <= 41);   
    g_p.holdingBow = (hi0 >= Renderer::ITEM_BASE && hk0 == 44 && g_bowCharge >= 0.0f);   
    g_p.holdingTrident = (hi0 >= Renderer::ITEM_BASE && hk0 == 43 && g_trCharge >= 0.0f);   
    g_p.usingItem = (g_bowCharge >= 0.0f || g_trCharge >= 0.0f || g_cur->surv.eating);   
    float lt0[3];
    PetLightRGB(lt0);
    ModelPose startupPose = g_p.GetPose();
    ApplySurvivalPose(startupPose, *g_cur);
    PushEntity(startupPose, 0, 0, lt0[0], lt0[1], lt0[2]);
    g_r.EndFrame();
    if (g_running) {   
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        CreatePetView(hInst);   
        SyncViewSkin();
    }
    g_lastWx = (int)std::floor(g_p.x - g_cw * 0.5f);
    g_lastWy = (int)std::floor(g_p.y - (g_ch - 6.0f));
    
    SetWindowPos(hwnd, g_p.layer ? HWND_NOTOPMOST : HWND_TOPMOST, g_lastWx, g_lastWy, g_cw, g_ch, SWP_NOACTIVATE);

    CreateIpcWindow(hInst);    
    CreateDebugWindow(hInst);  
    
    if (g_running && g_mcReady) {
        for (int id = 2; id <= PET_MAX; ++id)
            if (petcfg::PetConfigExists(id) && petcfg::IsActive(id)) SummonPet(id);
    }
    
    falling::SetBreakCallback([](int c, int r, bool bg) -> bool { return BreakBlockAt(c, r, bg); });
    
    if (g_saveSessionOn && g_mcReady) LoadSessionSnapshot();
    furnace::EnsureAll();
    chest::EnsureAll();   
    
    if (!g_r.AsciiBits().empty()) mcchat::SetAsciiFont(g_r.AsciiBits(), g_r.AsciiW());
    mcchat::Toggle(g_mcChatOn);

    
    using clk = std::chrono::steady_clock;
    auto prev = clk::now();
    float acc = 0;
    const float STEP = 1.0f / 120.0f;
    float groundT = 0;
    bool running = true;
    MSG msg{};
    
    
    HANDLE fpsTimer = CreateWaitableTimerExW(nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    auto frameStart = clk::now();   
    while (running) {
        
        if (g_fpsMode == 2) {              
            
            
            MsgWaitForMultipleObjectsEx(0, nullptr, 0, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            DwmFlush();
        } else if (g_fpsMode == 3) {       
            MsgWaitForMultipleObjectsEx(0, nullptr, 0, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        } else {                            
            double target = g_fpsMode == 0 ? 1.0 / 30.0 : 1.0 / 60.0;
            auto deadline = frameStart + std::chrono::duration_cast<clk::duration>(
                                             std::chrono::duration<double>(target));
            
            
            
            int mode0 = g_fpsMode;          
            for (;;) {
                auto nowT = clk::now();
                if (nowT >= deadline) break;
                auto remain = deadline - nowT;
                if (fpsTimer) {   
                    long long r100 = std::chrono::duration_cast<std::chrono::nanoseconds>(remain).count() / 100;
                    LARGE_INTEGER due;
                    due.QuadPart = -std::max<long long>(1, r100);   
                    SetWaitableTimer(fpsTimer, &due, 0, nullptr, nullptr, FALSE);
                    MsgWaitForMultipleObjectsEx(1, &fpsTimer, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                } else {          
                    long long rMs = std::chrono::duration_cast<std::chrono::milliseconds>(remain).count();
                    MsgWaitForMultipleObjectsEx(0, nullptr,
                        (DWORD)std::max<long long>(1, rMs), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                }
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {   
                    if (msg.message == WM_QUIT) { Glog("[life] WM_QUIT received (throttle)\n"); running = false; }
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                if (!running || g_fpsMode != mode0) break;   
            }
            if (!running) break;
        }
        frameStart = clk::now();
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { Glog("[life] WM_QUIT received\n"); running = false; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        Sound::Update();   

        overlay::Tick();   
                           

        auto now = clk::now();
        float dtReal = std::chrono::duration<float>(now - prev).count();   
        float dt = dtReal;
        prev = now;
        if (dt > 0.1f) dt = 0.1f;
        
        
        g_dbgAcc += dtReal;
        ++g_dbgFrames;
        g_dbgHist[g_dbgHistPos] = dtReal * 1000.0f;
        g_dbgHistPos = (g_dbgHistPos + 1) % 300;
        if (g_dbgHistN < 300) ++g_dbgHistN;
        if (g_dbgAcc >= 1.0) {
            g_dbgFps = (float)(g_dbgFrames / g_dbgAcc);
            g_dbgFrameMs = (float)(1000.0 * g_dbgAcc / g_dbgFrames);
            g_dbgAcc = 0;
            g_dbgFrames = 0;
            if (g_dbgHistN >= 30) {   
                float tmp[300];
                memcpy(tmp, g_dbgHist, sizeof(float) * (size_t)g_dbgHistN);
                std::sort(tmp, tmp + g_dbgHistN);
                g_dbgLow1 = tmp[std::min(g_dbgHistN - 1, (int)(g_dbgHistN * 0.99f))];
            }
            if (g_dbgBusyN > 0) {     
                g_dbgCpuMs = (float)(g_dbgBusySum / g_dbgBusyN);
                g_dbgBusySum = 0;
                g_dbgBusyN = 0;
            }
        }
        g_cur = &g_pets[0];   
        
        {
            static bool mcAsciiSynced = false;
            if (!mcAsciiSynced && !g_loadingMc && !g_r.AsciiBits().empty()) {
                mcchat::SetAsciiFont(g_r.AsciiBits(), g_r.AsciiW());
                mcAsciiSynced = true;
            }
            SyncMcChatPresence();
            mcchat::Tick(dt);
        }
        
        
        {
            static ULONGLONG dispPollLast = 0, guardLast = 0, dispPendingSince = 0;
            static bool dispPending = false;
            static DisplayEnv dispPendingEnv{};
            ULONGLONG nowMs = GetTickCount64();
            if (nowMs - dispPollLast >= 150) {
                dispPollLast = nowMs;
                DisplayEnv curEnv = QueryDisplayEnv();
                if (!EnvLayoutEqual(curEnv, g_disp)) {
                    if (!dispPending || !EnvLayoutEqual(curEnv, dispPendingEnv)) {
                        dispPendingEnv = curEnv;
                        dispPending = true;
                        dispPendingSince = nowMs;
                    } else if (nowMs - dispPendingSince >= 250) {
                        dispPending = false;
                        if (!ApplyDisplayChange(curEnv) && !g_guardFailed)
                            GuardFail("apply display change failed");
                    }
                } else {
                    dispPending = false;
                    if (nowMs - guardLast >= 500) {
                        guardLast = nowMs;
                        if (!GuardDisplayInvariants(g_disp, false) && !g_guardFailed)
                            GuardFail("periodic guard failed");
                    }
                }
            }
            if (g_guardFailed) { UpdateIpcStatus(); continue; }
        }
        if (!g_running) {   
            UpdateIpcStatus();   
            continue;            
        }

        
        if (InterlockedExchange(&g_conClearFg, 0)) { g_world.clear(); furnace::ClearBand(0); chest::ClearBand(0); falling::ResetAll(); MarkLightDirty(); }
        if (InterlockedExchange(&g_conClearBg, 0)) { g_worldBg.clear(); furnace::ClearBand(1); chest::ClearBand(1); falling::ResetAll(); MarkLightDirty(); }
        ProcessConDebugReqs();   
        
        
        {
            static bool s_lPrevInv = false;
            bool lDownInv = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            Pet* up = UserCtrlPet();
            if (up && up->invOpen && (up->uiKind != 0 || up->gameMode == GameMode::Survival)) {
                POINT cp{};
                GetCursorPos(&cp);
                POINT cl = cp;
                ScreenToClient(up->hwnd, &cl);
                up->mouseCX = (float)cl.x;
                up->mouseCY = (float)cl.y;
                bool inClient = cl.x >= 0 && cl.y >= 0 && cl.x < (int)up->cw && cl.y < (int)up->ch;
                if (!inClient && !up->inv.carried.isEmpty() && lDownInv && !s_lPrevInv)
                    InvMenuClick(*up, -999, 0, ContainerInput::Pickup);
            }
            s_lPrevInv = lDownInv;
        }

        
        SocialTick(dt);

        
        
        
        g_cur = &g_pets[0];
        if (g_ctrlSlot < 0) {
            
            if (g_cur->surv.dead) {   
                g_p.manualIn = ManualInput{};
                g_pet0AiManual = false;
            } else {
            bool aiBusy = g_brain.busy();
            if (aiBusy && !g_pet0AiManual) { g_p.manual = true; g_pet0AiManual = true; }
            g_brain.tick(dt);   
            if (!aiBusy && g_pet0AiManual) { g_p.manual = false; g_pet0AiManual = false;
                                             g_p.manualIn = ManualInput{}; }   
            AutoBrainTick(dt);   
            }
        } else if (g_ctrlSlot == 0) {
            
            g_pet0AiManual = false;
            g_p.manual = true;
            g_p.aiHold = false;
        } else {
            
            g_pet0AiManual = false;
            g_p.manual = false;
            g_p.manualIn = ManualInput{};
            g_p.aiHold = false;
        }
        
        for (int pi = 1; pi < PET_MAX; ++pi) {
            Pet& bp = g_pets[pi];
            if (!bp.alive) continue;
            if (bp.surv.dead) { bp.p.manualIn = ManualInput{}; bp.aiManual = false; continue; }   
            g_cur = &bp;
            if (g_ctrlSlot >= 0) {   
                bp.aiManual = false;
                g_p.aiHold = false;
                if (g_ctrlSlot == pi) { g_p.manual = true; }
                else { g_p.manual = false; g_p.manualIn = ManualInput{}; }
                continue;
            }
            PetMailItem pm{};
            while (MailPopSlot(pi, pm))   
                DispatchPetMailItem(bp, pm);
            bool aiBusy = g_brain.busy();
            if (aiBusy && !g_p.manual) { g_p.manual = true; bp.aiManual = true; }   
            g_brain.tick(dt);
            if (!aiBusy && bp.aiManual) { g_p.manual = false; bp.aiManual = false;
                                          g_p.manualIn = ManualInput{}; }
            if (g_brain.busy()) g_brain.applyInput(g_p.manualIn);
            AutoBrainTick(dt);          
        }
        
        {
            Pet* ctrlP = UserCtrlPet();
            g_cur = ctrlP ? ctrlP : &g_pets[0];
            g_manual = (ctrlP != nullptr);
        }
        if (g_manual) {             
            
            
            g_p.manualIn.turnMode = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            g_p.manualIn.left = (GetAsyncKeyState('A') & 0x8000) != 0;
            g_p.manualIn.right = (GetAsyncKeyState('D') & 0x8000) != 0;
            g_p.manualIn.jump = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            g_p.manualIn.sneak = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            g_p.manualIn.sit = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            g_p.manualIn.moveIn = (GetAsyncKeyState('W') & 0x8000) != 0;
            g_p.manualIn.moveOut = (GetAsyncKeyState('S') & 0x8000) != 0;
            if (g_cur->surv.dead) g_p.manualIn = ManualInput{};   
            
            
            if (g_p.sleeping && g_p.manualIn.jump)
                g_brain.clear();
            
            
            for (int k = 0; k < 9; ++k)
                if (GetAsyncKeyState('1' + k) & 0x8000) g_hotbarSel = k;
            
            
            
            
            bool qNow = (GetAsyncKeyState('Q') & 0x8000) != 0;
            if (qNow && !qPrev && !g_invOpen) {
                bool all = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                if (DropItemFromPetHand(PetSlot(g_cur), all)) g_p.Swing();
            }
            qPrev = qNow;
        } else {
            qPrev = false;
        }

        
        if (g_brain.busy()) g_brain.applyInput(g_p.manualIn);

        
        
        
        {
            POINT ep;
            GetCursorPos(&ep);
            float bE = BLOCK_PX * std::max(0.1f, g_p.pixelScale);
            float hE = (g_p.manualIn.sneak ? 1.5f : 1.8f) * bE;
            bool onHitbox = ep.x > g_p.x - 0.3f * bE && ep.x < g_p.x + 0.3f * bE &&
                            ep.y > g_p.y - hE     && ep.y < g_p.y;
            bool eNow = (GetAsyncKeyState('E') & 0x8000) != 0;
            if (eNow && !ePrev && onHitbox && !g_userMode) {
                if (g_invOpen) PetCloseInventory(*g_cur);   
                else { survival::StopEating(*g_cur); menu::OpenInventory(*g_cur); }   
            }
            ePrev = eNow;
            if (g_invOpen && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
                PetCloseInventory(*g_cur);
            }
        }

        
        
        
        
        
        
        bool rbtn = g_rbtnHook || (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;   
        
        
        
        bool rbtnOurs = (g_rbtnGlobal || !g_mouseHook) ? rbtn : g_rbtnHook;
        
        if (g_manual && g_cur->surv.dead) {
            if (g_mining) { g_mining = false; mining::ResetMining(*g_cur); }
            g_pp.active = false; g_bowCharge = -1.0f; g_trCharge = -1.0f;
            survival::StopEating(*g_cur);
        }
        if (g_manual && g_grabbing && g_cur->surv.eating)
            survival::StopEating(*g_cur);   
        
        if (g_manual && !g_grabbing) {
            
            
            auto aimBowAtCursor = [&]() {
                POINT bp;
                GetCursorPos(&bp);
                float bsAim = BLOCK_PX * g_scale;
                float cx, cy, cdz;
                if (MobAimTargetAtCursor((float)bp.x, (float)bp.y, bsAim, cx, cy, cdz)) {
                    g_p.AimAt(cx, (float)bp.y, cdz);
                    g_p.SnapAimYawNow();
                    return;
                }
                
                
                float adz = 0.0f;
                if ((GetAsyncKeyState('W') & 0x8000) != 0) adz = -1.0f;
                else if ((GetAsyncKeyState('S') & 0x8000) != 0) adz = 0.5f;
                g_p.AimAt((float)bp.x, (float)bp.y, adz);
            };
            if (g_bowCharge >= 0.0f) {
                bool keep = rbtnOurs && IsBow(g_hotbarInv[g_hotbarSel]) && !g_pendDown;
                if (!keep) {
                    float f = std::min(1.0f, g_bowCharge / 1.0f);   
                    g_bowCharge = -1.0f;
                    if (f > 0.125f) ShootArrow(f);   
                } else {
                    g_bowCharge += dt;
                    aimBowAtCursor();
                }
            } else if (rbtnOurs && !rbtnPrev && IsBow(g_hotbarInv[g_hotbarSel]) &&
                       !g_pendDown && (g_p.layer == 0 || g_p.layer == 3)) {
                g_bowCharge = 0.0f;   
                aimBowAtCursor();     
            }
        }
        
        
        
        if (g_manual && !g_grabbing) {
            if (g_trCharge >= 0.0f) {
                bool keep = rbtnOurs && IsTrident(g_hotbarInv[g_hotbarSel]) && !g_pendDown;
                if (!keep) {
                    float th = g_trCharge;
                    bool stillHolding = IsTrident(g_hotbarInv[g_hotbarSel]);   
                    g_trCharge = -1.0f;
                    if (stillHolding && th >= 0.5f) ShootTrident();   
                } else {
                    g_trCharge += dt;
                    POINT bp;
                    GetCursorPos(&bp);
                    
                    float adz = 0.0f;
                    if ((GetAsyncKeyState('W') & 0x8000) != 0) adz = -1.0f;
                    else if ((GetAsyncKeyState('S') & 0x8000) != 0) adz = 0.5f;
                    g_p.AimAt((float)bp.x, (float)bp.y, adz);
                }
            } else if (rbtnOurs && !rbtnPrev && IsTrident(g_hotbarInv[g_hotbarSel]) &&
                       !g_pendDown && (g_p.layer == 0 || g_p.layer == 3)) {
                g_trCharge = 0.0f;   
            }
        }
        if (g_manual && !g_grabbing && !g_invOpen && !g_cur->surv.dead) {   
        
        
        
        
        if (rbtnOurs && !rbtnPrev && !g_pendDown) {
            int heldE = g_hotbarInv[g_hotbarSel];
            if (survival::IsFoodItem(heldE) && survival::CanEat(*g_cur)) {
                g_pp.active = false;
                survival::StartEating(*g_cur);
            }
        }
        if (!rbtnOurs || g_invOpen || g_pendDown)
            survival::StopEating(*g_cur);
        if (g_pp.active) {
                
                if (!rbtnOurs) g_pp.active = false;   
                else {
                    POINT cp2; GetCursorPos(&cp2);   
                                                     
                    float ctz2 = CursorTargetDepth(cp2.x, cp2.y);
                    g_p.AimAt((float)cp2.x, (float)cp2.y,
                              ctz2 > 0.0f ? g_p.z - ctz2 : 0.0f);   
                    if (g_p.AimReady()) {
                        float bs2 = BLOCK_PX * g_scale;
                        
                        
                        
                        
                        
                        float eyeH2 = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs2;
                        float vvx, vvy, vvz;
                        g_p.GetViewVec(vvx, vvy, vvz);
                        PickHit vp = ClipView(g_p.x, g_p.y - eyeH2, vvx, vvy, vvz,
                                              (float)mining::BlockInteractionRange(*g_cur), bs2, g_p.z);
                        
                        
                        
                        
                        
                        
                        if (!vp.hit) { g_pp.active = false; }
                        else {
                            g_pp.col = vp.ground ? vp.col : vp.col + vp.fdx;
                            g_pp.row = vp.ground ? 0     : vp.row + vp.fdy;
                            g_pp.deep = vp.ground ? (g_p.z >= 1.0f ? 1 : 0)
                                                  : (vp.isBg ? 1 : 0) + vp.fdz;
                            g_pp.tcol = vp.col; g_pp.trow = vp.ground ? 0 : vp.row;
                        }
                        bool viewOk = vp.hit && g_pp.deep >= 0 && g_pp.deep <= 1;
                        int held = g_hotbarInv[g_hotbarSel];
                        int torchAttach = -1;
                        if (held == 133) {
                            
                            if (vp.ground || vp.fdy > 0) torchAttach = 0;
                            else if (vp.fdx > 0) torchAttach = 1;        
                            else if (vp.fdx < 0) torchAttach = 2;        
                            else if (vp.fdy < 0) {                       
                                if (falling::TorchAttachSupported(g_pp.col, g_pp.row, g_pp.deep, 0))
                                    torchAttach = 0;
                            } else {                                     
                                torchAttach = falling::TorchAttachForPlacement(g_pp.col, g_pp.row, g_pp.deep);
                            }
                        }
                        bool sup;
                        if (held == 133) {
                            sup = torchAttach >= 0 &&
                                  falling::TorchAttachSupported(g_pp.col, g_pp.row, g_pp.deep, torchAttach);
                        } else {
                            sup = g_pp.row == 0 || SolidSupportCell(g_pp.col, g_pp.row - 1) ||
                                  SolidSupportCell(g_pp.col, g_pp.row + 1) ||
                                  SolidSupportCell(g_pp.col - 1, g_pp.row) ||
                                  SolidSupportCell(g_pp.col + 1, g_pp.row);
                        }
                        bool ok = viewOk && held >= 0 && sup &&
                                  (g_p.layer == 0 || g_p.layer == 3);
                        
                        
                        
                        
                        bool bedUsed = false;
                        if (vp.hit) {
                            int tb = vp.ground ? (g_p.z >= 1.0f ? 1 : 0) : (vp.isBg ? 1 : 0);
                            int tr2 = vp.ground ? 0 : vp.row;
                            auto& bm = tb ? g_worldBg : g_world;
                            auto itb = bm.find(CellKey(vp.col, tr2));
                            int tid2 = (itb != bm.end()) ? itb->second : -1;
                            if (tid2 == 131 || tid2 == 132) {
                                bedUsed = true;
                                if (g_p.sleeping) {                       
                                    g_brain.clear();
                                    Glog("[sleep] wake: click\n");
                                } else if (held < 0 || IsItem(held)) {
                                    bool isHead = (tid2 == 132);           
                                    int hc2 = vp.col;                      
                                    if (!isHead) {
                                        if (bm.count(CellKey(vp.col - 1, tr2)) && bm.at(CellKey(vp.col - 1, tr2)) == 132) { isHead = true; hc2 = vp.col - 1; }
                                        else if (bm.count(CellKey(vp.col + 1, tr2)) && bm.at(CellKey(vp.col + 1, tr2)) == 132) { isHead = true; hc2 = vp.col + 1; }
                                    }
                                    if (isHead) {
                                        wchar_t a2[32];
                                        swprintf(a2, 32, L"%d,%d,%d", hc2, tr2, tb);
                                        BrainMailSet("sleep", a2);         
                                        g_p.Swing();                        
                                        Glog("[sleep] use bed (%d,%d,%d) head=(%d,%d)\n",
                                             vp.col, tr2, tb, hc2, tr2);
                                    }
                                }
                                g_bedUseLatch = true;
                                g_pp.active = false;
                                useAcc = 0;
                            }
                        }
                        
                        
                        
                        
                        bool containerUsed = false;
                        if (vp.hit && !bedUsed && !g_p.manualIn.sneak) {
                            int tb = vp.ground ? (g_p.z >= 1.0f ? 1 : 0) : (vp.isBg ? 1 : 0);
                            int tr2 = vp.ground ? 0 : vp.row;
                            auto& bm = tb ? g_worldBg : g_world;
                            auto itb = bm.find(CellKey(vp.col, tr2));
                            int tid2 = (itb != bm.end()) ? itb->second : -1;
                            if (tid2 == 123 || tid2 == 124 || tid2 == chest::kChestBlock) {
                                containerUsed = true;
                                bool opened = false;
                                if (tid2 == 123) opened = menu::OpenCraftingTable(*g_cur);
                                else if (tid2 == 124) opened = menu::OpenFurnace(*g_cur, tb, vp.col, tr2);
                                else opened = menu::OpenChest(*g_cur, tb, vp.col, tr2);
                                if (opened) {
                                    g_p.Swing();
                                    Glog("[use] open %s cell=(%d,%d) %s\n",
                                         tid2 == 123 ? "crafting_table" :
                                         tid2 == 124 ? "furnace" : "chest",
                                         vp.col, tr2, tb ? "bg" : "fg");
                                }
                                g_bedUseLatch = true;   
                                g_pp.active = false;
                                useAcc = 0;
                            }
                        }
                        if (!bedUsed && !containerUsed && ok && IsItem(held) && !IsEgg(held)) {   
                            
                            
                            
                            
                            
                            long long tk2 = CellKey(g_pp.tcol, g_pp.trow);
                            auto it = g_world.find(tk2);
                            int tid = (it != g_world.end()) ? it->second : -1;
                            long long ak = CellKey(g_pp.tcol, g_pp.trow - 1);
                            bool aboveEmpty = !g_world.count(ak) && !g_worldBg.count(ak);
                            int to = -1; const char* ev = nullptr;
                            if (IsHoe(held) && (tid == 0 || tid == 2) && aboveEmpty)
                                { to = 127; ev = "item.hoe.till"; }
                            else if (IsShovel(held) && (tid == 0 || tid == 2) && aboveEmpty)
                                { to = 128; ev = "item.shovel.flatten"; }
                            else if (IsAxe(held) && tid == 129)
                                { to = 130; ev = "item.axe.strip"; }
                            if (to >= 0 && it != g_world.end()) {
                                it->second = to;
                                MarkLightDirty();
                                Sound::PlayEvent(ev, 1.0f, 1.0f);
                                g_p.Swing();
                                Glog("[use] %s cell=(%d,%d) %d->%d\n", ev, g_pp.tcol, g_pp.trow, tid, to);
                            }
                        } else if (!bedUsed && !containerUsed && ok) {
                            if (IsEgg(held)) {
                                
                                SpawnMobAt(held - Renderer::ITEM_BASE - 46, g_pp.col, g_pp.row,
                                           g_pp.deep == 0);
                                ConsumeHeldOneInSurvival();   
                                g_p.Swing();
                                Glog("[place] egg %s cell=(%d,%d)\n",
                                     g_pp.deep ? "bg" : "fg", g_pp.col, g_pp.row);
                            } else if (IsBedId(held)) {
                            
                            
                            
                            
                            
                            
                            int bedFace = vvx > 1e-3f ? 1 : (vvx < -1e-3f ? -1 :
                                          (g_pp.hx > g_p.x ? 1 : (g_pp.hx < g_p.x ? -1 :
                                           (g_p.facing >= 0 ? 1 : -1))));
                            int hc = g_pp.col + bedFace;
                            if (CanPlaceAt(g_pp.col, g_pp.row, g_pp.deep) &&
                                CanPlaceAt(hc, g_pp.row, g_pp.deep)) {
                                (g_pp.deep ? g_worldBg : g_world).emplace(CellKey(g_pp.col, g_pp.row), 131);
                                (g_pp.deep ? g_worldBg : g_world).emplace(CellKey(hc, g_pp.row), 132);
                                MarkLightDirty();
                                Sound::PlayBlockSound(131, false);
                                ConsumeHeldOneInSurvival();   
                                g_p.Swing();
                                Glog("[place] bed %s cells=(%d,%d)+(%d,%d) facing=%d\n",
                                     g_pp.deep ? "bg" : "fg", g_pp.col, g_pp.row, hc, g_pp.row, bedFace);
                            } else {
                                Glog("[place] bed rejected (%d,%d) facing=%d\n",
                                     g_pp.col, g_pp.row, bedFace);
                            }
                            } else {
                            
                            
                            PlaceBlockAt(g_pp.col, g_pp.row, g_pp.deep, held, torchAttach);
                            }
                        }
                        g_pp.active = false;
                        useAcc = 0;   
                    }
                }
            } else if (rbtnOurs && !rbtnPrev && !g_pendDown &&
                       !survival::IsFoodItem(g_hotbarInv[g_hotbarSel])) {   
                useAcc = 0.0f;
                POINT rp;
                GetCursorPos(&rp);
                if (g_p.layer == 0 || g_p.layer == 3) {
                    float bs2 = BLOCK_PX * g_scale;
                    float eyeH = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs2;
                    int held = g_hotbarInv[g_hotbarSel];
                    if (!g_bedUseLatch &&
                        (held < 0 || (!IsBow(held) && !IsTrident(held)))) {   
                                                                              
                        
                        
                        
                        g_pp.active = true;                        g_pp.kind = held;
                        g_pp.isBg = false;
                        g_pp.hx = (float)rp.x; g_pp.hy = (float)rp.y;
                        float ctzP = CursorTargetDepth(rp.x, rp.y);
                        g_p.AimAt(g_pp.hx, g_pp.hy, ctzP > 0.0f ? g_p.z - ctzP : 0.0f);
                    }
                }
            } else if (rbtnOurs && !g_pendDown &&
                       !survival::IsFoodItem(g_hotbarInv[g_hotbarSel])) {   
                
                useAcc += dt;                   
                if (useAcc >= 0.2f) {
                    useAcc = 0.0f;
                    POINT rp;
                    GetCursorPos(&rp);
                    if (g_p.layer == 0 || g_p.layer == 3) {
                        float bs2 = BLOCK_PX * g_scale;
                        float eyeH = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs2;
                        int held = g_hotbarInv[g_hotbarSel];
                        if (!g_bedUseLatch &&
                            (held < 0 || (!IsBow(held) && !IsTrident(held)))) {
                            
                            g_pp.active = true;
                            g_pp.kind = held;
                            g_pp.isBg = false;
                            g_pp.hx = (float)rp.x; g_pp.hy = (float)rp.y;
                            float ctzR = CursorTargetDepth(rp.x, rp.y);
                            g_p.AimAt(g_pp.hx, g_pp.hy, ctzR > 0.0f ? g_p.z - ctzR : 0.0f);
                        }
                    }
                }
            }
        } else {
            g_pp.active = false;   
        }
        rbtnPrev = rbtnOurs;
        if (!rbtnOurs) g_bedUseLatch = false;   

        
        
        
        
        
        
        
        
        {
            bool lbtn = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 && !g_cur->surv.dead;
            float bsM = BLOCK_PX * g_scale;
            float reachM = (float)mining::BlockInteractionRange(*g_cur);   
            auto mineTarget = [&](int& col, int& row, int& kind, bool& isBg, float& hx, float& hy,
                                  float& dz) {
                POINT mp2;
                GetCursorPos(&mp2);
                col = row = kind = 0; isBg = false; dz = 0.0f;
                if (!g_manual || g_grabbing || g_pendDown) return false;   
                float eyeM = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bsM;
                float vvx, vvy, vvz;
                g_p.GetViewVec(vvx, vvy, vvz);
                
                
                
                hx = (float)mp2.x; hy = (float)mp2.y;
                float ctzM = CursorTargetDepth(mp2.x, mp2.y);
                dz = ctzM > 0.0f ? g_p.z - ctzM : 0.0f;
                PickHit ph = ClipView(g_p.x, g_p.y - eyeM, vvx, vvy, vvz, reachM, bsM, g_p.z);
                
                if (!ph.hit || ph.ground) return false;
                col = ph.col; row = ph.row; kind = ph.kind; isBg = ph.isBg;
                return true;
            };
            if (g_mobAtkCd > 0.0f) g_mobAtkCd = std::max(0.0f, g_mobAtkCd - dt);
            if (!g_invOpen && lbtn && !lbtnPrev && g_manual && !g_grabbing && !g_pendDown) {
                int c, r, kind; bool isBg; float hx, hy, adz;
                mining::ResetMining(*g_cur);   
                
                
                bool mobHit = false;
                POINT mpAtk; GetCursorPos(&mpAtk);
                float aimX, aimY, aimDzM;
                if (MobAimTargetAtCursor((float)mpAtk.x, (float)mpAtk.y, bsM,
                                         aimX, aimY, aimDzM)) {
                    g_p.AimAt(aimX, aimY, aimDzM);
                    g_p.SnapAimNow();
                    mobHit = true;
                    g_mining = false;
                    if (g_mobAtkCd <= 0.0f && g_cur && g_cur->alive && !g_cur->surv.dead) {
                        int heldAtk = g_hotbarInv[g_hotbarSel];
                        float attackDmg = 1.0f;
                        if (heldAtk >= 0) {
                            const mc::ItemProps* ip = mc::ItemById(heldAtk);
                            if (ip) attackDmg += ip->attackDamage;
                        }
                        if (MobMeleeAttackAt((float)mpAtk.x, (float)mpAtk.y, 3.0f * bsM, bsM,
                                             attackDmg, g_cur->id)) {
                            g_p.Swing();
                            g_mobAtkCd = 0.5f;
                        }
                    }
                }
                if (!mobHit && mineTarget(c, r, kind, isBg, hx, hy, adz)) {
                    g_p.AimAt(hx, hy, adz);   
                    g_destroyDelay = 0;
                    g_mining = true;
                } else if (!mobHit) {
                    g_p.AimAt(hx, hy, adz);   
                    g_p.Swing();   
                }
            }
            if (!g_invOpen && lbtn && g_mining) {
                mineAcc += dt;
                while (mineAcc >= 1.0f / 20.0f) {
                    mineAcc -= 1.0f / 20.0f;
                    int c, r, kind; bool isBg; float hx, hy, adz;
                    if (mineTarget(c, r, kind, isBg, hx, hy, adz)) {
                        g_p.AimAt(hx, hy, adz);   
                        if (!g_p.AimReady()) continue;   
                        if (g_destroyDelay > 0) {
                            g_destroyDelay--;
                            SpawnHitChip(g_worldOx + c * bsM, g_worldGround - r * bsM, bsM,
                                         kind, isBg ? 0 : 1);   
                            g_p.Swing();   
                        } else if (g_cur->gameMode == GameMode::Survival) {
                            
                            int deep = isBg ? 1 : 0;
                            int mr = mining::ManualMineTick20(*g_cur, c, r, deep, kind);
                            if (mr == 1) {
                                
                                BreakBlockAt(c, r, isBg);
                                g_destroyDelay = 5;   
                            } else if (mr == 0) {
                                
                                
                                
                                
                                if ((g_cur->mining.ticks % 4) == 1) {
                                    Sound::PlayBlockHitSound(kind);   
                                    SpawnHitChip(g_worldOx + c * bsM, g_worldGround - r * bsM, bsM,
                                                 kind, isBg ? 0 : 1);
                                }
                                g_p.Swing();   
                            }
                            
                        } else {
                            
                            BreakBlockAt(c, r, isBg);
                            g_destroyDelay = 5;
                        }
                    } else {
                        g_p.AimAt(hx, hy, adz);   
                        if (g_cur->gameMode == GameMode::Survival && !g_cur->mining.ai)
                            mining::ResetMining(*g_cur);   
                    }
                }
            } else {
                mineAcc = 0.0f;
                if (!lbtn || g_invOpen) {
                    g_mining = false;
                    
                    if (g_cur->gameMode == GameMode::Survival && !g_cur->mining.ai)
                        mining::ResetMining(*g_cur);
                }
            }
            lbtnPrev = lbtn;
        }
        
        
        {
            bool a = (GetAsyncKeyState('A') & 0x8000) != 0;
            bool d = (GetAsyncKeyState('D') & 0x8000) != 0;
            if (((a && !aPrev) || (d && !dPrev)) && !g_mining && !g_pp.active)
                g_p.ClearAim();
            aPrev = a; dPrev = d;
        }
        g_cur = &g_pets[0];   
        UserPollInput();   
        UpdateParts(dt);   
        
        
        if (g_ctrlSlot < 0 && !g_cur->surv.dead) {
            PetMailItem pm0{};
            while (MailPopSlot(0, pm0))
                DispatchPetMailItem(g_pets[0], pm0);   
        }
        UpdateArrows(dt);  
        ArrowMobHits(BLOCK_PX * g_scale);  
        UpdateMobs(dt, BLOCK_PX * g_scale);  
        ItemEntsTick(dt);    
        UpdateIpcStatus();   
        
        
        
        {
            static DWORD64 dbgLast = 0;
            DWORD64 dbgNow = GetTickCount64();
            if (g_dbgHwnd && dbgNow - dbgLast >= 250) {
                dbgLast = dbgNow;
                std::wstring s = CollectDebugInfo();
                SetWindowTextW(g_dbgHwnd, s.c_str());
            }
        }
        
        {
            static DWORD64 pstatLast = 0;
            DWORD64 pstatNow = GetTickCount64();
            if (g_pstatHwnd && pstatNow - pstatLast >= 500) {
                pstatLast = pstatNow;
                std::wstring s = CollectPetStatus();
                SetWindowTextW(g_pstatHwnd, s.c_str());
            }
        }
        
        {
            static DWORD64 campLast = 0;
            DWORD64 campNow = GetTickCount64();
            if (g_campHwnd && campNow - campLast >= 500) {
                campLast = campNow;
                std::wstring s = chest::Describe() + L"\n" + camp::Describe();
                SetWindowTextW(g_campHwnd, s.c_str());
            }
        }

        
        for (int pi = 0; pi < PET_MAX; ++pi) {
            Pet& grabPet = g_pets[pi];
            if (!grabPet.alive) continue;
            g_cur = &grabPet;
            if (g_grabbing) {
                POINT mp;
                GetCursorPos(&mp);
                g_p.x = mp.x + g_grabDX;
                
                if (g_workRC.right > g_workRC.left)
                    g_p.x = std::clamp(g_p.x, (float)g_workRC.left + 14.0f, (float)g_workRC.right - 14.0f);
                g_p.y = mp.y + g_grabDY;
                float t = GetTickCount64() / 1000.0f;
                GrabSample s{ t, (float)mp.x, (float)mp.y };
                if (g_mhN < 16) g_mh[g_mhN++] = s;
                else {
                    memmove(g_mh, g_mh + 1, sizeof(GrabSample) * 15);
                    g_mh[15] = s;
                }
            }
        }
        
        if (MobGrabActive()) {
            POINT mpMob;
            GetCursorPos(&mpMob);
            MobGrabMove((float)mpMob.x, (float)mpMob.y);
        }
        g_cur = &g_pets[0];

        
        for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& prepPet = g_pets[pi];
        if (!prepPet.alive) continue;
        g_cur = &prepPet;
        
        if (g_worldReady && g_ctrlSlot == pi && g_p.layer == 3) {
            float bsz = BLOCK_PX * g_scale;
            int pcol = (int)std::floor((g_p.x - g_worldOx) / bsz);
            g_p.blockCol = pcol;
            {
                auto ab = g_world.find(CellKey(pcol, 1));
                g_p.blockAbove = (ab != g_world.end()) &&
                    !(mc::BlockById(ab->second) && mc::BlockById(ab->second)->noCollision);
            }
        }

        g_prevY = g_p.y;
        
        
        
        BuildWinBoxes();
        
        
        
        
        
        
        if (g_p.depthHost) {
            const Player::WinBox* hb = nullptr;
            for (const auto& w : g_p.winBoxes)
                if (w.host == g_p.depthHost) { hb = &w; break; }
            if (!hb) {
                g_p.depthHost = nullptr;                 
            } else {
                float dz = hb->z1 - g_p.depthHostZ1;     
                if (std::fabs(dz) > 1e-4f) {
                    
                    
                    
                    float nz = g_p.z + dz;
                    bool blk = false;
                    float hwb = 0.3f * BLOCK_PX * std::max(0.1f, g_scale);
                    float Hb = (g_p.manualIn.sneak ? 1.5f : 1.8f) * BLOCK_PX * std::max(0.1f, g_scale);
                    for (const auto& b : g_p.collBoxes) {
                        if (b.z0 < 0.5f) continue;   
                        if (g_p.x + hwb > b.x0 && g_p.x - hwb < b.x1 &&
                            g_p.y > b.topY && g_p.y - Hb < b.botY &&
                            nz + 0.3f > b.z0 && nz - 0.3f < b.z1) { blk = true; break; }
                    }
                    if (!blk) { g_p.z = nz; g_p.vz = 0.0f; }
                }
                g_p.depthHostZ0 = hb->z0; g_p.depthHostZ1 = hb->z1;
                if (g_p.z + 0.3f <= hb->z0) g_p.depthHost = nullptr;   
            }
        }
        
        
        
        
        
        
        
        
        
        
        if (g_p.sillHost && g_p.layer == 3 && !g_p.grabbed) {
            const Player::WinBox* sw = nullptr;
            for (const auto& w : g_p.winBoxes)
                if (w.host == g_p.sillHost) { sw = &w; break; }
            if (sw && std::fabs(sw->sillY - g_p.groundY) <= 1.0f) {
                float bsF = BLOCK_PX * g_scale;
                float dy = sw->sillY - g_p.groundY;
                float dx = sw->l - g_p.sillHostL;
                const float maxD = 150.0f;   
                                             
                bool yJump = std::fabs(dy) > maxD;
                g_p.groundY = sw->sillY;
                if (yJump) {
                    g_p.onGround = false;    
                } else if (g_p.onGround) {
                    g_p.y = sw->sillY;       
                } else {
                    g_p.y += dy;             
                }
                
                
                
                if (dx) {
                    g_p.x += dx;
                    float hwF = 0.3f * bsF;
                    float loF = sw->l + hwF, hiF = sw->r - hwF;
                    if (g_workRC.right > g_workRC.left) {   
                        loF = std::max(loF, (float)g_workRC.left + 14.0f);
                        hiF = std::min(hiF, (float)g_workRC.right - 14.0f);
                    }
                    if (loF <= hiF) g_p.x = std::clamp(g_p.x, loF, hiF);
                }
                if (!yJump) g_p.sillHostL = sw->l;
            } else {
                g_p.sillHost = nullptr;      
            }
        }
        
        
        
        
        
        if (g_worldReady) {
            float bsz = BLOCK_PX * g_scale;
            g_p.collBoxes.clear();
            bool noLandCell = false;
            for (const auto& kv : g_world) {
                int col = (int)(kv.first >> 32);
                int row = (int)(unsigned int)kv.first;
                const mc::BlockProps* bp = mc::BlockById(kv.second);
                if (bp && bp->noCollision) continue;   
                float x0 = g_worldOx + col * bsz;
                
                float top = g_worldGround - (row + (IsBedId(kv.second) ? 0.5625f : 1.0f)) * bsz;
                noLandCell = col == g_p.noCatchBlockCol && row == g_p.noCatchBlockRow;
                g_p.collBoxes.push_back({ x0, x0 + bsz, top, top + bsz,
                                          0.0f, 1.0f, noLandCell });
            }
            for (const auto& kv : g_worldBg) {
                int col = (int)(kv.first >> 32);
                int row = (int)(unsigned int)kv.first;
                const mc::BlockProps* bp = mc::BlockById(kv.second);
                if (bp && bp->noCollision) continue;   
                float x0 = g_worldOx + col * bsz;
                float top = g_worldGround - (row + (IsBedId(kv.second) ? 0.5625f : 1.0f)) * bsz;
                g_p.collBoxes.push_back({ x0, x0 + bsz, top, top + bsz,
                                          1.0f, 2.0f,
                                          col == g_p.noCatchBlockCol && row == g_p.noCatchBlockRow });
            }
            
            
            
            
            
            
            
            
            
            
            for (const auto& w : g_p.winBoxes) {
                const float weps = 0.05f;   
                g_p.collBoxes.push_back({ w.l, w.l + weps, w.sillY, w.topY, w.z0, w.z1, false, true });
                g_p.collBoxes.push_back({ w.r - weps, w.r, w.sillY, w.topY, w.z0, w.z1, false, true });
                g_p.collBoxes.push_back({ w.l, w.r, w.sillY, w.topY, w.z1 - weps, w.z1, false, true });
            }
        }
        }   
        SyncHeldPoseFlags();
        g_cur = &g_pets[0];
        acc += dt;
        while (acc >= STEP) {
            
            for (int pi = 0; pi < PET_MAX; ++pi) {
                Pet& stPet = g_pets[pi];
                if (!stPet.alive) continue;
                if (stPet.surv.dead) continue;   
                g_cur = &stPet;
                g_p.Update(STEP);
            }
            g_cur = &g_pets[0];
            ApplyPetPetPush(STEP);   
            UpdateSiblingSocial();   
            acc -= STEP;
        }
        
        
        
        
        static float g_fallAlpha = 1.0f;
        {
            static double tick20Acc = 0.0;
            static uint64_t tick20Count = 0;
            tick20Acc += std::clamp((double)dt, 0.0, 0.25);
            int steps20 = 0;
            while (tick20Acc >= 0.05 && steps20 < 5) {
                tick20Acc -= 0.05;
                ++steps20;
                ++tick20Count;   
                
                
                for (int pi = 0; pi < PET_MAX; ++pi) {
                    Pet& mp = g_pets[pi];
                    if (!mp.alive) continue;
                    g_cur = &mp;   
                    
                    
                    survival::Tick20(mp);
                    if (mp.surv.dead) continue;   
                    AiSurvivalMineTick20(mp);
                    AutoEatTick20(mp);            
                    Phase0SurvivalTick20(pi, mp); 
                }
                
                for (int pi = 0; pi < PET_MAX; ++pi) {
                    Pet& cp = g_pets[pi];
                    if (!cp.alive) continue;
                    g_cur = &cp;
                    Phase0CreativeTick20(pi, cp);
                }
                g_cur = &g_pets[0];
                
                furnace::Tick20();
                chest::Tick20();
                
                falling::Tick20();
                
                for (int pi = 0; pi < PET_MAX; ++pi) {
                    Pet& up = g_pets[pi];
                    if (up.alive && up.invOpen && up.uiKind == 2 &&
                        !furnace::Find(up.uiFurnaceBand, up.uiFurnaceCol, up.uiFurnaceRow)) {
                        g_cur = &up;
                        PetCloseInventory(up);
                    } else if (up.alive && up.invOpen && up.uiKind == 3 &&
                               !chest::IsChestBlockAt(up.uiChestBand, up.uiChestCol, up.uiChestRow)) {
                        g_cur = &up;
                        PetCloseInventory(up);
                    }
                }
                g_cur = &g_pets[0];
            }
            if (tick20Acc > 0.05) tick20Acc = 0.05;   
            g_fallAlpha = (float)std::clamp(tick20Acc / 0.05, 0.0, 1.0);
            falling::SetRenderAlpha(g_fallAlpha);
        }

        
        for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& postPet = g_pets[pi];
        if (!postPet.alive) continue;
        g_cur = &postPet;
        HWND hwnd = postPet.hwnd;   
        
        
        
        
        
        
        if (g_worldReady && g_p.vy > 0 && (g_p.layer == 0 || g_p.layer == 3)) {
            float bsz = BLOCK_PX * g_scale;
            float half = 0.3f * bsz;
            float bestTop = 1e9f;
            int bCol = INT_MIN, bRow = INT_MIN, bestId = -1;   
            
            
            
            auto sweep = [&](const std::unordered_map<long long, int>& m, float bz0, float bz1) {
                for (const auto& kv : m) {
                    int col = (int)(kv.first >> 32);
                    int row = (int)(unsigned int)kv.first;
                    if (col == g_p.noCatchBlockCol && row == g_p.noCatchBlockRow) continue;
                    const mc::BlockProps* bp = mc::BlockById(kv.second);
                    if (bp && bp->noCollision) continue;   
                    float top = g_worldGround - (row + (IsBedId(kv.second) ? 0.5625f : 1.0f)) * bsz;
                    float x0 = g_worldOx + col * bsz;
                    
                    
                    if (g_p.z + 0.3f <= bz0 || g_p.z - 0.3f >= bz1) continue;
                    if (g_prevY <= top + 0.5f && g_p.y >= top &&
                        g_p.x + half > x0 && g_p.x - half < x0 + bsz && top < bestTop) {
                        bestTop = top; bCol = col; bRow = row; bestId = kv.second;
                    }
                }
            };
            sweep(g_world, 0.0f, 1.0f);
            sweep(g_worldBg, 1.0f, 2.0f);
            if (bestTop < 1e8f) {
                GlogD("[catch] BLOCK col=%d row=%d top=%.1f y=%.1f->%.1f z=%.2f\n",
                     bCol, bRow, bestTop, g_prevY, g_p.y, g_p.z);
                g_p.landedBlockId = bestId;   
                g_p.EnterBlock(bestTop, g_worldOx + bCol * bsz, g_worldOx + (bCol + 1) * bsz);
            }
            
            
            
            
            
            
            
            if (bestTop >= 1e8f) {
                
                
                
                
                bool adv = std::fabs(g_p.vz) > 0.01f;
                for (const auto& w : g_p.winBoxes) {
                    
                    
                    
                    
                    if (g_prevY <= w.sillY + 0.5f && g_p.y >= w.sillY &&
                        g_p.x + half > w.l && g_p.x - half < w.r &&
                        g_p.z + 0.3f > w.z0 - (adv ? 0.02f : 0.0f) && g_p.z - 0.3f < w.z1) {
                        GlogD("[catch] SILL sill=%.1f y=%.1f->%.1f z=%.2f\n",
                             w.sillY, g_prevY, g_p.y, g_p.z);
                        g_p.landedBlockId = -1;   
                        g_p.EnterBlock(w.sillY, w.l, w.r);
                        g_p.sillHost = w.host; g_p.sillHostL = w.l;   
                        break;
                    }
                }
            }
            static float missT = 0;   
            missT += dt;
            if (bestTop >= 1e8f && missT > 0.5f && g_p.y > g_worldGround - 3.0f * bsz) {
                missT = 0;
                GlogD("[miss] vy=%.2f prevY=%.1f y=%.1f x=%.1f z=%.2f layer=%d noCol=%d gY=%.1f\n",
                     g_p.vy, g_prevY, g_p.y, g_p.x, g_p.z, g_p.layer, g_p.noCatchBlockCol, g_worldGround);
            }
        }
        
        
        
        
        if (g_p.layer == 3 && !g_p.grabbed) {
            float bsz4 = BLOCK_PX * g_scale;
            float half4 = 0.3f * bsz4;
            bool sup = false;
            auto supCheck = [&](const std::unordered_map<long long, int>& m, float bz0, float bz1) {
                if (sup) return;
                for (const auto& kv : m) {
                    int col = (int)(kv.first >> 32);
                    int row = (int)(unsigned int)kv.first;
                    const mc::BlockProps* bp = mc::BlockById(kv.second);
                    if (bp && bp->noCollision) continue;   
                    
                    float top = g_worldGround - (row + (IsBedId(kv.second) ? 0.5625f : 1.0f)) * bsz4;
                    if (std::fabs(top - g_p.groundY) > 1.0f) continue;
                    if (g_p.z + 0.3f <= bz0 || g_p.z - 0.3f >= bz1) continue;
                    float x0 = g_worldOx + col * bsz4;
                    if (g_p.x + half4 > x0 && g_p.x - half4 < x0 + bsz4) { sup = true; break; }
                }
            };
            supCheck(g_world, 0.0f, 1.0f);
            supCheck(g_worldBg, 1.0f, 2.0f);
            
            
            
            for (const auto& w : g_p.winBoxes) {
                if (sup) break;
                if (std::fabs(w.sillY - g_p.groundY) > 1.0f) continue;
                if (g_p.z + 0.3f <= w.z0 || g_p.z - 0.3f >= w.z1) continue;
                if (g_p.x + half4 > w.l && g_p.x - half4 < w.r) sup = true;
            }
            
            
            
            if (!sup) {
                GlogD("[block] walk-off edge x=%.1f z=%.2f\n", g_p.x, g_p.z);
                g_p.LeaveBlock(false, (int)std::floor((g_p.x - g_worldOx) / bsz4),
                               (int)std::lround((g_worldGround - g_p.groundY) / bsz4) - 1);
            }
        }

        
        
        
        if ((g_p.layer == 1 || g_p.layer == 2) && g_p.layerHwnd && !g_p.grabbed) {
            bool ok = IsWindow((HWND)g_p.layerHwnd) && !IsIconic((HWND)g_p.layerHwnd);
            if (ok && g_p.layer == 2) ok = (GetForegroundWindow() == (HWND)g_p.layerHwnd);   
            if (ok) {
                RECT wr{};
                if (FAILED(DwmGetWindowAttribute((HWND)g_p.layerHwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr))))
                    GetWindowRect((HWND)g_p.layerHwnd, &wr);
                bool topGround = (g_p.layer == 2);
                g_p.SyncWindowLayer((float)wr.left, topGround ? (float)wr.top : (float)wr.bottom, (float)wr.right, topGround, dt);
            } else {
                QueryGroundApplied(gy, g0, g1);
                g_p.layer = 0;
                g_p.layerHwnd = nullptr;
                g_p.SetGround(gy, g0, g1);
                g_p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
                g_p.onGround = false;   
            }
        }

        
        
        
        
        
        
        if (!g_pinTop && g_p.z >= 1.0f && (g_p.layer == 1 || g_p.layer == 2 || !g_p.topLayer)) {
            bool occ = false;
            const float bodyL = g_p.x - 12.0f, bodyR = g_p.x + 12.0f;
            const float bodyT = g_p.y - 42.0f, bodyB = g_p.y;
            for (HWND h = GetWindow(hwnd, GW_HWNDPREV); h && !occ; h = GetWindow(h, GW_HWNDPREV)) {
                if (!IsWindowVisible(h) || IsIconic(h)) continue;
                if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) continue;
                wchar_t vcls[64]{};   
                GetClassNameW(h, vcls, 64);
                if (!wcscmp(vcls, L"PET_VIEW") || !wcscmp(vcls, L"PET_USER")) continue;
                RECT r{};
                if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
                    GetWindowRect(h, &r);
                if ((float)r.right > bodyL && (float)r.left < bodyR &&
                    (float)r.bottom > bodyT && (float)r.top < bodyB)
                    occ = true;
            }
            g_p.occluded = occ;
        } else {
            g_p.occluded = false;   
        }

        
        
        
        if ((g_p.layer == 0 || g_p.z < 1.0f) && !g_p.topLayer && !g_p.occluded && !g_p.grabbed) {
            g_p.topLayer = true;
        }
        
        if (!g_p.grabbed && g_workRC.right > g_workRC.left) {
            float loS = (float)g_workRC.left + 14.0f, hiS = (float)g_workRC.right - 14.0f;
            if (g_p.x < loS) { g_p.x = loS; if (g_p.vx < 0) g_p.vx = 0; }
            if (g_p.x > hiS) { g_p.x = hiS; if (g_p.vx > 0) g_p.vx = 0; }
        }
        }   
        
        
        for (int pi = 0; pi < PET_MAX; ++pi) {
            Pet& lp = g_pets[pi];
            if (!lp.alive) continue;
            if (lp.p.justLanded) {
                float fd = lp.p.landedFall;
                int bid = lp.p.landedBlockId;
                lp.p.justLanded = false;
                lp.p.landedBlockId = -1;
                if (!lp.surv.dead) {
                    g_cur = &lp;   
                    survival::OnLanded(lp, fd, bid);
                }
            }
        }
        
        for (int pi = 0; pi < PET_MAX; ++pi)
            if (g_pets[pi].alive) survival::FrameUpdate(g_pets[pi], dt);
        g_cur = &g_pets[0];

        
        groundT += dt;
        bool anyGrabbing = false;
        for (int pi = 0; pi < PET_MAX; ++pi)
            if (g_pets[pi].alive && g_pets[pi].grabbing) { anyGrabbing = true; break; }
        if (groundT > 2.0f && !anyGrabbing) {
            groundT = 0;
            QueryGroundApplied(gy, g0, g1);
            for (int pi = 0; pi < PET_MAX; ++pi) {
                Pet& gp2 = g_pets[pi];
                if (!gp2.alive || gp2.p.layer != 0) continue;
                gp2.p.SetGround(gy, g0, g1);
                gp2.p.SetBounds((float)g_workRC.left, (float)g_workRC.top, (float)g_workRC.right);
            }
        }

        
        for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& vp2 = g_pets[pi];
        if (!vp2.alive) continue;
        g_cur = &vp2;
        HWND hwnd = vp2.hwnd;   

        Skin got;
        if (TryTakeFetchedSkinFor(pi, got)) {   
            g_skin = std::move(got);
            g_r.SetSkin(g_skin);
            g_r.SetCape(g_skin);
            g_r.SetCapeOF(g_skin);
            EnsureModel();
            EnsureCapeModel();
            if (pi == 0) SyncViewSkin();   
            else if (g_viewReady) {        
                g_vr.SetSkinSlot(pi, g_skin);
                g_vr.SetCapeSlot(pi, g_skin);
                g_vr.SetCapeOFSlot(pi, g_skin);
            }
            if (g_worldReady) {            
                g_wr.SetSkinSlot(pi, g_skin);
                g_wr.SetCapeSlot(pi, g_skin);
                g_wr.SetCapeOFSlot(pi, g_skin);
            }
        }

        ComputeCanvas();
        if (g_sizeDirty) {
            g_r.SetCanvasSize(g_cw, g_ch);
            g_sizeDirty = false;
            g_lastWx = INT_MIN;
        }

        float wx = g_p.x - g_cw * 0.5f;
        float wy = g_p.y - (g_ch - 6.0f);
        int wxi = (int)std::floor(wx), wyi = (int)std::floor(wy);
        
        
        
        Player::s_pinTop = g_pinTop;   
        bool needMove = (wxi != g_lastWx || wyi != g_lastWy);
        if (needMove) { g_lastWx = wxi; g_lastWy = wyi; }
        if (pi == 0) {   
        bool onSill = (!g_pinTop && g_p.layer == 1 && g_p.layerHwnd && IsWindow((HWND)g_p.layerHwnd)
                       && g_p.z >= 1.0f);   
        int wantBand = 1;                    
        if (g_pinTop) {
            wantBand = 1;                    
        } else if (g_grabbing) {
            wantBand = 1;                    
            onSill = false;
        } else if (g_p.z < 1.0f) {
            wantBand = 1;                    
        } else if (onSill) {
            wantBand = (GetWindowLongPtrW((HWND)g_p.layerHwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? 1 : 0;
        } else if (g_p.layer == 1) {
            wantBand = 0;                    
        } else if (!g_p.topLayer) {
            wantBand = 0;                    
        }
        if (g_userMode) {                    
            wantBand = 1;
            onSill = false;
        }
        if (g_bandSync != wantBand) {
            g_bandSync = wantBand;
            SetWindowPos(hwnd, wantBand ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            
            if (g_worldHwnd) {
                SetWindowPos(g_worldHwnd, wantBand ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                SetWindowPos(g_worldHwnd, hwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            
            
            
            
            if (g_foreHwnd) {
                SetWindowPos(g_foreHwnd, wantBand ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                HWND foreAfter = GetWindow(hwnd, GW_HWNDPREV);
                if (foreAfter) SetWindowPos(g_foreHwnd, foreAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
        if (onSill) {
            
            
            if (GetWindow(hwnd, GW_HWNDNEXT) != (HWND)g_p.layerHwnd) {
                HWND prev = GetWindow((HWND)g_p.layerHwnd, GW_HWNDPREV);
                if (prev) {
                    SetWindowPos(hwnd, prev, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                } else {
                    
                    SetWindowPos((HWND)g_p.layerHwnd, hwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
            }
            
            if (g_worldHwnd) SetWindowPos(g_worldHwnd, hwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            
            if (g_foreHwnd) {
                HWND foreAfter2 = GetWindow(hwnd, GW_HWNDPREV);
                if (foreAfter2) SetWindowPos(g_foreHwnd, foreAfter2, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            if (needMove) SetWindowPos(hwnd, nullptr, wxi, wyi, g_cw, g_ch, SWP_NOACTIVATE | SWP_NOZORDER);
        } else if (needMove) {
            SetWindowPos(hwnd, nullptr, wxi, wyi, g_cw, g_ch, SWP_NOACTIVATE | SWP_NOZORDER);
        }
        } else {
            
            int wb = (g_pinTop || g_grabbing || g_p.z < 1.0f || g_p.layer == 0 || g_p.topLayer) ? 1 : 0;
            if (g_bandSync != wb) {
                g_bandSync = wb;
                SetWindowPos(hwnd, wb ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            if (needMove) SetWindowPos(hwnd, nullptr, wxi, wyi, g_cw, g_ch, SWP_NOACTIVATE | SWP_NOZORDER);
        }
        }   
        g_cur = &g_pets[0];
        KeepWorldBelowTaskbar();   

        
        
        
        
        
        if (g_worldReady) {
            float bs = BLOCK_PX * g_scale;
            if (!g_worldInit) {   
                g_worldInit = true;
                g_worldOx = g_p.x - 0.5f * bs;
                g_worldGround = g_p.savedGroundY;   
            }
            if (g_lightDirty) ComputeLightField();
            g_wr.BeginFrame();
            
            
            
            Mat4 o = {};
            const float W = (float)g_cw3d, H = (float)g_ch3d;
            
            
            o.m[0] = 2.0f * bs / W;
            o.m[3] = -1.0f;
            o.m[5] = 2.0f * bs / H;
            o.m[7] = 1.0f - 2.0f * (g_worldGround - g_worldStripTop) / H;
            
            
            o.m[10] = 1.0f / 4.5f;
            o.m[11] = 1.0f / 4.5f;
            o.m[15] = 1.0f;
            g_wr.SetViewProj(o);
            g_wr.SetFlat(false);
            
            
            auto pushPart = [&](Renderer& r, int win) {
                for (const auto& p : g_parts) {
                    if (p.item > 0) {
                        
                        float ly = p.y - g_worldStripTop;
                        r.PushItemCrumb(p.item, p.x - p.size * 0.5f, ly - p.size,
                                        p.x + p.size * 0.5f, ly, 0.42f, 1.0f, p.uo, p.vo);
                        continue;
                    }
                    if (p.crit) {
                        
                        
                        
                        
                        float sz = p.size * std::clamp(p.age / p.life * 32.0f, 0.0f, 1.0f);
                        float ly = p.y - g_worldStripTop;
                        
                        
                        float pz = p.depth > 0.0f ? (p.depth + 0.5f) / 4.5f : 0.42f;
                        r.PushCritParticle(p.x - sz, ly - sz, p.x + sz, ly + sz,
                                           pz, p.r, p.g, p.b);
                        continue;
                    }
                    float ly = p.y - g_worldStripTop;
                    float u0 = (p.uo + 1.0f) / 16.0f, u1 = p.uo / 16.0f;
                    float v0 = p.vo / 16.0f, v1 = (p.vo + 1.0f) / 16.0f;
                    r.PushParticle(p.x - p.size * 0.5f, ly - p.size, p.x + p.size * 0.5f, ly,
                                   0.42f, u0, v0, u1, v1, 0.6f, p.tex);
                }
            };
            pushPart(g_wr, 0);
            
            
            
            auto pushArrows = [&](Renderer& r) {
                float zsc = (1.0f / (64.0f * g_scale)) * (16.0f / bs);
                for (const auto& a : g_arrows) {
                    
                    
                    if (g_showHitbox && a.trail.size() >= 4) {
                        float cr = a.trident ? 0.4f : 1.0f, cg = a.trident ? 0.9f : 1.0f;
                        for (size_t t = 0; t + 3 < a.trail.size(); t += 2)
                            r.PushLine(a.trail[t], a.trail[t + 1] - g_worldStripTop,
                                       a.trail[t + 2], a.trail[t + 3] - g_worldStripTop,
                                       0.50f, cr, cg, 1.0f, 0.7f);
                    }
                    if (a.trident) {
                        r.PushTridentHeld(BuildThrownTridentMat(a, bs), 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
                        continue;
                    }
                    const float ly = a.y - g_worldStripTop;
                    const float zz = (a.depth + 0.5f) / 4.5f;
                    
                    float angR = a.ang;
                    if (a.shakeT > 0) {
                        float st = a.shakeT / 0.05f;
                        angR += -sinf(st * 3.0f) * st * (3.14159265f / 180.0f);
                    }
                    r.PushArrow(a.x, ly, angR, bs / 16.0f, zz, zsc, 1.0f, a.axisS);
                }
            };
            pushArrows(g_wr);
            
            
            
            
            
            
            
            
            {
                int tW = GetSystemMetrics(SM_CXSCREEN), tH = GetSystemMetrics(SM_CYSCREEN);
                RECT tWrk; SystemParametersInfoW(SPI_GETWORKAREA, 0, &tWrk, 0);
                float tbY0 = (g_worldGround - (float)tH) / bs;   
                float tbY1 = (g_worldGround - tWrk.bottom) / bs; 
                g_wr.PushWDepthQuad(0.0f, tbY0, 0.0f, (float)tW / bs, tbY1);
            }
            
            
            
            
            
            
            
            for (const auto& w : g_p.winBoxes) {
                float dwx0 = w.l / bs, dwx1 = w.r / bs;
                float dwy0 = (g_worldGround - w.sillY) / bs, dwy1 = (g_worldGround - w.topY) / bs;
                if (dwx1 - dwx0 < 0.01f || dwy1 - dwy0 < 0.01f) continue;
                g_wr.PushWDepthQuad(dwx0, dwy0, w.z1 - 0.3f, dwx1, dwy1);
            }
            
            for (const auto& kv : g_worldBg) {
                int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
                float x0 = g_worldOx / bs + (float)col;
                if (IsBedId(kv.second)) {   
                    auto lit = g_lightBg.find(kv.first);
                    DrawBedCell(g_wr, x0, col, row, 1.0f, 2.0f, kv.second,
                                lit != g_lightBg.end() ? lit->second.vc : nullptr);
                    continue;
                }
                if (kv.second == chest::kChestBlock) {   
                    auto lit = g_lightBg.find(kv.first);
                    g_wr.PushWChest(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f,
                                    chest::RenderOpen(1, col, row), 1.0f, 1.0f, 1.0f,
                                    lit != g_lightBg.end() ? lit->second.vc : nullptr);
                    continue;
                }
                auto it = g_lightBg.find(kv.first);
                if (it != g_lightBg.end()) {
                    bool flit = (kv.second == 124 && furnace::IsLitAt(1, col, row));
                    const int tatt = (kv.second == 133) ? falling::TorchAttachAt(col, row, 1) : 0;
                    g_wr.PushWBlockV(x0, (float)row, 1.0f, x0 + 1.0f, (float)(row + 1), 2.0f, kv.second, it->second.vc, flit, tatt);
                }
            }
            
            
            
            
            
            
            
            
            
            
            for (int pi = 0; pi < PET_MAX; ++pi) {
                Pet& ep = g_pets[pi];
                if (!ep.alive) continue;
                g_cur = &ep;
                g_wr.SetSkinSlotCur(pi);
                ModelPose pose = g_p.GetPose();
                ApplySurvivalPose(pose, *g_cur);
                float wx = g_p.x / bs, wyUp = (g_worldGround - g_p.y) / bs;
                float zr = g_p.z;
                float lt[3];
                PetLightRGB(lt);
                PushEntityView(g_wr, pose, wx, wyUp, zr, lt[0], lt[1], lt[2]);
                
                
                if (g_showHitbox) {
                    float Hh = pose.sneaking ? 1.5f : 1.8f;
                    float vvx, vvy, vvz;
                    g_p.GetViewVec(vvx, vvy, vvz);
                    g_wr.PushWBoxFrame(wx - 0.3f, wyUp, g_p.z - 0.3f, wx + 0.3f, wyUp + Hh, g_p.z + 0.3f,
                                       1, 1, 1, 0.9f, 0.025f, false);
                    float eyy = wyUp + (pose.sneaking ? 1.27f : 1.62f);
                    g_wr.PushWDebugLine(wx, eyy, g_p.z,
                                        wx + vvx * 2.0f, eyy - vvy * 2.0f, g_p.z + vvz * 2.0f,
                                        0.0f, 1.0f, 1.0f, 1.0f, 1.5f, false);
                }
                if (pi == 0) {
                    static int pet3dLog = 0;
                    if (pet3dLog++ < 3) {
                        float zmn = 0, zmx = 0;
                        g_wr.dbgMeshZ(zmn, zmx);
                        Glog("[pet3d] wx=%.3f wy=%.3f zr=%.3f lt=%.2f px=%.0f py=%.0f m0=%.5f m5=%.5f m7=%.4f m10=%.4f W=%d H=%d ox=%.1f gY=%.1f st=%d meshV=%d skin=%d meshZ=%.3f..%.3f\n",
                             wx, wyUp, zr, lt[0], wx * bs, g_worldGround - wyUp * bs - g_worldStripTop,
                             o.m[0], o.m[5], o.m[7], o.m[10], g_cw3d, g_ch3d,
                             g_worldOx, g_worldGround, (int)g_worldStripTop,
                             g_wr.dbgMeshVerts(), (int)g_wr.dbgSkin(), zmn, zmx);
                    }
                }
            }
            g_wr.SetSkinSlotCur(0);
            g_cur = &g_pets[0];
            
            for (const auto& kv : g_world) {
                int col = (int)(kv.first >> 32), row = (int)(kv.first & 0xffffffff);
                float x0 = g_worldOx / bs + (float)col;
                if (IsBedId(kv.second)) {   
                    auto lit = g_lightFg.find(kv.first);
                    DrawBedCell(g_wr, x0, col, row, 0.0f, 1.0f, kv.second,
                                lit != g_lightFg.end() ? lit->second.vc : nullptr);
                    continue;
                }
                if (kv.second == chest::kChestBlock) {   
                    auto lit = g_lightFg.find(kv.first);
                    g_wr.PushWChest(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f,
                                    chest::RenderOpen(0, col, row), 1.0f, 1.0f, 1.0f,
                                    lit != g_lightFg.end() ? lit->second.vc : nullptr);
                    continue;
                }
                auto it = g_lightFg.find(kv.first);
                if (it != g_lightFg.end()) {
                    bool flit = (kv.second == 124 && furnace::IsLitAt(0, col, row));
                    const int tatt = (kv.second == 133) ? falling::TorchAttachAt(col, row, 0) : 0;
                    g_wr.PushWBlockV(x0, (float)row, 0.0f, x0 + 1.0f, (float)(row + 1), 1.0f, kv.second, it->second.vc, flit, tatt);
                }
            }
            falling::RenderWorld(g_wr, bs);   
            
            
            
            for (int pi = 0; pi < PET_MAX; ++pi) {
                const Pet& mp = g_pets[pi];
                if (!mp.alive) continue;
                const mining::MiningState& ms = mp.mining;
                if (!ms.active || ms.progress <= 0.0f) continue;
                long long key = CellKey(ms.col, ms.row);
                bool exists = ms.deep ? (g_worldBg.find(key) != g_worldBg.end())
                                      : (g_world.find(key) != g_world.end());
                if (!exists) continue;
                int stage = (int)(ms.progress * 10.0f);
                if (stage < 0) stage = 0;
                if (stage > 9) stage = 9;
                float x0 = g_worldOx / bs + (float)ms.col;
                float zf = (ms.deep ? 1.0f : 0.0f) - 0.003f;
                g_wr.PushWDestroyStage(x0, (float)ms.row, x0 + 1.0f, (float)(ms.row + 1), zf, stage);
            }
            
            for (const auto& mb : g_mobs)
                PushMobEntityWorld(mb, g_wr, bs, mb.fgLayer ? 0.55f : 1.55f);
            
            PushItemEntsWorld(g_wr, bs);
            
            
            
            POINT mp;
            GetCursorPos(&mp);
            static float dbgT = 0;
            dbgT += dt;
            if (dbgT > 0.5f) {
                dbgT = 0;
                float lt[3];
                PetLightRGB(lt);
                GlogD("[world] mp=(%d,%d) gY=%.0f ox=%.1f bs=%.1f manual=%d layer=%d bgW=%d pet=(%.0f,%.0f) z=%.3f lt=%.3f\n",
                      mp.x, mp.y, g_worldGround, g_worldOx, bs,
                      g_manual ? 1 : 0, g_p.layer, (int)g_worldBg.size(), g_p.x, g_p.y,
                      g_p.z, (lt[0] + lt[1] + lt[2]) / 3.0f);
            }
            bool outlineShow = false;
            long long tk = 0;
            int outlineLayer = 0;   
            Pet* outlinePet = UserCtrlPet();   
            Pet* outlinePrev = g_cur;
            if (outlinePet) g_cur = outlinePet;
            if (outlinePet) {
                
                
                
                float eyeH = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs;
                float vvx, vvy, vvz;
                g_p.GetViewVec(vvx, vvy, vvz);
                PickHit ph = ClipView(g_p.x, g_p.y - eyeH, vvx, vvy, vvz,
                                      (float)mining::BlockInteractionRange(*outlinePet), bs, g_p.z);
                int held = g_hotbarInv[g_hotbarSel];
                if (held >= 0 && ph.hit) {
                    
                    int col = ph.ground ? ph.col : ph.col + ph.fdx;
                    int row = ph.ground ? 0     : ph.row + ph.fdy;
                    int deep = ph.ground ? (g_p.z >= 1.0f ? 1 : 0) : (ph.isBg ? 1 : 0) + ph.fdz;
                    if (row >= 0 && deep >= 0 && deep <= 1) {
                        long long k = CellKey(col, row);
                        const bool isTorch = (held == 133);
                        int attach = -1;
                        if (isTorch) {
                            
                            if (ph.ground || ph.fdy > 0) attach = 0;
                            else if (ph.fdx > 0) attach = 1;
                            else if (ph.fdx < 0) attach = 2;
                            else if (ph.fdy < 0) {
                                if (falling::TorchAttachSupported(col, row, deep, 0)) attach = 0;
                            } else {
                                attach = falling::TorchAttachForPlacement(col, row, deep);
                            }
                        }
                        bool sup;
                        if (isTorch) {
                            sup = attach >= 0 &&
                                  falling::TorchAttachSupported(col, row, deep, attach);   
                        } else {
                            sup = row == 0 || SolidSupportCell(col, row - 1) || SolidSupportCell(col, row + 1) ||
                                  SolidSupportCell(col - 1, row) || SolidSupportCell(col + 1, row);
                        }
                        float halfP = 0.3f * bs;
                        float pH = (g_p.manualIn.sneak ? 1.5f : 1.8f) * bs;
                        float bx0 = g_worldOx + col * bs;
                        float byT = g_worldGround - (row + 1) * bs;
                        bool hitPet = false;   
                        for (int k2 = 0; k2 < PET_MAX && !hitPet && !isTorch; ++k2) {
                            if (!g_pets[k2].alive) continue;
                            Player& op = g_pets[k2].p;
                            float oH = (op.manualIn.sneak ? 1.5f : 1.8f) * bs;
                            if (op.x + halfP > bx0 && op.x - halfP < bx0 + bs &&
                                op.y > byT && op.y - oH < byT + bs) hitPet = true;
                        }
                        bool occupied = (deep ? g_worldBg : g_world).count(k) != 0;
                        if (!occupied && sup && !hitPet) {
                            tk = k;
                            outlineLayer = deep;
                            outlineShow = true;
                        }
                    }
                } else if (ph.fHit) {
                    
                    tk = CellKey(ph.fCol, ph.fRow);
                    outlineShow = true;
                }
            }
            g_cur = outlinePrev;
            if (outlineShow) {
                int col = (int)(tk >> 32);
                int row = (int)(unsigned int)tk;
                float x0 = g_worldOx / bs + (float)col;
                g_wr.PushWBoxFrame(x0, (float)row, (float)outlineLayer, x0 + 1.0f, (float)(row + 1),
                                   (float)(outlineLayer + 1), 0.0f, 0.0f, 0.0f, 0.75f, 0.035f, false);
            }
            
            if (g_userMode && g_worldReady) {
                POINT up{};
                GetCursorPos(&up);
                int ucol = (int)std::floor(((float)up.x - g_worldOx) / bs);
                int urow = (int)std::floor((g_worldGround - (float)up.y) / bs);
                if (urow >= 0 && WindowFromPoint(up) == g_worldHwnd) {
                    long long uk = CellKey(ucol, urow);
                    bool fgE = g_world.find(uk) != g_world.end();
                    bool bgE = g_worldBg.find(uk) != g_worldBg.end();
                    bool chestHere = (fgE && g_world.at(uk) == chest::kChestBlock) ||
                                     (!fgE && bgE && g_worldBg.at(uk) == chest::kChestBlock);
                    float hx0 = g_worldOx / bs + (float)ucol;
                    float hr = 0.35f, hg = 0.9f, hb = 1.0f;      
                    if (chestHere) { hr = 1.0f; hg = 0.78f; hb = 0.22f; }   
                    else if (fgE || bgE) { hr = 0.82f; hg = 0.86f; hb = 0.95f; }   
                    g_wr.PushWBoxFrame(hx0, (float)urow, 0.0f, hx0 + 1.0f, (float)(urow + 1),
                                       1.0f, hr, hg, hb, 0.9f, 0.03f, false);
                }
            }
            g_wr.EndFrame();
            
            
            if (g_foreReady && g_foreHwnd) {
                ShowWindow(g_foreHwnd, SW_HIDE);
                g_foreReady = false;
            }
        }

        
        
        for (int pi = 0; pi < PET_MAX; ++pi) {
            Pet& hp = g_pets[pi];
            if (!hp.alive) continue;
            g_cur = &hp;
            float target = 0.0f;
            if (g_ctrlSlot != pi) {   
                if (hp.invOpen && hp.aiUiOpen && g_ctrlSlot < 0 && hp.brain.busy()) {
                    target = 1.0f;    
                } else if (hp.invOpen) {
                    PetCloseInventory(hp);   
                }
            } else {
                POINT cmp;
                GetCursorPos(&cmp);
                float bs3 = BLOCK_PX * g_scale;
                float ddx = (float)cmp.x - g_p.x, ddy = (float)cmp.y - (g_p.y - 0.9f * bs3);
                float dist = std::sqrt(ddx * ddx + ddy * ddy);
                if (g_invOpen) target = 1.0f;   
                else if (g_mcReady && dist < 2.0f * bs3)   
                    target = std::clamp((2.0f * bs3 - dist) / (0.8f * bs3), 0.0f, 1.0f);
            }
            g_hotbarA += (target - g_hotbarA) * std::min(1.0f, dt * 10.0f);
            if (g_hotbarA < 0.003f) g_hotbarA = 0.0f;
            else if (g_hotbarA > 0.997f) g_hotbarA = 1.0f;
        }
        g_cur = &g_pets[0];

        
        for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& rp = g_pets[pi];
        if (!rp.alive) continue;
        g_cur = &rp;
        HWND hwnd = rp.hwnd;   
        float fx = (g_p.x - g_cw * 0.5f) - std::floor(g_p.x - g_cw * 0.5f);
        float fy = (g_p.y - (g_ch - 6.0f)) - std::floor(g_p.y - (g_ch - 6.0f));
        rp.r->BeginFrame();
        ModelPose hbp = g_p.GetPose();
        
        
        PushEntity(hbp, fx, fy, 1.0f, 1.0f, 1.0f, false);
        if (g_showHitbox) {
            
            
            float bsz = BLOCK_PX * g_scale;
            float half = 0.3f * bsz;
            float H = hbp.sneaking ? 1.5f * bsz : 1.8f * bsz;
            float cxF = g_cw * 0.5f + fx;
            float feetF = (float)g_ch - 6.0f + fy;
            float l = cxF - half, r = cxF + half;
            float t = feetF - H, b = feetF;
            auto hbLine = [&](float x0, float y0, float x1, float y1, float cr, float cg, float cb) {
                const float w = 1.0f;   
                g_r.PushQuad(std::min(x0,x1)-w, std::min(y0,y1)-w, std::max(x0,x1)+w, std::max(y0,y1)+w,
                             0.5f, cr, cg, cb, 1.0f);   
            };
            hbLine(l, t, r, t, 1, 1, 1);
            hbLine(l, b, r, b, 1, 1, 1);
            hbLine(l, t, l, b, 1, 1, 1);
            hbLine(r, t, r, b, 1, 1, 1);
            
            
            
            
            
            
            
            
            {
                float yaw = hbp.yRot - hbp.head.ry;   
                                                      
                float pitch = hbp.head.rx;
                float ex = cxF, ey = feetF - (hbp.sneaking ? 1.27f : 1.62f) * bsz;
                float vx = -std::sin(yaw) * std::cos(pitch);
                float vy = std::sin(pitch);
                float tx = ex + vx * 2.0f * bsz, ty = ey + vy * 2.0f * bsz;
                g_r.PushLine(ex, ey, tx, ty, 0.5f, 0.0f, 1.0f, 1.0f, 1.0f);   
                                                                              
                                                                              
                float dl = cxF - 0.006f * bsz, dr = cxF + 0.006f * bsz;   
                g_r.PushQuad(ex - 3, ey - 3, ex + 3, ey + 3, 0.5f, 1.0f, 0.5f, 0.0f, 1.0f);   
                POINT mc; GetCursorPos(&mc); ScreenToClient(hwnd, &mc);
                float mx = (float)mc.x, my = (float)mc.y;
                bool inDead = mx > dl && mx < dr;
                float cc = 1.0f, cg = inDead ? 0.85f : 1.0f, cb = inDead ? 0.1f : 1.0f;
                auto cLine = [&](float x0, float y0, float x1, float y1) {
                    g_r.PushQuad(std::min(x0,x1)-1, std::min(y0,y1)-1, std::max(x0,x1)+1, std::max(y0,y1)+1,
                                 0.5f, cc, cg, cb, 1.0f);
                };
                cLine(mx - 10, my - 10, mx + 10, my - 10);
                cLine(mx - 10, my + 10, mx + 10, my + 10);
                cLine(mx - 10, my - 10, mx - 10, my + 10);
                cLine(mx + 10, my - 10, mx + 10, my + 10);
            }
        }
        rp.r->EndFrame();
        }   
        g_cur = &g_pets[0];
        RenderPetView();   
        RenderUserUI();    
        
        g_dbgBusySum += std::chrono::duration<double>(clk::now() - frameStart).count() * 1000.0;
        ++g_dbgBusyN;
    }

    Glog("[life] main loop exited g_running=%d\n", (int)g_running);   
    
    
    
    if (g_ipcHwnd) { DestroyWindow(g_ipcHwnd); g_ipcHwnd = nullptr; }
    
    {
        bool exitShown = false;
        for (int pi = 0; pi < PET_MAX; ++pi) {
            if (!g_mcPresent[pi]) continue;
            mcchat::PushLeave(g_mcPresentName[pi], true);
            g_mcPresent[pi] = false;
            exitShown = true;
        }
        if (exitShown && mcchat::On()) {
            mcchat::Tick(0.0f);
            auto exitUntil = clk::now() + std::chrono::milliseconds(2800);
            auto exitPrev = clk::now();
            while (clk::now() < exitUntil) {
                MSG em{};
                while (PeekMessageW(&em, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&em);
                    DispatchMessageW(&em);
                }
                auto en = clk::now();
                float edt = std::chrono::duration<float>(en - exitPrev).count();
                exitPrev = en;
                if (edt > 0.05f) edt = 0.05f;
                mcchat::Tick(edt);
                Sleep(12);
            }
        }
    }
    mcchat::Shutdown();
    
    if (g_saveSessionOn && g_mcReady) SaveSessionSnapshot();
    DestroyWindow(hwnd);
    Sound::Shutdown();
    CoUninitialize();
    return 0;
}
