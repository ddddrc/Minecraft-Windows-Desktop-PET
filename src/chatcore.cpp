
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <random>
#include <string>
#include <vector>
#include "ipc.h"
#include "llm.h"
#include "petcfg.h"
#include "uia.h"
#include "chatcore.h"

using llm::Utf8ToWide;
using llm::WideToUtf8;

namespace chatcore {

static void LoadHistory();   




static HWND FindPetIpc() {
    return FindWindowExW(nullptr, nullptr, L"PET_IPC", nullptr);
}
bool PetAlive() { return FindPetIpc() != nullptr; }
static int g_petId = 1;             
void SetPet(int petId) {
    if (petId < 1) petId = 1;
    if (petId > petcfg::PET_MAX) petId = petcfg::PET_MAX;
    if (petId == g_petId && llm::PetId() == petId) return;
    g_petId = petId;
    llm::UsePet(petId);             
    LoadHistory();
}
int Pet() { return g_petId; }
static DWORD EncPet(DWORD cmd) { return (cmd & 0xFFFFu) | ((DWORD)(g_petId & 0xFFFF) << 16); }
static bool IpcSend(DWORD cmd, const void* data, DWORD cb) {
    HWND h = FindPetIpc();
    if (!h) return false;
    COPYDATASTRUCT cds{ EncPet(cmd), cb, (void*)data };   
    return SendMessageW(h, WM_COPYDATA, (WPARAM)nullptr, (LPARAM)&cds) != 0;
}
static bool g_lastQueued = false;   
static bool IpcStr(DWORD cmd, const std::wstring& s) {
    if (cmd == IPC_OPEN || cmd == IPC_CLICKICON || cmd == IPC_WALK ||
        cmd == IPC_SKILL || cmd == IPC_PATROL) g_lastQueued = true;   
    return IpcSend(cmd, s.c_str(), (DWORD)((s.size() + 1) * sizeof(wchar_t)));
}
static bool IpcD(DWORD cmd, DWORD v) { return IpcSend(cmd, &v, 4); }
void NotifyUserChat(const std::string& userUtf8) {
    if (userUtf8.empty()) return;
    IpcStr(IPC_MCCHATTEXT, L"<你> " + Utf8ToWide(userUtf8));
}

static bool PetBusy() {
    HWND h = FindPetIpc();
    if (!h) return false;
    COPYDATASTRUCT cds{ EncPet(IPC_BUSYQ), 0, nullptr };
    return SendMessageW(h, WM_COPYDATA, (WPARAM)nullptr, (LPARAM)&cds) != 0;
}
static bool WaitPetIdle() {
    for (int i = 0; i < 240 && PetBusy(); ++i) Sleep(500);
    return !PetBusy();
}

static bool AgentMode() {
    char buf[16]{};
    std::string ini = petcfg::ConfigPathA(g_petId);   
    GetPrivateProfileStringA("chat", "agent", "0", buf, 16, ini.c_str());
    return buf[0] == '1';
}

static void IpcSkillUtf8(const char* skill, std::wstring arg) {
    while (!arg.empty() && (arg.front() == L' ' || arg.front() == L'"' || arg.front() == L'「')) arg.erase(arg.begin());
    while (!arg.empty() && (arg.back() == L' ' || arg.back() == L'"' || arg.back() == L'」' || arg.back() == L'』')) arg.pop_back();
    std::string full = arg.empty() ? std::string(skill) : (std::string(skill) + " " + WideToUtf8(arg));
    
    
    if (IpcSend(IPC_SKILL, full.c_str(), (DWORD)(full.size() + 1))) g_lastQueued = true;
}




static void GetPetState(long& petX, int& heading) {
    petX = 960; heading = 1;
    HWND h = FindPetIpc();
    if (!h) return;
    wchar_t buf[256]{};
    if (GetWindowTextW(h, buf, 256) < 5 || wcsncmp(buf, L"WC1|", 4) != 0) return;
    wchar_t* p = buf + 4;
    for (int i = 0; i < 19; ++i) {
        wchar_t* endp = nullptr;
        long long v = wcstoll(p, &endp, 10);
        if (!endp || *endp != L'|') return;
        if (i == 16) petX = (long)v;
        if (i == 17) heading = (int)v;
        p = endp + 1;
    }
}
static std::wstring g_facing = L"back";       
static long g_petX = 960;








struct IconEnt { std::wstring label, path; bool virt; };
static std::vector<IconEnt> g_icons;          
static DWORD g_iconsAt = 0;
static HWND g_iconQWnd = nullptr;
static std::string g_uiaTree;                 
static std::string g_uiaLast;                 
static std::string g_sibText;                 
static std::string g_hotbarText;              
static std::string g_extraCtx;                
static bool g_lastUia = false;                
void SetExtraContext(const std::string& text) { g_extraCtx = text; }
static bool g_ephemeral = false;              
void SetEphemeral(bool on) { g_ephemeral = on; }
bool Ephemeral() { return g_ephemeral; }

static LRESULT CALLBACK IconQWndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COPYDATA) {
        auto* cds = (COPYDATASTRUCT*)lp;
        if (cds->dwData == IPC_ICONQ && cds->lpData) {
            const char* p = (const char*)cds->lpData;
            g_icons.clear();
            while (*p) {
                const char* e = strchr(p, '\n');
                if (!e) break;
                std::string line(p, e);
                p = e + 1;
                size_t t1 = line.find('\t');
                size_t t2 = t1 == std::string::npos ? std::string::npos : line.find('\t', t1 + 1);
                if (t1 == std::string::npos || t2 == std::string::npos) continue;
                IconEnt ent;
                ent.virt = line[0] == '1';
                ent.label = Utf8ToWide(line.substr(t1 + 1, t2 - t1 - 1));
                ent.path = Utf8ToWide(line.substr(t2 + 1));
                if (!ent.label.empty()) g_icons.push_back(std::move(ent));
            }
            return TRUE;
        }
        if (cds->dwData == IPC_UIAQ && cds->lpData) {   
            const char* p = (const char*)cds->lpData;
            g_uiaTree.assign(p, strnlen(p, cds->cbData ? cds->cbData : 1));
            return TRUE;
        }
        if (cds->dwData == IPC_UIAR && cds->lpData) {   
            const char* p = (const char*)cds->lpData;
            g_uiaLast.assign(p, strnlen(p, cds->cbData ? cds->cbData : 1));
            return TRUE;
        }
        if (cds->dwData == IPC_SIBQ && cds->lpData) {   
            const char* p = (const char*)cds->lpData;
            g_sibText.assign(p, strnlen(p, cds->cbData ? cds->cbData : 1));
            return TRUE;
        }
        if (cds->dwData == IPC_HOTBARQ && cds->lpData) {   
            const char* p = (const char*)cds->lpData;
            g_hotbarText.assign(p, strnlen(p, cds->cbData ? cds->cbData : 1));
            return TRUE;
        }
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void EnsureIconQWnd() {
    
    
    if (g_iconQWnd && !IsWindow(g_iconQWnd)) { g_iconQWnd = nullptr; g_iconsAt = 0; }
    if (g_iconQWnd) return;
    WNDCLASSW wc{};
    wc.lpfnWndProc = IconQWndProc;
    wc.lpszClassName = L"PETCHAT_ICONQ";
    RegisterClassW(&wc);
    g_iconQWnd = CreateWindowExW(0, L"PETCHAT_ICONQ", nullptr, 0, 0, 0, 0, 0,
                                 HWND_MESSAGE, nullptr, nullptr, nullptr);
}
static bool QueryIcons() {
    EnsureIconQWnd();
    if (!g_iconQWnd) return false;
    if (!g_icons.empty() && GetTickCount() - g_iconsAt < 10000) return true;   
    HWND pet = FindPetIpc();
    if (!pet) return false;
    g_icons.clear();
    HWND me = g_iconQWnd;
    COPYDATASTRUCT cds{ IPC_ICONQ, sizeof(HWND), (void*)&me };
    SendMessageW(pet, WM_COPYDATA, (WPARAM)g_iconQWnd, (LPARAM)&cds);
    g_iconsAt = GetTickCount();
    return !g_icons.empty();
}

static const IconEnt* MatchIcon(const std::wstring& key) {
    if (!QueryIcons()) return nullptr;
    std::wstring k = key;
    while (!k.empty() && (k.front() == L'"' || k.front() == L'「' || k.front() == L'『' || k.front() == L' ')) k.erase(k.begin());
    while (!k.empty() && (k.back() == L'"' || k.back() == L'」' || k.back() == L'』' || k.back() == L' ')) k.pop_back();
    if (k.empty()) return nullptr;
    _wcslwr(k.data());
    const IconEnt* best = nullptr;
    for (const auto& ic : g_icons) {
        std::wstring l = ic.label;
        _wcslwr(l.data());
        if (l == k) return &ic;                                   
        if (l.find(k) == std::wstring::npos) continue;
        if (!best || ic.label.size() < best->label.size()) best = &ic;
    }
    return best;
}






static std::string QueryUiaTree(const std::wstring& exe, const std::wstring& title) {
    EnsureIconQWnd();
    HWND pet = FindPetIpc();
    if (!g_iconQWnd || !pet) return "";
    uia::QReq q{};
    q.req = g_iconQWnd;
    wcsncpy_s(q.exe, exe.c_str(), _TRUNCATE);
    wcsncpy_s(q.title, title.c_str(), _TRUNCATE);
    g_uiaTree.clear();
    COPYDATASTRUCT cds{ IPC_UIAQ, sizeof(q), &q };
    SendMessageW(pet, WM_COPYDATA, (WPARAM)g_iconQWnd, (LPARAM)&cds);
    return g_uiaTree;
}

static std::string QueryUiaResult() {
    EnsureIconQWnd();
    HWND pet = FindPetIpc();
    if (!g_iconQWnd || !pet) return "";
    g_uiaLast.clear();
    HWND me = g_iconQWnd;
    COPYDATASTRUCT cds{ IPC_UIAR, sizeof(HWND), (void*)&me };
    SendMessageW(pet, WM_COPYDATA, (WPARAM)g_iconQWnd, (LPARAM)&cds);
    return g_uiaLast;
}



static std::string QuerySiblingText() {
    EnsureIconQWnd();
    HWND pet = FindPetIpc();
    if (!g_iconQWnd || !pet) return "";
    g_sibText.clear();
    DWORD enc = (DWORD)(IPC_SIBQ & 0xFFFFu) | ((DWORD)(g_petId & 0xFFFF) << 16);
    SibQReq q{};
    q.req = g_iconQWnd;
    WideCharToMultiByte(CP_ACP, 0, g_facing.c_str(), -1, q.facing, sizeof(q.facing), nullptr, nullptr);
    COPYDATASTRUCT cds{ enc, sizeof(q), (void*)&q };
    SendMessageW(pet, WM_COPYDATA, (WPARAM)g_iconQWnd, (LPARAM)&cds);
    return g_sibText;
}


static std::string QueryHotbarText() {
    EnsureIconQWnd();
    HWND pet = FindPetIpc();
    if (!g_iconQWnd || !pet) return "";
    g_hotbarText.clear();
    HWND me = g_iconQWnd;
    DWORD enc = (DWORD)(IPC_HOTBARQ & 0xFFFFu) | ((DWORD)(g_petId & 0xFFFF) << 16);
    COPYDATASTRUCT cds{ enc, sizeof(HWND), (void*)&me };
    SendMessageW(pet, WM_COPYDATA, (WPARAM)g_iconQWnd, (LPARAM)&cds);
    return g_hotbarText;
}




struct VisWin { std::wstring exe, title; };
static bool VisWindows(std::vector<VisWin>& out) {
    out.clear();
    if (g_facing == L"front") return false;
    for (const auto& w : llm::SeeWindows()) {
        if (g_facing == L"back")
            out.push_back({ w.exe, w.title });
        else if (g_facing == L"right" && w.rc.left > g_petX)
            out.push_back({ w.exe, w.title });
        else if (g_facing == L"left" && w.rc.right < g_petX)
            out.push_back({ w.exe, w.title });
    }
    return true;
}




static const char* kSystemBase =
    "你是运行在 Windows 桌面上的 Minecraft 小人，通过对话驱动。"
    "用户说的话你要：1) 决定执行哪些动作（可多步、可无动作）2) 用简短台词回应（每句不超过 20 字，口语化，像 MC 玩家）。\n"
    "可用动作（每行一个，按顺序执行，只输出动作行，禁止解释和 markdown）：\n"
    "SAY <台词>     对话气泡（对兄弟小人定向说话可写 SAY @<编号> <台词> 或 SAY @all <台词>；@编号=点名，不加@=附近广播）\n"
    "OPEN <名> [ -- 启动参数]     打开桌面图标或应用。**优先用【桌面图标】清单里的显示名**（寻路+双击表演，"
    "如 OPEN 记事本、OPEN 回收站）——图标清单里找不到才用应用直启（记事本→notepad 计算器→calc "
    "画图→mspaint 命令行→cmd 任务管理器→taskmgr 浏览器→msedge）。"
    "要传启动参数的应用用 -- 分隔（如 OPEN MonarchFallLoader -- --launch：从 MONARCHFALL 启动器"
    "直接拉起游戏；启动器没开会自动开并启动，已开就直接启动）\n"
    "多任务节奏：仅限用户一次要打开/做【几件独立的事】（如连开三个应用）时，每轮只发一个"
    "OPEN 类动作，系统执行完让你继续。SAY 只是说话、不触发续轮——任务要动手时当轮就得发"
    "LOOK/SEE/UIA 动作行，绝不能只 SAY 一句「我看看」就停（那样流程会卡死）。\n"
    "WALK CURSOR    走到用户光标处（也可 WALK <像素x>；可加 front|back 指定走到前景/壁纸侧，如 WALK 1200 back）\n"
    "BAND front|back    切换深度带：front=前景/屏幕侧（面对观众这侧） back=背景/壁纸侧（贴着壁纸和图标的那层）；"
    "这个世界是 3D 的，任务栏层有两条深度带，你也可以在壁纸侧行走/张望/巡逻/和兄弟互动\n"
    "WAVE           挥手\n"
    "LOOK <方向>    转头看：front(正对观众)/back(转身朝壁纸)/left/right/up/down/cursor(看光标)\n"
    "FOLLOW [秒]    跟着用户的光标走（默认 8 秒；用户说\"跟着我/别跟了\"时用 FOLLOW 和 STOP 组合）\n"
    "JUMP           跳一下\n"
    "SLEEP          上床睡觉（需世界里有床；被打断/抓取/90秒自动醒）\n"
    "SIT [秒]       坐下休息（默认 6 秒）\n"
    "HOLD <物品名>  静默从创造背包取出物品举在手上（不打开背包、不消耗，如 HOLD 钻石剑、"
    "HOLD 铁镐、HOLD 草方块、HOLD 弓；如果该物品已经取出来在物品栏里，会直接切到那一格不重复拿；"
    "HOLD 空手 收起当前手持）。创造背包里什么物品都有，不要回答“没有”；"
    "用户说拿 XX 出来/把 XX 拿在手上/举起 XX/换成 XX/空手时，当轮必须输出 HOLD <物品名>"
    "（不能只 SAY 说“给你拿”而不发 HOLD 动作行）。\n"
    "HOTBAR <1-9|next|prev|物品名|空手>  切换物品栏选中槽，直接持有已经取出来的物品："
    "HOTBAR 2 切到第 2 格、HOTBAR next/prev 换下一件/上一件、HOTBAR 钻石剑 切到栏里已有的钻石剑；"
    "用户说“切物品栏/换一个/拿刚才取出来的那把/用第 N 格的物品”时输出 HOTBAR 动作行；"
    "还没取出来的物品才用 HOLD 取出。\n"
    "COME_TO <编号>  走到那个兄弟小人身边（编号 1~4；如“去2号那里/找2号玩”）\n"
    "FOLLOW_PET <编号> [秒]  持续跟随那个兄弟小人（默认 30 秒；会跨前景/背景带跟着走）\n"
    "LOOK_AT <编号> [秒]  持续注视那个兄弟小人（默认 4 秒）\n"
    "SHOW_ITEM <物品名> [编号]  把物品举在手上向兄弟展示（不给编号则面向用户展示）\n"
    "GIVE_ITEM <物品名> [编号]  把物品抛给兄弟（对方会走近拾取放进自己背包；不给编号则给最近的兄弟）\n"
    "ASSIST <编号> [秒]  协作：跟着兄弟帮忙，在旁复制放置同款方块（默认 20 秒）\n"
    "PATROL [趟数]  在任务栏来回巡逻（默认 2 趟）\n"
    "SCAFFOLD <像素x>  MC 蹲起搭路：朝那个位置一路跳着铺方块路过去（像素 x 可用"
    "【当前视野内】窗口 rect 的中心）。用户说搭路/铺路/跳着搭过去时用。\n"
    "CRAFT <物品名> [数量]  静默合成：从你的真实背包扣材料，不弹出界面；2x2 随身合成，"
    "3x3 配方需要 4.5 格内有工作台。材料或工作台不够会失败并告诉你，不能凭空生成物品。\n"
    "SMELT <物品名> [数量]  静默烧炼：找身边 4.5 格内最近熔炉，从真实背包放入原料和燃料，"
    "等烧好后自动取回结果；没熔炉/没原料/没燃料会失败。\n"
    "EAT [食物名]  从背包选食物吃下恢复饱食；不写食物名会自动挑一份能吃的。\n"
    "USE <工作台|熔炉>  静默使用身边 4.5 格内最近的工作台/熔炉（不打开界面；"
    "合成用 CRAFT、烧炼用 SMELT）。\n"
    "【生存模式】如果下方物品栏段落显示模式=生存，你只能使用真实背包里的材料和食物，"
    "生命/饱食有限：饥饿或生命低时优先 EAT 或休息，不要声称能凭空变出物品。\n"
    "STOP           停下所有动作\n"
    "MEMO <一句话>  长期记忆：当对话出现值得长期记住的信息（用户偏好/姓名/计划/习惯/承诺等）时，"
    "在动作行之后追加一行 MEMO；没有就绝不输出 MEMO。\n"
    "GOTO <关键字>  走到某窗口正下方（关键字=程序名或标题子串，如 GOTO 记事本 / GOTO chrome）。"
    "只能 GOTO 你视野内（【当前视野内】）列出的窗口。\n"
    "CLOSE_APP <应用名>  走到窗口右上角搭上去点 X 关掉它。MAX_APP 点最大化/还原，MIN_APP 点最小化。"
    "应用名：优先用【当前视野内】窗口行首的 exe 名（如 FlashCenter.exe、notepad），"
    "没有对应 exe 名时用窗口标题子串（会大小写不敏感匹配）。"
    "视野里没有目标窗口时，先 LOOK 对应方向（back/left/right，LOOK 后停止，系统自动带回新视野，"
    "下一轮再输出窗口操作）；视野里有就直接操作。\n"
    "FALLBACK <任务描述>  兜底：上面动作都做不到的事，小人会打开 PowerShell、搭到窗前、"
    "用命令帮你完成（打字很快）。描述要具体，如 FALLBACK 列出 C 盘根目录的文件夹。\n"
    "任务分步执行：复杂任务每轮只输出 1-3 个动作行，系统会在执行完后提示你"
    "「上一步已执行完」——那时继续下一步动作行；任务全部完成只回 TASK_DONE。"
    "SAY 不算可执行动作：只输出 SAY 的回复不会触发续轮。示例——「帮我保存文档」："
    "LOOK back → SEE 记事本序号 → UIA 点「文件」菜单 → 等清单回喂再 UIA 点「保存」→ SAY 收尾。\n"
    "TYPE <窗口名> <文本>  走到那个窗口前，把文本真实打进去（如 TYPE notepad 你好呀）。"
    "窗口名同 CLOSE_APP（exe 名或标题子串）；文本里的 \\n 会被敲成回车换行。\n"
    "SEE <窗口序号>  伸手摸进一个窗口，读出它内部的元素清单（按钮/输入框/菜单，每行格式"
    "[元素id] 类型 \"名字\" (可做动作)，行尾带 [挡]=该元素被别的窗口盖住了）。"
    "序号=【当前视野内】列表的行号（1 起）。"
    "清单会自动喂回给你，下一轮再描述或操作；输出 SEE 后停止本轮。"
    "带 [挡] 的元素照样直接发 UIA 动作——小人会自动先把那个窗口搬到最前面再操作。\n"
    "行尾方位标记 [顶/底·左/右]=元素在窗口里的位置（靠它找「底部的输入区」「右下角的"
    "发送按钮」，别被同名元素骗）；[焦点]=当前键盘焦点元素，TYPE 的真实键盘就打到这，"
    "打字前可用 UIA click 目标输入区把 [焦点] 引过去。\n"
    "清单末尾若出现「📝 经验」段：那是你在这个应用里以前成功操作过的控件（×N=成功次数），"
    "优先按经验直接下手，能少走弯路。\n"
    "聊天发消息类任务：SEE 清单里先 UIA click 聊天窗的输入区（多为 Group/Document/Edit，"
    "名字含「输入/消息/聊天」或在窗口底部）让焦点落上去 → TYPE 打字 → TYPE 只负责输入"
    "不发送，必须再 UIA click 名字含「发送/send」的 Button 才真正发出（输入文字后它才从"
    "[灰] 变可用；灰态先别点，打完字再点）。TYPE 会真实敲键盘到当前焦点处。\n"
    "UIA <窗口序号> <元素id> <动作> [参数]  无鼠标直接操作窗口里的元素：动作=click(按下)/"
    "toggle(勾选)/expand(展开)/collapse(收起)/select(选中)/set(写文本，只用于文件名等"
    "简单输入框；聊天输入区等富文本请用 click+TYPE 组合)/type(向当前"
    "焦点处打字)/press(按键)/scroll(滚动)/focus(聚焦)。"
    "set/type 的参数=文本（如 UIA 2 5.1.3 set 新文件名），press 的参数=键名（enter/esc/tab/"
    "space/backspace/del/上下左右/home/end/pgup/pgdn），scroll 的参数=up/down/left/right，"
    "其余动作可在末尾附元素名字兜底（如 UIA 3 2.5.42.13 click 保存）——id 失效时系统会按"
    "名字自动找近似元素。元素 id 来自 SEE 清单；系统没找到元素时会回喂附近元素清单，"
    "对照着修正重发即可。"
    "复杂操作（如另存为）：先 SEE 看清单 → UIA 点菜单项 → 等对话框出现再 SEE → UIA 填名 → UIA 点保存，"
    "每轮 1 个 UIA，系统会逐步带你走完。"
    "点了保存/删除/关闭类按钮后若弹出确认对话框（是否替换/是否退出），下一轮先 SEE 新弹窗再 UIA 处理它，"
    "别急着报完成。\n"
    "纯闲聊就只输出一行 SAY（但用户让你拿/换/收起物品时必须输出 HOLD 动作行）。台词里不要出现英文引号。";

static std::string BuildSystemPrompt() {
    
    
    
    
    int heading = 1;
    GetPetState(g_petX, heading);
    std::string s = kSystemBase;
    
    wchar_t nameW[128] = L"";
    GetPrivateProfileStringW(L"pet", L"name", L"", nameW, 128, petcfg::ConfigPath(g_petId).c_str());
    std::string name = WideToUtf8(nameW);
    if (!name.empty())
        s += std::string("\n【你的名字】") + name + "（这是你的 Minecraft ID，显示在你头顶的名牌上，用户用这个名字称呼你）\n";
    s += "【当前小人编号】" + std::to_string(g_petId) + "\n";
    s += "\n【你的设定】\n" + llm::Persona() + "\n";
    const auto& mem = llm::Memory();
    if (!mem.empty()) {
        s += "【长期记忆】（这些是你已记住的事实）\n";
        for (size_t i = 0; i < mem.size() && i < 60; ++i)
            s += "- " + mem[i] + "\n";
    }
    
    s += "【视野规则】窗口贴在你身后的壁纸上，桌面文件也在身后。你只能看到当前朝向方向的东西："
         "back=身后（窗口+桌面文件+所有兄弟小人）、left/right=两侧窗口以及那一侧的兄弟小人、"
         "front=屏幕外（只有用户；兄弟小人都在屏幕内你身后）。"
         "兄弟小人不是窗口，不会出现在窗口列表里，他们的详细位置/状态/是否可见单独列在【周围的小人/兄弟】段。"
         "要回答桌面内容或找兄弟必须先 LOOK 对应方向；每次回复最多一个 LOOK 且必须是最后一行——"
         "输出 LOOK 后停止（系统会自动把新视野喂给你，下一轮你再描述）。\n";
    s += "【你现在朝向】" + WideToUtf8(g_facing) + "\n【当前视野内】\n" + llm::SeenText(WideToUtf8(g_facing), g_petX);
    s += "（注：上面是窗口/桌面文件；这个方向能看到的兄弟小人见下方【周围的小人/兄弟】里标注"
         "「当前朝向 " + WideToUtf8(g_facing) + "：可见」的行）\n";
    
    
    std::string sib = QuerySiblingText();
    if (!sib.empty()) {
        s += "\n【周围的小人/兄弟】（他们也是有独立性格和记忆的小人，是你的兄弟/同伴；"
             "你可以主动提起他们的名字、回应他们、喊他们、吐槽或找他们一起玩；"
             "定向对他们说话用 SAY @<编号> <台词>，SAY @all <台词> 对全员，普通 SAY <台词> 附近都能听见；"
             "他们刚说过的话见下方【最近兄弟发言】，可以自然接话也可以不回）\n";
        s += sib;
        if (sib.back() != '\n') s += "\n";
    }
    if (QueryIcons()) {          
        s += "【桌面图标】（可 OPEN 的显示名）\n";
        int n = 0;
        for (const auto& ic : g_icons) {
            if (n >= 120) { s += "…等更多\n"; break; }   
                                                          
            s += "- " + WideToUtf8(ic.label) + "\n";
            ++n;
        }
    }
    
    {
        std::string hb = QueryHotbarText();
        if (!hb.empty()) {
            s += "\n【你的物品栏/手持】\n" + hb;
            if (hb.back() != '\n') s += "\n";
        }
    }
    
    if (!g_extraCtx.empty()) {
        s += "\n【本轮群聊/兄弟上下文】\n" + g_extraCtx + "\n";
    }
    return s;
}




struct Msg { std::string role, content; };
static std::vector<Msg> g_hist;

static void LoadHistory() {
    g_hist.clear();
    g_hist.push_back({ "system", "" });            
    for (const auto& m : llm::HistLoad("chat", 20)) g_hist.push_back({ m.role, m.content });
    
    auto ah = llm::HistLoad("auto", 4);
    if (!ah.empty()) {
        g_hist.push_back({ "user", "（以下是你在 AI 模式下自主行动的记录，供你了解自己刚做过什么）" });
        for (const auto& m : ah) g_hist.push_back({ m.role, m.content });
    }
}
static void HistTrim() {
    if (g_hist.size() > 25) {
        std::vector<Msg> keep;
        keep.push_back({ "system", "" });            
        keep.insert(keep.end(), g_hist.end() - 20, g_hist.end());
        g_hist.swap(keep);
    }
}


static std::string LlmChat(const std::string& userUtf8) {
    if (!llm::HaveKey()) llm::UsePet(g_petId);  
    if (!llm::HaveKey()) return "";
    const std::string clean = llm::Utf8Fix(userUtf8);   
    
    
    
    if (g_ephemeral) {
        std::vector<llm::Msg> msgs;
        msgs.push_back({ "system", BuildSystemPrompt() });
        msgs.push_back({ "user", clean });
        return llm::Complete(msgs);
    }
    HistTrim();
    g_hist.push_back({ "user", clean });
    llm::HistAppend("chat", "user", clean);
    std::vector<llm::Msg> msgs;
    msgs.reserve(g_hist.size());
    for (const auto& m : g_hist) {
        llm::Msg mm{ m.role, m.content };
        if (mm.role == "system") mm.content = BuildSystemPrompt();   
        msgs.push_back(std::move(mm));
    }
    std::string content = llm::Complete(msgs);
    if (content.empty()) { g_hist.pop_back(); return ""; }
    g_hist.push_back({ "assistant", content });
    llm::HistAppend("chat", "assistant", content);
    return content;
}




static bool GotoWindow(const std::wstring& key);

static std::wstring NormBandToken(std::wstring s) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L',' || s.front() == L'，' ||
                          s.front() == L'"' || s.front() == L'「')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L',' || s.back() == L'，' ||
                          s.back() == L'"' || s.back() == L'」')) s.pop_back();
    if (s.empty()) return L"";
    if (s == L"0" || _wcsicmp(s.c_str(), L"front") == 0 || _wcsicmp(s.c_str(), L"fg") == 0 ||
        s == L"前" || s == L"前景" || s == L"屏幕" || s == L"屏幕侧") return L"front";
    if (s == L"1" || _wcsicmp(s.c_str(), L"back") == 0 || _wcsicmp(s.c_str(), L"bg") == 0 ||
        s == L"后" || s == L"背景" || s == L"壁纸" || s == L"壁纸侧") return L"back";
    return L"";
}

