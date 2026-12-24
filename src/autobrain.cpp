










#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <cmath>
#include <memory>
#include "autobrain.h"
#include "globals.h"
#include "brain.h"
#include "caps.h"
#include "skill.h"
#include "llm.h"
#include "petcfg.h"
#include "log.h"


struct PendingLine {
    std::wstring line;
    int sayDepth = 0;                
};
struct AutoState {
    volatile LONG mode = 0;          
    volatile LONG thinking = 0;      
    volatile LONG discard = 0;       
    volatile LONG gen = 0;           
    float idleT = 0.0f;              
    float wait = 12.0f;              
    float interval = 30.0f;          
    std::vector<PendingLine> pending;   
};
static AutoState g_auto[petcfg::PET_MAX];
static CRITICAL_SECTION g_cs;
static bool g_csInit = false;

static AutoState* StateByPet(int petId) {
    if (petId < 1 || petId > petcfg::PET_MAX) return nullptr;
    return &g_auto[petId - 1];
}






static const char* kAutoHead =
    "你是运行在 Windows 桌面上的 Minecraft 小人。现在没有用户和你说话——自主模式："
    "结合你的设定、当下时间和周围环境，给自己排一段接下来几分钟的小日程。\n"
    "输出 3~6 行动作行（按顺序逐条执行），可用：\n";
static const char* kAutoTail =
    "MEMO <一句话> 记住值得长期记住的事\n"
    "NOTHING 什么都不做（可放日程末尾表示休息）\n"
    "STOP 停下\n"
    "立体世界提醒：这个世界是 3D 的——任务栏层有【前景/屏幕侧】（z≈0.5，靠观众和窗口）和"
    "【背景/壁纸侧】（z≈1.5，贴着壁纸和桌面图标）两条深度带。用 BAND back 走进壁纸侧、"
    "BAND front 回到屏幕侧；WALK <像素x> back 可走到壁纸侧的某个位置。两条带都能走动/张望/巡逻/"
    "和兄弟互动，别总待在屏幕这一侧，日程里可以时不时去壁纸侧逛逛。\n"
    "日程要求：像一个人自然度过几分钟（走动/张望/发呆/说话穿插，别全是同一种动作）；"
    "SAY 台词全程最多 2 行；禁止解释、禁止 markdown、禁止编号，每行只写一个动作。台词里不要英文引号。";


static bool PetHasKey(int petId) {
    char buf[256]{};
    GetPrivateProfileStringA("chat", "apikey", "", buf, 256, petcfg::ConfigPathA(petId).c_str());
    if (buf[0]) return true;
    char env[256]{};
    return GetEnvironmentVariableA("DEEPSEEK_API_KEY", env, 256) != 0 && env[0] != 0;
}


static void LoadPetState(int petId) {
    AutoState* s = StateByPet(petId);
    if (!s) return;
    std::string path = petcfg::ConfigPathA(petId);
    char buf[32]{};
    GetPrivateProfileStringA("ai", "mode", "0", buf, 32, path.c_str());
    InterlockedExchange(&s->mode, atoi(buf) != 0 ? 1 : 0);
    GetPrivateProfileStringA("ai", "interval", "30", buf, 32, path.c_str());
    float iv = (float)atof(buf);
    if (iv < 8.0f) iv = 8.0f;
    s->interval = iv;
    s->wait = iv;
    s->idleT = 0.0f;
    InterlockedIncrement(&s->gen);       
    InterlockedExchange(&s->thinking, 0);
    InterlockedExchange(&s->discard, 0);
    if (g_csInit) {
        EnterCriticalSection(&g_cs);
        s->pending.clear();
        LeaveCriticalSection(&g_cs);
    }
}

void AutoBrainInit() {
    if (!g_csInit) { InitializeCriticalSection(&g_cs); g_csInit = true; }
    for (int id = 1; id <= petcfg::PET_MAX; ++id) {
        LoadPetState(id);
        AutoState* s = StateByPet(id);
        if (s && s->mode) Glog("[auto] pet%d AI mode ON (interval=%.0fs)\n", id, (double)s->interval);
    }
}

