





#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <string>
#include <cstring>
#include <atomic>
#include <memory>
#include <vector>
#include <algorithm>
#include <initializer_list>
#include "ipc.h"
#include "chatcore.h"
#include "petcfg.h"

static HINSTANCE g_hInst = nullptr;
static int       g_selPet = 1;         
static int       g_manualPet = 0;      
static void ReloadPetUi(HWND hwnd);    
static bool SetTextIfChanged(HWND h, const wchar_t* s);   
static std::wstring PetDisplayName(int pet);              
static std::wstring PetLabel(int pet);                    
static HWND      g_self = nullptr;     
static HFONT     g_font = nullptr;     
static HFONT     g_fontSmall = nullptr;
static HFONT     g_fontH1 = nullptr;   
static HFONT     g_fontBold = nullptr; 
static const int SIDE_W = 190;         
static HBRUSH    g_bgBrush = nullptr;  
static int       g_hoverId = 0;        
static bool      g_aiReady = false;    
static HWND      g_wiz = nullptr;      
static void OpenWizard(HWND owner, int petId);   
static bool IsFirstRunSetup();                    


static int g_tab = 4;
static int g_hoverTab = -1;            
struct TabDef { RECT r; const wchar_t* name; };
static TabDef g_tabs[8] = {
    { { 206, 8, 272, 38 }, L"总览" },
    { { 272, 8, 338, 38 }, L"宠物" },
    { { 338, 8, 404, 38 }, L"操控" },
    { { 404, 8, 470, 38 }, L"AI 配置" },
    { { 470, 8, 536, 38 }, L"对话" },
    { { 536, 8, 602, 38 }, L"调试" },
    { { 602, 8, 684, 38 }, L"宠物状态" },
    { { 684, 8, 766, 38 }, L"营地" },
};

static HWND g_tabRoot = nullptr;   
static BOOL CALLBACK TabEnumProc(HWND h, LPARAM lp) {
    if (GetParent(h) != g_tabRoot) return TRUE;   
    LONG_PTR pg = GetWindowLongPtrW(h, GWLP_USERDATA);
    if (pg >= 0 && pg <= 7) {
        bool show = ((int)lp == (int)pg);
        bool vis = (GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE) != 0;
        if (vis != show) {
            ShowWindow(h, show ? SW_SHOW : SW_HIDE);
            
            if (show) InvalidateRect(h, nullptr, TRUE);
        }
    }
    return TRUE;
}



static int g_lang = 0;                  
static void ApplyLanguage(HWND hwnd);   
static const wchar_t* L3(const wchar_t* zh, const wchar_t* en, const wchar_t* jp) {
    return g_lang == 1 ? en : (g_lang == 2 ? jp : zh);
}
struct TrItem { const wchar_t* zh; const wchar_t* en; const wchar_t* jp; };
static const TrItem kTr[] = {
    
    { L"总览", L"Overview", L"概要" }, { L"宠物", L"Pet", L"ペット" }, { L"操控", L"Controls", L"操作" },
    { L"AI 配置", L"AI", L"AI 設定" }, { L"对话", L"Chat", L"チャット" }, { L"调试", L"Debug", L"デバッグ" },
    { L"宠物状态", L"Pet Status", L"ペット状態" },
    { L"营地", L"Camp", L"キャンプ" },
    { L"营地 · 玩家模式 / 需求看板", L"Camp · Player Mode / Needs", L"キャンプ · プレイヤーモード / 必要物資" },
    { L"进入玩家模式", L"Enter Player Mode", L"プレイヤーモード開始" },
    { L"退出玩家模式", L"Exit Player Mode", L"プレイヤーモード終了" },
    
    { L"运行状态", L"Status", L"実行状態" },
    { L"Pet 连接", L"Pet Link", L"Pet 接続" },
    { L"游戏资源", L"Game Assets", L"ゲーム資産" },
    { L"界面语言", L"Language", L"表示言語" },
    { L"选择 .minecraft 目录", L"Choose .minecraft Folder", L".minecraft フォルダーを選択" },
    { L"当前选中宠物", L"Selected Pet", L"選択中のペット" },
    { L"配置向导", L"Setup Wizard", L"セットアップガイド" },
    { L"打开配置文件夹", L"Open Config Folder", L"設定フォルダーを開く" },
    { L"打开聊天目录", L"Open Chat Folder", L"チャットフォルダーを開く" },
    { L"新手引导 / 快速上手", L"Getting Started", L"はじめに" },
    
    { L"身份与皮肤", L"Identity & Skin", L"プロフィールとスキン" },
    { L"Minecraft 正版 ID / 显示名", L"Minecraft ID / Display Name", L"Minecraft ID / 表示名" },
    { L"应用", L"Apply", L"適用" },
    { L"披风", L"Cape", L"マント" },
    { L"Cape", L"Cape", L"マント" },
    { L"名牌大小", L"Name Tag Size", L"ネームタグの大きさ" },
    { L"名牌缩放", L"Name Tag Scale", L"ネームタグ倍率" },
    { L"Reset", L"Reset", L"リセット" },
    { L"独立配置位置", L"Per-Pet Config Location", L"個別設定の場所" },
    
    { L"手动操控（全局互斥）", L"Manual Control (Exclusive)", L"手動操作（排他）" },
    { L"Manual Mode", L"Manual Mode", L"手動モード" },
    { L"交互与碰撞", L"Interaction & Collision", L"操作と当たり判定" },
    { L"Hitbox", L"Hitbox", L"ヒットボックス" },
    { L"Cursor Grab", L"Cursor Grab", L"カーソルで掴む" },
    { L"Pin On Top", L"Pin On Top", L"常に最前面" },
    { L"Global R-Click", L"Global R-Click", L"グローバル右クリック" },
    { L"视图与渲染", L"View & Rendering", L"表示とレンダリング" },
    { L"World View", L"World View", L"ワールド表示" },
    { L"Textured View", L"Textured View", L"テクスチャ表示" },
    { L"第一人称相机", L"First-Person Cam", L"一人称カメラ" },
    { L"会话存档（退出时保存全部状态）", L"Session Save (all state on exit)", L"セッション保存（終了時に全状態を保存）" },
    { L"退出时保存状态", L"Save State on Exit", L"終了時に状態を保存" },
    { L"立即保存", L"Save Now", L"今すぐ保存" },
    { L"读取存档", L"Load Save", L"読込" },
    { L"控件透视", L"Control Overlay", L"コントロール透視" },
    { L"渲染帧率限制", L"FPS Limit", L"フレームレート制限" },
    { L"MC 消息栏", L"MC Chat Bar", L"MC チャットバー" },
    
    { L"AI 自主模式（当前选中宠物）", L"Autonomous AI (Selected Pet)", L"自律 AI（選択中のペット）" },
    { L"AI Mode", L"AI Mode", L"AI モード" },
    { L"思考间隔", L"Think Interval", L"思考間隔" },
    { L"模型与连接（每只宠物独立）", L"Model & Connection (Per Pet)", L"モデルと接続（ペットごと）" },
    { L"模型", L"Model", L"モデル" },
    { L"显示 API Key", L"Show API Key", L"API キーを表示" },
    { L"API Key", L"API Key", L"API キー" },
    { L"Base URL", L"Base URL", L"ベース URL" },
    { L"保存 Key / URL", L"Save Key / URL", L"キー / URL を保存" },
    { L"填入 DeepSeek 默认", L"Fill DeepSeek Defaults", L"DeepSeek 推奨値を入力" },
    { L"获取 API Key（网页）", L"Get API Key (Web)", L"API キーを取得（Web）" },
    { L"同步到所有宠物", L"Sync to All Pets", L"全ペットへ同期" },
    { L"对话行为与记忆", L"Chat Behavior & Memory", L"会話設定と記憶" },
    { L"思考模式（更聪明，较慢）", L"Thinking Mode (smarter, slower)", L"思考モード（高精度、低速）" },
    { L"高级模式（分步执行任务）", L"Advanced Mode (multi-step)", L"アドバンスモード（段階実行）" },
    { L"人设文件", L"Persona File", L"ペルソナファイル" },
    { L"记忆文件", L"Memory File", L"記憶ファイル" },
    { L"清空记忆", L"Clear Memory", L"記憶を消去" },
    
    { L"对话（单聊各自独立窗口；群组模式广播给所有在场宠物）", L"Chat (separate window per pet; group mode broadcasts to all online pets)", L"チャット（ペットごとに個別ウィンドウ。グループモードで全員へ送信）" },
    { L"新会话", L"New Session", L"新しい会話" },
    { L"群组模式", L"Group Mode", L"グループモード" },
    { L"发送", L"Send", L"送信" },
    { L"调试信息（pet 运行时指标）", L"Debug Info (pet runtime metrics)", L"デバッグ情報（pet 実行時指標）" },
    { L"调试信息", L"Debug Info", L"デバッグ情報" },
    { L"更新频率", L"Refresh Rate", L"更新頻度" },
    { L"复制日志", L"Copy Log", L"ログをコピー" },
    
    { L"宠物状态（全部小人的实时信息）", L"Pet Status (live info for all pets)", L"ペット状態（全ペットのリアルタイム情報）" },
    { L"复制状态", L"Copy Status", L"状態をコピー" },
    
    { L"基本状态", L"Basic", L"基本状態" },
    { L"位置与动作", L"Position & Action", L"位置と動作" },
    { L"物品与手持", L"Item & Hand", L"アイテムと手持ち" },
    { L"社交状态", L"Social", L"社交状態" },
    { L"名称", L"Name", L"名前" },
    { L"在线", L"Online", L"オンライン" },
    { L"AI 模式", L"AI Mode", L"AI モード" },
    { L"思考中", L"Thinking", L"思考中" },
    { L"手动接管", L"Manual", L"手動操作" },
    { L"背包", L"Inventory", L"インベントリ" },
    { L"姿态", L"Posture", L"姿勢" },
    { L"模式", L"Mode", L"モード" },
    { L"坐标", L"Cell", L"座標" },
    { L"层", L"Layer", L"レイヤー" },
    { L"朝向", L"Facing", L"向き" },
    { L"深度", L"Depth", L"深度" },
    { L"屏幕", L"Screen", L"画面" },
    { L"运动", L"Motion", L"運動" },
    { L"动作", L"Goal", L"動作" },
    { L"台词", L"Speech", L"セリフ" },
    { L"主手", L"Main Hand", L"メインハンド" },
    { L"背包格", L"Slots", L"スロット" },
    { L"游戏模式", L"Game Mode", L"ゲームモード" },
    { L"生命与饱食", L"Health & Hunger", L"体力と満腹度" },
    { L"切换游戏模式", L"Toggle Game Mode", L"ゲームモード切替" },
    { L"全部切换游戏模式", L"Toggle All Game Modes", L"全員ゲームモード切替" },
    { L"没有在线的小人可切换", L"No online pets to toggle", L"切替可能なオンラインのペットはいません" },
    { L"已请求全部切换为生存模式", L"Requested Survival mode for all pets", L"全員をサバイバルモードへの切替を要求しました" },
    { L"已请求全部切换为创造模式", L"Requested Creative mode for all pets", L"全員をクリエイティブモードへの切替を要求しました" },
    { L"当前选中宠物：创造 ↔ 生存。切换后真实材料/生命/饱食生效。", L"Selected pet: Creative ↔ Survival. Real materials/health/hunger apply after switching.", L"選択ペット：クリエイティブ ↔ サバイバル。切替後は素材・体力・満腹度が有効になります。" },
    { L"鼠标持有", L"Cursor Item", L"カーソル所持" },
    { L"社交需求", L"Social Need", L"社交欲求" },
    { L"主动冷却", L"Init CD", L"自発 CD" },
    { L"回复冷却", L"Reply CD", L"返信 CD" },
    { L"事件冷却", L"Event CD", L"イベント CD" },
    { L"注视", L"Gaze", L"注視" },
    { L"关系", L"Relations", L"関係" },
    { L"社交配置", L"[social] Config", L"[social] 設定" },
    { L"来自 pet 的实时状态快照：位置/动作/手持/社交/关系/AI 模式；只读，每 500 毫秒刷新。", L"Live snapshot from pet: position/action/hand/social/relations/AI mode; read-only, refresh 500 ms.", L"pet のリアルタイム状態：位置/動作/手持ち/社交/関係/AI モード。読み取り専用、500 ミリ秒更新。" },
    
    { L"宠物列表", L"Pets", L"ペット一覧" },
    { L"+ 召唤宠物", L"+ Summon Pet", L"+ ペットを召喚" },
    { L"收回选中宠物", L"Recall Selected", L"選択したペットを収納" },
    { L"WinCraft Control", L"WinCraft Control", L"WinCraft Control" },
    { L"Quit Pet", L"Quit Pet", L"Pet を終了" },
    
    { L"下一步", L"Next", L"次へ" },
    { L"上一步", L"Back", L"戻る" },
    { L"跳过向导", L"Skip", L"スキップ" },
    { L"完成并进入", L"Finish", L"完了して開始" },
    { L"自动检测（%APPDATA%\\.minecraft）", L"Auto-detect (%APPDATA%\\.minecraft)", L"自動検出（%APPDATA%\\.minecraft）" },
    { L"选择文件夹…", L"Choose Folder...", L"フォルダーを選択…" },
    { L"API Key（sk-...）", L"API Key (sk-...)", L"API キー（sk-...）" },
    { L"填入 DeepSeek 推荐配置", L"Fill DeepSeek Defaults", L"DeepSeek 推奨設定を入力" },
    { L"打开网页获取 API Key", L"Get API Key (Web)", L"Web で API キーを取得" },
    { L"同时应用到 1~4 号所有宠物（各自名字 / 人设 / 记忆 / 历史不变）", L"Apply to all pets 1-4 (names, personas, memory, history unchanged)", L"1~4 の全ペットに適用（名前、ペルソナ、記憶、履歴は維持）" },
    { L"完成后自动启动 pet.exe（若尚未连接）；已连接但未运行且资源就绪则 Start", L"Auto-start pet.exe after finishing (if not connected)", L"完了後に pet.exe を自動起動（未接続時）" },
    { L"完成后切换到「对话」页", L"Switch to Chat page after finishing", L"完了後に「チャット」へ切り替え" },
};
static const wchar_t* TrStatic(const wchar_t* zh) {
    if (!zh || !*zh) return zh;
    
    if (wcsncmp(zh, L"① 选好 .minecraft", 8) == 0)
        return L3(zh, L"① Select .minecraft: choose the official Minecraft 26.1 .minecraft folder above (read-only: versions\\26.1 + assets).\r\n"
                     L"② Configure AI: click Setup Wizard or open the AI page and fill API Key / Base URL / Model. Each pet has its own config, persona, memory, inventory and chat history under pets\\1~4\\.\r\n"
                     L"③ Start: click Launch / Start Pet; chat in the Chat page, or tune appearance/behavior in Pet/Controls. Offline edits apply on next connection/start; use AI → Sync to All Pets to fill keys at once.",
                  L"① .minecraft の選択：上のボタンで正規版 Minecraft 26.1 の .minecraft を選択（読み取り専用）。\r\n"
                     L"② AI 設定：「セットアップガイド」または AI ページで API キー / ベース URL / モデルを入力。設定、ペルソナ、記憶、アイテム、履歴は pets\\1~4\\ に個別保存されます。\r\n"
                     L"③ 開始：Launch / Start Pet で起動し、チャットページで会話。オフライン変更は次回接続/起動時に反映。AI 設定は「全ペットへ同期」で一括入力できます。");
    if (wcsncmp(zh, L"填写正版 Minecraft ID", 8) == 0)
        return L3(zh, L"Enter an official Minecraft ID (e.g. Notch) to fetch its skin; display name is used for the name tag and chat.",
                  L"正規の Minecraft ID（例: Notch）を入力するとスキンを取得します。表示名はネームタグと会話に使われます。");
    if (wcsncmp(zh, L"每只宠物独立保存名字", 8) == 0)
        return L3(zh, L"Each pet stores its own name / skin: online rename applies immediately, offline edits apply next launch.",
                  L"名前 / スキンはペットごとに保存。オンライン変更は即時反映、オフライン変更は次回起動時に反映されます。");
    if (wcsncmp(zh, L"Cape：", 5) == 0)
        return L3(zh, L"Cape: show/hide cape; Mojang: official cape fetched by ID; OptiFine: local OptiFine cape. Saved per pet.",
                  L"マント：表示切替。Mojang：ID から公式マントを取得。OptiFine：ローカルの OptiFine マント。ペットごとに保存。");
    if (wcsncmp(zh, L"拖动实时调整头顶名字牌缩放", 8) == 0)
        return L3(zh, L"Drag to adjust name tag scale (0.5x–4.0x); Reset restores 1.0x. Offline edits apply next launch.",
                  L"ドラッグでネームタグ倍率を調整（0.5x–4.0x）。Reset で 1.0x に戻します。オフライン変更は次回起動時に反映。");
    if (wcsncmp(zh, L"同一时间只允许一只宠物", 8) == 0)
        return L3(zh, L"Only one pet can receive keyboard/mouse control at a time. Enabling it for this pet automatically releases all others to AI / idle.",
                  L"キーボードとマウス操作を受けられるペットは同時に1匹のみ。有効にすると他のペットは自動的に操作解除され AI / 待機に戻ります。");
    if (wcsncmp(zh, L"操控键：", 4) == 0)
        return L3(zh, L"Keys: WASD move, Space jump, Shift sneak, 1-9 / wheel hotbar, E inventory, LMB mine/place, RMB interact.",
                  L"操作：WASD 移動、Space ジャンプ、Shift スニーク、1-9 / ホイール ホットバー、E インベントリ、左クリック 採掘/設置、右クリック 操作。");
    if (wcsncmp(zh, L"Hitbox：", 6) == 0)
        return L3(zh, L"Hitbox: show collision boxes; Cursor Grab: drag pets with mouse; Pin On Top: always on top; Global R-Click: right-click interaction. Saved per pet.",
                  L"Hitbox：当たり判定を表示。Cursor Grab：マウスでペットをドラッグ可能。Pin On Top：常に最前面。Global R-Click：右クリックで遠隔操作。ペットごとに保存。");
    if (wcsncmp(zh, L"World View：", 8) == 0)
        return L3(zh, L"World View: open standalone world preview; Textured View: real textures in preview; Control Overlay: show desktop control borders for automation.",
                  L"World View：独立したワールドプレビューを開く。Textured View：プレビューに実テクスチャを使用。Control Overlay：自動化用にデスクトップコントロール枠を表示。");
    if (wcsncmp(zh, L"MC 消息栏：", 6) == 0)
        return L3(zh, L"MC Chat Bar: Minecraft-style messages at the bottom-left ground line (above the taskbar): pet join/leave and chat lines; toggle takes effect immediately.",
                  L"MC チャットバー：画面左下の地面ライン（タスクバー上）に Minecraft 風の参加/退出・チャット行を表示。切替は即時反映。");
    if (wcsncmp(zh, L"营地：", 3) == 0)
        return L3(zh, L"Camp: deliver supplies through real chests in the world. Click \u201cEnter Player Mode\u201d (independent from pet control): LMB places the block selected in the palette (Shift+LMB places in foreground), RMB on a chest opens it, RMB elsewhere breaks a block (Shift+RMB force-breaks a chest), Esc closes the chest / exits. Pick items from the creative palette and click chest slots to deposit them. AI-mode Survival pets still chop/mine/craft/smelt/eat/sleep, and withdraw what they need from world chests.",
                  L"キャンプ：物資は世界中のチェストで受け渡します。「プレイヤーモード開始」を押すと（ペット操作とは独立）：左クリックでパレット選択ブロックを設置（Shift+左クリックで前景）、チェストを右クリックで開き、それ以外を右クリックで破壊（Shift+右クリックでチェスト強制破壊）、Esc でチェストを閉じる／終了。クリエイティブパレットからアイテムを取り、チェストのスロットをクリックして投入します。AI モード + サバイバルのペットは実際に伐採・採掘・クラフト・製錬・食事・睡眠し、必要な物資を世界のチェストから取り出します。");
    if (wcsncmp(zh, L"箱子内容随会话存档保存", 8) == 0)
        return L3(zh, L"Chest contents are saved with the session snapshot (session.sav); the player panel never takes over pet control.",
                  L"チェストの中身はセッションスナップショット（session.sav）と一緒に保存されます。プレイヤーパネルはペット操作を奪いません。");
    if (wcsncmp(zh, L"第一人称相机：", 7) == 0)
        return L3(zh, L"First-Person Cam: view the world through the selected pet's eyes; switching pets on the left switches the camera (press V in the view window to toggle).",
                  L"一人称カメラ：選択中のペットの目線で世界を見る。左でペットを切り替えるとカメラも追従（ビューウィンドウで V キーでも切替）。");
    if (wcsncmp(zh, L"帧率：", 3) == 0)
        return L3(zh, L"FPS: VSync is smoothest; 30/60 saves power; Unlimited uses more power. Offline edits apply next launch.",
                  L"FPS：垂直同期が最も滑らか。30/60 は省電力。無制限は消費電力増。オフライン変更は次回起動時に反映。");
    if (wcsncmp(zh, L"AI 自主思考", 6) == 0)
        return L3(zh, L"Autonomous AI think/act interval (10-120 s). Per pet; turn AI Mode off for idle roaming only.",
                  L"AI 自律思考 / 行動の間隔（10-120 秒）。ペットごとに独立。AI Mode をオフにすると待機のみ。");
    if (wcsncmp(zh, L"人设（persona.txt）", 6) == 0)
        return L3(zh, L"Persona / memory / history live in pets\\<id>\\chat\\ and are independent per pet.",
                  L"ペルソナ / 記憶 / 履歴は pets\\<id>\\chat\\ に保存され、ペットごとに独立しています。");
    if (wcsncmp(zh, L"Enter 发送", 7) == 0)
        return L3(zh, L"Enter to send; chat affects only the selected pet, each has its own history. Group mode replies per pet persona/history.",
                  L"Enter で送信。チャットは選択中のペットのみに影響し、履歴も個別です。グループモードでは各ペットが自分のペルソナ / 履歴で返答します。");
    if (wcsncmp(zh, L"调试信息来自", 6) == 0)
        return L3(zh, L"Runtime metrics from pet (read-only); copy and share to report issues.",
                  L"pet の実行時指標（読み取り専用）。問題報告時にコピーして共有できます。");
    if (wcsncmp(zh, L"点击卡片切换当前宠物", 8) == 0)
        return L3(zh, L"Click a card to switch pet:\r\n▪ Pet/Controls/AI: selected pet\r\n▪ Chat: pet's own window\r\n▪ Pet 1 cannot be recalled\r\n▪ Each pet: own avatar, name, config, history",
                  L"カードでペットを切替：\r\n▪ ペット/操作/AI は選択中の設定\r\n▪ チャットは専用ウィンドウ\r\n▪ 1 号ペットは収納不可\r\n▪ 各自のアバター、名前、設定、履歴");
    
    if (wcsncmp(zh, L"WinCraft Control 配置保存在", 16) == 0)
        return L3(zh, L"Config: %APPDATA%\\WinCraft\\pets\\<id>\\config.ini",
                  L"設定保存先：%APPDATA%\\WinCraft\\pets\\<id>\\config.ini");
    if (wcsncmp(zh, L"欢迎使用 WinCraft 桌面宠物", 8) == 0)
        return L3(zh, L"Welcome to WinCraft Desktop Pets!\r\n\r\nThree quick steps to get started:\r\n\r\n① Game assets: select the official Minecraft 26.1 .minecraft folder (read-only).\r\n② AI chat: enter API Key / Base URL / Model (DeepSeek by default; can sync to all pets 1-4 at once).\r\n③ Launch & play: pet.exe stands on the taskbar; chat or give commands from this panel or petchat.\r\n\r\nEach pet has its own config, persona, memory, inventory and chat history under\r\n%APPDATA%\\WinCraft\\pets\\1~4\\. Everything can be changed later in this panel.",
                  L"WinCraft デスクトップペットへようこそ！\r\n\r\n3 ステップで準備完了：\r\n\r\n① Minecraft リソース：正規版 26.1 の .minecraft フォルダーを選択（読み取り専用）。\r\n② AI チャット：API キー / ベース URL / モデルを入力（既定は DeepSeek、1~4 号へ一括同期可）。\r\n③ 起動して遊ぶ：pet.exe がタスクバーに常駐し、パネルや petchat から会話や指示ができます。\r\n\r\n設定、ペルソナ、記憶、アイテム、履歴は %APPDATA%\\WinCraft\\pets\\1~4\\ に個別保存。すべて後から変更可能です。");
    if (wcsncmp(zh, L"请选择正版 Minecraft 26.1", 8) == 0)
        return L3(zh, L"Select the official Minecraft 26.1 .minecraft root folder.\r\nOnly versions\\26.1\\26.1.jar and assets (textures, fonts, sounds) are read; nothing is modified or uploaded.",
                  L"正規版 Minecraft 26.1 の .minecraft ルートフォルダーを選択してください。\r\nversions\\26.1\\26.1.jar と assets（テクスチャ、フォント、音）のみ読み取り、変更や送信は行いません。");
    if (wcsncmp(zh, L"说明：如果暂时没有正版客户端", 8) == 0)
        return L3(zh, L"Note: if you don't have the official client yet, skip this step and choose it later in Overview.\r\nWithout valid assets pet.exe shows Not ready; it starts loading automatically after you choose the folder.",
                  L"注意：正規クライアント未導入でもこの手順をスキップし、後で「概要」から選択できます。\r\nリソースがないと pet.exe は Not ready と表示し、フォルダー選択後に自動で読み込みます。");
    if (wcsncmp(zh, L"推荐使用 DeepSeek", 8) == 0)
        return L3(zh, L"Recommended: Base URL https://api.deepseek.com, model deepseek-flash.\r\nCreate an API Key at platform.deepseek.com. You can also skip and fill it later in the AI page.\r\nThe key is stored locally in %APPDATA%\\WinCraft\\pets\\N\\config.ini.",
                  L"推奨：Base URL https://api.deepseek.com、モデル deepseek-flash。\r\nAPI キーは platform.deepseek.com で作成。スキップして後から AI ページで入力も可能です。\r\nキーは %APPDATA%\\WinCraft\\pets\\N\\config.ini にローカル保存されます。");
    if (wcsncmp(zh, L"所有设置随时都能", 8) == 0)
        return L3(zh, L"All settings can be changed anytime in this panel; reopen this wizard from Overview → Setup Wizard.",
                  L"設定はこのパネルでいつでも変更可能。「概要 → セットアップガイド」から再表示できます。");
    for (const auto& t : kTr)
        if (wcscmp(zh, t.zh) == 0) return g_lang == 1 ? t.en : (g_lang == 2 ? t.jp : t.zh);
    return zh;
}
static std::vector<std::pair<HWND, std::wstring>> g_i18n;
static void RegI18n(HWND h, const wchar_t* zh) {
    if (!h || !zh || !*zh) return;
    for (auto& e : g_i18n) {   
        if (e.first == h) {
            e.second = zh;
            if (g_lang != 0) SetWindowTextW(h, TrStatic(zh));
            return;
        }
    }
    g_i18n.push_back({ h, zh });
    if (g_lang != 0) SetWindowTextW(h, TrStatic(zh));
}
static void ApplyI18nRegistry() {
    for (auto& e : g_i18n) {
        if (!IsWindow(e.first)) continue;
        SetWindowTextW(e.first, TrStatic(e.second.c_str()));
    }
}
static const wchar_t* kTabZh[8] = { L"总览", L"宠物", L"操控", L"AI 配置", L"对话", L"调试", L"宠物状态", L"营地" };
static void RefreshTabNames() {   
    for (int i = 0; i < 8; ++i) g_tabs[i].name = TrStatic(kTabZh[i]);
}
static void LoadLang() {
    char buf[16]{};
    GetPrivateProfileStringA("pet", "lang", "zh", buf, 16, petcfg::SettingsPathA().c_str());
    if (!_stricmp(buf, "en")) g_lang = 1;
    else if (!_stricmp(buf, "jp") || !_stricmp(buf, "ja")) g_lang = 2;
    else g_lang = 0;
    RefreshTabNames();
}