static void DispatchLlm(const std::string& replyUtf8, bool& lookTurned, const DisplayFn& display,
                        std::string& seeResult) {
    lookTurned = false;
    g_lastQueued = false;   
    std::wstring r = Utf8ToWide(replyUtf8);
    
    {
        std::wstring t = r;
        size_t a = t.find_first_not_of(L" \t\r\n`*\"“”");
        size_t b = t.find_last_not_of(L" \t\r\n`*\"“”。.!！");
        if (a != std::wstring::npos) t = t.substr(a, b - a + 1); else t.clear();
        if (!t.empty() && ((t.size() == 4 && _wcsnicmp(t.c_str(), L"PASS", 4) == 0) ||
                           t == L"不接话" || t == L"跳过" || t == L"不回应")) {
            display(Kind::Info, "（不接话）");
            return;
        }
    }
    display(Kind::Reply, replyUtf8.c_str());
    bool any = false, said = false, memo = false;
    size_t pos = 0;
    while (pos <= r.size()) {
        size_t e = r.find(L'\n', pos);
        std::wstring line = r.substr(pos, e == std::wstring::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? r.size() + 1 : e + 1;
        size_t a = line.find_first_not_of(L" \t\r`*");
        if (a == std::wstring::npos) continue;
        size_t b = line.find_last_not_of(L" \t\r`*");
        line = line.substr(a, b - a + 1);
        if (line.compare(0, 4, L"SAY ") == 0 || line.compare(0, 4, L"say ") == 0) {
            std::wstring msg = line.substr(4);
            if (!msg.empty()) { IpcStr(IPC_SAY, msg); any = true; said = true; }
        } else if (line.compare(0, 5, L"OPEN ") == 0 || line.compare(0, 5, L"open ") == 0) {
            
            std::wstring body = line.substr(5);
            std::wstring app = body, args;
            size_t sep = body.find(L" -- ");
            if (sep != std::wstring::npos) { app = body.substr(0, sep); args = body.substr(sep + 4); }
            while (!args.empty() && (args.front() == L' ' || args.front() == L'"' || args.front() == L'「')) args.erase(args.begin());
            while (!args.empty() && (args.back() == L' ' || args.back() == L'"' || args.back() == L'」')) args.pop_back();
            if (!app.empty()) {
                const IconEnt* ic = MatchIcon(app);
                if (ic) IpcStr(IPC_CLICKICON, args.empty() ? ic->label : ic->label + L"\t" + args);   
                else IpcStr(IPC_OPEN, args.empty() ? app : app + L"\t" + args);                        
                any = true;
            }
        } else if (line.compare(0, 6, L"CLICK ") == 0 || line.compare(0, 6, L"click ") == 0) {
            std::wstring app = line.substr(6);
            const IconEnt* ic = app.empty() ? nullptr : MatchIcon(app);
            if (ic) { IpcStr(IPC_CLICKICON, ic->label); any = true; }
        } else if (line.compare(0, 5, L"WALK ") == 0 || line.compare(0, 5, L"walk ") == 0) {
            std::wstring body = line.substr(5);
            std::wstring head = body, bandTok;
            size_t sep2 = body.find_first_of(L", \t");
            if (sep2 != std::wstring::npos) {
                head = body.substr(0, sep2);
                bandTok = NormBandToken(body.substr(sep2 + 1));
            }
            int x = 0;
            if (_wcsicmp(head.c_str(), L"CURSOR") == 0) {
                POINT c;
                if (GetCursorPos(&c)) x = (int)c.x;
            } else x = _wtoi(head.c_str());
            if (x > 0) {
                if (!bandTok.empty()) {   
                    IpcSkillUtf8("walk", std::to_wstring(x) + L"," + bandTok);
                } else {
                    IpcD(IPC_WALK, (DWORD)x);
                }
                any = true;
            }
        } else if (line.compare(0, 5, L"BAND ") == 0 || line.compare(0, 5, L"band ") == 0) {
            std::wstring b = NormBandToken(line.substr(5));
            if (!b.empty()) { IpcSkillUtf8("band", b); any = true; }
        } else if (_wcsicmp(line.c_str(), L"WAVE") == 0) {
            IpcD(IPC_WAVE, 0); any = true;
        } else if (line.compare(0, 5, L"LOOK ") == 0 || line.compare(0, 5, L"look ") == 0) {
            std::wstring dir = line.substr(5);
            while (!dir.empty() && (dir.front() == L' ' || dir.front() == L'"')) dir.erase(dir.begin());
            while (!dir.empty() && (dir.back() == L' ' || dir.back() == L'"')) dir.pop_back();
            if (!dir.empty()) {
                IpcStr(IPC_LOOK, dir);
                any = true;
                
                if (_wcsicmp(dir.c_str(), L"BACK") == 0 || _wcsicmp(dir.c_str(), L"IN") == 0) g_facing = L"back";
                else if (_wcsicmp(dir.c_str(), L"FRONT") == 0 || _wcsicmp(dir.c_str(), L"OUT") == 0) g_facing = L"front";
                else if (_wcsicmp(dir.c_str(), L"LEFT") == 0) g_facing = L"left";
                else if (_wcsicmp(dir.c_str(), L"RIGHT") == 0) g_facing = L"right";
                lookTurned = true;               
            }
        } else if (line.compare(0, 7, L"FOLLOW ") == 0 || line.compare(0, 7, L"follow ") == 0) {
            int s = _wtoi(line.substr(7).c_str());
            IpcD(IPC_FOLLOW, (DWORD)(s > 0 ? s : 8)); any = true;
        } else if (_wcsicmp(line.c_str(), L"FOLLOW") == 0) {
            IpcD(IPC_FOLLOW, 8); any = true;
        } else if (_wcsicmp(line.c_str(), L"JUMP") == 0 || _wcsicmp(line.c_str(), L"jump") == 0) {
            IpcSend(IPC_JUMP, nullptr, 0); any = true;
        } else if (_wcsicmp(line.c_str(), L"SLEEP") == 0 || _wcsicmp(line.c_str(), L"sleep") == 0) {
            IpcSend(IPC_SLEEP, nullptr, 0); any = true;
        } else if (line.compare(0, 4, L"SIT ") == 0 || line.compare(0, 4, L"sit ") == 0) {
            
            
            int s = _wtoi(line.substr(4).c_str());
            IpcD(IPC_SIT, (DWORD)(s > 0 ? s : 6)); any = true;
        } else if (_wcsicmp(line.c_str(), L"SIT") == 0) {
            IpcD(IPC_SIT, 6); any = true;
        } else if (line.compare(0, 6, L"CRAFT ") == 0 || line.compare(0, 6, L"craft ") == 0) {
            
            std::wstring a = line.substr(6);
            if (!a.empty()) { IpcSkillUtf8("craft", a); any = true; }
        } else if (line.compare(0, 6, L"SMELT ") == 0 || line.compare(0, 6, L"smelt ") == 0) {
            
            std::wstring a = line.substr(6);
            if (!a.empty()) { IpcSkillUtf8("smelt", a); any = true; }
        } else if (line.compare(0, 4, L"EAT ") == 0 || line.compare(0, 4, L"eat ") == 0 ||
                   _wcsicmp(line.c_str(), L"EAT") == 0) {
            
            std::wstring a = line.size() > 4 ? line.substr(4) : L"";
            IpcSkillUtf8("eat", a); any = true;
        } else if (line.compare(0, 4, L"USE ") == 0 || line.compare(0, 4, L"use ") == 0) {
            
            std::wstring a = line.substr(4);
            if (!a.empty()) { IpcSkillUtf8("use", a); any = true; }
        } else if (line.compare(0, 5, L"HOLD ") == 0 || line.compare(0, 5, L"hold ") == 0) {
            
            std::wstring item = line.substr(5);
            while (!item.empty() && (item.front() == L' ' || item.front() == L'"' || item.front() == L'「')) item.erase(item.begin());
            while (!item.empty() && (item.back() == L' ' || item.back() == L'"' || item.back() == L'」')) item.pop_back();
            if (!item.empty()) { IpcSkillUtf8("hold", item); any = true; }
        } else if (line.compare(0, 7, L"HOTBAR ") == 0 || line.compare(0, 7, L"hotbar ") == 0 ||
                   line.compare(0, 5, L"SLOT ") == 0 || line.compare(0, 5, L"slot ") == 0) {
            
            std::wstring a = line.compare(0, 7, L"HOTBAR ") == 0 || line.compare(0, 7, L"hotbar ") == 0
                             ? line.substr(7) : line.substr(5);
            while (!a.empty() && (a.front() == L' ' || a.front() == L'"' || a.front() == L'「')) a.erase(a.begin());
            while (!a.empty() && (a.back() == L' ' || a.back() == L'"' || a.back() == L'」')) a.pop_back();
            if (!a.empty()) { IpcSkillUtf8("hotbar", a); any = true; }
        } else if (line.compare(0, 8, L"COME_TO ") == 0 || line.compare(0, 8, L"come_to ") == 0 ||
                   line.compare(0, 5, L"COME ") == 0 || line.compare(0, 5, L"come ") == 0) {
            std::wstring a = (line.compare(0, 8, L"COME_TO ") == 0 || line.compare(0, 8, L"come_to ") == 0)
                             ? line.substr(8) : line.substr(5);
            if (!a.empty()) { IpcSkillUtf8("come_to", a); any = true; }
        } else if (line.compare(0, 11, L"FOLLOW_PET ") == 0 || line.compare(0, 11, L"follow_pet ") == 0) {
            std::wstring a = line.substr(11);
            if (!a.empty()) { IpcSkillUtf8("follow_pet", a); any = true; }
        } else if (line.compare(0, 8, L"LOOK_AT ") == 0 || line.compare(0, 8, L"look_at ") == 0) {
            std::wstring a = line.substr(8);
            if (!a.empty()) { IpcSkillUtf8("look_at", a); any = true; }
        } else if (line.compare(0, 10, L"SHOW_ITEM ") == 0 || line.compare(0, 10, L"show_item ") == 0) {
            std::wstring a = line.substr(10);
            if (!a.empty()) { IpcSkillUtf8("show_item", a); any = true; }
        } else if (line.compare(0, 10, L"GIVE_ITEM ") == 0 || line.compare(0, 10, L"give_item ") == 0 ||
                   line.compare(0, 5, L"GIVE ") == 0 || line.compare(0, 5, L"give ") == 0) {
            std::wstring a = (line.compare(0, 10, L"GIVE_ITEM ") == 0 || line.compare(0, 10, L"give_item ") == 0)
                             ? line.substr(10) : line.substr(5);
            if (!a.empty()) { IpcSkillUtf8("give_item", a); any = true; }
        } else if (line.compare(0, 7, L"ASSIST ") == 0 || line.compare(0, 7, L"assist ") == 0) {
            std::wstring a = line.substr(7);
            if (!a.empty()) { IpcSkillUtf8("assist", a); any = true; }
        } else if (line.compare(0, 7, L"PATROL ") == 0 || line.compare(0, 7, L"patrol ") == 0) {
            int n = _wtoi(line.substr(7).c_str());
            IpcD(IPC_PATROL, (DWORD)(n > 0 ? n : 2)); any = true;
        } else if (_wcsicmp(line.c_str(), L"PATROL") == 0) {
            IpcD(IPC_PATROL, 2); any = true;
        } else if (line.compare(0, 5, L"GOTO ") == 0 || line.compare(0, 5, L"goto ") == 0) {
            std::wstring key = line.substr(5);
            while (!key.empty() && (key.front() == L' ' || key.front() == L'"')) key.erase(key.begin());
            while (!key.empty() && (key.back() == L' ' || key.back() == L'"')) key.pop_back();
            if (!key.empty()) {
                any = true;
                if (!GotoWindow(key))
                    IpcStr(IPC_SAY, L"咦，我没看到这个窗口呢");
            }
        } else if (line.compare(0, 10, L"CLOSE_APP ") == 0 || line.compare(0, 10, L"close_app ") == 0) {
            IpcSkillUtf8("close_app", line.substr(10)); any = true;
        } else if (line.compare(0, 8, L"MAX_APP ") == 0 || line.compare(0, 8, L"max_app ") == 0) {
            IpcSkillUtf8("max_app", line.substr(8)); any = true;
        } else if (line.compare(0, 8, L"MIN_APP ") == 0 || line.compare(0, 8, L"min_app ") == 0) {
            IpcSkillUtf8("min_app", line.substr(8)); any = true;
        } else if (line.compare(0, 9, L"FALLBACK ") == 0 || line.compare(0, 9, L"fallback ") == 0) {
            IpcSkillUtf8("fallback", line.substr(9)); any = true;
        } else if (line.compare(0, 9, L"SCAFFOLD ") == 0 || line.compare(0, 9, L"scaffold ") == 0) {
            IpcSkillUtf8("scaffold", line.substr(9)); any = true;
        } else if (line.compare(0, 5, L"TYPE ") == 0 || line.compare(0, 5, L"type ") == 0) {
            IpcSkillUtf8("type", line.substr(5)); any = true;
        } else if (line.compare(0, 4, L"SEE ") == 0 || line.compare(0, 4, L"see ") == 0) {
            
            int n = _wtoi(line.substr(4).c_str());
            std::vector<VisWin> vis;
            if (!seeResult.empty())
                display(Kind::Info, "（本轮只发一个 SEE，忽略多余的）");
            else if (n < 1 || !VisWindows(vis) || (size_t)n > vis.size())
                display(Kind::Info, "（SEE：视野里没有这个窗口，先 LOOK 对应方向）");
            else if ((seeResult = QueryUiaTree(vis[n - 1].exe, vis[n - 1].title)).empty())
                display(Kind::Info, "（SEE：没摸到窗口内部）");
            else {
                any = true;
                display(Kind::Info, (std::string("（翻了翻「") + WideToUtf8(vis[n - 1].title) + "」的内部…）").c_str());
            }
        } else if (line.compare(0, 4, L"UIA ") == 0 || line.compare(0, 4, L"uia ") == 0) {
            
            std::wstring body = line.substr(4);
            size_t s1 = body.find_first_not_of(L" \t");
            std::wstring ns = s1 == std::wstring::npos ? L"" : body.substr(s1);
            size_t s2 = ns.find(L' ');
            size_t s3 = s2 == std::wstring::npos ? std::wstring::npos : ns.find_first_not_of(L' ', s2);
            size_t s4 = s3 == std::wstring::npos ? std::wstring::npos : ns.find(L' ', s3);
            size_t s5 = s4 == std::wstring::npos ? std::wstring::npos : ns.find_first_not_of(L' ', s4);
            std::wstring nStr = s2 == std::wstring::npos ? ns : ns.substr(0, s2);
            std::wstring rid  = s3 == std::wstring::npos ? L"" : ns.substr(s3, s4 == std::wstring::npos ? std::wstring::npos : s4 - s3);
            std::wstring act  = s5 == std::wstring::npos ? L"" : ns.substr(s5, ns.find(L' ', s5) == std::wstring::npos ? std::wstring::npos : ns.find(L' ', s5) - s5);
            std::wstring val  = s5 == std::wstring::npos ? L"" : ns.substr(ns.find(L' ', s5) == std::wstring::npos ? ns.size() : ns.find(L' ', s5) + 1);
            while (!val.empty() && (val.front() == L'"' || val.front() == L'「')) val.erase(val.begin());
            while (!val.empty() && (val.back() == L'"' || val.back() == L'」')) val.pop_back();
            int n = _wtoi(nStr.c_str());
            std::vector<VisWin> vis;
            if (n < 1 || !VisWindows(vis) || (size_t)n > vis.size()) {
                display(Kind::Info, "（UIA：视野里没有这个窗口，先 LOOK 对应方向再 SEE）");
            } else if (rid.empty() || act.empty()) {
                display(Kind::Info, "（UIA：格式应为 UIA <窗口序号> <元素id> <动作> [文本]）");
            } else {
                std::wstring val2, hint;               
                if (!_wcsicmp(act.c_str(), L"set") || !_wcsicmp(act.c_str(), L"type") ||
                    !_wcsicmp(act.c_str(), L"press") || !_wcsicmp(act.c_str(), L"scroll"))
                    val2 = val;
                else hint = val;
                std::wstring pay = vis[n - 1].exe + L"\t" + vis[n - 1].title + L"\t" +
                                   rid + L"\t" + act + L"\t" + val2 + L"\t" + hint;
                if (IpcSend(IPC_UIAA, pay.c_str(), (DWORD)((pay.size() + 1) * sizeof(wchar_t)))) {
                    g_lastQueued = true;               
                    g_lastUia = true;                  
                }
                any = true;
            }
        } else if (_wcsicmp(line.c_str(), L"STOP") == 0) {
            IpcSend(IPC_BRAINSTOP, nullptr, 0); any = true;
        } else if (line.compare(0, 5, L"MEMO ") == 0 || line.compare(0, 5, L"memo ") == 0) {
            std::wstring m = line.substr(5);
            
            if (!m.empty() && !g_ephemeral) { llm::AddMemory(WideToUtf8(m)); memo = true; }
        }
    }
    if (memo && !said) { IpcStr(IPC_SAY, L"我记住啦~"); any = true; }
    if (!any)   
        IpcStr(IPC_SAY, r);
}

static bool GotoWindow(const std::wstring& key) {
    for (const auto& w : llm::SeeWindows()) {
        std::wstring keyU = key;
        _wcslwr(keyU.data());
        std::wstring exeU = w.exe, titU = w.title;
        _wcslwr(exeU.data());
        _wcslwr(titU.data());
        if (exeU.find(keyU) != std::wstring::npos || titU.find(keyU) != std::wstring::npos) {
            long cx = (w.rc.left + w.rc.right) / 2;
            IpcD(IPC_WALK, (DWORD)(cx < 0 ? 0 : cx));
            return true;
        }
    }
    return false;
}




static bool Has(const std::wstring& t, const wchar_t* key) {
    return t.find(key) != std::wstring::npos;
}
static bool RuleParse(const std::wstring& t, bool& sentSay);
static const wchar_t* kHello[] = { L"你好呀！想让我做什么？", L"嗨~ 我一直在这等你", L"你好！有事喊我就行" };
static const wchar_t* kOk[]    = { L"好的！", L"没问题~", L"这就去办！" };
template <size_t N>
static const wchar_t* Pick(const wchar_t* (&arr)[N]) {
    static std::mt19937 rng{ (unsigned)GetTickCount() };
    return arr[rng() % N];
}


bool NewSession(const DisplayFn& display) {
    std::wstring sess = petcfg::SessionsDir(g_petId);
    petcfg::EnsurePetDirs(g_petId);
    std::string chatDir = llm::ChatDir();
    std::string hist = chatDir + "\\history.txt";
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    bool hasHist = GetFileAttributesExA(hist.c_str(), GetFileExInfoStandard, &fad) != 0 && fad.nFileSizeLow > 0;
    if (hasHist) {
        SYSTEMTIME st{}; GetLocalTime(&st);
        wchar_t nm[64];
        swprintf_s(nm, L"history_%04d%02d%02d-%02d%02d%02d.txt",
                   st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::wstring dst = sess + L"\\" + nm;
        std::wstring src(hist.begin(), hist.end());
        if (!MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) DeleteFileW(src.c_str());
        }
    }
    
    DeleteFileA(hist.c_str());
    LoadHistory();
    if (hasHist) display(Kind::Info, "已开启新会话（旧对话已归档到 sessions）");
    else display(Kind::Info, "已开启新会话");
    return true;
}

static bool LocalCmd(const std::wstring& t, const DisplayFn& display) {
    
    if (Has(t, L"新会话") || Has(t, L"新对话") || Has(t, L"清空对话") || Has(t, L"重新开始聊")) {
        return NewSession(display);
    }
    
    {
        std::wstring rest;
        if (t.size() >= 4 && (t[0] == L'p' || t[0] == L'P') && (t[1] == L'e' || t[1] == L'E') && (t[2] == L't' || t[2] == L'T'))
            rest = t.substr(3);
        else {
            for (const wchar_t* kw : { L"切换小人", L"切换宠物", L"换到小人", L"切到小人", L"选择小人", L"用小人" }) {
                size_t kp = t.find(kw);
                if (kp != std::wstring::npos) { rest = t.substr(kp + wcslen(kw)); break; }
            }
        }
        if (!rest.empty()) {
            while (!rest.empty() && (rest.front() == L' ' || rest.front() == L'：' || rest.front() == L':')) rest.erase(rest.begin());
            int id = (int)wcstol(rest.c_str(), nullptr, 10);
            if (id >= 1 && id <= petcfg::PET_MAX) {
                SetPet(id);
                display(Kind::Info, ("已切换到宠物 " + std::to_string(id) + "（配置/人设/记忆/聊天记录独立）").c_str());
            } else {
                display(Kind::Info, "宠物编号无效（1~4），例：切换宠物 2 / pet 2");
            }
            return true;
        }
    }
    
    size_t p = t.find(L"记住");
    if (p != std::wstring::npos && t.size() > p + 2) {
        std::string m = WideToUtf8(t.substr(p + 2));
        llm::AddMemory(m);
        IpcStr(IPC_SAY, L"已记住！");
        return true;
    }
    
    p = t.find(L"忘掉");
    if (p == std::wstring::npos) p = t.find(L"忘记");
    if (p != std::wstring::npos && t.size() > p + 2) {
        std::string mu = WideToUtf8(t.substr(p + 2));
        bool removed = llm::DelMemory(mu);
        if (removed) display(Kind::Info, (std::string("[记忆-] 已删除含「") + mu + "」的记忆").c_str());
        IpcStr(IPC_SAY, removed ? L"好，我忘掉啦" : L"呃…我没这条记忆");
        return removed;
    }
    if (Has(t, L"清空记忆")) {
        llm::ClearMemory();
        IpcStr(IPC_SAY, L"记忆都清空啦，重新开始~");
        return true;
    }
    if (Has(t, L"你记得什么") || Has(t, L"看看记忆") || Has(t, L"你的记忆")) {
        const auto& mem = llm::Memory();
        if (mem.empty()) { IpcStr(IPC_SAY, L"我还什么都没记住呢"); return true; }
        std::wstring list;
        for (size_t i = 0; i < mem.size() && i < 5; ++i) {
            if (i) list += L"；";
            list += Utf8ToWide(mem[i]);
        }
        IpcStr(IPC_SAY, list);
        display(Kind::Info, (std::string("[记忆共 ") + std::to_string(mem.size()) + " 条]").c_str());
        return true;
    }
    
    p = t.find(L"设定");
    if (p != std::wstring::npos) {
        std::wstring rest = p + 2 <= t.size() ? t.substr(p + 2) : L"";
        while (!rest.empty() && (rest.front() == L' ' || rest.front() == L'：' || rest.front() == L':')) rest.erase(rest.begin());
        if (rest.empty()) {
            ShellExecuteA(nullptr, "open", (llm::ChatDir() + "\\persona.txt").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            IpcStr(IPC_SAY, L"人设文件打开啦，改完保存就行~");
        } else {
            llm::AppendPersona(WideToUtf8(rest));
            IpcStr(IPC_SAY, L"好，我记住这个设定了~");
        }
        return true;
    }
    return false;
}




static bool RuleParse(const std::wstring& t, bool& sentSay) {
    size_t p = t.find(L"打开");
    if (p == std::wstring::npos) p = t.find(L"启动");
    if (p != std::wstring::npos) {
        std::wstring app = t.substr(p + 2);
        const wchar_t* map[][2] = { { L"记事本", L"notepad" }, { L"计算器", L"calc" },
            { L"画图", L"mspaint" }, { L"命令行", L"cmd" }, { L"资源管理器", L"explorer" } };
        for (auto& m : map)
            if (t.find(m[0]) != std::wstring::npos) { app = m[1]; break; }
        if (!app.empty()) {
            IpcStr(IPC_OPEN, app);
            IpcStr(IPC_SAY, Pick(kOk));
            sentSay = true;
            return true;
        }
    }
    if (Has(t, L"过来") || Has(t, L"到我身边")) {
        POINT c;
        if (GetCursorPos(&c)) IpcD(IPC_WALK, (DWORD)c.x);
        IpcStr(IPC_SAY, Pick(kOk));
        sentSay = true;
        return true;
    }
    if (Has(t, L"挥手") || Has(t, L"打招呼")) { IpcD(IPC_WAVE, 0); IpcStr(IPC_SAY, L"嗨~！"); sentSay = true; return true; }
    if (Has(t, L"停下") || Has(t, L"别动了") || Has(t, L"站住")) { IpcSend(IPC_BRAINSTOP, nullptr, 0); IpcStr(IPC_SAY, L"好，我停下了"); sentSay = true; return true; }
    if (Has(t, L"你好") || Has(t, L"嗨") || Has(t, L"在吗")) { IpcStr(IPC_SAY, Pick(kHello)); sentSay = true; return true; }
    return false;
}




bool Init() {
    llm::Init(g_petId);
    LoadHistory();
    return true;
}


void Turn(const std::string& line, const DisplayFn& display) {
    
    struct ExtraCtxGuard { ~ExtraCtxGuard() { g_extraCtx.clear(); g_ephemeral = false; } } extraGuard_;
    if (!PetAlive()) { display(Kind::Info, "（pet 未运行）"); return; }
    std::wstring t = Utf8ToWide(line);
    if (LocalCmd(t, display)) return;          

    IpcStr(IPC_INTERRUPT, L"1");               
    std::string reply = LlmChat(line);
    if (!reply.empty()) {
        bool lookTurned = false;
        std::string seePend;                   
        bool acted = false;
        
        auto FollowTurns = [&]() {
            for (int follow = 0; follow < 6 && (lookTurned || !seePend.empty()); ++follow) {
                std::string feed;
                if (!seePend.empty()) {
                    feed = "（你伸手摸进了那个窗口，它内部的元素清单如下，每行 [元素id] 类型 \"名字\" (可做动作)。"
                           "继续你的回应：向用户描述里面有什么，或用 UIA 动作行操作）\n" + seePend;
                    seePend.clear();
                } else {
                    feed = "（你完成了一次转头，当前视野已更新：窗口/桌面清单以及【周围的小人/兄弟】里的"
                           "「当前朝向 xxx：可见/视野外」标注都已刷新；请按新朝向重新判断，继续你的回应）";
                }
                reply = LlmChat(feed);
                if (reply.empty()) break;
                g_lastQueued = false;
                DispatchLlm(reply, lookTurned, display, seePend);
                acted = acted || g_lastQueued;
            }
        };
        g_lastQueued = false;
        g_lastUia = false;
        DispatchLlm(reply, lookTurned, display, seePend);
        acted = g_lastQueued;
        FollowTurns();
        
        for (int step = 0; acted && AgentMode() && step < 10; ++step) {
            if (!WaitPetIdle()) {
                IpcStr(IPC_SAY, L"（执行超时啦，任务先停在这）");
                display(Kind::Info, "（执行超时，任务先停在这）");
                break;
            }
            std::string feed = "（上一步已执行完。任务还有后续步骤就继续输出动作行；全部完成只回 TASK_DONE）";
            if (g_lastUia) {                           
                g_lastUia = false;
                std::string res = QueryUiaResult();
                if (!res.empty() && res != "OK")
                    feed = "（上一步 UIA 动作失败：" + res +
                           "\n对照上面的清单修正元素 id 或动作后重发 UIA 行；清单不对就重新 SEE 一遍）";
            }
            reply = LlmChat(feed);
            if (reply.empty()) break;
            bool doneMark = reply.find("TASK_DONE") != std::string::npos;
            g_lastQueued = false;
            g_lastUia = false;
            DispatchLlm(reply, lookTurned, display, seePend);
            FollowTurns();
            if (doneMark && !g_lastQueued) break;
            acted = g_lastQueued;
        }
        return;
    }

    bool sentSay = false;
    if (RuleParse(t, sentSay)) return;
    IpcStr(IPC_SAY, Pick(kHello));
    display(Kind::Info, (std::string("（") +
             (llm::HaveKey() ? "LLM 调用失败: " + llm::LastError() : std::string("LLM 未配置")) +
             "，随机回应了）").c_str());
}

}