void AutoBrainLoadPet(int petId) {
    LoadPetState(petId);
    AutoState* s = StateByPet(petId);
    if (s && s->mode) Glog("[auto] pet%d AI mode ON (interval=%.0fs)\n", petId, (double)s->interval);
}

void AutoBrainStopPet(int petId) {
    AutoState* s = StateByPet(petId);
    if (!s) return;
    InterlockedExchange(&s->mode, 0);    
    InterlockedIncrement(&s->gen);
    InterlockedExchange(&s->thinking, 0);
    InterlockedExchange(&s->discard, 1);
    s->idleT = 0.0f;
    if (g_csInit) {
        EnterCriticalSection(&g_cs);
        s->pending.clear();
        LeaveCriticalSection(&g_cs);
    }
}

bool AutoBrainMode(int petId) {
    AutoState* s = StateByPet(petId);
    return s && s->mode != 0;
}

void AutoBrainSetMode(bool on, int petId) {
    AutoState* s = StateByPet(petId);
    if (!s) return;
    InterlockedExchange(&s->mode, on ? 1 : 0);
    if (!on) {
        s->idleT = 0;
        InterlockedIncrement(&s->gen);
        InterlockedExchange(&s->thinking, 0);
        InterlockedExchange(&s->discard, 1);
        if (g_csInit) {
            EnterCriticalSection(&g_cs);
            s->pending.clear();
            LeaveCriticalSection(&g_cs);
        }
    }
    petcfg::EnsurePetDirs(petId);
    WritePrivateProfileStringA("ai", "mode", on ? "1" : "0", petcfg::ConfigPathA(petId).c_str());
    Glog("[auto] pet%d AI mode %s\n", petId, on ? "ON" : "OFF");
}


static int HeadingNow() {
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
    return heading;
}
static const char* FacingStr(int h) {
    switch (h) { case 0: return "front"; case 2: return "right"; case 3: return "left"; default: return "back"; }
}


static void AppendMemoryPet(int petId, const std::wstring& arg) {
    std::string mem = llm::WideToUtf8(arg);
    for (auto& c : mem) if (c == '\n' || c == '\r') c = ' ';
    if (mem.empty()) return;
    petcfg::EnsurePetDirs(petId);
    std::string path = petcfg::ChatDirA(petId) + "\\memory.txt";
    std::string cur;
    {
        HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER sz{};
            if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart <= 0x100000) {
                cur.resize((size_t)sz.QuadPart);
                DWORD rd = 0;
                ReadFile(f, cur.data(), (DWORD)cur.size(), &rd, nullptr);
                cur.resize(rd);
            }
            CloseHandle(f);
        }
    }
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= cur.size()) {
        size_t e = cur.find('\n', pos);
        std::string line = cur.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? cur.size() + 1 : e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) lines.push_back(line);
        if (lines.size() >= 200) break;
    }
    for (const auto& l : lines) if (l == mem) return;   
    lines.push_back(mem);
    if (lines.size() > 200) lines.erase(lines.begin(), lines.begin() + (lines.size() - 200));
    std::string out;
    for (const auto& l : lines) { out += l; out += '\n'; }
    HANDLE f = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(f, out.data(), (DWORD)out.size(), &wr, nullptr);
        CloseHandle(f);
    }
}