static void RebuildCombo(HWND root, int id, std::initializer_list<const wchar_t*> items) {
    HWND c = GetDlgItem(root, id);
    if (!c) return;
    int sel = (int)SendMessageW(c, CB_GETCURSEL, 0, 0);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    for (const wchar_t* s : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s);
    if (sel >= 0) SendMessageW(c, CB_SETCURSEL, (WPARAM)sel, 0);
}
static void RefreshComboTexts(HWND root) {
    if (!root) return;
    RebuildCombo(root, 2064, {
        L"30 FPS", L"60 FPS",
        L3(L"垂直同步", L"VSync", L"垂直同期"),
        L3(L"无限制（不建议）", L"Unlimited (not recommended)", L"無制限（非推奨）") });
    RebuildCombo(root, 2036, {
        L3(L"10 秒", L"10 s", L"10 秒"), L3(L"20 秒", L"20 s", L"20 秒"),
        L3(L"30 秒", L"30 s", L"30 秒"), L3(L"60 秒", L"60 s", L"60 秒"),
        L3(L"120 秒", L"120 s", L"120 秒") });
    RebuildCombo(root, 2062, {
        L3(L"250 毫秒", L"250 ms", L"250 ミリ秒"), L3(L"500 毫秒", L"500 ms", L"500 ミリ秒"),
        L3(L"1 秒", L"1 s", L"1 秒"), L3(L"2 秒", L"2 s", L"2 秒"),
        L3(L"5 秒", L"5 s", L"5 秒") });
}
static void SetTab(HWND hwnd, int t) {
    g_tab = t;
    g_tabRoot = hwnd;
    EnumChildWindows(hwnd, TabEnumProc, (LPARAM)t);
    
    if (IsWindowVisible(hwnd))
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
static bool      g_have = false;       
static IpcStatus g_st{};               
static bool      g_warnedStart = false;
static HWND g_chatLog = nullptr;       
static HWND g_chatEdit = nullptr;      




struct ChatSlot {
    std::wstring buf;            
    bool loaded = false;         
    bool busy = false;           
    bool resetPending = false;   
};
static ChatSlot g_chatState[petcfg::PET_MAX];

static bool     g_groupMode = false;       
static ChatSlot g_groupChat;               
static unsigned g_groupBusyMask = 0;       
static bool GroupAnyBusy();                
static std::wstring GroupMemberNums();     
static bool SlotBusy(int pet) {
    return pet >= 1 && pet <= petcfg::PET_MAX && g_chatState[pet - 1].busy;
}
static bool AnySlotBusy() {
    if (g_groupChat.busy) return true;
    for (int i = 0; i < petcfg::PET_MAX; ++i) if (g_chatState[i].busy) return true;
    return false;
}
static HFONT g_fontMsg = nullptr;      
static HFONT g_fontDbg = nullptr;      


static HWND FindPetIpc() {
    
    return FindWindowExW(nullptr, nullptr, L"PET_IPC", nullptr);
}
static bool IpcQuery() {
    
    HWND h = FindPetIpc();
    if (!h) { g_have = false; return false; }
    wchar_t buf[256]{};
    int n = GetWindowTextW(h, buf, 256);
    if (n < 5 || wcsncmp(buf, L"WC1|", 4) != 0) { g_have = false; return false; }
    
    
    wchar_t* p = buf + 4;
    long long v[24]{};
    static int s_fail = 0;                 
    for (int i = 0; i < 24; ++i) {         
        wchar_t* endp = nullptr;
        v[i] = wcstoll(p, &endp, 10);
        if (!endp || *endp != L'|') { if (++s_fail >= 2) g_have = false; return false; }
        p = endp + 1;
    }
    s_fail = 0;
    g_st.mcReady = v[0] != 0;  g_st.running = v[1] != 0;
    g_st.manual = v[2] != 0;   g_st.loadingMc = v[3] != 0;
    g_st.showCape = v[4] != 0; g_st.capeOF = v[5] != 0;
    g_st.showHitbox = v[6] != 0; g_st.grabEnabled = v[7] != 0;
    g_st.pinTop = v[8] != 0;   g_st.rbtnGlobal = v[9] != 0;
    g_st.tagScaleX10 = (unsigned long)v[10];
    g_st.fgBlocks = (unsigned long)v[11];
    g_st.bgBlocks = (unsigned long)v[12];
    g_st.mobs = (unsigned long)v[13];
    g_st.viewOn = v[14] != 0;
    g_st.viewTexOn = v[15] != 0;
    g_st.petX = (long)v[16];
    g_st.heading = (long)v[17];
    g_st.aiMode = (long)v[18];
    g_st.overlayOn = (unsigned long)(v[19] != 0);
    g_st.viewFpOn = (unsigned long)(v[20] != 0);
    g_st.viewPetId = (long)v[21];
    g_st.saveSessionOn = (unsigned long)(v[22] != 0);
    g_st.mcChatOn = (unsigned long)(v[23] != 0);
    lstrcpynW(g_st.name, p, 64);
    g_have = true;
    return true;
}
static DWORD EncPet(DWORD cmd) { return (cmd & 0xFFFFu) | ((DWORD)(g_selPet & 0xFFFF) << 16); }
static bool IpcSendPet(int pet, DWORD cmd, const void* data, DWORD cb) {
    HWND h = FindPetIpc();
    if (!h) return false;
    if (pet < 1) pet = 1;
    COPYDATASTRUCT cds{ (cmd & 0xFFFFu) | ((DWORD)(pet & 0xFFFF) << 16), cb, (void*)data };   
    
    DWORD_PTR ret = 0;
    return SendMessageTimeoutW(h, WM_COPYDATA, (WPARAM)g_self, (LPARAM)&cds,
                               SMTO_ABORTIFHUNG | SMTO_BLOCK, 4000, &ret) != 0 && ret != 0;
}
static bool IpcSend(DWORD cmd, const void* data, DWORD cb) {
    (void)EncPet(cmd);   
    return IpcSendPet(g_selPet, cmd, data, cb);
}
static bool IpcSendD(DWORD cmd, DWORD v) { return IpcSend(cmd, &v, 4); }
static bool IpcSendStr(DWORD cmd, const wchar_t* s) {
    return IpcSend(cmd, s, (DWORD)((lstrlenW(s) + 1) * sizeof(wchar_t)));
}
static bool IpcToggle(DWORD cmd, bool cur) { return IpcSendD(cmd, cur ? 0 : 1); }





static bool g_dbgOn = false;           
static int  g_dbgMs = 1000;            
static const int kDbgMsSel[5] = { 250, 500, 1000, 2000, 5000 };   





static void RequestDebug() {
    HWND txt = GetDlgItem(g_self, 2063);
    HWND h = FindWindowExW(nullptr, nullptr, L"PET_DBG", nullptr);
    if (!h) {
        SetTextIfChanged(txt, L3(L"等待 pet 运行…\r\n", L"Waiting for pet to run...\r\n", L"pet の起動を待機中…\r\n"));
        return;
    }
    static wchar_t s_dbgBuf[4096];
    int n = GetWindowTextW(h, s_dbgBuf, 4096);
    if (n <= 0) {
        SetTextIfChanged(txt, L3(L"等待 pet 采集…\r\n", L"Waiting for pet metrics...\r\n", L"pet の収集を待機中…\r\n"));
        return;
    }
    std::wstring text(s_dbgBuf, (size_t)n);   
    
    int curLen = GetWindowTextLengthW(txt);
    if (curLen == (int)text.size()) {
        std::wstring cur((size_t)curLen + 1, L'\0');
        GetWindowTextW(txt, cur.data(), curLen + 1);
        cur.resize((size_t)curLen);
        if (cur == text) return;
    }
    
    int first = (int)SendMessageW(txt, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(txt, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(txt, text.c_str());
    if (first > 0) SendMessageW(txt, EM_LINESCROLL, 0, first);
    SendMessageW(txt, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(txt, nullptr, FALSE);
}



struct PetStatusRec {
    bool ok = false;
    int id = 0;
    bool alive = false;
    std::wstring name;
    bool mainPet = false, cur = false, ai = false, think = false, manual = false, inv = false, autoHold = false;
    int col = 0, row = 0;
    float z = 0.0f;
    std::wstring layer, head;
    float x = 0, y = 0;
    bool onGround = true;
    float vx = 0, vy = 0;
    std::wstring posture = L"正常", goal = L"空闲";
    int queue = 0;
    std::wstring hand, carried;
    int slot = 0, handCnt = 0, invCnt = 0, carriedCnt = 0;
    float need = 0, needCd = 0, replyCd = 0, eventCd = 0;
    std::wstring gm;
    float hp = 20.0f, sat = 0.0f, sleepy = 0.0f;
    int food = 20;
    std::wstring gaze = L"无";
    int rel[5] = {};
    std::wstring relN[5];
    int en = 1, ap = 1, nd = 1, ev = 1, em = 1, depth = 2, range = 16;
    std::wstring say;
    float sayT = 0;
};
static PetStatusRec g_pstat[5];       
static bool   g_pstatHave = false;    
static std::wstring g_pstatTime;      

static std::wstring PsGetKv(const std::vector<std::pair<std::wstring, std::wstring>>& kv,
                            const wchar_t* key, const wchar_t* def = L"") {
    for (const auto& p : kv) if (p.first == key) return p.second;
    return def;
}
static int PsGetInt(const std::vector<std::pair<std::wstring, std::wstring>>& kv, const wchar_t* key, int def = 0) {
    std::wstring v = PsGetKv(kv, key);
    return v.empty() ? def : _wtoi(v.c_str());
}
static float PsGetFloat(const std::vector<std::pair<std::wstring, std::wstring>>& kv, const wchar_t* key, float def = 0.0f) {
    std::wstring v = PsGetKv(kv, key);
    return v.empty() ? def : (float)_wtof(v.c_str());
}
static bool PsGetFlag(const std::vector<std::pair<std::wstring, std::wstring>>& kv, const wchar_t* key) {
    return PsGetKv(kv, key) == L"1";
}

static void ParsePetStatus(const std::wstring& text) {
    for (int i = 0; i < 5; ++i) g_pstat[i] = PetStatusRec{};
    g_pstatTime.clear();
    g_pstatHave = false;
    bool anyPet = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t e = text.find(L'\n', pos);
        if (e == std::wstring::npos) e = text.size();
        std::wstring line = text.substr(pos, e - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        pos = (e >= text.size()) ? text.size() + 1 : e + 1;
        if (line.empty()) continue;
        std::vector<std::pair<std::wstring, std::wstring>> kv;
        std::wstring tag;
        bool first = true;
        size_t p0 = 0;
        while (p0 <= line.size()) {
            size_t p1 = line.find(L'|', p0);
            if (p1 == std::wstring::npos) p1 = line.size();
            std::wstring tok = line.substr(p0, p1 - p0);
            if (first) { tag = tok; first = false; }
            else {
                size_t eq = tok.find(L'=');
                if (eq != std::wstring::npos) kv.emplace_back(tok.substr(0, eq), tok.substr(eq + 1));
            }
            if (p1 >= line.size()) break;
            p0 = p1 + 1;
        }
        if (tag == L"PS1") {
            g_pstatTime = PsGetKv(kv, L"time");
            continue;
        }
        if (tag != L"P") continue;
        int id = PsGetInt(kv, L"id", 0);
        if (id < 1 || id > petcfg::PET_MAX) continue;
        PetStatusRec& r = g_pstat[id];
        r.ok = true;
        r.id = id;
        r.alive = PsGetFlag(kv, L"alive");
        r.name = PsGetKv(kv, L"name");
        r.mainPet = PsGetFlag(kv, L"main");
        r.cur = PsGetFlag(kv, L"cur");
        r.ai = PsGetFlag(kv, L"ai");
        r.think = PsGetFlag(kv, L"think");
        r.manual = PsGetFlag(kv, L"manual");
        r.inv = PsGetFlag(kv, L"inv");
        r.autoHold = PsGetFlag(kv, L"autohold");
        r.col = PsGetInt(kv, L"col");
        r.row = PsGetInt(kv, L"row");
        r.z = PsGetFloat(kv, L"z");
        r.layer = PsGetKv(kv, L"layer");
        r.head = PsGetKv(kv, L"head");
        r.x = PsGetFloat(kv, L"x");
        r.y = PsGetFloat(kv, L"y");
        r.onGround = PsGetFlag(kv, L"onGround");
        r.vx = PsGetFloat(kv, L"vx");
        r.vy = PsGetFloat(kv, L"vy");
        if (!r.alive) continue;
        r.posture = PsGetKv(kv, L"posture", L"正常");
        r.goal = PsGetKv(kv, L"goal", L"空闲");
        r.queue = PsGetInt(kv, L"queue");
        r.hand = PsGetKv(kv, L"hand");
        r.slot = PsGetInt(kv, L"slot");
        r.handCnt = PsGetInt(kv, L"handCnt");
        r.invCnt = PsGetInt(kv, L"invCnt");
        r.carried = PsGetKv(kv, L"carried");
        r.carriedCnt = PsGetInt(kv, L"carriedCnt");
        r.gm = PsGetKv(kv, L"gm", L"creative");
        r.hp = PsGetFloat(kv, L"hp", 20.0f);
        r.food = PsGetInt(kv, L"food", 20);
        r.sat = PsGetFloat(kv, L"sat", 0.0f);
        r.sleepy = PsGetFloat(kv, L"sleep", 0.0f);
        r.need = PsGetFloat(kv, L"need");
        r.needCd = PsGetFloat(kv, L"needCd");
        r.replyCd = PsGetFloat(kv, L"replyCd");
        r.eventCd = PsGetFloat(kv, L"eventCd");
        r.gaze = PsGetKv(kv, L"gaze", L"无");
        for (int k = 2; k <= 4; ++k) {
            wchar_t kc[16], kn[16];
            swprintf_s(kc, L"rel%d", k);
            swprintf_s(kn, L"rel%dn", k);
            r.rel[k] = PsGetInt(kv, kc);
            r.relN[k] = PsGetKv(kv, kn, L"陌生");
        }
        r.en = PsGetInt(kv, L"en", 1);
        r.ap = PsGetInt(kv, L"ap", 1);
        r.nd = PsGetInt(kv, L"nd", 1);
        r.ev = PsGetInt(kv, L"ev", 1);
        r.em = PsGetInt(kv, L"em", 1);
        r.depth = PsGetInt(kv, L"depth", 2);
        r.range = PsGetInt(kv, L"range", 16);
        r.say = PsGetKv(kv, L"say");
        r.sayT = PsGetFloat(kv, L"sayT");
        anyPet = true;
    }
    g_pstatHave = anyPet;
}


static COLORREF StatValueColor(int id) {
    const int pet = g_selPet;
    const PetStatusRec& r = (pet >= 1 && pet <= petcfg::PET_MAX) ? g_pstat[pet] : PetStatusRec{};
    const bool online = g_pstatHave && r.ok && r.alive;
    const COLORREF dark = RGB(31, 41, 55), gray = RGB(107, 114, 128), green = RGB(22, 163, 74),
                   red = RGB(220, 38, 38), orange = RGB(217, 119, 6), blue = RGB(37, 99, 235);
    if (id >= 2160 && id <= 2163) return dark;          
    if (id == 2146) return RGB(156, 163, 175);          
    if ((id < 2120 || id > 2145) && id != 2147 && id != 2148) return gray;   
    if (!online) return id == 2121 ? red : gray;
    switch (id) {
    case 2121: return green;                            
    case 2122: return r.ai ? green : gray;              
    case 2123: return r.think ? orange : gray;          
    case 2124: return r.manual ? orange : gray;         
    case 2125: return r.inv ? blue : gray;              
    case 2126: return r.posture == L"正常" ? dark : orange;
    case 2127: return r.autoHold ? blue : gray;
    case 2139: return r.need >= 70.0f ? orange : (r.need >= 40.0f ? blue : dark);
    case 2147: return r.gm == L"survival" ? orange : blue;   
    case 2148: return r.hp <= 6.0f ? red : (r.food <= 6 || r.sleepy >= 70.0f ? orange : dark);
    default: return dark;
    }
}

static void StatSetText(int id, const std::wstring& s) {
    HWND c = GetDlgItem(g_self, id);
    if (!c) return;
    SetTextIfChanged(c, s.c_str());
    InvalidateRect(c, nullptr, FALSE);
}
static void UpdateStatusCards() {
    if (!g_self) return;
    const int pet = g_selPet;
    const PetStatusRec& r = (pet >= 1 && pet <= petcfg::PET_MAX) ? g_pstat[pet] : PetStatusRec{};
    const bool online = g_pstatHave && r.ok && r.alive;
    wchar_t b[320];
    
    std::wstring nm = online ? r.name : PetLabel(pet);
    if (nm.empty()) nm = L"#" + std::to_wstring(pet);
    if (online) swprintf_s(b, L"%ls（%d 号%s）", nm.c_str(), pet, r.mainPet ? L"·主" : L"");
    else swprintf_s(b, L"%ls（%d 号）", nm.c_str(), pet);
    StatSetText(2120, b);
    StatSetText(2121, online ? L3(L"在线", L"Online", L"オンライン") : L3(L"离线", L"Offline", L"オフライン"));
    if (!online) {
        for (int id = 2122; id <= 2145; ++id) StatSetText(id, L"—");
        StatSetText(2147, L"—");
        StatSetText(2148, L"—");
        if (!g_pstatHave)
            StatSetText(2146, L3(L"等待 pet 运行…（请先启动宠物）", L"Waiting for pet... (launch it first)",
                                  L"pet の起動を待機中…"));
        else
            StatSetText(2146, L3(L"该槽位未召唤（离线）；点击左侧其他在线小人查看其状态",
                                  L"Slot offline (not summoned). Click an online pet on the left.",
                                  L"この枠はオフライン（未召喚）。左のオンラインのカードを選択してください。"));
        return;
    }
    const wchar_t* onS = L3(L"开", L"On", L"オン");
    const wchar_t* offS = L3(L"关", L"Off", L"オフ");
    const wchar_t* yesS = L3(L"是", L"Yes", L"はい");
    const wchar_t* noS = L3(L"否", L"No", L"いいえ");
    StatSetText(2122, r.ai ? onS : offS);
    StatSetText(2123, r.think ? yesS : noS);
    StatSetText(2124, r.manual ? yesS : noS);
    StatSetText(2125, r.inv ? onS : offS);
    StatSetText(2126, r.posture);
    StatSetText(2127, r.autoHold ? L3(L"AI 接管", L"AI hold", L"AI 操作") : L3(L"自动", L"Auto", L"自動"));
    swprintf_s(b, L"(%d, %d)", r.col, r.row); StatSetText(2128, b);
    StatSetText(2129, r.layer);
    StatSetText(2130, r.head);
    swprintf_s(b, L"z=%.2f", (double)r.z); StatSetText(2131, b);
    swprintf_s(b, L"(%.0f, %.0f)", (double)r.x, (double)r.y); StatSetText(2132, b);
    swprintf_s(b, L"vx=%.1f  vy=%.1f  %ls", (double)r.vx, (double)r.vy,
               r.onGround ? L3(L"着地", L"Ground", L"接地") : L3(L"空中", L"Air", L"空中"));
    StatSetText(2133, b);
    swprintf_s(b, L"Goal=%ls  队列=%d", r.goal.c_str(), r.queue); StatSetText(2134, b);
    if (r.sayT > 0.0f && !r.say.empty()) swprintf_s(b, L"“%ls”（%.1fs）", r.say.c_str(), (double)r.sayT);
    else wcscpy_s(b, L"—");
    StatSetText(2135, b);
    if (r.hand.empty()) wcscpy_s(b, L3(L"空手", L"Empty", L"空手"));
    else swprintf_s(b, L"%ls（第%d格 x%d）", r.hand.c_str(), r.slot, r.handCnt);
    StatSetText(2136, b);
    swprintf_s(b, L"%d / 9", r.invCnt); StatSetText(2137, b);
    StatSetText(2147, r.gm == L"survival" ? L3(L"生存", L"Survival", L"サバイバル")
                                          : L3(L"创造", L"Creative", L"クリエイティブ"));
    swprintf_s(b, L"HP %.0f/20  饱食 %d/20  饱和 %.0f  睡眠 %.0f/100",
               (double)r.hp, r.food, (double)r.sat, (double)r.sleepy);
    StatSetText(2148, b);
    if (r.carried.empty()) wcscpy_s(b, L"—");
    else swprintf_s(b, L"%ls x%d", r.carried.c_str(), r.carriedCnt);
    StatSetText(2138, b);
    swprintf_s(b, L"%.0f / 100", (double)r.need); StatSetText(2139, b);
    swprintf_s(b, L"%.1fs", (double)r.needCd); StatSetText(2140, b);
    swprintf_s(b, L"%.1fs", (double)r.replyCd); StatSetText(2141, b);
    swprintf_s(b, L"%.1fs", (double)r.eventCd); StatSetText(2142, b);
    StatSetText(2143, r.gaze);
    swprintf_s(b, L"2号 %d（%ls）   3号 %d（%ls）   4号 %d（%ls）",
               r.rel[2], r.relN[2].c_str(), r.rel[3], r.relN[3].c_str(), r.rel[4], r.relN[4].c_str());
    StatSetText(2144, b);
    swprintf_s(b, L"enable=%d  approach=%d  need=%d  events=%d  emote=%d  深度=%d  范围=%d",
               r.en, r.ap, r.nd, r.ev, r.em, r.depth, r.range);
    StatSetText(2145, b);
    wchar_t hint[256];
    swprintf_s(hint, L3(L"左边切换小人即更新 · 快照 %s · 每 500 毫秒刷新（只读）",
                        L"Switch pets on the left · snapshot %s · refresh 500 ms (read-only)",
                        L"左のカードで切替 · スナップショット %s · 500ms 更新（読取専用）"),
               g_pstatTime.empty() ? L"—" : g_pstatTime.c_str());
    StatSetText(2146, hint);
}


static void RequestPetStatus() {
    HWND h = FindWindowExW(nullptr, nullptr, L"PET_PSTAT", nullptr);
    if (!h) {
        g_pstatHave = false;
        for (int i = 0; i < 5; ++i) g_pstat[i] = PetStatusRec{};
        UpdateStatusCards();
        return;
    }
    static wchar_t s_pstatBuf[8192];
    int n = GetWindowTextW(h, s_pstatBuf, 8192);
    if (n <= 0) {
        g_pstatHave = false;
        for (int i = 0; i < 5; ++i) g_pstat[i] = PetStatusRec{};
        UpdateStatusCards();
        return;
    }
    ParsePetStatus(std::wstring(s_pstatBuf, (size_t)n));
    UpdateStatusCards();
}


static void RequestCamp() {
    HWND txt = GetDlgItem(g_self, 2095);
    if (!txt) return;
    HWND h = FindWindowExW(nullptr, nullptr, L"PET_CAMP", nullptr);
    if (!h) {
        SetTextIfChanged(txt, L3(L"等待 pet 运行…\r\n", L"Waiting for pet to run...\r\n", L"pet の起動を待機中…\r\n"));
        return;
    }
    static wchar_t s_campBuf[8192];
    int n = GetWindowTextW(h, s_campBuf, 8192);
    if (n <= 0) {
        SetTextIfChanged(txt, L3(L"等待 pet 刷新世界箱子与需求…\r\n", L"Waiting for pet chest & needs data...\r\n", L"pet のチェスト・必要物資情報を待機中…\r\n"));
        return;
    }
    std::wstring raw(s_campBuf, (size_t)n);
    std::wstring text;   
    text.reserve(raw.size() + 32);
    for (wchar_t ch : raw) {
        if (ch == L'\r') continue;
        if (ch == L'\n') text += L"\r\n";
        else text += ch;
    }
    int curLen = GetWindowTextLengthW(txt);
    if (curLen == (int)text.size()) {
        std::wstring cur((size_t)curLen + 1, L'\0');
        GetWindowTextW(txt, cur.data(), curLen + 1);
        cur.resize((size_t)curLen);
        if (cur == text) return;
    }
    int first = (int)SendMessageW(txt, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(txt, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(txt, text.c_str());
    if (first > 0) SendMessageW(txt, EM_LINESCROLL, 0, first);
    SendMessageW(txt, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(txt, nullptr, FALSE);
}


static bool IsGlobalKey(const char* sec, const char* key) {
    if (strcmp(sec, "pet") != 0) return false;
    return !strcmp(key, "mcPath") || !strcmp(key, "viewWin") || !strcmp(key, "viewTex") ||
           !strcmp(key, "viewFp") || !strcmp(key, "saveSession") || !strcmp(key, "overlay") ||
           !strcmp(key, "mcChat") || !strcmp(key, "fpsMode") || !strcmp(key, "debugOn") || !strcmp(key, "debugMs");
}
static std::string CfgPathA(int petId) {
    petcfg::EnsurePetDirs(petId);
    return petcfg::ConfigPathA(petId);
}
static void IniSet(const char* sec, const char* key, const char* val) {
    std::string ini = IsGlobalKey(sec, key) ? petcfg::SettingsPathA() : CfgPathA(g_selPet);
    WritePrivateProfileStringA(sec, key, val, ini.c_str());
}
static void IniSetW(const char* sec, const char* key, const wchar_t* val) {
    petcfg::EnsurePetDirs(g_selPet);
    wchar_t wsec[32]{}, wkey[64]{};
    MultiByteToWideChar(CP_ACP, 0, sec, -1, wsec, 32);
    MultiByteToWideChar(CP_ACP, 0, key, -1, wkey, 64);
    WritePrivateProfileStringW(wsec, wkey, val, petcfg::ConfigPath(g_selPet).c_str());
}
static std::wstring ChatFilePath(const wchar_t* name) {   
    petcfg::EnsurePetDirs(g_selPet);
    std::wstring p = petcfg::ChatDir(g_selPet) + L"\\" + name;
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    return p;
}


static std::wstring TrimWCtl(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}
static std::wstring Utf8ToWideCtl(const char* p) {
    if (!p || !*p) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, p, -1, nullptr, 0);
    if (n <= 1) return L"";
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, p, -1, w.data(), n);
    w.resize((size_t)(n - 1));
    return w;
}
struct PetChatCfg {
    std::wstring key, base, model;
    bool thinking = true, agent = false, aiMode = false;
    int interval = 30;
};


static std::string IniReadSectionA(const std::string& path, const char* section) {
    std::string buf(16384, '\0');
    DWORD n = GetPrivateProfileSectionA(section, buf.data(), (DWORD)buf.size(), path.c_str());
    if (n >= buf.size()) n = (DWORD)buf.size() - 1;
    buf.resize(n);
    return buf;
}
static bool SecGetA(const std::string& secData, const char* key, std::string& out) {
    size_t klen = strlen(key);
    size_t pos = 0;
    while (pos < secData.size()) {
        size_t e = secData.find('\0', pos);
        if (e == std::string::npos) e = secData.size();
        if (e - pos > klen && strncmp(secData.data() + pos, key, klen) == 0 && secData[pos + klen] == '=') {
            std::string v = secData.substr(pos + klen + 1, e - pos - klen - 1);
            
            size_t a = v.find_first_not_of(" \t");
            size_t b = v.find_last_not_of(" \t");
            if (a == std::string::npos) { out.clear(); return true; }
            v = v.substr(a, b - a + 1);
            if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') || (v.front() == '\'' && v.back() == '\'')))
                v = v.substr(1, v.size() - 2);
            out = v;
            return true;
        }
        pos = e + 1;
    }
    return false;
}
static std::string SecStr(const std::string& secData, const char* key, const char* def) {
    std::string v;
    return SecGetA(secData, key, v) ? v : std::string(def);
}
static int SecInt(const std::string& secData, const char* key, int def) {
    std::string v;
    return SecGetA(secData, key, v) ? atoi(v.c_str()) : def;
}

static bool g_active[petcfg::PET_MAX + 1] = { false, true, false, false, false };
static void RefreshActiveFlags() {
    if (petcfg::PET_MAX >= 1) g_active[1] = true;
    for (int id = 2; id <= petcfg::PET_MAX; ++id) {
        std::string pSec = IniReadSectionA(petcfg::ConfigPathA(id), "pet");
        g_active[id] = SecInt(pSec, "active", 0) != 0;
    }
}
static bool PetIsActive(int id) {
    return id >= 1 && id <= petcfg::PET_MAX ? g_active[id] : false;
}

static bool ReadPetAiModeFast(int pet) {
    std::string aiSec = IniReadSectionA(petcfg::ConfigPathA(pet), "ai");
    return SecInt(aiSec, "mode", 0) != 0;
}
static PetChatCfg ReadPetChatCfg(int pet) {
    PetChatCfg c;
    std::string pi = petcfg::ConfigPathA(pet);
    std::string chSec = IniReadSectionA(pi, "chat");
    std::string aiSec = IniReadSectionA(pi, "ai");
    c.key = Utf8ToWideCtl(SecStr(chSec, "apikey", "").c_str());
    c.base = Utf8ToWideCtl(SecStr(chSec, "base", "").c_str());
    c.model = Utf8ToWideCtl(SecStr(chSec, "model", "deepseek-flash").c_str());
    c.thinking = SecInt(chSec, "thinking", 1) != 0;
    c.agent    = SecInt(chSec, "agent", 0) != 0;
    c.aiMode   = SecInt(aiSec, "mode", 0) != 0;
    c.interval = SecInt(aiSec, "interval", 30);
    return c;
}
static std::wstring ReadMcPathGlobal() {
    wchar_t buf[MAX_PATH * 2]{};
    GetPrivateProfileStringW(L"pet", L"mcPath", L"", buf, MAX_PATH * 2, petcfg::SettingsPath().c_str());
    return buf;
}
static std::wstring AutoDetectMcDir() {
    wchar_t ad[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH)) {
        std::wstring p = std::wstring(ad) + L"\\.minecraft";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    return L"";
}
static bool IsFirstRunSetup() {
    char buf[8]{};
    GetPrivateProfileStringA("pet", "setupDone", "0", buf, 8, petcfg::SettingsPathA().c_str());
    return atoi(buf) == 0;
}
static void WriteAiFieldUtf8(int pet, const char* sec, const char* key, const std::wstring& val) {
    if (val.empty()) return;
    petcfg::EnsurePetDirs(pet);
    std::string pi = petcfg::ConfigPathA(pet);
    int n = WideCharToMultiByte(CP_UTF8, 0, val.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return;
    std::string mb((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, val.c_str(), -1, mb.data(), n, nullptr, nullptr);
    mb.resize((size_t)(n - 1));
    WritePrivateProfileStringA(sec, key, mb.c_str(), pi.c_str());
}


static HBITMAP g_avatarBmp[petcfg::PET_MAX]{};
static std::wstring g_avatarName[petcfg::PET_MAX];
static bool g_avatarTried[petcfg::PET_MAX]{};
static bool g_avatarReal[petcfg::PET_MAX]{};
static bool LoadFaceFromSkinCache(const std::wstring& name, uint8_t face[8][8][3]) {
    wchar_t ad[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH)) return false;
    std::wstring lower = name;
    for (auto& c : lower) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    std::wstring path = std::wstring(ad) + L"\\WinCraft\\cache\\skin_" + lower + L".bin";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart < 24 || sz.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    std::vector<uint8_t> buf((size_t)sz.QuadPart);
    DWORD rd = 0;
    ReadFile(f, buf.data(), (DWORD)buf.size(), &rd, nullptr);
    CloseHandle(f);
    buf.resize(rd);
    if (buf.size() < 20) return false;
    int w = 0, h = 0, len = 0;
    memcpy(&w, buf.data() + 4, 4);
    memcpy(&h, buf.data() + 8, 4);
    memcpy(&len, buf.data() + 12, 4);
    if (w < 64 || h < 32 || h > 64 || len < w * h * 4 || buf.size() < (size_t)16 + (size_t)len)
        return false;
    const uint8_t* px = buf.data() + 16;   
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            size_t o = ((size_t)(8 + y) * w + (8 + x)) * 4;
            uint8_t b = px[o], g = px[o + 1], r = px[o + 2], a = px[o + 3];
            if (a > 8) { face[y][x][0] = r; face[y][x][1] = g; face[y][x][2] = b; }
            
            size_t ho = ((size_t)(8 + y) * w + (40 + x)) * 4;
            uint8_t ha = px[ho + 3];
            if (ha > 8) {
                uint8_t hr = px[ho + 2], hg = px[ho + 1], hb = px[ho];
                face[y][x][0] = (uint8_t)((face[y][x][0] * (255 - ha) + hr * ha) / 255);
                face[y][x][1] = (uint8_t)((face[y][x][1] * (255 - ha) + hg * ha) / 255);
                face[y][x][2] = (uint8_t)((face[y][x][2] * (255 - ha) + hb * ha) / 255);
            }
        }
    }
    return true;
}
static HBITMAP BuildAvatarDib(const uint8_t face[8][8][3]) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 40;
    bi.bmiHeader.biHeight = -40;   
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP hb = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hb || !bits) return nullptr;
    uint8_t* dst = (uint8_t*)bits;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x) {
            int sx = x * 8 / 40, sy = y * 8 / 40;
            uint8_t* p = dst + (y * 40 + x) * 4;
            p[0] = face[sy][sx][2];   
            p[1] = face[sy][sx][1];   
            p[2] = face[sy][sx][0];   
            p[3] = 255;
        }
    return hb;
}
static std::wstring PetNameCfg(int pet) {
    wchar_t nm[128]{};
    GetPrivateProfileStringW(L"pet", L"name", L"", nm, 128, petcfg::ConfigPath(pet).c_str());
    return nm;
}
static void EnsurePetAvatars() {
    wchar_t ad[MAX_PATH]{};
    bool haveAd = GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH) != 0;
    for (int slot = 0; slot < petcfg::PET_MAX; ++slot) {
        int id = slot + 1;
        std::wstring name = PetNameCfg(id);
        std::wstring lower = name;
        for (auto& c : lower) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
        std::wstring bin = (haveAd && !lower.empty())
            ? std::wstring(ad) + L"\\WinCraft\\cache\\skin_" + lower + L".bin" : L"";
        bool exists = !bin.empty() && GetFileAttributesW(bin.c_str()) != INVALID_FILE_ATTRIBUTES;
        bool nameChanged = (g_avatarName[slot] != name);
        bool need = nameChanged || (exists != g_avatarTried[slot]) || (g_avatarReal[slot] && !g_avatarBmp[slot]);
        if (!need) continue;
        g_avatarName[slot] = name;
        g_avatarTried[slot] = exists;
        bool real = false;
        if (g_avatarBmp[slot]) { DeleteObject(g_avatarBmp[slot]); g_avatarBmp[slot] = nullptr; }
        if (exists) {
            uint8_t face[8][8][3]{};
            real = LoadFaceFromSkinCache(name, face);
            if (real) g_avatarBmp[slot] = BuildAvatarDib(face);
        }
        g_avatarReal[slot] = real;   
    }
}
static void CopyTextToClipboard(HWND hwnd, const std::wstring& text) {
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* p = GlobalLock(mem);
        if (p) { memcpy(p, text.c_str(), bytes); GlobalUnlock(mem); }
        SetClipboardData(CF_UNICODETEXT, mem);
    }
    CloseClipboard();
}


