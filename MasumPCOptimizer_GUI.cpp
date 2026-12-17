// MASUM PC OPTIMIZER - Native Windows GUI
// Build with: build_windows.bat (Visual Studio 2022 Build Tools, x64 Native Tools prompt)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <powrprof.h>
#include <tlhelp32.h>
#include <winmm.h>
#include <string>
#include <sstream>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "advapi32.lib")

namespace {
constexpr int ID_LOG = 100;
constexpr int ID_TIMER = 101;
constexpr int ID_STANDBY = 102;
constexpr int ID_MODIFIED = 103;
constexpr int ID_PRIORITY = 104;
constexpr int ID_PROCESS = 105;
constexpr int ID_HIGH = 106;
constexpr int ID_BALANCED = 107;
constexpr int ID_SAVER = 108;
constexpr int ID_AUDIT = 109;
constexpr int ID_ALL = 110;

HWND g_log = nullptr;
HWND g_process = nullptr;
bool g_timerActive = false;

const GUID k_high_performance = {0x8c5e7fda,0xe8bf,0x4a65,{0x86,0x9e,0x9c,0x65,0x3c,0x65,0x5c,0x47}};
const GUID k_power_saver = {0xa1841304,0x3540,0x4101,{0xb8,0x11,0x44,0x61,0x0c,0xa5,0x55,0x53}};
const GUID k_balanced = {0x381b4222,0xf694,0x41fc,{0xbe,0x19,0x42,0x13,0x65,0x65,0x46,0x24}};

void Log(const std::wstring& s) {
    if (!g_log) return;
    int len = GetWindowTextLengthW(g_log);
    SendMessageW(g_log, EM_SETSEL, len, len);
    std::wstring line = s + L"\r\n";
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)line.c_str());
}

bool PurgeMemory(ULONG action) {
    using Fn = LONG(NTAPI*)(ULONG, PVOID, ULONG);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto fn = ntdll ? reinterpret_cast<Fn>(GetProcAddress(ntdll, "NtSetSystemInformation")) : nullptr;
    if (!fn) { Log(L"[ERROR] Memory cleanup API unavailable."); return false; }
    ULONG value = action;
    LONG status = fn(80, &value, sizeof(value));
    if (status != 0) {
        std::wstringstream ss; ss << L"[ERROR] Memory cleanup failed. NTSTATUS: " << status;
        Log(ss.str()); return false;
    }
    Log(L"[OK] Memory list cleanup request completed.");
    return true;
}

void SetPower(const GUID& guid, const wchar_t* name) {
    LONG status = PowerSetActiveScheme(nullptr, &guid);
    if (status == ERROR_SUCCESS) {
        std::wstring s = L"[OK] Power plan set to "; s += name; Log(s);
    } else {
        std::wstringstream ss; ss << L"[ERROR] Power plan change failed. Code: " << status; Log(ss.str());
    }
}

void SetPriority() {
    wchar_t name[MAX_PATH]{};
    GetWindowTextW(g_process, name, MAX_PATH);
    std::wstring target(name);
    if (target.empty()) { Log(L"[ERROR] Enter a process name, e.g. game.exe"); return; }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) { Log(L"[ERROR] Could not list processes."); return; }
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do { if (_wcsicmp(pe.szExeFile, target.c_str()) == 0) { pid = pe.th32ProcessID; break; } }
        while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    if (!pid) { Log(L"[ERROR] Process is not running."); return; }
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!h) { Log(L"[ERROR] Access denied. Try running as administrator."); return; }
    BOOL ok = SetPriorityClass(h, HIGH_PRIORITY_CLASS);
    CloseHandle(h);
    Log(ok ? L"[OK] Process priority set to HIGH." : L"[ERROR] Could not change process priority.");
}