static void EnqueueLine(int petId, const std::wstring& line) {
    
    std::wstring s = line;
    size_t a = s.find_first_not_of(L" \t\r`*-•·");
    if (a == std::wstring::npos) return;
    size_t b = s.find_last_not_of(L" \t\r`*-•·");
    s = s.substr(a, b - a + 1);
    
    {
        size_t i = 0;
        while (i < s.size() && iswdigit(s[i])) ++i;
        if (i > 0 && i < s.size()) {
            wchar_t c = s[i];
            if (c == L'.' || c == L'、' || c == L')' || c == L'．') {
                size_t j = i + 1;
                while (j < s.size() && (s[j] == L' ' || s[j] == L'\t')) ++j;
                s = s.substr(j);
            }
        }
    }
    size_t sp = s.find_first_of(L" \t");
    std::wstring verb = sp == std::wstring::npos ? s : s.substr(0, sp);
    std::wstring arg = sp == std::wstring::npos ? L"" : s.substr(sp + 1);
    while (!arg.empty() && (arg.front() == L' ' || arg.front() == L'"')) arg.erase(arg.begin());
    while (!arg.empty() && (arg.back() == L' ' || arg.back() == L'"')) arg.pop_back();
    if (_wcsicmp(verb.c_str(), L"NOTHING") == 0) return;
    if (_wcsicmp(verb.c_str(), L"STOP") == 0) { g_brain.clear(); return; }
    if (_wcsicmp(verb.c_str(), L"MEMO") == 0) {
        if (!arg.empty()) AppendMemoryPet(petId, arg);
        return;
    }
    std::string v = llm::WideToUtf8(verb);
    SkillDispatch(v.c_str(), arg.c_str());     
}


struct AutoCtx {
    int petId = 1;
    long petX = 0;
    int heading = 1;
    float petZ = 0.5f;          
    int petDeep = 0;            
    int petLayer = 0;           
    SYSTEMTIME st{};
    std::string siblings;   
    
    bool social = false;
    int replyToId = 0;
    int replyDepth = 0;          
    bool targeted = false;
    int relLevel = 0;            
    std::string replyFromName;
    std::string heardText;
    
    bool initiate = false;
    int initTarget = 0;
    bool initToAll = false;
    std::string initScene;       
    std::string topicLog;        
};


static const char* RelToneText(int lv) {
    static const char* kTone[4] = {
        "【你们的关系】陌生：语气客气一点，简短有分寸，不太主动分享。\n",
        "【你们的关系】熟络：语气自然友好，可以接话或反问。\n",
        "【你们的关系】朋友：语气亲近随意，可以开玩笑、主动分享自己刚才在做的事。\n",
        "【你们的关系】搭档：非常默契亲近，可以互相打趣/关心，主动分享自己的事并邀请一起行动。\n",
    };
    if (lv < 0) lv = 0;
    if (lv > 3) lv = 3;
    return kTone[lv];
}