static struct {
    bool cape = false, capeOF = true, hitbox = false, grab = true;
    bool pinTop = false, rbtn = false, viewWin = true, viewTex = true, viewFp = false, aiMode = false;
    bool overlay = false, saveSession = false, mcChat = true;
    bool thinking = true, agent = false;   
    float tagScale = 1.0f;
    std::wstring name;
} g_ini;
static void LoadIniState() {
    std::string pi = petcfg::ConfigPathA(g_selPet);    
    std::string gi = petcfg::SettingsPathA();          
    
    std::string pSec = IniReadSectionA(pi, "pet");
    std::string aiSec = IniReadSectionA(pi, "ai");
    std::string chSec = IniReadSectionA(pi, "chat");
    std::string gSec = IniReadSectionA(gi, "pet");
    g_ini.cape    = SecInt(pSec, "cape", 0) != 0;
    g_ini.capeOF  = SecInt(pSec, "capeOF", 1) != 0;
    g_ini.hitbox  = SecInt(pSec, "hitbox", 0) != 0;
    g_ini.grab    = SecInt(pSec, "grab", 1) != 0;
    g_ini.pinTop  = SecInt(pSec, "pinTop", 0) != 0;
    g_ini.rbtn    = SecInt(pSec, "rbtnGlobal", 0) != 0;
    g_ini.viewWin = SecInt(gSec, "viewWin", 1) != 0;
    g_ini.viewTex = SecInt(gSec, "viewTex", 1) != 0;
    g_ini.viewFp  = SecInt(gSec, "viewFp", 0) != 0;   
    g_ini.saveSession = SecInt(gSec, "saveSession", 0) != 0;   
    g_ini.overlay = SecInt(gSec, "overlay", 0) != 0;
    g_ini.mcChat = SecInt(gSec, "mcChat", 1) != 0;             
    g_ini.aiMode  = SecInt(aiSec, "mode", 0) != 0;
    g_ini.thinking = SecInt(chSec, "thinking", 1) != 0;
    g_ini.agent    = SecInt(chSec, "agent", 0) != 0;
    g_ini.tagScale = (float)atof(SecStr(pSec, "tagScale", "1.0").c_str());
    if (g_ini.tagScale < 0.5f) g_ini.tagScale = 0.5f;
    if (g_ini.tagScale > 4.0f) g_ini.tagScale = 4.0f;
    wchar_t nw[128]{};
    GetPrivateProfileStringW(L"pet", L"name", L"", nw, 128, petcfg::ConfigPath(g_selPet).c_str());
    g_ini.name = nw;
}

static bool LiveCtl() { return g_have && g_selPet == 1; }

static bool PetOnField(int id) {
    if (!g_have) return false;
    if (id == 1) return true;
    return PetIsActive(id);
}
static void ChatSlotAppend(int pet, const wchar_t* line);   
static void GroupAppend(const wchar_t* line);               
static void AppendInfo(const wchar_t* s) {   
    std::wstring l = std::wstring(L"▪ ") + s;
    ChatSlotAppend(g_selPet, l.c_str());
    if (g_groupMode) GroupAppend(l.c_str());
}

static void ReflectSt(DWORD cmd, bool on) {
    switch (cmd) {
    case IPC_CAPE:    g_st.showCape = on; break;
    case IPC_HITBOX:  g_st.showHitbox = on; break;
    case IPC_GRAB:    g_st.grabEnabled = on; break;
    case IPC_PINTOP:  g_st.pinTop = on; break;
    case IPC_RBTN:    g_st.rbtnGlobal = on; break;
    case IPC_VIEW:    g_st.viewOn = on; break;
    case IPC_VIEWTEX: g_st.viewTexOn = on; break;
    case IPC_VIEWFP:  g_st.viewFpOn = on ? 1 : 0; break;
    case IPC_SESSION: g_st.saveSessionOn = on ? 1 : 0; break;
    case IPC_OVERLAY: g_st.overlayOn = on ? 1 : 0; break;
    case IPC_MCCHAT:  g_st.mcChatOn = on ? 1 : 0; break;
    case IPC_AIMODE:  g_st.aiMode = on ? 1 : 0; break;
    default: break;
    }
}


static void Tg(DWORD cmd, bool cur, const char* key, const char* sec = "pet") {
    bool on = !cur;
    if (g_have) {
        IpcSendD(cmd, on ? 1u : 0u);             
        if (g_selPet == 1) ReflectSt(cmd, on);
    }
    if (!LiveCtl()) {                            
        IniSet(sec, key, on ? "1" : "0");
        LoadIniState();
    }
}


static bool LaunchPet() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    size_t s = dir.find_last_of(L"\\/");
    if (s != std::wstring::npos) dir = dir.substr(0, s + 1);
    std::wstring cmd = L"\"" + dir + L"pet.exe\"";
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0,
                             nullptr, dir.c_str(), &si, &pi);
    if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    return ok != 0;
}


static std::wstring PickFolder(HWND owner) {
    std::wstring out;
    IFileDialog* dlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&dlg)))) {
        DWORD opt = 0;
        dlg->GetOptions(&opt);
        dlg->SetOptions(opt | FOS_PICKFOLDERS);
        if (SUCCEEDED(dlg->Show(owner))) {
            IShellItem* it = nullptr;
            if (SUCCEEDED(dlg->GetResult(&it))) {
                PWSTR p = nullptr;
                if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
                    out = p;
                    CoTaskMemFree(p);
                }
                it->Release();
            }
        }
        dlg->Release();
    }
    return out;
}



static bool SetTextIfChanged(HWND h, const wchar_t* s) {
    if (!h || !s) return false;
    wchar_t cur[2048];
    int n = GetWindowTextW(h, cur, 2048);
    if (n >= 0 && wcscmp(cur, s) == 0) return false;
    SetWindowTextW(h, s);
    return true;
}

static void SetBtnText(HWND h, const wchar_t* s) {
    if (SetTextIfChanged(h, s)) InvalidateRect(h, nullptr, FALSE);
}

static void SyncUi() {
    RefreshActiveFlags();   
    
    uint64_t sig = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { sig ^= v; sig *= 1099511628211ull; };
    mix((uint64_t)g_have); mix((uint64_t)g_selPet); mix((uint64_t)g_manualPet);
    mix((uint64_t)g_groupMode); mix((uint64_t)g_dbgOn);
    mix((uint64_t)g_st.running); mix((uint64_t)g_st.mcReady); mix((uint64_t)g_st.loadingMc);
    mix((uint64_t)g_st.showCape); mix((uint64_t)g_st.capeOF); mix((uint64_t)g_st.showHitbox);
    mix((uint64_t)g_st.grabEnabled); mix((uint64_t)g_st.pinTop); mix((uint64_t)g_st.rbtnGlobal);
    mix((uint64_t)g_st.tagScaleX10);
    mix((uint64_t)g_st.viewOn); mix((uint64_t)g_st.viewTexOn); mix((uint64_t)g_st.aiMode);
    mix((uint64_t)g_st.overlayOn); mix((uint64_t)g_st.viewFpOn); mix((uint64_t)g_st.viewPetId);
    mix((uint64_t)g_st.saveSessionOn); mix((uint64_t)g_st.mcChatOn);
    for (const wchar_t* p = g_st.name; *p; ++p) mix((uint64_t)(unsigned)*p);
    mix((uint64_t)g_ini.cape); mix((uint64_t)g_ini.capeOF); mix((uint64_t)g_ini.hitbox);
    mix((uint64_t)g_ini.grab); mix((uint64_t)g_ini.pinTop); mix((uint64_t)g_ini.rbtn);
    mix((uint64_t)g_ini.viewWin); mix((uint64_t)g_ini.viewTex); mix((uint64_t)g_ini.viewFp);
    mix((uint64_t)g_ini.overlay); mix((uint64_t)g_ini.saveSession); mix((uint64_t)g_ini.mcChat);
    mix((uint64_t)g_ini.aiMode); mix((uint64_t)g_ini.thinking); mix((uint64_t)g_ini.agent);
    mix((uint64_t)(int)(g_ini.tagScale * 10.0f + 0.5f));
    for (const wchar_t* p = g_ini.name.c_str(); *p; ++p) mix((uint64_t)(unsigned)*p);
    for (int pid = 1; pid <= petcfg::PET_MAX; ++pid) {
        mix(PetOnField(pid) ? 1 : 0);
        mix(PetIsActive(pid) ? 1 : 0);
        mix(SlotBusy(pid) ? 1 : 0);
        mix(ReadPetAiModeFast(pid) ? 1 : 0);
    }
    mix(AnySlotBusy() ? 1 : 0);
    mix(GroupAnyBusy() ? 1 : 0);
    static uint64_t s_uiSig = ~0ull;
    const bool uiChanged = (sig != s_uiSig);
    s_uiSig = sig;
    
    HWND b2002 = GetDlgItem(g_self, 2002);
    SetBtnText(b2002, !g_have ? L3(L"Launch Pet", L"Launch Pet", L"Pet を起動")
                              : g_st.running ? L3(L"Stop Pet", L"Stop Pet", L"Pet を停止")
                                             : L3(L"Start Pet", L"Start Pet", L"Pet を開始"));
    EnableWindow(b2002, !(g_have && !g_st.running && !g_st.mcReady));  
    
    
    if (!g_have) g_manualPet = 0;
    else if (g_manualPet && !PetOnField(g_manualPet)) g_manualPet = 0;
    HWND b2009 = GetDlgItem(g_self, 2009);
    SetBtnText(b2009, (g_manualPet == g_selPet)
                              ? L3(L"Release", L"Release", L"操作を解除")
                              : L3(L"Manual Mode", L"Manual Mode", L"手動モード"));
    
    EnableWindow(GetDlgItem(g_self, 2018), g_have);
    EnableWindow(GetDlgItem(g_self, 2009), g_have && PetOnField(g_selPet));   
    EnableWindow(GetDlgItem(g_self, 2012), !(g_have && g_st.loadingMc));
    
    const bool chatBlocked = g_groupMode ? GroupAnyBusy() : SlotBusy(g_selPet);
    EnableWindow(g_chatEdit, g_have && !chatBlocked);
    EnableWindow(GetDlgItem(g_self, 2048), g_have && !chatBlocked);
    {
        std::wstring nums = GroupMemberNums();
        std::wstring gm = std::wstring(L3(L"群聊成员: ", L"Group members: ", L"グループメンバー: ")) +
                          (nums.empty() ? std::wstring(L"-") : nums);
        SetTextIfChanged(GetDlgItem(g_self, 2051), gm.c_str());
    }
    
    SendMessageW(GetDlgItem(g_self, 2038), BM_SETCHECK,
                 g_ini.thinking ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(g_self, 2045), BM_SETCHECK,
                 g_ini.agent ? BST_CHECKED : BST_UNCHECKED, 0);
    
    HWND tb = GetDlgItem(g_self, 2007);
    int want = LiveCtl() ? (int)g_st.tagScaleX10 : (int)(g_ini.tagScale * 10.0f);
    if ((int)SendMessageW(tb, TBM_GETPOS, 0, 0) != want)
        SendMessageW(tb, TBM_SETPOS, TRUE, want);
    wchar_t vb[16];
    swprintf_s(vb, L"%.1fx", want / 10.0f);
    SetTextIfChanged(GetDlgItem(g_self, 2010), vb);
    
    if (SetTextIfChanged(GetDlgItem(g_self, 2011),
                   !g_have ? L3(L"Not connected", L"Not connected", L"未接続")
                           : g_st.mcReady ? L3(L"Ready", L"Ready", L"準備完了")
                                          : L3(L"Not ready", L"Not ready", L"未準備")))
        InvalidateRect(GetDlgItem(g_self, 2011), nullptr, FALSE);
    HWND pb = GetDlgItem(g_self, 2013);
    SendMessageW(pb, PBM_SETMARQUEE, g_have && g_st.loadingMc ? 1 : 0, 30);
    
    if (SetTextIfChanged(GetDlgItem(g_self, 2019),
                   !g_have ? L3(L"Pet not running", L"Pet not running", L"Pet 未起動")
                           : g_st.running ? L3(L"Pet running", L"Pet running", L"Pet 実行中")
                                          : L3(L"Pet stopped", L"Pet stopped", L"Pet 停止中")))
        InvalidateRect(GetDlgItem(g_self, 2019), nullptr, FALSE);
    
    for (int i = 0; i < 4; ++i) {
        HWND b = GetDlgItem(g_self, 2070 + i);
        wchar_t t[16];
        swprintf_s(t, L"%d%ls", i + 1, PetOnField(i + 1) ? L" \x25AA" : L"");
        SetBtnText(b, t);
    }
    EnsurePetAvatars();   
    {
        wchar_t st[160];
        std::wstring nm = (LiveCtl() && g_st.name[0]) ? std::wstring(g_st.name) : g_ini.name;
        const wchar_t* fld = PetOnField(g_selPet) ? L3(L"在线", L"online", L"オンライン")
                                                  : L3(L"离线", L"offline", L"オフライン");
        if (nm.empty())
            swprintf_s(st, L3(L"当前 #%d %ls", L"Current #%d %ls", L"現在 #%d %ls"), g_selPet, fld);
        else
            swprintf_s(st, L3(L"当前 %d：%ls %ls", L"Current %d: %ls %ls", L"現在 %d：%ls %ls"),
                       g_selPet, nm.c_str(), fld);
        SetTextIfChanged(GetDlgItem(g_self, 2076), st);
        int onlineCnt = 0;
        for (int pid = 1; pid <= petcfg::PET_MAX; ++pid) if (PetOnField(pid)) ++onlineCnt;
        swprintf_s(st, L3(L"%d / %d 在线", L"%d / %d online", L"%d / %d オンライン"), onlineCnt, petcfg::PET_MAX);
        SetTextIfChanged(GetDlgItem(g_self, 2077), st);
    }
    
    {
        PetChatCfg cc = ReadPetChatCfg(g_selPet);
        std::wstring selName = PetLabel(g_selPet);
        std::wstring mc = ReadMcPathGlobal();
        
        {
            wchar_t b[640];
            swprintf_s(b, L3(L"当前 .minecraft：%ls",
                             L"Current .minecraft: %ls",
                             L"現在の .minecraft：%ls"),
                       mc.empty() ? L3(L"未选择（点击左侧按钮选择正版 26.1 的 .minecraft 根目录）",
                                       L"Not selected (click the button on the left to choose vanilla 26.1 .minecraft)",
                                       L"未選択（左のボタンから正規版 26.1 の .minecraft を選択）")
                                  : mc.c_str());
            SetTextIfChanged(GetDlgItem(g_self, 2090), b);
        }
        
        {
            std::wstring nm = (LiveCtl() && g_st.name[0]) ? std::wstring(g_st.name) : g_ini.name;
            if (nm.empty()) { wchar_t nb[32]; swprintf_s(nb, L"#%d", g_selPet); nm = nb; }
            bool hasKey = !TrimWCtl(cc.key).empty();
            wchar_t b[640];
            swprintf_s(b,
                L3(L"%ls（%ls）\r\n模型：%ls  API Key：%ls  AI 模式：%ls\r\n独立目录：pets\\%d\\chat\\（人设 / 记忆 / 历史 / 会话）",
                   L"%ls (%ls)\r\nModel: %ls  API Key: %ls  AI Mode: %ls\r\nPrivate folder: pets\\%d\\chat\\ (persona / memory / history / sessions)",
                   L"%ls（%ls）\r\nモデル：%ls  API Key：%ls  AI モード：%ls\r\n専用フォルダー：pets\\%d\\chat\\（ペルソナ / 記憶 / 履歴 / 会話）"),
                nm.c_str(),
                PetOnField(g_selPet) ? L3(L"在线", L"Online", L"オンライン")
                                     : L3(L"离线", L"Offline", L"オフライン"),
                cc.model.empty() ? L"deepseek-flash" : cc.model.c_str(),
                hasKey ? L3(L"已配置", L"Configured", L"設定済み")
                       : L3(L"未配置（点下方「配置向导」）", L"Not set (click Setup Wizard below)",
                            L"未設定（下のセットアップガイドから）"),
                cc.aiMode ? L3(L"开", L"On", L"オン") : L3(L"关", L"Off", L"オフ"), g_selPet);
            SetTextIfChanged(GetDlgItem(g_self, 2091), b);
        }
        
        {
            wchar_t b[512];
            swprintf_s(b,
                L3(L"当前宠物独立目录：%%APPDATA%%\\WinCraft\\pets\\%d\\\r\n"
                   L"config.ini + chat\\persona.txt / memory.txt / history.txt / sessions\\\r\n"
                   L"名字、皮肤、披风、名牌、AI 与对话配置都各存一份，互不影响。",
                   L"Selected pet's folder: %%APPDATA%%\\WinCraft\\pets\\%d\\\r\n"
                   L"config.ini + chat\\persona.txt / memory.txt / history.txt / sessions\\\r\n"
                   L"Name, skin, cape, name tag, AI and chat settings are stored separately per pet.",
                   L"選択中ペットの専用フォルダー：%%APPDATA%%\\WinCraft\\pets\\%d\\\r\n"
                   L"config.ini + chat\\persona.txt / memory.txt / history.txt / sessions\\\r\n"
                   L"名前、スキン、マント、ネームタグ、AI、チャット設定はペットごとに個別保存されます。"),
                g_selPet);
            SetTextIfChanged(GetDlgItem(g_self, 2105), b);
        }
        
        {
            std::wstring k = TrimWCtl(cc.key);
            g_aiReady = !k.empty();
            wchar_t b[640];
            if (!g_aiReady) {
                swprintf_s(b, L3(L"AI 未就绪：%ls 还没有填写 API Key。点下方「获取 API Key（网页）」或右上「配置向导」",
                                 L"AI not ready: %ls has no API Key yet. Click \"Get API Key (Web)\" below or \"Setup Wizard\" on the right",
                                 L"AI 未準備：%ls に API Key が未設定です。下の「API キーを取得（Web）」または右上の「セットアップガイド」をクリック"),
                           selName.c_str());
            } else {
                std::wstring tail = k.size() > 4 ? k.substr(k.size() - 4)
                                                 : std::wstring(L3(L"已填写", L"set", L"設定済み"));
                const wchar_t* onTxt = L3(L"开", L"On", L"オン");
                const wchar_t* offTxt = L3(L"关", L"Off", L"オフ");
                swprintf_s(b,
                    L3(L"AI 已就绪：%ls，Key 已填写（…%ls），AI 模式：%ls，间隔 %d 秒\r\n思考模式：%ls，高级模式：%ls，当前仅显示 %ls 的配置",
                       L"AI ready: %ls, Key set (…%ls), AI Mode: %ls, Interval %d s\r\nThinking: %ls, Advanced: %ls, Showing settings of %ls only",
                       L"AI 準備完了：%ls、Key 設定済み（…%ls）、AI モード：%ls、間隔 %d 秒\r\n思考モード：%ls、アドバンス：%ls、%ls の設定のみ表示"),
                    cc.model.empty() ? L"deepseek-flash" : cc.model.c_str(), tail.c_str(),
                    cc.aiMode ? onTxt : offTxt, cc.interval,
                    cc.thinking ? onTxt : offTxt, cc.agent ? onTxt : offTxt, selName.c_str());
            }
            if (SetTextIfChanged(GetDlgItem(g_self, 2083), b))
                InvalidateRect(GetDlgItem(g_self, 2083), nullptr, FALSE);
        }
        
        {
            wchar_t b[512];
            swprintf_s(b, L3(L"配置文件：pets\\%d\\config.ini（每只宠物独立保存；修改后立即写入当前宠物，不影响其它宠物）",
                             L"Config file: pets\\%d\\config.ini (stored per pet; changes save immediately and do not affect other pets)",
                             L"設定ファイル：pets\\%d\\config.ini（ペットごとに個別保存。変更は即時保存され、他のペットに影響しません）"),
                       g_selPet);
            SetTextIfChanged(GetDlgItem(g_self, 2102), b);
        }
        
        if (g_tab == 6) UpdateStatusCards();
    }
    
    if (uiChanged) {
        static const int kDrawIds[] = {
            2001, 2002, 2004, 2005, 2006, 2008, 2009, 2012, 2014, 2015, 2016, 2017, 2018,
            2020, 2021, 2022, 2023, 2024, 2025, 2026, 2035, 2041, 2042, 2043, 2048, 2049, 2050, 2061, 2074, 2075,
            2080, 2082, 2084, 2085, 2086, 2088, 2089, 2101,
            2070, 2071, 2072, 2073
        };
        for (int id : kDrawIds) {
            HWND h = GetDlgItem(g_self, id);
            if (h) InvalidateRect(h, nullptr, FALSE);
        }
    }
}