void AuditStartup() {
    Log(L"--- Startup audit (read-only) ---");
    const wchar_t* paths[] = {
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce"
    };
    HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    int count = 0;
    for (HKEY root : roots) {
        for (const wchar_t* path : paths) {
            HKEY key = nullptr;
            if (RegOpenKeyExW(root, path, 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
            for (DWORD i = 0;; ++i) {
                wchar_t name[256]{}; BYTE data[2048]{}; DWORD nl=256, dl=sizeof(data), type=0;
                LONG r = RegEnumValueW(key, i, name, &nl, nullptr, &type, data, &dl);
                if (r == ERROR_NO_MORE_ITEMS) break;
                if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) continue;
                std::wstring line = L"• "; line += name; line += L" — ";
                line += reinterpret_cast<wchar_t*>(data); Log(line); ++count;
            }
            RegCloseKey(key);
        }
    }
    std::wstringstream ss; ss << L"Startup registry entries found: " << count;
    Log(ss.str());
    Log(L"Note: This audit only reads startup entries; it does not delete or disable anything.");
}

void AddButton(HWND parent, const wchar_t* label, int id, int x, int y, int w=190) {
    CreateWindowW(L"BUTTON", label, WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        x,y,w,34,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND title = CreateWindowW(L"STATIC", L"MASUM PC OPTIMIZER", WS_CHILD|WS_VISIBLE,
            22,16,500,32,hwnd,nullptr,nullptr,nullptr);
        SendMessageW(title, WM_SETFONT, (WPARAM)font, TRUE);
        CreateWindowW(L"STATIC", L"Windows 10 / 11  |  Safe controls with status log",
            WS_CHILD|WS_VISIBLE, 24,48,500,22,hwnd,nullptr,nullptr,nullptr);
        AddButton(hwnd,L"Enable 1 ms Timer",ID_TIMER,24,86);
        AddButton(hwnd,L"Trim Standby Memory",ID_STANDBY,224,86);
        AddButton(hwnd,L"Trim Modified Page List",ID_MODIFIED,424,86,210);
        CreateWindowW(L"STATIC",L"Process name:",WS_CHILD|WS_VISIBLE,24,137,100,24,hwnd,nullptr,nullptr,nullptr);
        g_process = CreateWindowW(L"EDIT",L"HD-Player.exe",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,
            125,133,190,28,hwnd,(HMENU)ID_PROCESS,nullptr,nullptr);
        AddButton(hwnd,L"Set HIGH Priority",ID_PRIORITY,330,130,180);
        AddButton(hwnd,L"High Performance",ID_HIGH,24,176);
        AddButton(hwnd,L"Balanced",ID_BALANCED,224,176);
        AddButton(hwnd,L"Power Saver",ID_SAVER,424,176,210);
        AddButton(hwnd,L"Startup Audit (Read-only)",ID_AUDIT,24,222,230);
        AddButton(hwnd,L"Run Recommended Set",ID_ALL,264,222,220);
        CreateWindowW(L"STATIC",L"Activity log:",WS_CHILD|WS_VISIBLE,24,270,150,22,hwnd,nullptr,nullptr,nullptr);
        g_log = CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"Ready. Choose an action above.\r\n",
            WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,
            24,294,610,190,hwnd,(HMENU)ID_LOG,nullptr,nullptr);
        SendMessageW(g_log,WM_SETFONT,(WPARAM)font,TRUE);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_TIMER:
            if (!g_timerActive) {
                MMRESULT r=timeBeginPeriod(1);
                if (r==TIMERR_NOERROR) { g_timerActive=true; Log(L"[OK] 1 ms timer resolution enabled for this app session."); }
                else Log(L"[ERROR] Could not enable timer resolution.");
            } else Log(L"[INFO] 1 ms timer resolution is already enabled.");
            break;
        case ID_STANDBY: PurgeMemory(4); break;
        case ID_MODIFIED: PurgeMemory(6); break;
        case ID_PRIORITY: SetPriority(); break;
        case ID_HIGH: SetPower(k_high_performance,L"High Performance"); break;
        case ID_BALANCED: SetPower(k_balanced,L"Balanced"); break;
        case ID_SAVER: SetPower(k_power_saver,L"Power Saver"); break;
        case ID_AUDIT: AuditStartup(); break;
        case ID_ALL:
            Log(L"Running recommended actions...");
            if (!g_timerActive && timeBeginPeriod(1)==TIMERR_NOERROR) { g_timerActive=true; Log(L"[OK] 1 ms timer enabled."); }
            PurgeMemory(4);
            SetPower(k_high_performance,L"High Performance");
            Log(L"Recommended actions completed. Set process priority separately if needed.");
            break;
        }
        return 0;
    case WM_DESTROY:
        if (g_timerActive) timeEndPeriod(1);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&icc);
    WNDCLASSW wc{}; wc.lpfnWndProc=WndProc; wc.hInstance=instance;
    wc.lpszClassName=L"MasumPCOptimizerWindow";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    wc.hIcon=LoadIcon(nullptr,IDI_APPLICATION);
    if (!RegisterClassW(&wc)) return 1;
    HWND hwnd=CreateWindowW(wc.lpszClassName,L"MASUM PC OPTIMIZER",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,680,550,nullptr,nullptr,instance,nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd,show); UpdateWindow(hwnd);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return (int)msg.wParam;
}