static void ApplyLlmSay(const std::string& reply, int defaultTarget, bool defaultAll,
                        std::vector<std::wstring>& lines, int petId) {
    std::wstring w = llm::Utf8ToWide(reply);
    size_t pos = 0;
    while (pos <= w.size()) {
        size_t e = w.find(L'\n', pos);
        std::wstring ln = w.substr(pos, e == std::wstring::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? w.size() + 1 : e + 1;
        size_t a = ln.find_first_not_of(L" \t\r`*-•·");
        if (a == std::wstring::npos) continue;
        size_t b = ln.find_last_not_of(L" \t\r`*-•·");
        std::wstring t = ln.substr(a, b - a + 1);
        if (!_wcsicmp(t.c_str(), L"PASS") || t == L"不接话" || t == L"跳过" || t == L"不想说") {
            Glog("[social] pet%d llm pass\n", petId);
            break;
        }
        if (t.size() > 3 && _wcsnicmp(t.c_str(), L"SAY", 3) == 0 &&
            (t[3] == L' ' || t[3] == L'\t')) {
            std::wstring msg = t.substr(4);
            size_t ma = msg.find_first_not_of(L" \t\"“”「」");
            if (ma != std::wstring::npos) {
                msg = msg.substr(ma);
                while (!msg.empty() && (msg.back() == L'"' || msg.back() == L'”' ||
                                        msg.back() == L'」' || msg.back() == L' ')) msg.pop_back();
                if (!msg.empty() && msg[0] != L'@' && msg[0] != L'＠') {
                    std::wstring pre = defaultAll ? L"@all "
                                                  : (L"@" + std::to_wstring(defaultTarget) + L" ");
                    msg = pre + msg;
                }
                if (msg.size() > 90) msg = msg.substr(0, 90);
                if (!msg.empty()) lines.push_back(L"SAY " + msg);
            }
            break;
        }
    }
}

static std::string BuildStateText(const AutoCtx& c) {
    char buf[640];
    std::string s;
    const char* bandTxt = c.petDeep ? "背景/壁纸侧" : "前景/屏幕侧";
    snprintf(buf, 640, "时间 %02d:%02d，你站在任务栏【%s】（x=%ld 像素处，深度 z=%.2f），当前朝向 %s。\n",
             c.st.wHour, c.st.wMinute, bandTxt, c.petX, (double)c.petZ, FacingStr(c.heading));
    s += buf;
    s += "【立体世界】这个桌面是 3D 的：任务栏层有两条深度带——前景/屏幕侧（z≈0.5，靠观众与窗口这一侧）"
         "和背景/壁纸侧（z≈1.5，贴着桌面壁纸和图标，站这边像走进背景里）。"
         "你现在在【" + std::string(bandTxt) + "】。想换到另一侧用 `BAND back`（进壁纸侧）/"
         "`BAND front`（回屏幕侧），`WALK <像素x> back` 可直接走到壁纸侧的某处；"
         "如果在壁纸侧被方块挡住会提示过不去，换个 x 再进。两条带都能行走、张望、巡逻、和兄弟互动。\n";
    s += "【当前视野内】\n";
    s += llm::SeenText(FacingStr(c.heading), c.petX);
    s += "【桌面图标】（可 OPEN 的显示名）\n";
    s += g_caps.deskListUtf8();    
    return s;
}

static DWORD WINAPI ThinkProc(LPVOID lp) {
    std::unique_ptr<AutoCtx> c((AutoCtx*)lp);
    const int petId = c->petId;
    AutoState* st = StateByPet(petId);
    if (!st) return 0;
    const LONG gen = st->gen;
    std::vector<std::wstring> lines;

    llm::Lock();
    llm::UsePet(petId);            
    if (!llm::HaveKey()) {
        Glog("[auto] pet%d think skipped (no key)\n", petId);
    } else if (c->social) {
        
        
        std::vector<llm::Msg> msgs;
        msgs.push_back({ "system", "" });
        std::string& sys = msgs[0].content;
        sys = "你是运行在 Windows 桌面上的 Minecraft 小人。现在旁边的兄弟小人刚刚对你说话，"
              "请用一句很短、自然、口语化的中文回应（不超过20字）。"
              "尽量顺着【最近对话/话题】里的话题接话或追问，不要重复你或兄弟最近说过的句子。\n"
              "格式：只输出一行 `SAY @<对方编号> <台词>`（@<编号> 会定向回给对方）；"
              "不要输出其他动作、解释、引号或 markdown。如果不想回应或没什么可说，只输出 `PASS`。\n";
        sys += RelToneText(c->relLevel);
        sys += "\n【你的设定】\n" + llm::Persona() + "\n";
        const auto& mem = llm::Memory();
        if (!mem.empty()) {
            sys += "【长期记忆】\n";
            for (size_t i = 0; i < mem.size() && i < 20; ++i) sys += "- " + mem[i] + "\n";
        }
        if (!c->topicLog.empty()) sys += "\n" + c->topicLog;
        if (!c->siblings.empty()) {
            sys += "\n【周围的小人/兄弟】\n" + c->siblings;
            if (c->siblings.back() != '\n') sys += "\n";
        }
        const std::string toId = std::to_string(c->replyToId);
        std::string user = "刚才小人 " + toId + "·" + c->replyFromName +
                           (c->targeted ? "（点名你）" : "") + " 对你说：“" + c->heardText +
                           "”。请用 `SAY @" + toId + " <台词>` 回应（可承接最近话题，别复读），或输出 PASS。";
        msgs.push_back({ "user", user });
        std::string reply = llm::Complete(msgs, 48, 0.85f);
        const bool stale = (st->discard != 0) || (st->gen != gen);
        if (!reply.empty() && !stale) {
            Glog("[social] pet%d llm raw: %s\n", petId, reply.c_str());
            ApplyLlmSay(reply, c->replyToId, false, lines, petId);
        } else if (reply.empty()) {
            Glog("[social] pet%d llm reply failed (network)\n", petId);
        }
    } else if (c->initiate) {
        
        
        std::vector<llm::Msg> msgs;
        msgs.push_back({ "system", "" });
        std::string& sys = msgs[0].content;
        sys = "你是运行在 Windows 桌面上的 Minecraft 小人。现在你闲着有点无聊，想主动找身边的兄弟小人开启一段对话或话题。\n"
              "请结合【当前场景】【最近对话/话题】【你们的关系】和你的设定，用一句很短、自然、口语化的中文主动搭话（不超过20字）。\n"
              "要求：优先承接或延伸【最近对话/话题】里还没聊完的话题（追问、回应或分享相关的事）；"
              "也可以结合你正在做的事、刚看到的桌面/世界事件、所在深度带或手里的物品换一个新话题；"
              "不要重复你或兄弟最近说过的句子，不要解释、引号或 markdown。\n";
        if (c->initToAll)
            sys += "格式：只输出一行 `SAY @all <台词>`（对身边的兄弟们说）；不想说或没什么可说就只输出 `PASS`。\n";
        else
            sys += "格式：只输出一行 `SAY @" + std::to_string(c->initTarget) + " <台词>`；"
                   "不想说或没什么可说就只输出 `PASS`。\n";
        sys += RelToneText(c->relLevel);
        sys += "\n【你的设定】\n" + llm::Persona() + "\n";
        const auto& mem = llm::Memory();
        if (!mem.empty()) {
            sys += "【长期记忆】\n";
            for (size_t i = 0; i < mem.size() && i < 20; ++i) sys += "- " + mem[i] + "\n";
        }
        if (!c->initScene.empty()) sys += "\n【当前场景】\n" + c->initScene;
        if (!c->topicLog.empty()) sys += "\n" + c->topicLog;
        if (!c->siblings.empty()) {
            sys += "\n【周围的小人/兄弟】\n" + c->siblings;
            if (c->siblings.back() != '\n') sys += "\n";
        }
        std::string user;
        if (c->initToAll)
            user = "请主动对身边的兄弟们开启一段对话，输出一行 `SAY @all <台词>` 或 PASS。";
        else
            user = "请主动对小人 " + std::to_string(c->initTarget) + " 开启一段对话，输出一行 `SAY @" +
                   std::to_string(c->initTarget) + " <台词>` 或 PASS。";
        msgs.push_back({ "user", user });
        std::string reply = llm::Complete(msgs, 48, 0.9f);
        const bool stale = (st->discard != 0) || (st->gen != gen);
        if (!reply.empty() && !stale) {
            Glog("[social] pet%d llm initiate raw: %s\n", petId, reply.c_str());
            ApplyLlmSay(reply, c->initTarget, c->initToAll, lines, petId);
        } else if (reply.empty()) {
            Glog("[social] pet%d llm initiate failed (network)\n", petId);
        }
    } else {
        
        std::vector<llm::Msg> msgs;
        msgs.push_back({ "system", "" });
        for (const auto& m : llm::HistLoad("auto", 4)) msgs.push_back(m);
        std::string state = BuildStateText(*c);
        std::string user = state + "【最近自主行动见上文】请决定接下来做什么。";
        
        std::string& sys = msgs[0].content;
        sys = kAutoHead;
        sys += SkillPromptUtf8("nav,social,survival");
        sys += kAutoTail;
        sys += "\n【你的设定】\n" + llm::Persona() + "\n";
        const auto& mem = llm::Memory();
        if (!mem.empty()) {
            sys += "【长期记忆】\n";
            for (size_t i = 0; i < mem.size() && i < 40; ++i) sys += "- " + mem[i] + "\n";
        }
        sys += "\n" + state;
        if (!c->topicLog.empty()) sys += "\n" + c->topicLog;
        
        
        if (!c->siblings.empty()) {
            sys += "\n【周围的小人/兄弟】（他们也是有独立性格和记忆的小人，是你的兄弟/同伴；"
                   "你认得他们，可以主动打招呼、回应、吐槽、走过去找他们一起行动；"
                   "想定向和他们说话用 SAY @编号 台词，@all 全员；听到兄弟说话可以直接用 SAY @编号 回应，"
                   "不要刷屏）\n" + c->siblings;
            if (c->siblings.back() != '\n') sys += "\n";
        }
        sys += "（规则提醒：left/right=两侧窗口、back=身后窗口+桌面文件、front=屏幕外只有用户；"
               "移动前想清楚要不要先 LOOK 看看；连续几轮 NOTHING 也可以，你不必一直动。）";

        msgs.push_back({ "user", user });
        std::string reply = llm::Complete(msgs, 60, 0.9f);
        const bool stale = (st->discard != 0) || (st->gen != gen);
        if (!reply.empty() && !stale) {
            llm::HistAppend("auto", "user", user);
            llm::HistAppend("auto", "assistant", reply);
            Glog("[auto] pet%d think: %s\n", petId, reply.c_str());
            
            int sayN = 0;
            std::wstring w = llm::Utf8ToWide(reply);
            size_t pos = 0;
            while (pos <= w.size() && lines.size() < 8) {
                size_t e = w.find(L'\n', pos);
                std::wstring ln = w.substr(pos, e == std::wstring::npos ? std::string::npos : e - pos);
                pos = e == std::string::npos ? w.size() + 1 : e + 1;
                size_t a = ln.find_first_not_of(L" \t\r`*");
                if (a == std::wstring::npos) continue;
                std::wstring t = ln.substr(a);
                if (_wcsnicmp(t.c_str(), L"SAY", 3) == 0 &&
                    (t.size() == 3 || t[3] == L' ' || t[3] == L'\t')) {
                    if (++sayN > 2) continue;          
                }
                lines.push_back(ln);
            }
        } else if (reply.empty()) {
            Glog("[auto] pet%d think failed (no key / network)\n", petId);
        }
    }
    llm::Unlock();

    if (!lines.empty()) {
        EnterCriticalSection(&g_cs);
        if (st->gen == gen && st->discard == 0) {
            const int dep = c->social ? (c->replyDepth + 1) : 0;
            for (auto& ln : lines) st->pending.push_back({ ln, dep });
        }
        LeaveCriticalSection(&g_cs);
    }
    if (st->gen == gen) InterlockedExchange(&st->thinking, 0);
    return 0;
}

void SetAutoInterval(float sec, int petId) {   
    if (sec < 8.0f) sec = 8.0f;
    if (sec > 600.0f) sec = 600.0f;
    AutoState* s = StateByPet(petId);
    if (s) s->interval = sec;
    Glog("[auto] pet%d interval -> %.0fs\n", petId, (double)sec);
}

void AutoBrainInterrupt(int petId) {   
    AutoState* s = StateByPet(petId);
    if (!s) return;
    InterlockedIncrement(&s->gen);
    InterlockedExchange(&s->discard, 1);
    InterlockedExchange(&s->thinking, 0);
    if (g_csInit) {
        EnterCriticalSection(&g_cs);
        s->pending.clear();
        LeaveCriticalSection(&g_cs);
    }
    s->idleT = 0;                      
}

bool AutoBrainThinking(int petId) {
    AutoState* s = StateByPet(petId);
    return s && s->thinking != 0;
}



bool AutoBrainSocialReply(int petId, int fromId, const std::wstring& fromName,
                          const std::wstring& heard, bool targeted, int parentDepth) {
    AutoState* s = StateByPet(petId);
    if (!s || s->mode == 0) return false;
    if (!PetHasKey(petId)) return false;
    if (InterlockedCompareExchange(&s->thinking, 1, 0) != 0) return false;   
    AutoCtx* c = new AutoCtx();
    c->petId = petId;
    c->social = true;
    c->replyToId = fromId;
    c->replyDepth = parentDepth;
    c->targeted = targeted;
    c->relLevel = PetRelLevel(petId, fromId);   
    c->replyFromName = llm::WideToUtf8(fromName);
    c->heardText = llm::WideToUtf8(heard);
    c->siblings = SiblingContextUtf8(petId, "back");   
    c->topicLog = SocialLogSnapshotUtf8(petId);        
    InterlockedExchange(&s->discard, 0);
    HANDLE h = CreateThread(nullptr, 0, ThinkProc, c, 0, nullptr);
    if (h) { CloseHandle(h); return true; }
    InterlockedExchange(&s->thinking, 0);
    delete c;
    return false;
}



bool AutoBrainSocialInitiate(int petId, int targetId, bool toAll, const std::string& scene) {
    AutoState* s = StateByPet(petId);
    if (!s || s->mode == 0) return false;
    if (!PetHasKey(petId)) return false;
    if (InterlockedCompareExchange(&s->thinking, 1, 0) != 0) return false;
    AutoCtx* c = new AutoCtx();
    c->petId = petId;
    c->initiate = true;
    c->initTarget = targetId;
    c->initToAll = toAll;
    c->initScene = scene;
    c->relLevel = PetRelLevel(petId, targetId);
    c->siblings = SiblingContextUtf8(petId, "back");
    c->topicLog = SocialLogSnapshotUtf8(petId);
    InterlockedExchange(&s->discard, 0);
    HANDLE h = CreateThread(nullptr, 0, ThinkProc, c, 0, nullptr);
    if (h) { CloseHandle(h); return true; }
    InterlockedExchange(&s->thinking, 0);
    delete c;
    return false;
}

void AutoBrainTick(float dt) {
    const int petId = (g_cur && g_cur->id >= 1 && g_cur->id <= petcfg::PET_MAX) ? g_cur->id : 1;
    AutoState* st = StateByPet(petId);
    if (!st) return;
    const bool modeOn = st->mode != 0;
    g_p.aiHold = modeOn;               
    
    if (g_csInit) {
        std::vector<PendingLine> got;
        EnterCriticalSection(&g_cs);
        got.swap(st->pending);
        LeaveCriticalSection(&g_cs);
        for (const auto& it : got) {
            g_cur->sayNextDepth = it.sayDepth;     
            EnqueueLine(petId, it.line);
            g_cur->sayNextDepth = 0;
        }
    }
    if (!modeOn) { st->idleT = 0; return; }
    if (st->thinking) return;
    if (g_brain.busy() || g_p.grabbed || g_loadingMc) { st->idleT = 0; return; }
    st->idleT += dt;
    if (st->idleT < st->wait) return;
    if (!PetHasKey(petId)) {           
        st->idleT = 0;
        st->wait = st->interval;
        return;
    }
    st->idleT = 0;
    st->wait = st->interval * (0.7f + (float)(rand() % 1000) / 1000.0f * 0.6f);
    
    AutoCtx* c = new AutoCtx();
    c->petId = petId;
    c->petX = (long)g_p.x;
    c->petZ = g_p.z;
    c->petDeep = g_p.z >= 1.0f ? 1 : 0;
    c->petLayer = g_p.layer;
    c->heading = HeadingNow();
    
    {
        const char* fw = c->heading == 0 ? "front" : c->heading == 1 ? "back" :
                         c->heading == 2 ? "right" : "left";
        c->siblings = SiblingContextUtf8(petId, fw);
    }
    c->topicLog = SocialLogSnapshotUtf8(petId);   
    GetLocalTime(&c->st);
    InterlockedExchange(&st->discard, 0);        
    InterlockedExchange(&st->thinking, 1);
    HANDLE h = CreateThread(nullptr, 0, ThinkProc, c, 0, nullptr);
    if (h) CloseHandle(h);
    else { InterlockedExchange(&st->thinking, 0); delete c; }
}