static void ChatAppendLine(const wchar_t* line) {   
    if (!g_chatLog) return;
    int len = GetWindowTextLengthW(g_chatLog);
    SendMessageW(g_chatLog, EM_SETSEL, len, len);
    SendMessageW(g_chatLog, EM_REPLACESEL, FALSE, (LPARAM)line);
    SendMessageW(g_chatLog, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
    SendMessageW(g_chatLog, EM_SCROLLCARET, 0, 0);
}
static std::wstring ChatUtf8ToWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::wstring ChatCrlf(const std::wstring& s) {   
    std::wstring o;
    o.reserve(s.size() + 8);
    for (wchar_t c : s) {
        if (c == L'\r') continue;
        if (c == L'\n') o += L"\r\n";
        else o += c;
    }
    return o;
}
static std::string ChatHistUnesc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == 'n' || s[i + 1] == 't')) {
            o += s[i + 1] == 'n' ? '\n' : '\t';
            ++i;
        } else o += s[i];
    }
    return o;
}
static std::wstring ChatHeader(int pet) {   
    std::wstring label = PetLabel(pet);
    wchar_t h[512];
    swprintf_s(h, L3(L"%ls 的对话窗口（历史：pets\\%d\\chat\\history.txt）\r\n",
                     L"%ls chat window (history: pets\\%d\\chat\\history.txt)\r\n",
                     L"%ls の専用チャット（履歴：pets\\%d\\chat\\history.txt）\r\n"),
               label.c_str(), pet);
    std::wstring out(h);
    char key[16]{};
    GetPrivateProfileStringA("chat", "apikey", "", key, 16, petcfg::ConfigPathA(pet).c_str());
    if (!key[0])
        out += L3(L"⚠ 提示：这只宠物还没有配置 API Key。请到「总览」点「配置向导」，或到「AI 配置」页填写 API Key / Base URL / 模型。\r\n",
                  L"⚠ Notice: this pet has no API Key yet. Click \"Setup Wizard\" in Overview, or fill API Key / Base URL / Model in the AI page.\r\n",
                  L"⚠ 注意：このペットには API Key が未設定です。「概要」の「セットアップガイド」または AI 設定ページで入力してください。\r\n");
    return out;
}

static bool ChatLoadHistoryInto(int pet, std::wstring& out) {
    std::wstring path = petcfg::ChatDir(pet) + L"\\history.txt";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    std::string all((size_t)sz.QuadPart, '\0');
    DWORD rd = 0;
    ReadFile(f, all.data(), (DWORD)all.size(), &rd, nullptr);
    CloseHandle(f);
    all.resize(rd);
    struct HMsg { bool user; std::string text; };
    std::vector<HMsg> msgs;
    size_t pos = 0;
    while (pos <= all.size()) {
        size_t e = all.find('\n', pos);
        std::string line = all.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? all.size() + 1 : e + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3 && (line[0] == 'U' || line[0] == 'A') && line[1] == '\t')
            msgs.push_back({ line[0] == 'U', line.substr(2) });
    }
    if (msgs.empty()) return false;
    size_t start = msgs.size() > 40 ? msgs.size() - 40 : 0;
    if (start) out += L3(L"（仅显示最近 40 条，完整记录见 history.txt）\r\n",
                          L"(Showing the latest 40 messages only; full log in history.txt)\r\n",
                          L"（最新 40 件のみ表示。全履歴は history.txt）\r\n");
    const std::wstring who = PetLabel(pet);
    for (size_t i = start; i < msgs.size(); ++i) {
        std::wstring text = ChatCrlf(ChatUtf8ToWide(ChatHistUnesc(msgs[i].text)));
        if (msgs[i].user) out += std::wstring(L3(L"你: ", L"You: ", L"あなた: ")) + text + L"\r\n";
        else out += who + L": " + text + L"\r\n";
    }
    return true;
}

static void ChatShowSlot(int pet) {
    if (pet < 1 || pet > petcfg::PET_MAX) pet = 1;
    ChatSlot& cs = g_chatState[pet - 1];
    if (!cs.loaded) {
        cs.loaded = true;
        cs.buf = ChatHeader(pet);
        if (!ChatLoadHistoryInto(pet, cs.buf))
            cs.buf += L3(L"（暂无对话记录，在下方输入开始聊；「新会话」只影响这只宠物的对话）\r\n",
                          L"(No chat history yet; type below to start. \"New Session\" affects this pet only.)\r\n",
                          L"（履歴なし。下の入力欄から会話を始めてください。「新しい会話」はこのペットのみに影響します）\r\n");
    }
    if (g_chatLog) {
        SetWindowTextW(g_chatLog, cs.buf.c_str());
        int len = GetWindowTextLengthW(g_chatLog);
        SendMessageW(g_chatLog, EM_SETSEL, len, len);
        SendMessageW(g_chatLog, EM_SCROLLCARET, 0, 0);
    }
}

static void ChatSlotAppend(int pet, const wchar_t* line) {
    if (pet < 1 || pet > petcfg::PET_MAX) pet = 1;
    ChatSlot& cs = g_chatState[pet - 1];
    if (!cs.loaded) {   
        cs.loaded = true;
        cs.buf = ChatHeader(pet);
        if (!ChatLoadHistoryInto(pet, cs.buf))
            cs.buf += L3(L"（暂无对话记录，在下方输入开始聊；「新会话」只影响这只宠物的对话）\r\n",
                          L"(No chat history yet; type below to start. \"New Session\" affects this pet only.)\r\n",
                          L"（履歴なし。下の入力欄から会話を始めてください。「新しい会話」はこのペットのみに影響します）\r\n");
    }
    std::wstring one = ChatCrlf(line);
    cs.buf += one + L"\r\n";
    if (pet == g_selPet && !g_groupMode) ChatAppendLine(one.c_str());
}

static std::wstring PetDisplayName(int pet) {   
    wchar_t nm[128]{};
    GetPrivateProfileStringW(L"pet", L"name", L"", nm, 128, petcfg::ConfigPath(pet).c_str());
    return nm;
}
static std::wstring PetLabel(int pet) {         
    std::wstring n = PetDisplayName(pet);
    if (!n.empty()) return n;
    wchar_t b[32];
    swprintf_s(b, L"#%d", pet);
    return b;
}
static std::string WideToUtf8Pet(const std::wstring& w) {   
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
static int CollectGroupMembers(int* out) {      
    int n = 0;
    for (int id = 1; id <= petcfg::PET_MAX; ++id)
        if (PetOnField(id)) out[n++] = id;
    return n;
}
static std::wstring GroupMemberNums() {         
    int ids[petcfg::PET_MAX]; int n = CollectGroupMembers(ids);
    std::wstring s;
    for (int i = 0; i < n; ++i) {
        if (i) s += L",";
        s += std::to_wstring(ids[i]);
    }
    return s;
}
static std::wstring GroupMemberDesc() {         
    int ids[petcfg::PET_MAX]; int n = CollectGroupMembers(ids);
    std::wstring s;
    const wchar_t* sep = L3(L"、", L", ", L"、");
    for (int i = 0; i < n; ++i) {
        if (i) s += sep;
        s += PetLabel(ids[i]);
    }
    return s.empty() ? std::wstring(L3(L"（无在线宠物）", L"(no pets online)", L"（オンラインのペットなし）")) : s;
}
static std::wstring GroupHeader() {
    return std::wstring(L3(L"群组对话（成员：", L"Group chat (members: ", L"グループチャット（メンバー：")) +
           GroupMemberDesc() +
           L3(L"；每只宠物仍用自己的人设/记忆/独立历史分别回复）\r\n",
              L"; each pet replies with its own persona/memory/history)\r\n",
              L"。各ペットは各自のペルソナ、記憶、履歴で返答します）\r\n");
}
static void GroupEnsureLoaded() {
    if (g_groupChat.loaded) return;
    g_groupChat.loaded = true;
    g_groupChat.buf = GroupHeader() +
        L3(L"（群组模式：消息广播给所有在场宠物；每只宠物都能看到其他伙伴刚才的发言并可以互相接话；"
           L"「新会话」只清空群组窗口，不影响各宠物个人历史）\r\n",
           L"(Group mode: messages are broadcast to all online pets; each pet sees other pets' recent replies and can respond; "
           L"\"New Session\" clears only the group window, not each pet's own history.)\r\n",
           L"（グループモード：メッセージは全オンラインペットへ送信され、他の兄弟の発言を確認して返答できます。"
           L"「新しい会話」はグループウィンドウのみをクリアし、各ペットの履歴には影響しません）\r\n");
}
static void GroupRefreshLog() {                 
    if (!g_chatLog || !g_groupMode) return;
    SetWindowTextW(g_chatLog, g_groupChat.buf.c_str());
    int len = GetWindowTextLengthW(g_chatLog);
    SendMessageW(g_chatLog, EM_SETSEL, len, len);
    SendMessageW(g_chatLog, EM_SCROLLCARET, 0, 0);
}
static void GroupAppend(const wchar_t* line) {  
    GroupEnsureLoaded();
    std::wstring one = ChatCrlf(line);
    g_groupChat.buf += one + L"\r\n";
    if (g_groupMode && g_chatLog) ChatAppendLine(one.c_str());
}
static bool GroupAnyBusy() {                    
    if (g_groupChat.busy) return true;
    for (int id = 1; id <= petcfg::PET_MAX; ++id)
        if (PetOnField(id) && SlotBusy(id)) return true;
    return false;
}
static LRESULT CALLBACK ChatEditProc(HWND h, UINT m, WPARAM wp, LPARAM lp,
                                     UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) {       
        SendMessageW(g_self, WM_COMMAND, MAKELPARAM(2048, BN_CLICKED), (LPARAM)h);
        return 0;
    }
    return DefSubclassProc(h, m, wp, lp);
}


static SRWLOCK g_chatLock = SRWLOCK_INIT;
struct ChatTask {
    int pet = 1;
    int kind = 0;        
    std::string u8;
};
static DWORD WINAPI ChatThreadProc(void* p) {
    std::unique_ptr<ChatTask> t((ChatTask*)p);
    const int pet = t->pet;
    auto dis = [pet](chatcore::Kind k, const char* s) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        auto* w = new wchar_t[wn > 0 ? wn : 1];      
        w[0] = L'\0';
        if (wn > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, wn);
        PostMessageW(g_self, WM_APP + 1, (WPARAM)((pet << 8) | (int)k), (LPARAM)w);
    };
    int newPet = pet;
    AcquireSRWLockExclusive(&g_chatLock);
    chatcore::SetPet(pet);
    chatcore::Init();
    if (t->kind == 0) chatcore::Turn(t->u8, dis);
    else chatcore::NewSession(dis);
    newPet = chatcore::Pet();       
    ReleaseSRWLockExclusive(&g_chatLock);
    PostMessageW(g_self, WM_APP + 2, (WPARAM)pet, (LPARAM)newPet);
    return 0;
}
static bool ChatStartTask(ChatTask* t) {   
    HANDLE h = CreateThread(nullptr, 0, ChatThreadProc, t, 0, nullptr);
    if (!h) { delete t; return false; }
    CloseHandle(h);
    return true;
}


static std::vector<std::wstring> g_groupRecent;
static void GroupRecentPush(const std::wstring& line) {
    g_groupRecent.push_back(line);
    if (g_groupRecent.size() > 12) g_groupRecent.erase(g_groupRecent.begin());
}

static std::string GroupMemberCtxUtf8() {
    int ids[petcfg::PET_MAX]; int n = CollectGroupMembers(ids);
    std::wstring s;
    for (int i = 0; i < n; ++i) {
        if (i) s += L3(L"、", L", ", L"、");
        s += std::to_wstring(ids[i]) + L3(L"号·", L"#", L"番·") + PetLabel(ids[i]);
    }
    return WideToUtf8Pet(s);
}
static bool MentionTokenMatches(const std::wstring& tok, int petId) {
    if (tok.empty()) return false;
    bool digits = true;
    for (wchar_t c : tok) if (c < L'0' || c > L'9') { digits = false; break; }
    if (digits) return _wtoi(tok.c_str()) == petId;
    std::wstring t = tok;
    if (!t.empty() && t[0] == L'#') t.erase(t.begin());
    return _wcsicmp(t.c_str(), PetLabel(petId).c_str()) == 0;
}

static void ParseGroupMentions(const wchar_t* s, int len, const int* mem, int cnt, std::vector<int>& out) {
    std::wstring t(s, (size_t)(len > 0 ? len : 0));
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] != L'@' && t[i] != L'＠') continue;
        size_t j = i + 1;
        while (j < t.size() && (t[j] == L' ' || t[j] == L'\t')) ++j;
        size_t k = j;
        while (k < t.size() && t[k] != L' ' && t[k] != L'\t' && t[k] != L',' && t[k] != L'，' &&
               t[k] != L'、' && t[k] != L':' && t[k] != L'：' && t[k] != L'!' && t[k] != L'！' &&
               t[k] != L'?' && t[k] != L'？' && t[k] != L'\n' && t[k] != L'\r') ++k;
        if (k <= j) continue;
        std::wstring tok = t.substr(j, k - j);
        bool all = _wcsicmp(tok.c_str(), L"all") == 0 || tok == L"全体" || tok == L"所有人" || tok == L"大家";
        for (int m = 0; m < cnt; ++m) {
            if ((all || MentionTokenMatches(tok, mem[m])) &&
                std::find(out.begin(), out.end(), mem[m]) == out.end())
                out.push_back(mem[m]);
        }
    }
}

static int ParseSayTarget(const std::string& spoken, const std::vector<int>& members, int selfPet,
                          std::vector<int>* allTargets = nullptr) {
    int first = 0;
    for (size_t i = 0; i < spoken.size(); ++i) {
        if (spoken[i] != '@') continue;
        size_t j = i + 1;
        int id = 0; bool any = false;
        while (j < spoken.size() && spoken[j] >= '0' && spoken[j] <= '9') {
            id = id * 10 + (spoken[j] - '0'); j++; any = true;
        }
        if (!any) continue;
        if (id < 1 || id > petcfg::PET_MAX || id == selfPet) continue;
        if (std::find(members.begin(), members.end(), id) == members.end()) continue;
        if (allTargets && std::find(allTargets->begin(), allTargets->end(), id) == allTargets->end())
            allTargets->push_back(id);
        if (!first) first = id;
    }
    return first;
}

static std::string StripMentionPrefixes(const std::string& s) {
    std::string out = s;
    for (;;) {
        size_t a = out.find_first_not_of(" \t");
        if (a == std::string::npos) { out.clear(); break; }
        out = out.substr(a);
        if (!out.empty() && out[0] == '@') {
            size_t j = 1;
            while (j < out.size() && ((out[j] >= '0' && out[j] <= '9') ||
                   (out[j] >= 'A' && out[j] <= 'Z') || (out[j] >= 'a' && out[j] <= 'z') ||
                   out[j] == '_')) ++j;
            if (j > 1) {
                size_t k = j;
                while (k < out.size() && (out[k] == ' ' || out[k] == '\t')) ++k;
                if (k > j || k == out.size()) { out = out.substr(k); continue; }
            }
        }
        break;
    }
    return out;
}

static std::string NormSpoken(const std::string& s) {
    std::string t = StripMentionPrefixes(s), out;
    for (size_t i = 0; i < t.size(); ++i) {
        unsigned char c = (unsigned char)t[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '!' || c == '.' || c == ',' || c == '~' || c == '?' || c == ':') continue;
        out += (char)c;   
    }
    return out;
}




struct ChatGroupTask {
    std::vector<int> pets;
    std::string u8;
    std::string members;            
    std::vector<int> mentioned;     
    std::string recent;             
};
static DWORD WINAPI ChatGroupThreadProc(void* p) {
    std::unique_ptr<ChatGroupTask> t((ChatGroupTask*)p);
    AcquireSRWLockExclusive(&g_chatLock);
    std::vector<std::pair<int, std::string>> said;   
    std::vector<std::string> seenNorm;               
    int replyCount[petcfg::PET_MAX + 1] = {};
    struct OutMsg { chatcore::Kind kind; std::string text; };
    auto postGroup = [](int pet, int kind, int replyTo, const char* utf8) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
        auto* w = new wchar_t[wn > 0 ? wn : 1];
        w[0] = L'\0';
        if (wn > 0) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, wn);
        WPARAM wp = 0x10000u | (unsigned)((replyTo & 0xF) << 17) |
                    (unsigned)((pet & 0xFF) << 8) | (unsigned)(kind & 0xFF);
        PostMessageW(g_self, WM_APP + 1, wp, (LPARAM)w);
    };
    
    auto runTurn = [&](int pet, const std::string& ctx, std::string& outSpoken, int& outTarget,
                       std::string& outDisplay) -> bool {
        chatcore::SetPet(pet);
        chatcore::Init();
        chatcore::SetExtraContext(ctx);
        chatcore::SetEphemeral(true);
        std::vector<OutMsg> outs;
        auto dis = [&outs](chatcore::Kind k, const char* s) {
            outs.push_back({ k, s ? std::string(s) : std::string() });
        };
        chatcore::Turn(t->u8, dis);
        chatcore::SetEphemeral(false);
        
        for (const auto& o : outs) {
            if (o.kind != chatcore::Kind::Reply)
                postGroup(pet, (int)o.kind, 0, o.text.c_str());
        }
        std::string replyBuf;
        for (const auto& o : outs) if (o.kind == chatcore::Kind::Reply) replyBuf += o.text;
        outSpoken.clear(); outDisplay.clear(); outTarget = 0;
        if (replyBuf.empty()) return false;
        
        std::string spoken;
        size_t pos = 0;
        while (pos <= replyBuf.size()) {
            size_t e = replyBuf.find('\n', pos);
            std::string ln = replyBuf.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
            pos = e == std::string::npos ? replyBuf.size() + 1 : e + 1;
            size_t a = ln.find_first_not_of(" \t\r");
            if (a == std::string::npos) continue;
            ln = ln.substr(a);
            if (ln.size() >= 4 && (ln.compare(0, 4, "SAY ") == 0 || ln.compare(0, 4, "say ") == 0)) {
                std::string msg = ln.substr(4);
                if (!msg.empty()) { if (!spoken.empty()) spoken += " / "; spoken += msg; }
            }
        }
        if (spoken.empty()) spoken = replyBuf;
        outSpoken = spoken;
        outTarget = ParseSayTarget(spoken, t->pets, pet);
        outDisplay = StripMentionPrefixes(spoken);
        
        std::string nm = NormSpoken(spoken);
        if (!nm.empty() && std::find(seenNorm.begin(), seenNorm.end(), nm) != seenNorm.end()) {
            postGroup(pet, (int)chatcore::Kind::Info, 0, "（不重复接话）");
            return false;
        }
        if (!nm.empty()) seenNorm.push_back(nm);
        
        postGroup(pet, (int)chatcore::Kind::Reply, outTarget, outDisplay.c_str());
        return true;
    };
    auto buildCtx = [&](int pet, bool firstRound, int relayFrom, const std::string& relayText) -> std::string {
        std::string ctx = "[群聊模式] 你和用户，以及这些兄弟在同一个群聊里：" + t->members +
                          "（成员用 编号·名字 标注；SAY @编号 <台词> 表示定向接某位兄弟的话）。"
                          "你只代表你自己说话，不要替其他兄弟发言。";
        if (!t->recent.empty())
            ctx += "\n【群聊记录（群聊独立上下文，不属于你的个人历史）】\n" + t->recent;
        if (firstRound) ctx += "\n用户刚才说：" + t->u8;
        bool mentioned = std::find(t->mentioned.begin(), t->mentioned.end(), pet) != t->mentioned.end();
        if (relayFrom > 0) {
            ctx += "\n【群聊接力】" + std::to_string(relayFrom) + "号·" +
                   WideToUtf8Pet(PetLabel(relayFrom)) + " 刚才 @ 了你并说：" + relayText +
                   "。请自然接一句（用 SAY @<编号> <台词> 或 SAY <台词>）；没有必要接或没新内容就只输出 PASS，不要复读。";
        } else if (mentioned) {
            ctx += "\n【点名】用户 @ 了你，请务必回应（可直接 SAY 台词，也可 SAY @<编号> 接某位兄弟）。";
        } else if (!t->mentioned.empty()) {
            ctx += "\n【未点名】用户只点名了别的兄弟，没有点名你；只有你有新角度/补充/吐槽时才简短说一句，"
                   "否则只输出 PASS 不接话，不要重复前面兄弟的话。";
        } else {
            ctx += "\n用户没有点名具体成员：每只小人都会看到这条消息；请只说你自己角度的新内容，不要复读别人的话。";
        }
        if (!said.empty()) {
            ctx += "\n在你之前，兄弟们的发言（编号·名字：台词）：";
            for (const auto& sd : said)
                ctx += "\n- " + std::to_string(sd.first) + "号·" +
                       WideToUtf8Pet(PetLabel(sd.first)) + "：" + sd.second;
            ctx += "\n可以自然接他们的话（赞同/吐槽/补充/反驳/打招呼），用 SAY @<编号> <台词> 定向接力；"
                   "如果前面的兄弟已经说完了你想说的，就只输出 PASS，避免全员复读。";
        } else if (firstRound) {
            ctx += "\n你是第一个回复的；其他兄弟也会看到你的话，并可能接着你的话回应。";
        }
        ctx += "\n发言规则：只输出 1~2 行，优先一行 SAY @<编号> <短台词> 或 SAY <短台词>；"
               "不想接话/没新内容就只输出 PASS（不会显示成台词）；不要替其他兄弟说话。";
        return ctx;
    };

    
    for (int pet : t->pets) {
        bool mentioned = std::find(t->mentioned.begin(), t->mentioned.end(), pet) != t->mentioned.end();
        if (!t->mentioned.empty() && !mentioned) {
            
            
            unsigned h = (unsigned)((unsigned)pet * 2654435761u + (unsigned)t->u8.size() * 97u +
                                    (t->u8.empty() ? 0u : (unsigned)(unsigned char)t->u8[0]));
            if ((h % 100u) >= 25u) continue;
        }
        std::string spoken, display;
        int target = 0;
        if (runTurn(pet, buildCtx(pet, true, 0, ""), spoken, target, display)) {
            said.push_back({ pet, spoken });
            replyCount[pet]++;
        }
    }
    
    {
        std::vector<int> relayPets, relayFrom;
        std::vector<std::string> relayText;
        for (size_t i = 0; i < said.size(); ++i) {
            std::vector<int> tg;
            ParseSayTarget(said[i].second, t->pets, said[i].first, &tg);
            for (int id : tg) {
                if (id == said[i].first) continue;
                if (replyCount[id] >= 2) continue;                    
                if (std::find(relayPets.begin(), relayPets.end(), id) != relayPets.end()) continue;
                relayPets.push_back(id);
                relayFrom.push_back(said[i].first);
                relayText.push_back(StripMentionPrefixes(said[i].second));
            }
        }
        int budget = 2;   
        for (size_t k = 0; k < relayPets.size() && budget > 0; ++k) {
            const int pet = relayPets[k];
            std::string spoken, display;
            int target = 0;
            if (runTurn(pet, buildCtx(pet, false, relayFrom[k], relayText[k]), spoken, target, display)) {
                said.push_back({ pet, spoken });
                replyCount[pet]++;
                --budget;
            }
        }
    }
    ReleaseSRWLockExclusive(&g_chatLock);
    PostMessageW(g_self, WM_APP + 3, 0, 0);   
    return 0;
}


static void ReloadPetUi(HWND hwnd) {
    
    if (!petcfg::PetConfigExists(g_selPet))
        petcfg::WriteDefaultPetConfig(g_selPet, L"", g_selPet == 1);
    LoadIniState();
    std::string pi = petcfg::ConfigPathA(g_selPet);
    wchar_t nm[128]{};
    GetPrivateProfileStringW(L"pet", L"name", L"", nm, 128, petcfg::ConfigPath(g_selPet).c_str());
    SetWindowTextW(GetDlgItem(hwnd, 2003), nm);
    int ts = (int)(g_ini.tagScale * 10.0f + 0.5f);
    SendMessageW(GetDlgItem(hwnd, 2007), TBM_SETPOS, TRUE, (LPARAM)ts);
    wchar_t vb[16];
    swprintf_s(vb, L"%.1fx", ts / 10.0f);
    SetWindowTextW(GetDlgItem(hwnd, 2010), vb);
    char buf[256]{};
    HWND ivCmb = GetDlgItem(hwnd, 2036);
    GetPrivateProfileStringA("ai", "interval", "30", buf, 256, pi.c_str());
    int sec = atoi(buf);
    SendMessageW(ivCmb, CB_SETCURSEL, sec <= 10 ? 0 : sec <= 20 ? 1 : sec <= 30 ? 2 : sec <= 60 ? 3 : 4, 0);
    HWND mdCmb = GetDlgItem(hwnd, 2037);
    GetPrivateProfileStringA("chat", "model", "deepseek-flash", buf, 256, pi.c_str());
    int n = (int)SendMessageW(mdCmb, CB_GETCOUNT, 0, 0);
    SendMessageW(mdCmb, CB_SETCURSEL, (WPARAM)-1, 0);
    for (int i = 0; i < n; ++i) {
        wchar_t w[64]{}; SendMessageW(mdCmb, CB_GETLBTEXT, i, (LPARAM)w);
        char mb[128]{}; WideCharToMultiByte(CP_UTF8, 0, w, -1, mb, 128, nullptr, nullptr);
        if (!strcmp(mb, buf)) { SendMessageW(mdCmb, CB_SETCURSEL, i, 0); break; }
    }
    GetPrivateProfileStringA("chat", "apikey", "", buf, 256, pi.c_str());
    { wchar_t w[256]{}; MultiByteToWideChar(CP_UTF8, 0, buf, -1, w, 256); SetWindowTextW(GetDlgItem(hwnd, 2040), w); }
    GetPrivateProfileStringA("chat", "base", "", buf, 256, pi.c_str());
    { wchar_t w[256]{}; MultiByteToWideChar(CP_UTF8, 0, buf, -1, w, 256); SetWindowTextW(GetDlgItem(hwnd, 2044), w); }
    GetPrivateProfileStringA("chat", "thinking", "1", buf, 256, pi.c_str());
    SendMessageW(GetDlgItem(hwnd, 2038), BM_SETCHECK, buf[0] == '0' ? BST_UNCHECKED : BST_CHECKED, 0);
    GetPrivateProfileStringA("chat", "agent", "0", buf, 256, pi.c_str());
    SendMessageW(GetDlgItem(hwnd, 2045), BM_SETCHECK, buf[0] == '1' ? BST_CHECKED : BST_UNCHECKED, 0);
    InvalidateRect(hwnd, nullptr, FALSE);
    SyncUi();
}



