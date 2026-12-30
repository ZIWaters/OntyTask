#include <windows.h>
#include <windowsx.h>
#include <cstdio>
#include <cstring>
#include <string>

static std::wstring g_logPath;
static std::wstring g_text;
static HHOOK g_kbHook = nullptr;

static void LogLine(const char *line) {
  HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE)
    return;
  DWORD written = 0;
  WriteFile(h, line, (DWORD)strlen(line), &written, nullptr);
  CloseHandle(h);
}

// Count only injected key-downs here so physical typing by the person at the
// test machine cannot pollute the automated assertions. F-keys (F10/F12) are
// controller/application commands and are intentionally not logged.
static LRESULT CALLBACK KbHookProc(int code, WPARAM wParam, LPARAM lParam) {
  if (code >= 0 && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
    const KBDLLHOOKSTRUCT *p = (const KBDLLHOOKSTRUCT *)lParam;
    UINT vk = p->vkCode;
    if ((p->flags & LLKHF_INJECTED) && vk < 0x70 && vk != VK_SHIFT &&
        vk != VK_LSHIFT && vk != VK_RSHIFT && vk != VK_CONTROL &&
        vk != VK_LCONTROL && vk != VK_RCONTROL && vk != VK_MENU &&
        vk != VK_LMENU && vk != VK_RMENU && vk != VK_LWIN && vk != VK_RWIN) {
      char line[64];
      snprintf(line, sizeof(line), "KEY %u\n", vk);
      LogLine(line);
    }
  }
  return CallNextHookEx(g_kbHook, code, wParam, lParam);
}

static LRESULT CALLBACK TargetProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, &rc, white);
    DeleteObject(white);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(30, 30, 30));
    HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, font);
    RECT title = {24, 20, rc.right - 24, 60};
    DrawTextW(dc, L"OntyTask input test target", -1, &title,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT body = {24, 80, rc.right - 24, rc.bottom - 24};
    DrawTextW(dc, g_text.c_str(), -1, &body,
              DT_LEFT | DT_TOP | DT_WORDBREAK);
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(hwnd, &ps);
    return 0;
  }
  case WM_LBUTTONDOWN: {
    char line[96];
    snprintf(line, sizeof(line), "DOWN %d %d\n", GET_X_LPARAM(l),
             GET_Y_LPARAM(l));
    LogLine(line);
    SetFocus(hwnd);
    return 0;
  }
  case WM_CHAR: {
    if (w >= 32 && w != 127) {
      g_text.push_back((wchar_t)w);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  }
  case WM_APP + 1: {
    char line[64];
    snprintf(line, sizeof(line), "SIZE %zu\n", g_text.size());
    LogLine(line);
    return 0;
  }
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
  g_logPath = cmdLine;
  if (g_logPath.size() >= 2 && g_logPath.front() == L'"' &&
      g_logPath.back() == L'"')
    g_logPath = g_logPath.substr(1, g_logPath.size() - 2);
  WNDCLASSW wc = {};
  wc.hInstance = inst;
  wc.lpfnWndProc = TargetProc;
  wc.lpszClassName = L"OntyTaskInputTarget";
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  RegisterClassW(&wc);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"OntyTask Input Target",
                              WS_OVERLAPPEDWINDOW | WS_VISIBLE, 180, 180, 520,
                              360, nullptr, nullptr, inst, nullptr);
  if (!hwnd)
    return 1;
  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);
  g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, KbHookProc, inst, 0);
  SetForegroundWindow(hwnd);
  SetFocus(hwnd);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (g_kbHook)
    UnhookWindowsHookEx(g_kbHook);
  return 0;
}
