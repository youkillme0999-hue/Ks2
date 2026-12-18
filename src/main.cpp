// узел: meridian/cs2_loader/main
// deps: Windows SDK 10.0.22621, comctl32.lib, shell32.lib, comdlg32.lib
// сборка: x64 Release, /MT, подсистема Windows
#include "injector.hpp"
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <cstdio>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")

#define ID_EDIT_PATH 101
#define ID_BTN_BROWSE 102
#define ID_BTN_LOAD   103
#define ID_STATIC_STATUS 104
#define ID_STATIC_PID    105

static HWND hEdit, hStatus, hPid;
static std::wstring g_log;

static void Log(const std::wstring& line) {
    g_log += line + L"\r\n";
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring logPath = exePath;
    logPath = logPath.substr(0, logPath.find_last_of(L"\\")) + L"\\cs2-loader.log";
    FILE* f = nullptr;
    _wfopen_s(&f, logPath.c_str(), L"a, ccs=UTF-8");
    if (f) { fwprintf(f, L"%s\n", line.c_str()); fclose(f); }
}

static void SetStatus(const std::wstring& s) {
    SetWindowTextW(hStatus, s.c_str());
}

static std::wstring GetEditText() {
    int len = GetWindowTextLengthW(hEdit);
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(hEdit, buf.data(), len + 1);
    buf.resize(len);
    return buf;
}

static void DoLoad() {
    std::wstring path = GetEditText();
    if (path.empty()) { SetStatus(L"укажи путь к DLL"); return; }
    if (path.front() == L'"' && path.back() == L'"') path = path.substr(1, path.size() - 2);

    SetStatus(L"поиск процесса...");
    DWORD pid = inj::FindProcessId(L"cs2.exe");
    if (!pid) { SetStatus(L"cs2.exe не найден"); Log(L"[-] cs2.exe not found"); return; }
    SetWindowTextW(hPid, (L"PID: " + std::to_wstring(pid)).c_str());

    SetStatus(L"инжект...");
    std::wstring err;
    if (inj::Inject(path, L"cs2.exe", err)) {
        SetStatus(L"OK — модуль загружен");
        Log(L"[+] injected: " + path);
    } else {
        SetStatus(L"FAIL — " + err);
        Log(L"[-] " + err);
    }
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 10, 10, 460, 24, hWnd, (HMENU)ID_EDIT_PATH, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            476, 10, 40, 24, hWnd, (HMENU)ID_BTN_BROWSE, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"LOAD", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            522, 10, 90, 24, hWnd, (HMENU)ID_BTN_LOAD, nullptr, nullptr);
        hStatus = CreateWindowW(L"STATIC", L"готов", WS_CHILD | WS_VISIBLE,
            10, 44, 400, 20, hWnd, (HMENU)ID_STATIC_STATUS, nullptr, nullptr);
        hPid = CreateWindowW(L"STATIC", L"PID: —", WS_CHILD | WS_VISIBLE,
            420, 44, 200, 20, hWnd, (HMENU)ID_STATIC_PID, nullptr, nullptr);
        DragAcceptFiles(hWnd, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_BTN_BROWSE) {
            wchar_t buf[MAX_PATH] = {};
            OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hWnd; ofn.lpstrFile = buf; ofn.nMaxFile = MAX_PATH;
            ofn.lpstrFilter = L"DLL\0*.dll\0All\0*.*\0";
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) SetWindowTextW(hEdit, buf);
        }
        if (LOWORD(wp) == ID_BTN_LOAD) DoLoad();
        return 0;
    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        wchar_t buf[MAX_PATH] = {};
        DragQueryFileW(hd, 0, buf, MAX_PATH);
        DragFinish(hd);
        SetWindowTextW(hEdit, buf);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmd) {
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"CS2LoaderWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);

    HWND hWnd = CreateWindowExW(0, L"CS2LoaderWnd", L"CS2 Loader",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 110, nullptr, nullptr, hInst, nullptr);
    ShowWindow(hWnd, nCmd);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