static void SelectPet(HWND hwnd, int id) {
    if (id < 1) id = 1;
    if (id > petcfg::PET_MAX) id = petcfg::PET_MAX;
    g_selPet = id;
    if (g_have) IpcSendD(IPC_VIEWPET, (DWORD)id);   
    if (g_groupMode) g_groupMode = false;   
    ReloadPetUi(hwnd);
    ChatShowSlot(id);
}


static void DrawPetCard(const DRAWITEMSTRUCT* d) {
    int slot = (int)d->CtlID - 2070;
    if (slot < 0 || slot >= petcfg::PET_MAX) return;
    int pet = slot + 1;
    RECT r = d->rcItem;
    HDC dc = d->hDC;
    bool selected = (g_selPet == pet);
    bool hover = (g_hoverId == (int)d->CtlID);
    bool online = PetOnField(pet);
    bool aiOn = ReadPetAiModeFast(pet);
    COLORREF bg = selected ? RGB(236, 253, 245) : (hover ? RGB(243, 244, 246) : RGB(255, 255, 255));
    COLORREF bd = selected ? RGB(22, 163, 74) : RGB(229, 231, 235);
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, selected ? 2 : 1, bd);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pen);
    DeleteObject(br);
    
    int ax = r.left + 8, ay = r.top + 15;
    if (g_avatarReal[slot] && g_avatarBmp[slot]) {
        HDC md = CreateCompatibleDC(dc);
        HGDIOBJ oldb = SelectObject(md, g_avatarBmp[slot]);
        SetStretchBltMode(dc, COLORONCOLOR);
        BitBlt(dc, ax, ay, 40, 40, md, 0, 0, SRCCOPY);
        SelectObject(md, oldb);
        DeleteDC(md);
    }
    {
        HPEN ap = CreatePen(PS_SOLID, 1, selected ? RGB(22, 163, 74) : RGB(209, 213, 219));
        HGDIOBJ o1 = SelectObject(dc, ap);
        HGDIOBJ o2 = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, ax - 1, ay - 1, ax + 41, ay + 41);
        SelectObject(dc, o1);
        SelectObject(dc, o2);
        DeleteObject(ap);
    }
    SetBkMode(dc, TRANSPARENT);
    HFONT oldf = (HFONT)SelectObject(dc, g_fontSmall);
    
    wchar_t idt[32];
    swprintf_s(idt, L"#%d", pet);
    SetTextColor(dc, RGB(107, 114, 128));
    RECT tr{ r.left + 58, r.top + 8, r.right - 8, r.top + 24 };
    DrawTextW(dc, idt, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    
    SelectObject(dc, g_fontBold);
    SetTextColor(dc, RGB(17, 24, 39));
    std::wstring nm = PetDisplayName(pet);
    RECT nr{ r.left + 58, r.top + 24, r.right - 8, r.top + 45 };
    if (!nm.empty())
        DrawTextW(dc, nm.c_str(), -1, &nr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER);
    
    COLORREF sc = online ? RGB(22, 163, 74) : RGB(156, 163, 175);
    int dx = r.left + 60, dy = r.top + 52;
    HBRUSH dot = CreateSolidBrush(sc);
    HGDIOBJ o3 = SelectObject(dc, dot);
    HGDIOBJ o4 = SelectObject(dc, GetStockObject(NULL_PEN));
    Rectangle(dc, dx, dy, dx + 8, dy + 8);
    SelectObject(dc, o3);
    SelectObject(dc, o4);
    DeleteObject(dot);
    SelectObject(dc, g_fontSmall);
    SetTextColor(dc, sc);
    const wchar_t* st = online
        ? (aiOn ? L3(L"在线（AI 开）", L"Online (AI On)", L"オンライン AI")
                : L3(L"在线", L"Online", L"オンライン"))
        : L3(L"离线", L"Offline", L"オフライン");
    RECT sr{ r.left + 72, r.top + 46, r.right - 8, r.top + 65 };
    DrawTextW(dc, st, -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER);
    
    if (online && g_pstat[pet].ok && g_pstat[pet].alive) {
        const bool sv = (g_pstat[pet].gm == L"survival");
        RECT pr{ r.right - 52, r.top + 7, r.right - 8, r.top + 22 };
        HBRUSH pbg = CreateSolidBrush(sv ? RGB(255, 237, 213) : RGB(219, 234, 254));
        HPEN ppen = CreatePen(PS_SOLID, 1, sv ? RGB(253, 186, 116) : RGB(147, 197, 253));
        HGDIOBJ ob2 = SelectObject(dc, pbg);
        HGDIOBJ op2 = SelectObject(dc, ppen);
        Rectangle(dc, pr.left, pr.top, pr.right, pr.bottom);
        SelectObject(dc, op2);
        SelectObject(dc, ob2);
        DeleteObject(ppen);
        DeleteObject(pbg);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, sv ? RGB(194, 65, 12) : RGB(29, 78, 216));
        SelectObject(dc, g_fontSmall);
        DrawTextW(dc, sv ? L3(L"生存", L"Survival", L"サバイバル") : L3(L"创造", L"Creative", L"クリエイティブ"),
                  -1, &pr, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
    SelectObject(dc, oldf);
}


static void DrawFlatButton(const DRAWITEMSTRUCT* d, bool primary, bool on, bool hover, bool disabled) {
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    bool down = (d->itemState & ODS_SELECTED) != 0;
    if (d->itemState & ODS_DISABLED) disabled = true;
    COLORREF bg, fg, border;
    if (disabled) {
        bg = RGB(203, 208, 214); fg = RGB(255, 255, 255); border = bg;
    } else if (primary || on) {
        bg = down ? RGB(11, 18, 32) : hover ? RGB(17, 24, 39) : RGB(31, 41, 55);
        fg = RGB(255, 255, 255); border = bg;
    } else {
        bg = (hover || down) ? RGB(243, 244, 246) : RGB(255, 255, 255);
        fg = RGB(55, 65, 81); border = RGB(229, 231, 235);
    }
    HPEN pen = CreatePen(PS_INSIDEFRAME, 1, border);
    HBRUSH br = CreateSolidBrush(bg);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ of = SelectObject(dc, g_font);
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    wchar_t t[256]{};
    GetWindowTextW(d->hwndItem, t, 256);
    if ((d->CtlID == 2001 || d->CtlID == 2050) && on) wcscat_s(t, L"  \x2713");
    SetTextColor(dc, fg);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, op); SelectObject(dc, ob); SelectObject(dc, of);
    DeleteObject(pen); DeleteObject(br);
}



static int g_wizStep = 1;
static int g_wizPet = 1;
static int g_wizHoverId = 0;    
static std::wstring g_wizMc, g_wizKeyInit, g_wizBaseInit, g_wizModelInit;
static void WizUpdateMcLabel(HWND hwnd) {
    std::wstring s = g_wizMc.empty()
        ? std::wstring(L3(L"当前路径：（尚未选择 .minecraft 目录）",
                          L"Current path: (no .minecraft folder selected yet)",
                          L"現在のパス：（.minecraft フォルダー未選択）"))
        : (std::wstring(L3(L"当前路径：", L"Current path: ", L"現在のパス：")) + g_wizMc);
    SetWindowTextW(GetDlgItem(hwnd, 3011), s.c_str());
}
static std::wstring WizGetModel(HWND hwnd) {
    wchar_t m[64]{};
    HWND c = GetDlgItem(hwnd, 3023);
    if (c) SendMessageW(c, WM_GETTEXT, 64, (LPARAM)m);
    return m[0] ? m : L"deepseek-flash";
}
static void WizShowStep(HWND hwnd, int step) {
    if (step < 1) step = 1;
    if (step > 4) step = 4;
    g_wizStep = step;
    struct Ctx { int step; } ctx{ step };
    EnumChildWindows(hwnd, [](HWND h, LPARAM lp) -> BOOL {
        LONG_PTR tag = GetWindowLongPtrW(h, GWLP_USERDATA);
        if (tag >= 1 && tag <= 4) ShowWindow(h, (int)tag == ((Ctx*)lp)->step ? SW_SHOW : SW_HIDE);
        return TRUE;
    }, (LPARAM)&ctx);
    
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    
    const wchar_t* title = step == 1 ? L3(L"欢迎使用 WinCraft 桌面宠物", L"Welcome to WinCraft Desktop Pets", L"WinCraft デスクトップペットへようこそ")
                          : step == 2 ? L3(L"游戏资源（.minecraft）", L"Game Assets (.minecraft)", L"ゲームリソース（.minecraft）")
                          : step == 3 ? L3(L"AI 配置", L"AI Setup", L"AI 設定")
                                      : L3(L"完成配置", L"Finish Setup", L"設定完了");
    SetWindowTextW(GetDlgItem(hwnd, 3000), title);
    wchar_t ind[48];
    swprintf_s(ind, L3(L"第 %d 步 / 共 4 步", L"Step %d of 4", L"ステップ %d / 4"), step);
    SetWindowTextW(GetDlgItem(hwnd, 3009), ind);
    EnableWindow(GetDlgItem(hwnd, 3005), step > 1);
    SetWindowTextW(GetDlgItem(hwnd, 3007),
                   step == 4 ? L3(L"完成并进入", L"Finish", L"完了して開始")
                             : L3(L"下一步", L"Next", L"次へ"));
    if (step == 4) {
        wchar_t wk[512]{}, wb[512]{};
        GetWindowTextW(GetDlgItem(hwnd, 3020), wk, 512);
        GetWindowTextW(GetDlgItem(hwnd, 3022), wb, 512);
        std::wstring key = TrimWCtl(wk), base = TrimWCtl(wb), model = WizGetModel(hwnd);
        bool syncAll = SendMessageW(GetDlgItem(hwnd, 3024), BM_GETCHECK, 0, 0) == BST_CHECKED;
        std::wstring keyTxt;
        if (key.empty()) {
            keyTxt = L3(L"未填写（稍后可在「AI 配置」页填写）",
                        L"Not set (fill later in the AI page)",
                        L"未入力（後で「AI 設定」ページで入力）");
        } else {
            std::wstring tail = key.size() > 4 ? key.substr(key.size() - 4) : std::wstring(L"****");
            if (g_lang == 1) keyTxt = L"Set (last 4: …" + tail + L")";
            else if (g_lang == 2) keyTxt = L"設定済み（末尾 …" + tail + L"）";
            else keyTxt = L"已填写（尾号 …" + tail + L"）";
        }
        std::wstring mcTxt = g_wizMc.empty()
            ? std::wstring(L3(L"未选择（稍后可在「总览」页选择）", L"Not selected (choose later in Overview)", L"未選択（後で「概要」ページで選択）"))
            : g_wizMc;
        std::wstring baseTxt = base.empty()
            ? (std::wstring(L"https://api.deepseek.com") + L3(L"（默认）", L" (default)", L"（既定）"))
            : base;
        std::wstring scopeTxt;
        if (syncAll) {
            scopeTxt = L3(L"1~4 号所有宠物（各自名字/人设/记忆/历史不变）",
                          L"All pets 1-4 (names/personas/memory/history unchanged)",
                          L"1~4 の全ペット（名前、ペルソナ、記憶、履歴は維持）");
        } else if (g_lang == 1) {
            scopeTxt = L"Pet " + std::to_wstring(g_wizPet);
        } else if (g_lang == 2) {
            scopeTxt = L"ペット " + std::to_wstring(g_wizPet);
        } else {
            scopeTxt = std::to_wstring(g_wizPet) + L" 号宠物";
        }
        wchar_t sum[2048];
        swprintf_s(sum,
            L3(L"即将完成配置：\r\n\r\n"
               L"▪ .minecraft：%ls\r\n"
               L"▪ API Key：%ls\r\n"
               L"▪ Base URL：%ls\r\n"
               L"▪ 模型：%ls\r\n"
               L"▪ 应用范围：%ls\r\n\r\n"
               L"配置会保存到 %%APPDATA%%\\WinCraft\\pets\\N\\config.ini；\r\n"
               L"完成后可在「总览 → 配置向导」或各设置页随时修改。",
               L"About to finish setup:\r\n\r\n"
               L"▪ .minecraft: %ls\r\n"
               L"▪ API Key: %ls\r\n"
               L"▪ Base URL: %ls\r\n"
               L"▪ Model: %ls\r\n"
               L"▪ Apply to: %ls\r\n\r\n"
               L"Saved to %%APPDATA%%\\WinCraft\\pets\\N\\config.ini.\r\n"
               L"You can change these anytime in Overview → Setup Wizard or each settings page.",
               L"設定を完了します：\r\n\r\n"
               L"▪ .minecraft：%ls\r\n"
               L"▪ API Key：%ls\r\n"
               L"▪ Base URL：%ls\r\n"
               L"▪ モデル：%ls\r\n"
               L"▪ 適用範囲：%ls\r\n\r\n"
               L"%%APPDATA%%\\WinCraft\\pets\\N\\config.ini に保存されます。\r\n"
               L"完了後も「概要 → セットアップガイド」や各ページでいつでも変更できます。"),
            mcTxt.c_str(), keyTxt.c_str(), baseTxt.c_str(), model.c_str(), scopeTxt.c_str());
        SetWindowTextW(GetDlgItem(hwnd, 3030), sum);
    }
}
static void WizSendStr(int pet, DWORD cmd, const std::wstring& w) {
    if (!g_have || w.empty()) return;
    IpcSendPet(pet, cmd, w.c_str(), (DWORD)((w.size() + 1) * sizeof(wchar_t)));
}
static void WizFinish(HWND hwnd) {
    
    if (!g_wizMc.empty()) {
        WritePrivateProfileStringW(L"pet", L"mcPath", g_wizMc.c_str(), petcfg::SettingsPath().c_str());
        if (g_have) IpcSendStr(IPC_MCPATH, g_wizMc.c_str());
    }
    
    wchar_t wk[512]{}, wb[512]{};
    GetWindowTextW(GetDlgItem(hwnd, 3020), wk, 512);
    GetWindowTextW(GetDlgItem(hwnd, 3022), wb, 512);
    std::wstring key = TrimWCtl(wk), base = TrimWCtl(wb), model = WizGetModel(hwnd);
    if (base.empty()) base = L"https://api.deepseek.com";
    bool syncAll = SendMessageW(GetDlgItem(hwnd, 3024), BM_GETCHECK, 0, 0) == BST_CHECKED;
    for (int id = 1; id <= petcfg::PET_MAX; ++id) {
        if (!syncAll && id != g_wizPet) continue;
        petcfg::EnsurePetDirs(id);
        WriteAiFieldUtf8(id, "chat", "apikey", key);
        WriteAiFieldUtf8(id, "chat", "base", base);
        WriteAiFieldUtf8(id, "chat", "model", model);
        if (g_have && (id == 1 || PetIsActive(id))) {
            WizSendStr(id, IPC_KEY, key);
            WizSendStr(id, IPC_BASE, base);
            WizSendStr(id, IPC_MODEL, model);
        }
    }
    WritePrivateProfileStringA("pet", "setupDone", "1", petcfg::SettingsPathA().c_str());
    bool autoStart = SendMessageW(GetDlgItem(hwnd, 3031), BM_GETCHECK, 0, 0) == BST_CHECKED;
    bool toChat = SendMessageW(GetDlgItem(hwnd, 3032), BM_GETCHECK, 0, 0) == BST_CHECKED;
    DestroyWindow(hwnd);                   
    if (autoStart) {
        if (!g_have) LaunchPet();
        else if (!g_st.running && g_st.mcReady) IpcSend(IPC_START, nullptr, 0);
    }
    ReloadPetUi(g_self);
    SetTab(g_self, toChat ? 4 : 0);
    SyncUi();
}
static LRESULT CALLBACK WizardWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        if (!g_fontH1)
            g_fontH1 = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_wizHoverId = 0;
        
        for (size_t i = 0; i < g_i18n.size(); ) {
            if (!IsWindow(g_i18n[i].first)) g_i18n.erase(g_i18n.begin() + (ptrdiff_t)i);
            else ++i;
        }
        auto tag = [&](HWND h, int t) { SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)t); return h; };
        auto wstatic = [&](int x, int y, int w, int h2, const wchar_t* t, int id, int tagn, HFONT f, DWORD st) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | st, x, y, w, h2,
                                     hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
            RegI18n(s, t);
            return tag(s, tagn);
        };
        auto wbtn = [&](int x, int y, int w, int h2, const wchar_t* t, int id, int tagn) {
            
            HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                     x, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(b, t);
            return tag(b, tagn);
        };
        auto wedit = [&](int x, int y, int w, int h2, int id, int tagn, DWORD st, const wchar_t* cue) {
            HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | st,
                                     x, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(e, WM_SETFONT, (WPARAM)g_font, TRUE);
            if (cue) SendMessageW(e, (UINT)(0x1501), TRUE, (LPARAM)cue);
            return tag(e, tagn);
        };
        auto wcheck = [&](int x, int y, int w, int h2, const wchar_t* t, int id, int tagn) {
            HWND c = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                     x, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(c, t);
            return tag(c, tagn);
        };
        
        wstatic(24, 16, 390, 34, L"", 3000, 0, g_fontH1, SS_LEFT);
        wstatic(420, 24, 116, 18, L"", 3009, 0, g_fontSmall, SS_RIGHT);
        
        wstatic(24, 82, 512, 322,
            L"欢迎使用 WinCraft 桌面宠物！\r\n\r\n"
            L"接下来只需要 3 件小事就能开始：\r\n\r\n"
            L"① 指定 Minecraft 资源：选择正版原版 26.1 的 .minecraft 根目录（只读取，不修改游戏文件）。\r\n"
            L"② 配置 AI 对话：填入 API Key / Base URL / 模型（默认 DeepSeek，一次可同步到全部 1~4 号宠物）。\r\n"
            L"③ 启动并开始玩：pet.exe 会站在任务栏上，控制面板和 petchat 都可以和它聊天、下指令。\r\n\r\n"
            L"每只宠物都有独立的配置、人设、记忆、物品栏、聊天历史与会话，保存在\r\n"
            L"%APPDATA%\\WinCraft\\pets\\1~4\\ 下；所有设置稍后都能在控制面板里继续调整。\r\n\r\n"
            L"点击「下一步」开始；也可以点「跳过向导」，稍后再通过「总览 → 配置向导」重新打开。",
            3010, 1, g_font, SS_LEFT);
        
        wstatic(24, 80, 512, 52,
            L"请选择正版 Minecraft 26.1 的 .minecraft 根目录。\r\n"
            L"程序只会读取其中的 versions\\26.1\\26.1.jar 与 assets（材质、字体、音效），不会修改或上传。",
            0, 2, g_font, SS_LEFT);
        wstatic(24, 142, 512, 44, L"", 3011, 2, g_font, SS_LEFT);
        wbtn(24, 198, 276, 32, L"自动检测（%APPDATA%\\.minecraft）", 3001, 2);
        wbtn(312, 198, 200, 32, L"选择文件夹…", 3002, 2);
        wstatic(24, 246, 512, 74,
            L"说明：如果暂时没有正版客户端，可以先跳过这一步，稍后在「总览」页选择；\r\n"
            L"没有正确资源时 pet.exe 会显示 Not ready，选好目录后会自动开始加载（进度条在总览页）。",
            3012, 2, g_fontSmall, SS_LEFT);
        
        wstatic(24, 74, 200, 18, L"API Key（sk-...）", 0, 3, g_font, SS_LEFT);
        wedit(24, 94, 512, 26, 3020, 3, ES_PASSWORD, L"sk-...");
        wcheck(24, 126, 160, 20, L"显示 API Key", 3028, 3);
        wstatic(24, 152, 200, 18, L"Base URL", 0, 3, g_font, SS_LEFT);
        wedit(24, 172, 512, 26, 3022, 3, 0, L"https://api.deepseek.com");
        wstatic(24, 208, 60, 18, L"模型", 0, 3, g_font, SS_LEFT);
        HWND md = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                  90, 202, 230, 180, hwnd, (HMENU)3023, nullptr, nullptr);
        for (const wchar_t* s : { L"deepseek-flash", L"deepseek-chat", L"deepseek-reasoner", L"deepseek-v4-pro" })
            SendMessageW(md, CB_ADDSTRING, 0, (LPARAM)s);
        SendMessageW(md, WM_SETFONT, (WPARAM)g_font, TRUE);
        tag(md, 3);
        wcheck(24, 236, 512, 20, L"同时应用到 1~4 号所有宠物（各自名字 / 人设 / 记忆 / 历史不变）", 3024, 3);
        wbtn(24, 270, 224, 32, L"填入 DeepSeek 推荐配置", 3025, 3);
        wbtn(260, 270, 210, 32, L"打开网页获取 API Key", 3026, 3);
        wstatic(24, 314, 512, 96,
            L"推荐使用 DeepSeek：Base URL 填 https://api.deepseek.com，模型选 deepseek-flash；\r\n"
            L"API Key 可在 platform.deepseek.com 创建。也可以先跳过，稍后在「AI 配置」页填写。\r\n"
            L"API Key 只保存在本机 %APPDATA%\\WinCraft\\pets\\N\\config.ini，不会上传到其它地方。",
            3027, 3, g_fontSmall, SS_LEFT);
        
        wstatic(24, 70, 512, 212, L"", 3030, 4, g_font, SS_LEFT);
        wcheck(24, 288, 512, 22, L"完成后自动启动 pet.exe（若尚未连接）；已连接但未运行且资源就绪则 Start", 3031, 4);
        wcheck(24, 316, 512, 22, L"完成后切换到「对话」页", 3032, 4);
        wstatic(24, 348, 512, 42,
            L"所有设置随时都能在控制面板里修改；也可以点「总览 → 配置向导」重新打开本向导。",
            3033, 4, g_fontSmall, SS_LEFT);
        
        wbtn(24, 420, 96, 32, L"上一步", 3005, 0);
        wbtn(130, 420, 110, 32, L"跳过向导", 3006, 0);
        wbtn(408, 420, 128, 32, L"下一步", 3007, 0);
        
        WizUpdateMcLabel(hwnd);
        SetWindowTextW(GetDlgItem(hwnd, 3020), g_wizKeyInit.c_str());
        SetWindowTextW(GetDlgItem(hwnd, 3022), g_wizBaseInit.empty() ? L"https://api.deepseek.com" : g_wizBaseInit.c_str());
        {
            int n = (int)SendMessageW(md, CB_GETCOUNT, 0, 0), sel = 0;
            for (int i = 0; i < n; ++i) {
                wchar_t w[64]{}; SendMessageW(md, CB_GETLBTEXT, i, (LPARAM)w);
                if (g_wizModelInit == w) { sel = i; break; }
            }
            SendMessageW(md, CB_SETCURSEL, sel, 0);
        }
        SendMessageW(GetDlgItem(hwnd, 3024), BM_SETCHECK, IsFirstRunSetup() ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(GetDlgItem(hwnd, 3031), BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(GetDlgItem(hwnd, 3032), BM_SETCHECK, BST_CHECKED, 0);
        WizShowStep(hwnd, 1);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(229, 231, 235));
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, 24, 62, nullptr);
        LineTo(dc, 536, 62);
        SelectObject(dc, op);
        DeleteObject(pen);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        int id = GetDlgCtrlID((HWND)lp);
        SetTextColor(dc, id == 3009 ? RGB(107, 114, 128) : RGB(31, 41, 55));
        return (LRESULT)g_bgBrush;
    }
    case WM_DRAWITEM: {     
        const DRAWITEMSTRUCT* d = (const DRAWITEMSTRUCT*)lp;
        bool hover = (d->CtlID == g_wizHoverId);
        bool disabled = !IsWindowEnabled(d->hwndItem) || (d->itemState & ODS_DISABLED);
        DrawFlatButton(d, d->CtlID == 3007, false, hover, disabled);   
        return TRUE;
    }
    case WM_MOUSEMOVE: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        HWND h = ChildWindowFromPoint(hwnd, pt);
        int id = (h && h != hwnd) ? GetDlgCtrlID(h) : 0;
        if (id != g_wizHoverId) {
            if (g_wizHoverId) InvalidateRect(GetDlgItem(hwnd, g_wizHoverId), nullptr, FALSE);
            g_wizHoverId = id;
            if (id) InvalidateRect(GetDlgItem(hwnd, id), nullptr, FALSE);
        }
        TRACKMOUSEEVENT te{ sizeof(te), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&te);
        break;
    }
    case WM_MOUSELEAVE:
        if (g_wizHoverId) {
            InvalidateRect(GetDlgItem(hwnd, g_wizHoverId), nullptr, FALSE);
            g_wizHoverId = 0;
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        switch (id) {
        case 3001: {
            std::wstring d = AutoDetectMcDir();
            if (d.empty()) {
                MessageBoxW(hwnd,
                    L3(L"未在 %APPDATA%\\.minecraft 找到目录。\r\n请点击「选择文件夹…」手动指定 .minecraft 根目录。",
                       L".minecraft was not found at %APPDATA%\\.minecraft.\r\nClick \"Choose Folder...\" to select it manually.",
                       L"%APPDATA%\\.minecraft が見つかりません。\r\n「フォルダーを選択…」から手動で指定してください。"),
                    L"WinCraft", MB_ICONINFORMATION);
            } else { g_wizMc = d; WizUpdateMcLabel(hwnd); }
            break;
        }
        case 3002: {
            std::wstring d = PickFolder(hwnd);
            if (!d.empty()) { g_wizMc = d; WizUpdateMcLabel(hwnd); }
            break;
        }
        case 3025:
            SetWindowTextW(GetDlgItem(hwnd, 3022), L"https://api.deepseek.com");
            SendMessageW(GetDlgItem(hwnd, 3023), CB_SETCURSEL, 0, 0);
            break;
        case 3026:
            ShellExecuteW(nullptr, L"open", L"https://platform.deepseek.com/api_keys", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 3028: {
            bool show = SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
            SendMessageW(GetDlgItem(hwnd, 3020), EM_SETPASSWORDCHAR, show ? 0 : (WPARAM)L'*', 0);
            InvalidateRect(GetDlgItem(hwnd, 3020), nullptr, TRUE);
            break;
        }
        case 3005:
            WizShowStep(hwnd, g_wizStep - 1);
            break;
        case 3006:
            WritePrivateProfileStringA("pet", "setupDone", "1", petcfg::SettingsPathA().c_str());
            DestroyWindow(hwnd);
            break;
        case 3007:
            if (g_wizStep < 4) WizShowStep(hwnd, g_wizStep + 1);
            else WizFinish(hwnd);
            break;
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: {
        HWND owner = GetWindow(hwnd, GW_OWNER);
        if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
        g_wiz = nullptr;
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static void OpenWizard(HWND owner, int petId) {
    if (g_wiz && IsWindow(g_wiz)) { SetForegroundWindow(g_wiz); return; }
    if (petId < 1 || petId > petcfg::PET_MAX) petId = 1;
    g_wizPet = petId;
    PetChatCfg cc = ReadPetChatCfg(petId);
    g_wizKeyInit = cc.key;
    g_wizBaseInit = cc.base.empty() ? L"https://api.deepseek.com" : cc.base;
    g_wizModelInit = cc.model.empty() ? L"deepseek-flash" : cc.model;
    g_wizMc = ReadMcPathGlobal();
    if (g_wizMc.empty()) g_wizMc = AutoDetectMcDir();
    static bool s_wizCls = false;
    if (!s_wizCls) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WizardWndProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_bgBrush;
        wc.lpszClassName = L"PET_WIZARD";
        RegisterClassExW(&wc);
        s_wizCls = true;
    }
    RECT orc{};
    if (owner && IsWindow(owner)) GetWindowRect(owner, &orc);
    else { orc.right = 800; orc.bottom = 600; }
    const int W = 576, H = 500;
    int x = orc.left + ((orc.right - orc.left) - W) / 2;
    int y = orc.top + ((orc.bottom - orc.top) - H) / 2;
    if (owner && IsWindow(owner)) EnableWindow(owner, FALSE);
    g_wiz = CreateWindowExW(WS_EX_DLGMODALFRAME, L"PET_WIZARD",
                            L3(L"WinCraft 配置向导", L"WinCraft Setup Wizard", L"WinCraft セットアップガイド"),
                            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, W, H,
                            owner, nullptr, g_hInst, nullptr);
    if (g_wiz) {
        ShowWindow(g_wiz, SW_SHOW);
        SetForegroundWindow(g_wiz);
    } else if (owner) {
        EnableWindow(owner, TRUE);
    }
}


static void ApplyLanguage(HWND hwnd) {
    if (!hwnd) hwnd = g_self;
    RefreshTabNames();
    RefreshComboTexts(hwnd);
    ApplyI18nRegistry();
    if (HWND lc = GetDlgItem(hwnd, 2108)) SendMessageW(lc, CB_SETCURSEL, (WPARAM)g_lang, 0);
    if (HWND ce = GetDlgItem(hwnd, 2047))
        SendMessageW(ce, (UINT)(0x1501), TRUE,
                     (LPARAM)L3(L"聊点什么…", L"Type a message...", L"ペットに話しかける…"));
    if (HWND dbg = GetDlgItem(hwnd, 2063)) {
        if (!g_dbgOn)
            SetWindowTextW(dbg, L3(L"点击上方「调试信息」开关开始采集。\r\n",
                                   L"Turn on Debug Info above to start collecting.\r\n",
                                   L"上の「デバッグ情報」をオンにすると収集を開始します。\r\n"));
    }
    if (g_wiz && IsWindow(g_wiz)) {
        WizUpdateMcLabel(g_wiz);
        WizShowStep(g_wiz, g_wizStep);
    }
    if (hwnd == g_self) SyncUi();
    
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}


static LRESULT CALLBACK CtrlWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_fontSmall = CreateFontW(-11, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_fontBold = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_fontMsg = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_fontDbg = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        g_fontH1 = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        petcfg::MigrateLegacy();   
        LoadLang();                
        LoadIniState();            
        const int OX = SIDE_W;     
        int pg = 0;                
        auto setpg = [&](HWND h) { SetWindowLongPtrW(h, GWLP_USERDATA, pg); return h; };
        auto label = [&](int x, int y, const wchar_t* t, int w = 220) {
            HWND h = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE,
                                     x + OX, y, w, 16, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
            RegI18n(h, t);
            return setpg(h);
        };
        auto note = [&](int x, int y, int w, int h2, int id, const wchar_t* t) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     x + OX, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
            RegI18n(s, t);
            return setpg(s);
        };
        auto status = [&](int id, int x, int y, int w, int h2) {
            HWND s = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     x + OX, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
            return setpg(s);
        };
        auto flatBtn = [&](const wchar_t* t, int x, int y, int w, int h2, int id) {
            HWND b = CreateWindowExW(0, L"BUTTON", t,
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                     x + OX, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(b, t);
            return setpg(b);
        };
        auto group = [&](const wchar_t* t, int x, int y, int w, int h2) {
            HWND g = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                                     x + OX, y, w, h2, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(g, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(g, t);
            return setpg(g);
        };

        
        pg = 0;
        group(L"运行状态", 16, 46, 568, 154);
        label(32, 68, L"Pet 连接", 80);
        status(2019, 116, 65, 200, 18);
        label(356, 68, L"界面语言", 70);
        {
            HWND langCmb = setpg(CreateWindowExW(0, L"COMBOBOX", L"",
                                                 WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                                 OX + 428, 62, 138, 180, hwnd, (HMENU)2108, nullptr, nullptr));
            for (const wchar_t* s : { L"简体中文", L"English", L"日本語" })
                SendMessageW(langCmb, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(langCmb, WM_SETFONT, (WPARAM)g_font, TRUE);
            SendMessageW(langCmb, CB_SETCURSEL, (WPARAM)g_lang, 0);
        }
        label(32, 92, L"游戏资源", 80);
        status(2011, 116, 89, 220, 18);
        {
            HWND pb = setpg(CreateWindowExW(0, PROGRESS_CLASSW, L"",
                                            WS_CHILD | WS_VISIBLE | PBS_SMOOTH | PBS_MARQUEE,
                                            OX + 32, 114, 536, 8, hwnd, (HMENU)2013, nullptr, nullptr));
            SendMessageW(pb, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
            SendMessageW(pb, PBM_SETBARCOLOR, 0, RGB(22, 163, 74));
        }
        {
            HWND hMc = note(32, 128, 536, 18, 2090, L"");
            SetWindowLongPtrW(hMc, GWL_STYLE, GetWindowLongPtrW(hMc, GWL_STYLE) | SS_ENDELLIPSIS);
        }
        flatBtn(L"选择 .minecraft 目录", 32, 152, 236, 28, 2012);
        flatBtn(L"Launch Pet", 280, 152, 288, 28, 2002);

        group(L"当前选中宠物", 16, 206, 568, 166);
        {
            HWND st = setpg(CreateWindowExW(0, L"STATIC", L"当前 1 离线", WS_CHILD | WS_VISIBLE,
                                            OX + 32, 226, 536, 18, hwnd, (HMENU)2076, nullptr, nullptr));
            SendMessageW(st, WM_SETFONT, (WPARAM)g_font, TRUE);
        }
        note(32, 248, 536, 48, 2091, L"");
        flatBtn(L"配置向导", 32, 298, 150, 30, 2080);
        flatBtn(L"打开配置文件夹", 194, 298, 176, 30, 2085);
        flatBtn(L"打开聊天目录", 382, 298, 170, 30, 2086);

        group(L"新手引导 / 快速上手", 16, 380, 568, 198);
        note(32, 402, 536, 164, 2092,
             L"① 选好 .minecraft：在上方选择正版 Minecraft 26.1 的 .minecraft 根目录（只读取 versions\\26.1 与 assets，不会改动游戏文件）。\r\n"
             L"② 配置 AI：点「配置向导」或切到「AI 配置」页，填写 API Key / Base URL / 模型。每只宠物的配置、人设、记忆、物品栏与聊天记录都独立保存在 pets\\1~4\\。\r\n"
             L"③ 开始使用：点 Launch / Start Pet 启动宠物；在「对话」页选中宠物聊天或开群组模式；在「宠物 / 操控」页调整外观与行为。\r\n"
             L"提示：控制面板里的配置项离线也能修改，连接 / 启动后自动生效；AI 配置可用「AI 配置 → 同步到所有宠物」一次填好。");

        group(L"会话存档（退出时保存全部状态）", 16, 586, 568, 84);
        flatBtn(L"退出时保存状态", 32, 612, 236, 28, 2024);
        flatBtn(L"立即保存", 280, 612, 130, 28, 2025);
        flatBtn(L"读取存档", 422, 612, 146, 28, 2026);

        
        pg = 1;
        group(L"身份与皮肤", 16, 46, 568, 146);
        label(32, 68, L"Minecraft 正版 ID / 显示名", 260);
        {
            HWND edit = setpg(CreateWindowExW(0, L"EDIT", L"",
                                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                                              OX + 32, 88, 240, 26, hwnd, (HMENU)2003, nullptr, nullptr));
            SendMessageW(edit, WM_SETFONT, (WPARAM)g_font, TRUE);
            SendMessageW(edit, (UINT)(0x1501), TRUE, (LPARAM)L"Minecraft ID");
        }
        flatBtn(L"应用", 280, 88, 70, 26, 2004);
        note(360, 86, 208, 64, 0,
             L"填写正版 Minecraft ID（如 Notch）可联网获取皮肤；显示名同时用于头顶名牌与对话。");
        note(32, 152, 536, 34, 0,
             L"每只宠物独立保存名字 / 皮肤：在线改名立即换肤，离线修改下次启动生效。");

        group(L"披风", 16, 200, 568, 108);
        flatBtn(L"Cape", 32, 222, 150, 28, 2001);
        flatBtn(L"Mojang", 190, 222, 110, 28, 2005);
        flatBtn(L"OptiFine", 308, 222, 110, 28, 2006);
        note(32, 260, 536, 36, 0,
             L"Cape：是否显示披风；Mojang：官方披风（按正版 ID 抓取）；OptiFine：本地 OptiFine 披风。均按当前选中宠物独立保存。");

        group(L"名牌大小", 16, 316, 568, 126);
        label(32, 338, L"名牌缩放", 88);
        {
            HWND tb = setpg(CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                                            WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                                            OX + 124, 334, 292, 26, hwnd, (HMENU)2007, nullptr, nullptr));
            SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELPARAM(5, 40));
            SendMessageW(tb, TBM_SETPOS, TRUE, 10);
        }
        status(2010, 424, 338, 50, 18);
        flatBtn(L"Reset", 484, 334, 68, 26, 2008);
        note(32, 368, 536, 36, 0,
             L"拖动实时调整头顶名字牌缩放（0.5x – 4.0x）；Reset 恢复 1.0x。离线修改会在下次启动生效。");

        group(L"独立配置位置", 16, 450, 568, 152);
        note(32, 474, 536, 110, 2105, L"");

        
        pg = 2;
        group(L"手动操控（全局互斥）", 16, 46, 568, 128);
        flatBtn(L"Manual Mode", 32, 70, 260, 32, 2009);
        note(304, 68, 264, 56, 0,
             L"同一时间只允许一只宠物接受键盘 / 鼠标操控。给当前宠物开启后，pet.exe 会自动让其它宠物退出操控并恢复 AI / 闲逛。");
        note(32, 112, 536, 48, 0,
             L"操控键：WASD 移动，空格 跳跃，Shift 潜行，1-9 / 滚轮 切换物品栏，E 打开背包，鼠标左键挖 / 放，右键交互。");

        group(L"交互与碰撞", 16, 180, 568, 180);
        flatBtn(L"Hitbox", 32, 202, 256, 28, 2014);
        flatBtn(L"Cursor Grab", 300, 202, 256, 28, 2015);
        flatBtn(L"Pin On Top", 32, 236, 256, 28, 2016);
        flatBtn(L"Global R-Click", 300, 236, 256, 28, 2017);
        note(32, 274, 536, 38, 0,
             L"Hitbox：显示碰撞箱；Cursor Grab：允许鼠标拖拽 / 拎起宠物（生物也可拖）；Pin On Top：窗口始终置顶；Global R-Click：鼠标右键远程交互。");
        flatBtn(L"切换游戏模式", 32, 318, 256, 28, 2180);
        flatBtn(L"全部切换游戏模式", 300, 318, 256, 28, 2181);

        group(L"视图与渲染", 16, 366, 568, 218);
        flatBtn(L"World View", 32, 388, 172, 28, 2020);
        flatBtn(L"Textured View", 214, 388, 172, 28, 2021);
        flatBtn(L"第一人称相机", 396, 388, 172, 28, 2023);
        flatBtn(L"控件透视", 32, 422, 172, 28, 2022);
        flatBtn(L"MC 消息栏", 214, 422, 172, 28, 2027);
        label(396, 426, L"渲染帧率限制", 172);
        {
            HWND fpsCmb = setpg(CreateWindowExW(0, L"COMBOBOX", L"",
                                                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                                OX + 396, 444, 172, 200, hwnd, (HMENU)2064, nullptr, nullptr));
            for (const wchar_t* s : { L"30 FPS", L"60 FPS", L"垂直同步", L"无限制（不建议）" })
                SendMessageW(fpsCmb, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(fpsCmb, WM_SETFONT, (WPARAM)g_font, TRUE);
            char buf[16]{};
            GetPrivateProfileStringA("pet", "fpsMode", "2", buf, 16, petcfg::SettingsPathA().c_str());
            int m = atoi(buf);
            if (m < 0 || m > 3) m = 2;
            SendMessageW(fpsCmb, CB_SETCURSEL, (WPARAM)m, 0);
        }
        note(32, 460, 256, 36, 0,
             L"World View：世界预览窗；Textured View：真实材质；控件透视：显示桌面控件边框。");
        note(32, 500, 256, 36, 0,
             L"MC 消息栏：屏幕左下角（任务栏地面线）显示小人加入/退出与聊天消息。");
        note(300, 476, 256, 58, 0,
             L"帧率：垂直同步最顺滑；30 / 60 更省电；无限制耗电更高。离线修改下次启动生效。");
        note(32, 540, 536, 36, 0,
             L"第一人称相机：以选中小人的眼睛看世界；在左侧切换小人时相机跟随切换（视图窗内按 V 也可开关）。");

        
        pg = 3;
        group(L"AI 自主模式（当前选中宠物）", 16, 46, 568, 152);
        flatBtn(L"AI Mode", 32, 68, 536, 30, 2035);
        label(32, 110, L"思考间隔", 100);
        {
            HWND ivCmb = setpg(CreateWindowExW(0, L"COMBOBOX", L"",
                                               WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                               OX + 140, 104, 200, 180, hwnd, (HMENU)2036, nullptr, nullptr));
            for (const wchar_t* s : { L"10 秒", L"20 秒", L"30 秒", L"60 秒", L"120 秒" })
                SendMessageW(ivCmb, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(ivCmb, WM_SETFONT, (WPARAM)g_font, TRUE);
        }
        note(352, 104, 216, 42, 0,
             L"AI 自主思考 / 行动间隔（10-120 秒）；每只宠物独立，关闭 AI Mode 后只闲逛。");
        status(2083, 32, 148, 536, 44);

        group(L"模型与连接（每只宠物独立）", 16, 202, 568, 246);
        label(32, 224, L"模型", 60);
        {
            HWND mdCmb = setpg(CreateWindowExW(0, L"COMBOBOX", L"",
                                               WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                               OX + 110, 218, 230, 180, hwnd, (HMENU)2037, nullptr, nullptr));
            for (const wchar_t* s : { L"deepseek-flash", L"deepseek-chat", L"deepseek-reasoner", L"deepseek-v4-pro" })
                SendMessageW(mdCmb, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(mdCmb, WM_SETFONT, (WPARAM)g_font, TRUE);
        }
        {
            HWND sh = setpg(CreateWindowExW(0, L"BUTTON", L"显示 API Key",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                            OX + 356, 222, 180, 20, hwnd, (HMENU)2087, nullptr, nullptr));
            SendMessageW(sh, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(sh, L"显示 API Key");
        }
        label(32, 258, L"API Key", 80);
        {
            HWND keyEd = setpg(CreateWindowExW(0, L"EDIT", L"",
                                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER |
                                               ES_AUTOHSCROLL | ES_PASSWORD,
                                               OX + 32, 276, 330, 26, hwnd, (HMENU)2040, nullptr, nullptr));
            SendMessageW(keyEd, WM_SETFONT, (WPARAM)g_font, TRUE);
            SendMessageW(keyEd, (UINT)(0x1501), TRUE, (LPARAM)L"sk-...");
        }
        flatBtn(L"保存 Key / URL", 372, 276, 196, 26, 2089);
        label(32, 312, L"Base URL", 80);
        {
            HWND baseEd = setpg(CreateWindowExW(0, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                                                OX + 32, 330, 536, 26, hwnd, (HMENU)2044, nullptr, nullptr));
            SendMessageW(baseEd, WM_SETFONT, (WPARAM)g_font, TRUE);
            SendMessageW(baseEd, (UINT)(0x1501), TRUE, (LPARAM)L"https://api.deepseek.com");
        }
        flatBtn(L"填入 DeepSeek 默认", 32, 370, 184, 28, 2082);
        flatBtn(L"获取 API Key（网页）", 228, 370, 190, 28, 2088);
        flatBtn(L"同步到所有宠物", 430, 370, 138, 28, 2101);
        note(32, 404, 536, 38, 2102, L"");

        group(L"对话行为与记忆", 16, 456, 568, 130);
        {
            HWND tk = setpg(CreateWindowExW(0, L"BUTTON", L"思考模式（更聪明，较慢）",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                            OX + 32, 478, 260, 20, hwnd, (HMENU)2038, nullptr, nullptr));
            SendMessageW(tk, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(tk, L"思考模式（更聪明，较慢）");
            HWND ak = setpg(CreateWindowExW(0, L"BUTTON", L"高级模式（分步执行任务）",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                            OX + 304, 478, 260, 20, hwnd, (HMENU)2045, nullptr, nullptr));
            SendMessageW(ak, WM_SETFONT, (WPARAM)g_font, TRUE);
            RegI18n(ak, L"高级模式（分步执行任务）");
        }
        flatBtn(L"人设文件", 32, 508, 170, 28, 2041);
        flatBtn(L"记忆文件", 214, 508, 170, 28, 2042);
        flatBtn(L"清空记忆", 396, 508, 170, 28, 2043);
        note(32, 546, 536, 32, 0,
             L"人设（persona.txt）/ 记忆（memory.txt）/ 历史（history.txt）都存在 pets\\<编号>\\chat\\，每只宠物独立。");

        
        pg = 4;
        group(L"对话（单聊各自独立窗口；群组模式广播给所有在场宠物）", 16, 46, 568, 562);
        flatBtn(L"新会话", 32, 68, 100, 28, 2049);
        flatBtn(L"群组模式", 140, 68, 110, 28, 2050);
        {
            HWND gl = CreateWindowExW(0, L"STATIC", L"群聊成员: -", WS_CHILD | WS_VISIBLE,
                                      OX + 260, 73, 308, 18, hwnd, (HMENU)2051, nullptr, nullptr);
            SendMessageW(gl, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
            setpg(gl);
        }
        g_chatLog = setpg(CreateWindowExW(0, L"EDIT", L"",
                                          WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_READONLY |
                                          ES_MULTILINE | ES_AUTOVSCROLL | WS_BORDER,
                                          OX + 32, 104, 536, 424, hwnd, (HMENU)2046, nullptr, nullptr));
        SendMessageW(g_chatLog, WM_SETFONT, (WPARAM)g_fontMsg, TRUE);
        ChatShowSlot(1);                                         
        g_chatEdit = setpg(CreateWindowExW(0, L"EDIT", L"",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                                           OX + 32, 540, 440, 30, hwnd, (HMENU)2047, nullptr, nullptr));
        SendMessageW(g_chatEdit, WM_SETFONT, (WPARAM)g_fontMsg, TRUE);
        SendMessageW(g_chatEdit, (UINT)(0x1501), TRUE, (LPARAM)L"聊点什么…");
        SetWindowSubclass(g_chatEdit, ChatEditProc, 1, 0);
        flatBtn(L"发送", 480, 540, 88, 30, 2048);
        note(32, 574, 536, 32, 2103,
             L"Enter 发送；单聊只影响当前宠物，各有独立历史。群组模式每只宠物仍用自己的人设 / 记忆 / 历史分别回复。");

        
        pg = 5;
        group(L"调试信息（pet 运行时指标）", 16, 46, 568, 552);
        flatBtn(L"调试信息", 32, 68, 200, 28, 2061);
        label(252, 73, L"更新频率", 80);
        {
            HWND dbgCmb = setpg(CreateWindowExW(0, L"COMBOBOX", L"",
                                                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                                                OX + 334, 62, 234, 180, hwnd, (HMENU)2062, nullptr, nullptr));
            for (const wchar_t* s : { L"250 毫秒", L"500 毫秒", L"1 秒", L"2 秒", L"5 秒" })
                SendMessageW(dbgCmb, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(dbgCmb, WM_SETFONT, (WPARAM)g_font, TRUE);
            char buf[16]{};
            g_dbgOn = GetPrivateProfileIntA("pet", "debugOn", 0, petcfg::SettingsPathA().c_str()) != 0;
            GetPrivateProfileStringA("pet", "debugMs", "1000", buf, 16, petcfg::SettingsPathA().c_str());
            int ms = atoi(buf), sel = 2;
            for (int i = 0; i < 5; ++i) if (kDbgMsSel[i] == ms) { sel = i; break; }
            g_dbgMs = kDbgMsSel[sel];
            SendMessageW(dbgCmb, CB_SETCURSEL, sel, 0);
        }
        flatBtn(L"复制日志", 32, 106, 120, 28, 2084);
        note(164, 106, 404, 32, 2104, L"调试信息来自 pet 的运行时指标，只读；可复制后反馈问题。");
        {
            HWND dbgTxt = setpg(CreateWindowExW(0, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_READONLY |
                                                ES_MULTILINE | ES_AUTOVSCROLL | WS_BORDER,
                                                OX + 32, 144, 536, 420, hwnd, (HMENU)2063, nullptr, nullptr));
            SendMessageW(dbgTxt, WM_SETFONT, (WPARAM)g_fontDbg, TRUE);
            SetWindowTextW(dbgTxt, L3(L"点击上方「调试信息」开关开始采集。\r\n",
                                       L"Turn on Debug Info above to start collecting.\r\n",
                                       L"上の「デバッグ情報」をオンにすると収集を開始します。\r\n"));
        }

        
        pg = 6;
        auto cardTitle = [&](int x, int y, const wchar_t* t, int id) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     x + OX, y, 240, 20, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
            RegI18n(s, t);
            return setpg(s);
        };
        
        cardTitle(28, 54, L"基本状态", 2160);
        label(28, 86, L"名称", 36);        status(2120, 68, 86, 176, 18);
        label(250, 86, L"在线", 36);       status(2121, 290, 86, 42, 18);
        label(344, 86, L"AI 模式", 54);    status(2122, 402, 86, 40, 18);
        label(452, 86, L"思考中", 48);     status(2123, 504, 86, 48, 18);
        label(28, 112, L"手动接管", 56);   status(2124, 88, 112, 40, 18);
        label(150, 112, L"背包", 36);      status(2125, 190, 112, 40, 18);
        label(252, 112, L"姿态", 36);      status(2126, 292, 112, 150, 18);
        label(452, 112, L"模式", 36);      status(2127, 492, 112, 70, 18);
        
        cardTitle(28, 172, L"位置与动作", 2161);
        label(28, 204, L"坐标", 36);       status(2128, 68, 204, 90, 18);
        label(170, 204, L"层", 20);        status(2129, 194, 204, 90, 18);
        label(296, 204, L"朝向", 36);      status(2130, 336, 204, 70, 18);
        label(418, 204, L"深度", 36);      status(2131, 458, 204, 90, 18);
        label(28, 230, L"屏幕", 36);       status(2132, 68, 230, 150, 18);
        label(236, 230, L"运动", 36);      status(2133, 276, 230, 270, 18);
        label(28, 256, L"动作", 36);       status(2134, 68, 256, 200, 18);
        label(282, 256, L"台词", 36);      status(2135, 322, 256, 240, 18);
        
        cardTitle(28, 308, L"物品与手持", 2162);
        label(28, 342, L"主手", 36);       status(2136, 68, 342, 220, 18);
        label(300, 342, L"背包格", 48);    status(2137, 352, 342, 60, 18);
        label(426, 342, L"鼠标持有", 56);  status(2138, 486, 342, 90, 18);
        label(28, 364, L"游戏模式", 60);   status(2147, 92, 364, 100, 18);
        label(210, 364, L"生命与饱食", 72); status(2148, 286, 364, 250, 18);
        
        cardTitle(28, 404, L"社交状态", 2163);
        label(28, 436, L"社交需求", 56);   status(2139, 88, 436, 90, 18);
        label(200, 436, L"主动冷却", 56);  status(2140, 260, 436, 70, 18);
        label(350, 436, L"回复冷却", 56);  status(2141, 410, 436, 60, 18);
        label(462, 436, L"事件冷却", 56);  status(2142, 520, 436, 58, 18);
        label(28, 462, L"注视", 36);       status(2143, 68, 462, 480, 18);
        label(28, 488, L"关系", 36);       status(2144, 68, 488, 480, 18);
        label(28, 514, L"社交配置", 60);   status(2145, 92, 514, 460, 18);
        note(28, 548, 520, 18, 2146, L"左边切换小人即更新 · 快照 — · 每 500 毫秒刷新（只读）");

        
        pg = 7;
        group(L"营地 · 玩家模式 / 需求看板", 16, 46, 568, 562);
        flatBtn(L"进入玩家模式", 32, 72, 150, 30, 2031);
        flatBtn(L"退出玩家模式", 192, 72, 150, 30, 2032);
        note(32, 110, 536, 62, 0,
             L"营地：投放资源改用世界里的箱子 —— 点“进入玩家模式”（独立玩法，不操控小人）：左键空地放置调色板选中的方块（Shift+左键放前景），右键箱子打开箱子界面，在调色板取物品后点箱子槽位放入；右键非箱子方块拆除（Shift+右键强制拆箱）；Esc 关箱 / 退出。AI 模式 + 生存模式的小人会真实砍树、挖石/矿、3×3 合成、造熔炉烧炼、做火把；缺料时自动从世界箱子里领取，并在这里和 MC 消息栏喊需求。");
        {
            HWND campTxt = setpg(CreateWindowExW(0, L"EDIT", L"",
                                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_BORDER | ES_READONLY |
                                                 ES_MULTILINE | ES_AUTOVSCROLL,
                                                 OX + 32, 178, 536, 398, hwnd, (HMENU)2095, nullptr, nullptr));
            SendMessageW(campTxt, WM_SETFONT, (WPARAM)g_fontMsg, TRUE);
            SetWindowTextW(campTxt, L3(L"等待 pet 运行…\r\n", L"Waiting for pet to run...\r\n", L"pet の起動を待機中…\r\n"));
        }
        note(32, 582, 536, 20, 0, L"箱子内容随会话存档保存（session.sav）；箱子界面只在玩家模式下显示，不占用小人操控。");

        
        pg = 8;
        auto sideStatic = [&](int x, int y, int w, int h2, const wchar_t* t, int id, HFONT f, DWORD st) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | st,
                                     x, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
            if (id != 2076 && id != 2077) RegI18n(s, t);
            return setpg(s);
        };
        auto sideBtn = [&](const wchar_t* t, int x, int y, int w, int h2, int id) {
            HWND b = CreateWindowExW(0, L"BUTTON", t,
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                     x, y, w, h2, hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
            SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
            if (t && t[0]) RegI18n(b, t);
            return setpg(b);
        };
        sideStatic(14, 13, 110, 22, L"宠物列表", 0, g_fontBold, SS_LEFT);
        sideStatic(76, 16, 100, 18, L"0 / 4 在线", 2077, g_fontSmall, SS_RIGHT);
        sideStatic(14, 38, 162, 18, L"当前 1 离线", 2076, g_fontSmall, SS_LEFT | SS_ENDELLIPSIS);
        for (int i = 0; i < 4; ++i)                        
            sideBtn(L"", 10, 62 + i * 78, 170, 70, 2070 + i);
        sideBtn(L"+ 召唤宠物", 10, 382, 170, 30, 2074);
        sideBtn(L"收回选中宠物", 10, 418, 170, 28, 2075);
        sideStatic(14, 456, 162, 150,
                   L"点击卡片切换当前宠物：\r\n"
                   L"▪ 宠物 / 操控 / AI 页按选中的宠物独立读写\r\n"
                   L"▪ 对话页显示该宠物的独立窗口\r\n"
                   L"▪ 1 号主宠物不可收回\r\n"
                   L"▪ 每只宠物有独立头像、名字、配置与历史",
                   0, g_fontSmall, SS_LEFT);
        sideStatic(14, 616, 162, 18, L"WinCraft Control", 0, g_fontSmall, SS_LEFT);
        sideBtn(L"Quit Pet", 10, 640, 170, 28, 2018);
        
        note(16, 650, 536, 28, 0, L"WinCraft Control 配置保存在 %APPDATA%\\WinCraft\\pets\\<编号>\\config.ini");

        if (g_tab < 0 || g_tab > 7) g_tab = 4;
        SetTab(hwnd, g_tab);                 
        IpcQuery();                          
        RefreshComboTexts(hwnd);             
        ReloadPetUi(hwnd);                   
        SetTimer(hwnd, 1, 500, nullptr);     
        SetTimer(hwnd, 2, (UINT)g_dbgMs, nullptr);   
        return 0;
    }

    case WM_TIMER:
        if (wp == 1) {
            IpcQuery();
            {   
                static int s_viewPetSent = 0;
                if (!g_have) s_viewPetSent = 0;
                else if (s_viewPetSent != g_selPet && IpcSendD(IPC_VIEWPET, (DWORD)g_selPet))
                    s_viewPetSent = g_selPet;
            }
            LoadIniState();   
            SyncUi();
            RequestPetStatus();   
            if (g_tab == 7) RequestCamp();   
        }
        
        if (wp == 2 && g_dbgOn && g_tab == 5 && g_have) RequestDebug();
        return 0;
    case WM_ERASEBKGND: {   
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect((HDC)wp, &rc, g_bgBrush);
        return 1;
    }
    case WM_PAINT: {       
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HPEN op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        HBRUSH lineBr = CreateSolidBrush(RGB(229, 231, 235));
        HBRUSH accBr = CreateSolidBrush(RGB(22, 163, 74));
        SelectObject(dc, g_font);
        SetBkMode(dc, TRANSPARENT);
        {   
            RECT cr{};
            GetClientRect(hwnd, &cr);
            RECT sep{ SIDE_W, 0, SIDE_W + 1, cr.bottom };
            FillRect(dc, &sep, lineBr);
        }
        if (g_tab == 6) {   
            HBRUSH cardBr = CreateSolidBrush(RGB(255, 255, 255));
            HBRUSH cardSepBr = CreateSolidBrush(RGB(243, 244, 246));
            const RECT cards[4] = {
                { SIDE_W + 16, 46,  SIDE_W + 584, 156 },
                { SIDE_W + 16, 164, SIDE_W + 584, 292 },
                { SIDE_W + 16, 300, SIDE_W + 584, 388 },
                { SIDE_W + 16, 396, SIDE_W + 584, 592 },
            };
            for (const RECT& c : cards) {
                RECT rr = c;
                FillRect(dc, &rr, cardBr);
                FrameRect(dc, &rr, lineBr);
                RECT sep{ rr.left + 8, rr.top + 28, rr.right - 8, rr.top + 29 };
                FillRect(dc, &sep, cardSepBr);
            }
            DeleteObject(cardSepBr);
            DeleteObject(cardBr);
        }
        for (int i = 0; i < 8; ++i) {
            RECT r = g_tabs[i].r;
            bool active = i == g_tab;
            HBRUSH bg = CreateSolidBrush(active ? RGB(255, 255, 255)
                                                : i == g_hoverTab ? RGB(240, 242, 245)
                                                                  : RGB(249, 250, 251));
            FillRect(dc, &r, bg);
            DeleteObject(bg);
            FrameRect(dc, &r, lineBr);
            if (active) {
                RECT u = { r.left, r.bottom - 3, r.right, r.bottom };
                FillRect(dc, &u, accBr);                   
            }
            SetTextColor(dc, active ? RGB(31, 41, 55) : RGB(138, 145, 153));
            DrawTextW(dc, g_tabs[i].name, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        DeleteObject(lineBr);
        DeleteObject(accBr);
        SelectObject(dc, op);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: { 
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        for (int i = 0; i < 8; ++i) {
            RECT r = g_tabs[i].r;
            if (pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom) {
                SetTab(hwnd, i);
                if (i == 5 && g_dbgOn && g_have) RequestDebug();   
                if (i == 6) RequestPetStatus();                    
                if (i == 7) RequestCamp();                         
                break;
            }
        }
        return 0;
    }
    case WM_APP + 1: {   
                         
        auto* w = (wchar_t*)lp;
        bool isGroup = (wp & 0x10000u) != 0;
        int replyTo = (int)((wp >> 17) & 0xF);
        int pet = (int)((wp >> 8) & 0xFF);
        int kind = (int)(wp & 0xFF);
        if (pet < 1 || pet > petcfg::PET_MAX) pet = 1;
        ChatSlot& cs = g_chatState[pet - 1];
        if (cs.resetPending) {   
            cs.resetPending = false;
            cs.loaded = true;
            cs.buf = ChatHeader(pet);
            if (pet == g_selPet && !g_groupMode && g_chatLog) SetWindowTextW(g_chatLog, cs.buf.c_str());
        }
        std::wstring line;
        if (kind == (int)chatcore::Kind::Reply) {
            line = PetLabel(pet) + L": " + w;
        } else {
            line = std::wstring(L"▪ ") + w;
        }
        ChatSlotAppend(pet, line.c_str());
        if (isGroup) {   
            if (kind == (int)chatcore::Kind::Reply) {
                std::wstring who = PetLabel(pet);
                if (replyTo >= 1 && replyTo <= petcfg::PET_MAX && replyTo != pet)
                    who += L" → " + PetLabel(replyTo);
                else
                    who += L" → " + std::wstring(L3(L"你/大家", L"you/all", L"あなた/みんな"));
                std::wstring gl = who + L": " + w;
                GroupAppend(gl.c_str());
                GroupRecentPush(gl);                     
            } else {
                std::wstring gl = std::wstring(L"▪ [") + PetLabel(pet) + L"] " + w;
                GroupAppend(gl.c_str());
            }
        }
        delete[] w;
        return 0;
    }
    case WM_APP + 2: {   
        int pet = (int)wp;
        int newPet = (int)lp;
        if (pet < 1 || pet > petcfg::PET_MAX) pet = 1;
        ChatSlot& cs = g_chatState[pet - 1];
        if (cs.resetPending) {   
            cs.resetPending = false;
            cs.loaded = true;
            cs.buf = ChatHeader(pet);
            if (pet == g_selPet && !g_groupMode) ChatShowSlot(pet);
        }
        cs.busy = false;
        if (!g_groupMode && newPet >= 1 && newPet <= petcfg::PET_MAX && newPet != pet && g_selPet == pet) {
            SelectPet(hwnd, newPet);   
        } else {
            SyncUi();                  
        }
        if (!g_groupMode && pet == g_selPet) SetFocus(g_chatEdit);
        return 0;
    }
    case WM_APP + 3: {   
        g_groupChat.busy = false;
        for (int i = 0; i < petcfg::PET_MAX; ++i)
            if (g_groupBusyMask & (1u << i)) g_chatState[i].busy = false;
        g_groupBusyMask = 0;
        SyncUi();
        if (g_groupMode) SetFocus(g_chatEdit);
        return 0;
    }
    case WM_CTLCOLOREDIT: {   
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(31, 41, 55));
        static HBRUSH wb = CreateSolidBrush(RGB(255, 255, 255));
        return (LRESULT)wb;
    }
    case WM_CTLCOLORSTATIC: {   
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        HWND ctl = (HWND)lp;
        int id = GetDlgCtrlID(ctl);
        if (GetWindowLongPtrW(ctl, GWLP_USERDATA) == 6) {   
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, RGB(255, 255, 255));
            SetTextColor(dc, StatValueColor(id));
            static HBRUSH cardTxtBr = CreateSolidBrush(RGB(255, 255, 255));
            return (LRESULT)cardTxtBr;
        }
        if (id == 2011) {
            if (!g_have) SetTextColor(dc, RGB(138, 145, 153));
            else SetTextColor(dc, g_st.mcReady ? RGB(22, 163, 74) : RGB(220, 38, 38));
        } else if (id == 2019) {
            if (!g_have) SetTextColor(dc, RGB(220, 38, 38));
            else SetTextColor(dc, g_st.running ? RGB(22, 163, 74) : RGB(138, 145, 153));
        } else if (id == 2083) {   
            SetTextColor(dc, g_aiReady ? RGB(22, 163, 74) : RGB(220, 38, 38));
        } else if (id == 2090 || id == 2091 || id == 2102 || id == 2105 || id == 2092 || id == 2103 || id == 2104) {
            SetTextColor(dc, RGB(75, 85, 99));   
        } else if (id == 2046 || id == 2063) {   
            
            
            SetBkMode(dc, OPAQUE);
            SetTextColor(dc, RGB(31, 41, 55));
            SetBkColor(dc, RGB(255, 255, 255));
            static HBRUSH cb = CreateSolidBrush(RGB(255, 255, 255));
            return (LRESULT)cb;
        } else {
            SetTextColor(dc, id == 2010 ? RGB(31, 41, 55) : RGB(138, 145, 153));
        }
        return (LRESULT)g_bgBrush;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d->CtlID >= 2070 && d->CtlID <= 2073) {   
            DrawPetCard(d);
            return TRUE;
        }
        HDC dc = d->hDC;
        RECT r = d->rcItem;
        bool hover = (d->CtlID == g_hoverId);
        bool down = (d->itemState & ODS_SELECTED) != 0;
        bool primary = (d->CtlID == 2002 || d->CtlID == 2080);  
        
        bool disabled = false;
        const int cid = d->CtlID;
        
        const bool chatBusyD = g_groupMode ? GroupAnyBusy() : SlotBusy(g_selPet);
        if (cid == 2002) disabled = g_have && !g_st.running && !g_st.mcReady;
        else if (cid == 2012) disabled = g_have && g_st.loadingMc;
        else if (cid == 2048) disabled = !g_have || chatBusyD;
        else if (cid == 2049) disabled = chatBusyD;
        else if (cid == 2009) disabled = !g_have || !PetOnField(g_selPet);   
        else if (cid == 2018) disabled = !g_have;                            
        else if (cid == 2074) {
            bool full = PetIsActive(2) && PetIsActive(3) && PetIsActive(4);
            disabled = !g_have || AnySlotBusy() || full;
        } else if (cid == 2075) {
            disabled = !g_have || AnySlotBusy() || g_selPet < 2 || !PetIsActive(g_selPet);
        } else if (cid == 2070 || cid == 2071 || cid == 2072 || cid == 2073 || cid == 2050 || cid == 2061) {
            disabled = false;
        }
        
        
        bool on = false;
        if (d->CtlID == 2001) on = LiveCtl() ? g_st.showCape != 0 : g_ini.cape;
        if (d->CtlID == 2005) on = LiveCtl() ? g_st.capeOF == 0 : !g_ini.capeOF;
        if (d->CtlID == 2006) on = LiveCtl() ? g_st.capeOF != 0 : g_ini.capeOF;
        if (d->CtlID == 2014) on = LiveCtl() ? g_st.showHitbox != 0 : g_ini.hitbox;
        if (d->CtlID == 2015) on = LiveCtl() ? g_st.grabEnabled != 0 : g_ini.grab;
        if (d->CtlID == 2016) on = LiveCtl() ? g_st.pinTop != 0 : g_ini.pinTop;
        if (d->CtlID == 2017) on = LiveCtl() ? g_st.rbtnGlobal != 0 : g_ini.rbtn;
        if (d->CtlID == 2020) on = g_have ? g_st.viewOn != 0 : g_ini.viewWin;
        if (d->CtlID == 2021) on = g_have ? g_st.viewTexOn != 0 : g_ini.viewTex;
        if (d->CtlID == 2022) on = g_have ? g_st.overlayOn != 0 : g_ini.overlay;
        if (d->CtlID == 2023) on = g_have ? g_st.viewFpOn != 0 : g_ini.viewFp;
        if (d->CtlID == 2024) on = g_have ? g_st.saveSessionOn != 0 : g_ini.saveSession;
        if (d->CtlID == 2027) on = g_have ? g_st.mcChatOn != 0 : g_ini.mcChat;
        if (d->CtlID == 2035) on = LiveCtl() ? g_st.aiMode != 0 : g_ini.aiMode;
        if (d->CtlID == 2009) on = (g_manualPet == g_selPet);   
        if (d->CtlID == 2061) on = g_dbgOn;                    
        if (d->CtlID == 2050) on = g_groupMode;                
        if (d->CtlID >= 2070 && d->CtlID <= 2073) on = (g_selPet == d->CtlID - 2070 + 1);   
        DrawFlatButton(d, primary, on, hover, disabled);
        return TRUE;
    }
    case WM_MOUSEMOVE: {   
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        int ht = -1;
        if (pt.y >= 8 && pt.y <= 38)
            for (int i = 0; i < 8; ++i)
                if (pt.x >= g_tabs[i].r.left && pt.x < g_tabs[i].r.right) { ht = i; break; }
        if (ht != g_hoverTab) { g_hoverTab = ht; InvalidateRect(hwnd, nullptr, FALSE); }
        HWND h = ChildWindowFromPoint(hwnd, pt);
        int id = (h && h != hwnd) ? GetDlgCtrlID(h) : 0;
        if (id != g_hoverId) {
            if (g_hoverId) InvalidateRect(GetDlgItem(hwnd, g_hoverId), nullptr, FALSE);
            g_hoverId = id;
            if (id) InvalidateRect(GetDlgItem(hwnd, id), nullptr, FALSE);
        }
        TRACKMOUSEEVENT te{ sizeof(te), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hoverId) { InvalidateRect(GetDlgItem(hwnd, g_hoverId), nullptr, FALSE); g_hoverId = 0; }
        if (g_hoverTab != -1) { g_hoverTab = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_HSCROLL:   
        if ((HWND)lp && GetDlgCtrlID((HWND)lp) == 2007) {
            int pos = (int)SendMessageW((HWND)lp, TBM_GETPOS, 0, 0);
            if (g_have) {
                IpcSendD(IPC_TAGSCALE, (DWORD)pos);
                if (g_selPet == 1) g_st.tagScaleX10 = (unsigned long)pos;
            }
            if (!LiveCtl()) {
                char nb[16];
                snprintf(nb, 16, "%.1f", pos / 10.0f);
                IniSet("pet", "tagScale", nb);
                LoadIniState();
            }
            wchar_t vb[16];
            swprintf_s(vb, L"%.1fx", pos / 10.0f);
            SetWindowTextW(GetDlgItem(hwnd, 2010), vb);
        }
        return 0;
    case WM_COMMAND: {
        
        
        int nc = HIWORD(wp);
        if (nc != BN_CLICKED && nc != EN_CHANGE && nc != CBN_SELCHANGE && nc != EN_KILLFOCUS) return 0;
        int id = LOWORD(wp);
        
        
        switch (id) {
        case 2002:   
            if (!g_have) {
                if (!LaunchPet())
                    MessageBoxW(hwnd, L"Failed to launch pet.exe.\n"
                                L"Keep WinCraft Control in the same folder as pet.exe.",
                                L"WinCraft", MB_ICONWARNING);
            } else if (!g_st.running) {
                if (!g_st.mcReady) {
                    if (!g_warnedStart) {
                        g_warnedStart = true;
                        MessageBoxW(hwnd,
                            L"Minecraft assets are not loaded.\n"
                            L"Select your .minecraft folder (vanilla 26.1) first.",
                            L"WinCraft", MB_ICONWARNING);
                    }
                } else {
                    IpcSend(IPC_START, nullptr, 0);
                }
            } else {
                IpcSend(IPC_STOP, nullptr, 0);
            }
            break;
        case 2001:   
            Tg(IPC_CAPE, LiveCtl() ? g_st.showCape != 0 : g_ini.cape, "cape");
            InvalidateRect((HWND)lp, nullptr, FALSE);
            break;
        case 2005:
        case 2006: { 
            bool of = id == 2006;
            if (g_have) { IpcSendD(IPC_CAPEOF, of ? 1 : 0); if (g_selPet == 1) g_st.capeOF = of; }
            if (!LiveCtl()) { IniSet("pet", "capeOF", of ? "1" : "0"); LoadIniState(); }
            InvalidateRect((HWND)lp, nullptr, FALSE);
            InvalidateRect(GetDlgItem(hwnd, of ? 2005 : 2006), nullptr, FALSE);
            break;
        }
        case 2008:   
            if (g_have) { IpcSendD(IPC_TAGSCALE, 10); if (g_selPet == 1) g_st.tagScaleX10 = 10; }
            if (!LiveCtl()) { IniSet("pet", "tagScale", "1.0"); LoadIniState(); }
            InvalidateRect(GetDlgItem(hwnd, 2007), nullptr, FALSE);
            InvalidateRect(GetDlgItem(hwnd, 2010), nullptr, FALSE);
            break;
        case 2009: {  
            int pet = g_selPet;
            if (!PetOnField(pet)) {
                AppendInfo(L3(L"这只宠物不在场，无法开启操控",
                              L"This pet is not on the field; manual control unavailable.",
                              L"このペットは不在のため操作を開始できません"));
                break;
            }
            DWORD mv = (g_manualPet == pet) ? 0u : 1u;
            if (!IpcSendPet(pet, IPC_MANUAL, &mv, 4)) {
                AppendInfo(L3(L"操控切换失败：pet.exe 未响应",
                              L"Failed to toggle manual control: pet.exe not responding.",
                              L"操作の切替に失敗：pet.exe が応答しません"));
                break;
            }
            g_manualPet = mv ? pet : 0;
            if (mv) {
                wchar_t msg[220];
                std::wstring petName = PetLabel(pet);
                swprintf_s(msg,
                    L3(L"手动操控已切到 %ls（其余宠物保持非操控状态），WASD/鼠标/E 背包只作用于它",
                       L"Manual control switched to %ls (other pets stay released); WASD/mouse/E inventory apply to it only.",
                       L"手動操作を %ls に切替（他のペットは操作解除のまま）。WASD/マウス/E バッグはこの子のみ有効"),
                    petName.c_str());
                AppendInfo(msg);
            } else {
                AppendInfo(L3(L"已释放手动操控（该宠物恢复 AI / 闲逛）",
                              L"Manual control released (AI / idle resumed).",
                              L"手動操作を解除しました（AI / 待機に戻ります）"));
            }
            break;
        }
        case 2012: { 
            if (g_have && g_st.loadingMc) return 0;
            std::wstring dir = PickFolder(hwnd);
            if (!dir.empty()) {
                WritePrivateProfileStringW(L"pet", L"mcPath", dir.c_str(), petcfg::SettingsPath().c_str());
                if (g_have) IpcSendStr(IPC_MCPATH, dir.c_str());
            }
            break;
        }
        case 2004: { 
            wchar_t buf[64]{};
            GetDlgItemTextW(hwnd, 2003, buf, 64);
            std::wstring idn(buf);
            size_t a = idn.find_first_not_of(L" \t");
            size_t b = idn.find_last_not_of(L" \t");
            if (a != std::wstring::npos) {
                std::wstring trimmed = idn.substr(a, b - a + 1);
                if (g_have) {
                    IpcSendStr(IPC_NAME, trimmed.c_str());   
                }
                if (!LiveCtl()) {
                    IniSetW("pet", "name", trimmed.c_str()); 
                    LoadIniState();
                }
            }
            break;
        }
        case 2180: {   
            if (!g_have) break;
            const int pet = g_selPet;
            bool surv = pet >= 1 && pet <= petcfg::PET_MAX && g_pstat[pet].ok && g_pstat[pet].gm == L"survival";
            DWORD mode = surv ? 0u : 1u;
            if (IpcSendD(IPC_GAMEMODE, mode))
                AppendInfo(mode ? L3(L"已请求切换为生存模式（下一帧生效）", L"Requested Survival mode (applies next frame)", L"サバイバルモードへの切替を要求しました（次フレームで反映）")
                                : L3(L"已请求切换为创造模式（下一帧生效）", L"Requested Creative mode (applies next frame)", L"クリエイティブモードへの切替を要求しました（次フレームで反映）"));
            else
                AppendInfo(L3(L"切换失败：宠物主程序未响应", L"Toggle failed: pet.exe not responding", L"切替失敗：pet.exe が応答しません"));
            break;
        }
        case 2181: {   
            bool any = false, allSurv = true;
            for (int p = 1; p <= petcfg::PET_MAX; ++p) {
                if (g_pstat[p].ok && g_pstat[p].alive) {
                    any = true;
                    if (g_pstat[p].gm != L"survival") allSurv = false;
                }
            }
            if (!any) {
                AppendInfo(L3(L"没有在线的小人可切换", L"No online pets to toggle", L"切替可能なオンラインのペットはいません"));
                break;
            }
            DWORD mode = allSurv ? 0u : 1u;
            if (IpcSendPet(g_selPet, IPC_GAMEMODE_ALL, &mode, 4))
                AppendInfo(mode ? L3(L"已请求全部切换为生存模式", L"Requested Survival mode for all pets", L"全員をサバイバルモードへの切替を要求しました")
                                : L3(L"已请求全部切换为创造模式", L"Requested Creative mode for all pets", L"全員をクリエイティブモードへの切替を要求しました"));
            else
                AppendInfo(L3(L"切换失败：宠物主程序未响应", L"Toggle failed: pet.exe not responding", L"切替失敗：pet.exe が応答しません"));
            break;
        }
        case 2014: Tg(IPC_HITBOX,   LiveCtl() ? g_st.showHitbox != 0 : g_ini.hitbox,  "hitbox");     InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2015: Tg(IPC_GRAB,     LiveCtl() ? g_st.grabEnabled != 0 : g_ini.grab,   "grab");       InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2016: Tg(IPC_PINTOP,   LiveCtl() ? g_st.pinTop != 0 : g_ini.pinTop,      "pinTop");     InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2017: Tg(IPC_RBTN,     LiveCtl() ? g_st.rbtnGlobal != 0 : g_ini.rbtn,    "rbtnGlobal"); InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2020: Tg(IPC_VIEW,     g_have ? g_st.viewOn != 0 : g_ini.viewWin,     "viewWin");    InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2021: Tg(IPC_VIEWTEX,  g_have ? g_st.viewTexOn != 0 : g_ini.viewTex,  "viewTex");    InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2022: Tg(IPC_OVERLAY,  g_have ? g_st.overlayOn != 0 : g_ini.overlay,  "overlay");    InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2023: Tg(IPC_VIEWFP,   g_have ? g_st.viewFpOn != 0 : g_ini.viewFp,   "viewFp");     InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2024: Tg(IPC_SESSION,  g_have ? g_st.saveSessionOn != 0 : g_ini.saveSession, "saveSession"); InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2027: Tg(IPC_MCCHAT,   g_have ? g_st.mcChatOn != 0 : g_ini.mcChat, "mcChat"); InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2025:   
            if (!IpcSendD(IPC_SAVE, 0)) MessageBoxW(hwnd, L"保存失败：请确认宠物主程序正在运行。", L"会话存档", MB_ICONINFORMATION);
            break;
        case 2026:   
            if (MessageBoxW(hwnd, L"读取存档将覆盖当前世界、小人与物品状态，继续吗？", L"会话存档",
                            MB_ICONQUESTION | MB_YESNO) == IDYES) {
                if (!IpcSendD(IPC_LOAD, 0))
                    MessageBoxW(hwnd, L"读取失败：请确认宠物主程序正在运行且已有存档。", L"会话存档", MB_ICONINFORMATION);
            }
            break;
        case 2031:   
            if (IpcSendD(IPC_USERMODE, 1)) {
                AppendInfo(L3(L"已进入玩家模式：在世界里左键放方块、右键开箱子/拆方块，Esc 退出",
                              L"Player Mode on: LMB place, RMB open chest / break, Esc to exit",
                              L"プレイヤーモード開始：左クリック設置、右クリックでチェスト／破壊、Esc で終了"));
            } else {
                AppendInfo(L3(L"进入玩家模式失败：pet.exe 未运行或未响应",
                              L"Failed to enter Player Mode: pet.exe is not running or not responding",
                              L"プレイヤーモード開始失敗：pet.exe が起動していないか応答しません"));
            }
            break;
        case 2032:   
            if (IpcSendD(IPC_USERMODE, 0)) {
                AppendInfo(L3(L"已退出玩家模式", L"Player Mode off", L"プレイヤーモード終了"));
                RequestCamp();
            } else {
                AppendInfo(L3(L"退出玩家模式失败：pet.exe 未运行或未响应",
                              L"Failed to exit Player Mode: pet.exe is not running or not responding",
                              L"プレイヤーモード終了失敗：pet.exe が起動していないか応答しません"));
            }
            break;
        case 2035: Tg(IPC_AIMODE,   LiveCtl() ? g_st.aiMode != 0 : g_ini.aiMode,      "mode", "ai"); InvalidateRect((HWND)lp, nullptr, FALSE); break;
        case 2036: {   
            if (HIWORD(wp) != CBN_SELCHANGE) break;
            int sel = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            DWORD sec = (sel <= 0 ? 10 : sel == 1 ? 20 : sel == 2 ? 30 : sel == 3 ? 60 : 120);
            if (g_have) IpcSendD(IPC_AIV, sec);
            if (!LiveCtl() || !g_have) {
                char num[16];
                snprintf(num, 16, "%u", (unsigned)sec);
                IniSet("ai", "interval", num);
            }
            break;
        }
        case 2037: {   
            if (HIWORD(wp) != CBN_SELCHANGE) break;
            wchar_t w[64]{};
            SendMessageW((HWND)lp, CB_GETLBTEXT,
                         SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0), (LPARAM)w);
            if (w[0]) {
                if (g_have) IpcSendStr(IPC_MODEL, w);
                if (!LiveCtl() || !g_have) {
                    char mb[128]{};
                    WideCharToMultiByte(CP_UTF8, 0, w, -1, mb, 128, nullptr, nullptr);
                    IniSet("chat", "model", mb);
                }
            }
            break;
        }
        case 2038: {   
            bool on = SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (g_have) IpcSendD(IPC_THINK, on ? 1u : 0u);
            if (!LiveCtl() || !g_have) IniSet("chat", "thinking", on ? "1" : "0");
            LoadIniState();   
            break;
        }
        case 2045: {   
            bool on = SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
            IniSet("chat", "agent", on ? "1" : "0");
            LoadIniState();
            break;
        }
        case 2040: {   
            if (HIWORD(wp) != EN_KILLFOCUS) break;
            wchar_t w[256]{}; GetWindowTextW((HWND)lp, w, 256);
            char mb[512]{}; WideCharToMultiByte(CP_UTF8, 0, w, -1, mb, 512, nullptr, nullptr);
            IniSet("chat", "apikey", mb);
            if (g_have) IpcSendStr(IPC_KEY, w);
            break;
        }
        case 2044: {   
            if (HIWORD(wp) != EN_KILLFOCUS) break;
            wchar_t w[256]{}; GetWindowTextW((HWND)lp, w, 256);
            char mb[512]{}; WideCharToMultiByte(CP_UTF8, 0, w, -1, mb, 512, nullptr, nullptr);
            IniSet("chat", "base", mb);
            if (g_have) IpcSendStr(IPC_BASE, w);
            break;
        }
        case 2049: {   
            if (g_groupMode) {
                if (GroupAnyBusy()) {
                    GroupAppend(L3(L"▪ 群组对话进行中，等回复结束再开新群组会话",
                                   L"▪ Group chat is in progress; wait for replies before starting a new group session",
                                   L"▪ グループ会話が進行中です。返答が終わってから新しいグループ会話を開始してください"));
                    break;
                }
                g_groupChat.loaded = true;
                g_groupChat.resetPending = false;
                g_groupRecent.clear();                 
                g_groupChat.buf = GroupHeader() +
                    L3(L"（新的群组会话已开始；各宠物的个人历史 / 独立会话不受影响）\r\n",
                       L"(A new group session has started; each pet's personal history / session is unaffected)\r\n",
                       L"（新しいグループ会話を開始しました。各ペットの個人履歴、会話には影響しません）\r\n");
                GroupRefreshLog();
                SyncUi();
                break;
            }
            int pet = g_selPet;
            if (SlotBusy(pet)) {
                AppendInfo(L3(L"这只宠物的对话进行中，等回复结束再开新会话",
                              L"Chat is in progress for this pet; wait for the reply before starting a new session",
                              L"このペットの会話が進行中です。返答が終わってから新しい会話を開始してください"));
                break;
            }
            ChatSlot& cs = g_chatState[pet - 1];
            cs.busy = true;
            cs.resetPending = true;          
            IpcSendPet(pet, IPC_INTERRUPT, nullptr, 0);   
            auto* t = new ChatTask{ pet, 1, {} };
            if (!ChatStartTask(t)) {
                cs.busy = false;
                cs.resetPending = false;
                AppendInfo(L3(L"新会话启动失败（无法创建工作线程）",
                              L"Failed to start a new session (could not create worker thread)",
                              L"新しい会話を開始できません（ワーカースレッドを作成できません）"));
            }
            SyncUi();
            break;
        }
        case 2070: case 2071: case 2072: case 2073: {   
            int want = id - 2070 + 1;
            if (want != g_selPet) SelectPet(hwnd, want);
            break;
        }
        case 2074: {   
            if (!g_have) {
                MessageBoxW(hwnd,
                    L3(L"pet.exe 尚未运行。请先在「总览」页启动 pet.exe，并满足 ID 与 Minecraft 资源要求后再召唤。",
                       L"pet.exe is not running. Launch it from Overview first; an ID and Minecraft assets are required before summoning.",
                       L"pet.exe が起動していません。先に「概要」ページから起動し、ID と Minecraft リソースを準備してから召喚してください。"),
                    L"WinCraft", MB_ICONINFORMATION);
                break;
            }
            if (AnySlotBusy()) {
                AppendInfo(L3(L"有宠物正在对话/新会话中，稍候再召唤",
                              L"A pet is in chat / starting a new session; try summoning again in a moment",
                              L"会話中、または新しい会話中のペットがいます。少し待ってから召喚してください"));
                break;
            }
            int freeId = 0;
            for (int k = 2; k <= petcfg::PET_MAX; ++k) if (!PetIsActive(k)) { freeId = k; break; }
            if (!freeId) {
                AppendInfo(L3(L"最多 4 只宠物，已全部在场（先「收回」一只再加）",
                              L"All 4 pets are already on the field (recall one before summoning another)",
                              L"最大 4 匹のペットが全員オンラインです（先に1匹収納してください）"));
                break;
            }
            
            if (TrimWCtl(PetNameCfg(freeId)).empty()) {
                wchar_t msg[300];
                swprintf_s(msg,
                    L3(L"召唤失败：%d 号还没有设置 Minecraft ID。\r\n请先选中 %d 号，在「宠物」页填写 ID 并点「应用」，然后再召唤。",
                       L"Summon blocked: pet %d has no Minecraft ID yet.\r\nSelect pet %d, enter an ID on the Pet page and click Apply, then summon again.",
                       L"召喚できません：%d 号は Minecraft ID 未設定です。\r\n先に %d 号を選択し、「ペット」ページで ID を入力して「適用」を押してください。"),
                    freeId, freeId);
                MessageBoxW(hwnd, msg, L"WinCraft", MB_ICONINFORMATION);
                break;
            }
            
            if (!g_st.mcReady) {
                MessageBoxW(hwnd,
                    L3(L"召唤失败：Minecraft 资源尚未就绪。\r\n请先在「总览」页选择正版 Minecraft 26.1 的 .minecraft 目录，等待资源加载完成后再召唤。",
                       L"Summon blocked: Minecraft assets are not ready.\r\nChoose the official Minecraft 26.1 .minecraft folder on the Overview page and wait until loading finishes.",
                       L"召喚できません：Minecraft リソースが未準備です。\r\n「概要」ページで正規版 Minecraft 26.1 の .minecraft を選択し、読み込み完了後に召喚してください。"),
                    L"WinCraft", MB_ICONINFORMATION);
                break;
            }
            if (!g_st.running) {
                MessageBoxW(hwnd,
                    L3(L"召唤失败：宠物尚未启动。请先在「总览」页点击「Launch Pet / Start Pet」。",
                       L"Summon blocked: the pet is not started. Click \"Launch Pet / Start Pet\" on the Overview page first.",
                       L"召喚できません：ペットが起動していません。先に「概要」ページの「Launch Pet / Start Pet」を押してください。"),
                    L"WinCraft", MB_ICONINFORMATION);
                break;
            }
            if (!IpcSendD(IPC_SUMMON, (DWORD)freeId)) {
                AppendInfo(L3(L"召唤失败：pet.exe 未响应（可能资源未就绪）",
                              L"Summon failed: pet.exe not responding (assets may not be ready)",
                              L"召喚に失敗：pet.exe が応答しません（リソース未準備の可能性）"));
                break;
            }
            SelectPet(hwnd, freeId);
            {
                wchar_t msg[320];
                std::wstring petName = g_ini.name.empty()
                    ? std::wstring(L3(L"未命名", L"Unnamed", L"名称未設定")) : g_ini.name;
                swprintf_s(msg,
                           L3(L"已召唤 %ls（它的独立对话窗口已切到前台；配置 / 历史 / 新会话各自独立）",
                              L"Summoned %ls (switched to its own chat window; config / history / session are independent)",
                              L"%ls を召喚しました（専用チャットに切替。設定、履歴、会話は個別です）"),
                           petName.c_str());
                AppendInfo(msg);
            }
            break;
        }
        case 2075: {   
            if (!g_have) break;
            if (AnySlotBusy()) {
                AppendInfo(L3(L"有宠物正在对话/新会话中，稍候再收回",
                              L"A pet is in chat / starting a new session; try recalling again in a moment",
                              L"会話中、または新しい会話中のペットがいます。少し待ってから収納してください"));
                break;
            }
            if (g_selPet < 2) {
                MessageBoxW(hwnd,
                    L3(L"1 号是主宠物，不能收回。请先选中 2~4 号。",
                       L"Pet 1 is the main pet and cannot be recalled. Select pet 2-4 first.",
                       L"1 号はメインペットのため収納できません。2~4 号を選択してください。"),
                    L"WinCraft", MB_ICONINFORMATION);
                break;
            }
            if (!PetIsActive(g_selPet)) {
                AppendInfo(L3(L"当前选中的宠物本来就不在场",
                              L"The selected pet is not on the field",
                              L"選択中のペットはもともと不在です"));
                break;
            }
            int gone = g_selPet;
            if (!IpcSendD(IPC_DESPAWN, (DWORD)gone)) {
                AppendInfo(L3(L"收回失败：pet.exe 未响应",
                              L"Recall failed: pet.exe not responding",
                              L"収納に失敗：pet.exe が応答しません"));
                break;
            }
            SelectPet(hwnd, 1);
            {
                wchar_t msg[256];
                swprintf_s(msg,
                           L3(L"已收回宠物 %d（其对话窗口与聊天记录完整保留，点它的按钮仍可查看/离线继续编辑）",
                              L"Recalled pet %d (its chat window and history are kept; click its card to view or edit offline)",
                              L"ペット %d を収納しました（チャットと履歴は保持され、カードをクリックすれば閲覧、編集が可能です）"),
                           gone);
                AppendInfo(msg);
            }
            break;
        }
        case 2080:   
            OpenWizard(hwnd, g_selPet);
            break;
        case 2082: { 
            SetWindowTextW(GetDlgItem(hwnd, 2044), L"https://api.deepseek.com");
            SendMessageW(GetDlgItem(hwnd, 2037), CB_SETCURSEL, 0, 0);
            IniSet("chat", "base", "https://api.deepseek.com");
            IniSet("chat", "model", "deepseek-flash");
            if (g_have) {
                IpcSendStr(IPC_BASE, L"https://api.deepseek.com");
                IpcSendStr(IPC_MODEL, L"deepseek-flash");
            }
            SetFocus(GetDlgItem(hwnd, 2040));
            break;
        }
        case 2084: { 
            HWND e = GetDlgItem(hwnd, 2063);
            int len = GetWindowTextLengthW(e);
            std::wstring t((size_t)len + 1, L'\0');
            if (len > 0) GetWindowTextW(e, t.data(), len + 1);
            t.resize((size_t)len);
            CopyTextToClipboard(hwnd, t);
            SetWindowTextW(GetDlgItem(hwnd, 2104),
                           L3(L"调试信息已复制到剪贴板。", L"Debug info copied to clipboard.",
                              L"デバッグ情報をクリップボードにコピーしました。"));
            break;
        }
        case 2085:   
            petcfg::EnsurePetDirs(g_selPet);
            ShellExecuteW(nullptr, L"open", petcfg::PetDir(g_selPet).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 2086:   
            petcfg::EnsurePetDirs(g_selPet);
            ShellExecuteW(nullptr, L"open", petcfg::ChatDir(g_selPet).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 2087: { 
            bool show = SendMessageW((HWND)lp, BM_GETCHECK, 0, 0) == BST_CHECKED;
            SendMessageW(GetDlgItem(hwnd, 2040), EM_SETPASSWORDCHAR, show ? 0 : (WPARAM)L'*', 0);
            InvalidateRect(GetDlgItem(hwnd, 2040), nullptr, FALSE);
            break;
        }
        case 2088:   
            ShellExecuteW(nullptr, L"open", L"https://platform.deepseek.com/api_keys",
                          nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 2089: { 
            wchar_t wk[512]{}, wb[512]{}, wm[64]{};
            GetWindowTextW(GetDlgItem(hwnd, 2040), wk, 512);
            GetWindowTextW(GetDlgItem(hwnd, 2044), wb, 512);
            SendMessageW(GetDlgItem(hwnd, 2037), WM_GETTEXT, 64, (LPARAM)wm);
            std::wstring key = TrimWCtl(wk), base = TrimWCtl(wb), model = TrimWCtl(wm);
            if (base.empty()) base = L"https://api.deepseek.com";
            if (model.empty()) model = L"deepseek-flash";
            std::string k8 = WideToUtf8Pet(key), b8 = WideToUtf8Pet(base), m8 = WideToUtf8Pet(model);
            IniSet("chat", "apikey", k8.c_str());
            IniSet("chat", "base", b8.c_str());
            IniSet("chat", "model", m8.c_str());
            if (g_have) {
                IpcSendStr(IPC_KEY, key.c_str());
                IpcSendStr(IPC_BASE, base.c_str());
                IpcSendStr(IPC_MODEL, model.c_str());
            }
            LoadIniState();
            break;
        }
        case 2101: { 
            PetChatCfg cc = ReadPetChatCfg(g_selPet);
            std::string k8 = WideToUtf8Pet(cc.key);
            std::string b8 = WideToUtf8Pet(cc.base.empty() ? L"https://api.deepseek.com" : cc.base);
            std::string m8 = WideToUtf8Pet(cc.model.empty() ? L"deepseek-flash" : cc.model);
            for (int pid = 1; pid <= petcfg::PET_MAX; ++pid) {
                petcfg::EnsurePetDirs(pid);
                std::string pi = petcfg::ConfigPathA(pid);
                WritePrivateProfileStringA("chat", "apikey", k8.c_str(), pi.c_str());
                WritePrivateProfileStringA("chat", "base", b8.c_str(), pi.c_str());
                WritePrivateProfileStringA("chat", "model", (m8.empty() ? "deepseek-flash" : m8.c_str()), pi.c_str());
                WritePrivateProfileStringA("chat", "thinking", cc.thinking ? "1" : "0", pi.c_str());
                WritePrivateProfileStringA("chat", "agent", cc.agent ? "1" : "0", pi.c_str());
                if (g_have && (pid == 1 || PetIsActive(pid))) {
                    WizSendStr(pid, IPC_KEY, cc.key);
                    WizSendStr(pid, IPC_BASE, cc.base.empty() ? L"https://api.deepseek.com" : cc.base);
                    WizSendStr(pid, IPC_MODEL, cc.model.empty() ? L"deepseek-flash" : cc.model);
                    DWORD tv = cc.thinking ? 1u : 0u;
                    IpcSendPet(pid, IPC_THINK, &tv, 4);
                }
            }
            MessageBoxW(hwnd,
                L3(L"已把当前宠物的 API Key / Base URL / 模型 / 思考与高级模式同步到 1~4 号所有宠物。\r\n"
                   L"各自的名字、人设、记忆与聊天历史保持不变。",
                   L"Synced the current pet's API Key / Base URL / Model / Thinking & Advanced modes to all pets 1-4.\r\n"
                   L"Each pet's name, persona, memory and chat history remain unchanged.",
                   L"選択中ペットの API Key / Base URL / モデル / 思考、アドバンスモードを 1~4 の全ペットへ同期しました。\r\n"
                   L"各自の名前、ペルソナ、記憶、チャット履歴は変更されません。"),
                L"WinCraft", MB_ICONINFORMATION);
            LoadIniState();
            break;
        }
        case 2041: ShellExecuteW(nullptr, L"open", ChatFilePath(L"persona.txt").c_str(),
                                 nullptr, nullptr, SW_SHOWNORMAL); break;
        case 2042: ShellExecuteW(nullptr, L"open", ChatFilePath(L"memory.txt").c_str(),
                                 nullptr, nullptr, SW_SHOWNORMAL); break;
        case 2043: {   
            if (MessageBoxW(g_self,
                    L3(L"清空 AI 的长期记忆（memory.txt）？",
                       L"Clear the AI's long-term memory (memory.txt)?",
                       L"AI の長期記憶（memory.txt）を消去しますか？"),
                    L3(L"确认", L"Confirm", L"確認"),
                    MB_OKCANCEL | MB_ICONWARNING) != IDOK) break;
            DeleteFileW(ChatFilePath(L"memory.txt").c_str());
            ChatFilePath(L"memory.txt");                   
            if (g_have) IpcSend(IPC_CLEARMEM, nullptr, 0);
            break;
        }
        case 2048: {   
            if (g_groupMode) {
                if (GroupAnyBusy()) break;
                int mem[petcfg::PET_MAX];
                int cnt = CollectGroupMembers(mem);
                if (cnt <= 0) {
                    GroupAppend(L3(L"▪ 群组里没有在场的宠物，无法发送",
                                   L"▪ No pets are online in the group; cannot send",
                                   L"▪ グループにオンラインのペットがいないため送信できません"));
                    break;
                }
                wchar_t txt[2048]{};
                GetWindowTextW(g_chatEdit, txt, 2048);
                int a = 0, b = lstrlenW(txt);
                while (a < b && (txt[a] == L' ' || txt[a] == L'\t')) ++a;
                while (b > a && (txt[b - 1] == L' ' || txt[b - 1] == L'\t')) --b;
                if (a == b) break;
                for (int i = a; i < b; ++i) if (txt[i] == L'|') txt[i] = L'/';
                std::wstring uLine = std::wstring(L3(L"你: ", L"You: ", L"あなた: ")) + (txt + a);
                
                std::string recent;
                for (size_t i = (g_groupRecent.size() > 10 ? g_groupRecent.size() - 10 : 0); i < g_groupRecent.size(); ++i) {
                    recent += WideToUtf8Pet(g_groupRecent[i]);
                    recent += "\n";
                }
                
                std::vector<int> mentions;
                ParseGroupMentions(txt + a, b - a, mem, cnt, mentions);
                GroupAppend(uLine.c_str());                            
                GroupRecentPush(uLine);
                for (int i = 0; i < cnt; ++i) ChatSlotAppend(mem[i], uLine.c_str());  
                SetWindowTextW(g_chatEdit, L"");
                int n8 = WideCharToMultiByte(CP_UTF8, 0, txt + a, b - a, nullptr, 0, nullptr, nullptr);
                std::string u8((size_t)(n8 > 0 ? n8 : 0), '\0');
                if (n8 > 0) WideCharToMultiByte(CP_UTF8, 0, txt + a, b - a, u8.data(), n8, nullptr, nullptr);
                chatcore::NotifyUserChat(u8);                          
                g_groupChat.busy = true;
                g_groupBusyMask = 0;
                for (int i = 0; i < cnt; ++i) {
                    g_chatState[mem[i] - 1].busy = true;
                    g_groupBusyMask |= (1u << (mem[i] - 1));
                }
                SyncUi();
                auto* gt = new ChatGroupTask{ std::vector<int>(mem, mem + cnt), std::move(u8),
                                              GroupMemberCtxUtf8(), std::move(mentions), std::move(recent) };
                HANDLE gh = CreateThread(nullptr, 0, ChatGroupThreadProc, gt, 0, nullptr);
                if (!gh) {
                    delete gt;
                    g_groupChat.busy = false;
                    for (int i = 0; i < petcfg::PET_MAX; ++i)
                        if (g_groupBusyMask & (1u << i)) g_chatState[i].busy = false;
                    g_groupBusyMask = 0;
                    GroupAppend(L3(L"▪ 群组发送失败（无法创建工作线程）",
                                   L"▪ Group send failed (could not create worker thread)",
                                   L"▪ グループ送信に失敗（ワーカースレッドを作成できません）"));
                    SyncUi();
                } else {
                    CloseHandle(gh);
                }
                break;
            }
            int pet = g_selPet;
            ChatSlot& cs = g_chatState[pet - 1];
            if (cs.busy) break;
            wchar_t txt[2048]{};
            GetWindowTextW(g_chatEdit, txt, 2048);
            int a = 0, b = lstrlenW(txt);
            while (a < b && (txt[a] == L' ' || txt[a] == L'\t')) ++a;
            while (b > a && (txt[b - 1] == L' ' || txt[b - 1] == L'\t')) --b;
            if (a == b) break;
            for (int i = a; i < b; ++i) if (txt[i] == L'|') txt[i] = L'/';   
            ChatSlotAppend(pet, (std::wstring(L3(L"你: ", L"You: ", L"あなた: ")) + (txt + a)).c_str());
            SetWindowTextW(g_chatEdit, L"");
            int n8 = WideCharToMultiByte(CP_UTF8, 0, txt + a, b - a, nullptr, 0, nullptr, nullptr);
            std::string u8((size_t)(n8 > 0 ? n8 : 0), '\0');
            if (n8 > 0) WideCharToMultiByte(CP_UTF8, 0, txt + a, b - a, u8.data(), n8, nullptr, nullptr);
            chatcore::NotifyUserChat(u8);   
            cs.busy = true;                 
            SyncUi();
            auto* t = new ChatTask{ pet, 0, std::move(u8) };
            if (!ChatStartTask(t)) {
                cs.busy = false;
                AppendInfo(L3(L"发送失败（无法创建工作线程）",
                              L"Send failed (could not create worker thread)",
                              L"送信に失敗（ワーカースレッドを作成できません）"));
                SyncUi();
            }
            break;
        }
        case 2050: {   
            g_groupMode = !g_groupMode;
            if (g_groupMode) {
                GroupEnsureLoaded();
                GroupRefreshLog();
                if (g_have) SetFocus(g_chatEdit);
            } else {
                ChatShowSlot(g_selPet);
            }
            SyncUi();
            break;
        }
        case 2018:   
            if (!g_have) break;
            IpcSend(IPC_QUIT, nullptr, 0);
            g_have = false;
            break;
        case 2061: {   
            g_dbgOn = !g_dbgOn;
            IniSet("pet", "debugOn", g_dbgOn ? "1" : "0");
            if (!g_dbgOn)
                SetWindowTextW(GetDlgItem(hwnd, 2063),
                               L3(L"调试信息已关闭。\r\n", L"Debug Info turned off.\r\n",
                                  L"デバッグ情報をオフにしました。\r\n"));
            else if (g_have && g_tab == 5)
                RequestDebug();          
            InvalidateRect((HWND)lp, nullptr, FALSE);
            break;
        }
        case 2062: {   
            if (HIWORD(wp) != CBN_SELCHANGE) break;
            int sel = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            if (sel < 0 || sel > 4) sel = 2;
            g_dbgMs = kDbgMsSel[sel];
            char nb[16];
            snprintf(nb, 16, "%d", g_dbgMs);
            IniSet("pet", "debugMs", nb);
            KillTimer(hwnd, 2);
            SetTimer(hwnd, 2, (UINT)g_dbgMs, nullptr);
            break;
        }
        case 2064: {   
            if (HIWORD(wp) != CBN_SELCHANGE) break;
            int sel = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            if (sel < 0 || sel > 3) break;
            if (g_have) IpcSendD(IPC_FPS, (DWORD)sel);
            char nb[16];
            snprintf(nb, 16, "%d", sel);
            IniSet("pet", "fpsMode", nb);
            break;
        }
        case 2108: {   
            if (HIWORD(wp) != CBN_SELCHANGE) break;
            int sel = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            if (sel < 0 || sel > 2) break;
            g_lang = sel;
            WritePrivateProfileStringA("pet", "lang", sel == 1 ? "en" : sel == 2 ? "jp" : "zh",
                                       petcfg::SettingsPathA().c_str());
            ApplyLanguage(hwnd);
            break;
        }
        }
        SyncUi();
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);   
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    g_hInst = hInst;
    petcfg::MigrateLegacy();   
    
    
    if (lpCmdLine && *lpCmdLine) {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(lpCmdLine, &argc);
        bool sent = false;
        HWND w = argv && argc >= 1 ? FindPetIpc() : nullptr;
        if (w) {
            if (argc >= 2 && (!wcsicmp(argv[0], L"say") || !wcsicmp(argv[0], L"open"))) {
                bool isSay = !wcsicmp(argv[0], L"say");
                std::wstring txt;
                for (int i = 1; i < argc; ++i) { if (i > 1) txt += L' '; txt += argv[i]; }
                for (wchar_t* c = txt.data(); *c; ++c) { *c = (*c == L'|') ? L'/' : *c; }
                if (txt[0]) { IpcSendStr(isSay ? (DWORD)IPC_SAY : (DWORD)IPC_OPEN, txt.c_str()); sent = true; }
            } else if (argc >= 2 && !wcsicmp(argv[0], L"walk")) {
                IpcSendD(IPC_WALK, (DWORD)(_wtoi(argv[1]) < 0 ? 0 : _wtoi(argv[1])));
                sent = true;
            } else if (argc >= 2 && !wcsicmp(argv[0], L"look")) {
                IpcSendStr(IPC_LOOK, argv[1]);
                sent = true;
            } else if (argc >= 2 && !wcsicmp(argv[0], L"follow")) {
                int s = _wtoi(argv[1]); if (s < 0) s = 0;
                IpcSendD(IPC_FOLLOW, (DWORD)s);
                sent = true;
            } else if (argc >= 2 && !wcsicmp(argv[0], L"ai")) {
                IpcSendD(IPC_AIMODE, (DWORD)(_wtoi(argv[1]) != 0));
                sent = true;
            } else if (argc >= 2 && !wcsicmp(argv[0], L"aiv")) {
                
                DWORD s = (DWORD)_wtoi(argv[1]);
                if (s >= 8 && s <= 600) {
                    if (w) IpcSendD(IPC_AIV, s);
                    else {
                        petcfg::EnsurePetDirs(1);
                        char num[16];
                        snprintf(num, 16, "%u", (unsigned)s);
                        WritePrivateProfileStringA("ai", "interval", num, petcfg::ConfigPathA(1).c_str());
                    }
                    sent = true;
                }
            } else if (argc >= 2 && !wcsicmp(argv[0], L"model")) {
                
                if (w) { IpcSendStr(IPC_MODEL, argv[1]); sent = true; }
                else {
                    petcfg::EnsurePetDirs(1);
                    char mb[128]{};
                    WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, mb, 128, nullptr, nullptr);
                    WritePrivateProfileStringA("chat", "model", mb, petcfg::ConfigPathA(1).c_str());
                    sent = true;
                }
            } else if (!wcsicmp(argv[0], L"jump")) {
                IpcSend(IPC_JUMP, nullptr, 0);
                sent = true;
            } else if (!wcsicmp(argv[0], L"wave")) {
                IpcSend(IPC_WAVE, nullptr, 0);
                sent = true;
            } else if (!wcsicmp(argv[0], L"stop")) {
                IpcSend(IPC_BRAINSTOP, nullptr, 0);
                sent = true;
            } else if (!wcsicmp(argv[0], L"sleep")) {
                IpcSend(IPC_SLEEP, nullptr, 0);   
                sent = true;
            }
        }
        if (argv) LocalFree(argv);
        if (sent) return 0;   
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES | ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = CtrlWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    g_bgBrush = CreateSolidBrush(RGB(249, 250, 251));
    wc.hbrBackground = g_bgBrush;
    wc.lpszClassName = L"PET_CONTROL";
    RegisterClassExW(&wc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const bool firstRun = IsFirstRunSetup();   
    g_tab = firstRun ? 0 : 4;                  
    const int WW = 806, WH = 732;   
    g_self = CreateWindowExW(0, L"PET_CONTROL", L"WinCraft Control",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             wa.right - WW - 12, wa.bottom - WH - 12, WW, WH,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_self) return 1;
    ShowWindow(g_self, nCmdShow ? nCmdShow : SW_SHOWNOACTIVATE);
    UpdateWindow(g_self);
    if (firstRun) OpenWizard(g_self, 1);       

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return 0;
}