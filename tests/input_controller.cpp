#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

static int g_failures = 0;
static std::wstring g_desktopName;

struct TestDesktop {
  HDESK orig = nullptr;
  HDESK desk = nullptr;
  bool switched = false;
  TestDesktop() {
    orig = GetThreadDesktop(GetCurrentThreadId());
    wchar_t name[64];
    swprintf_s(name, L"OntyTaskQA_%lu", GetCurrentProcessId());
    g_desktopName = name;
    desk = CreateDesktopW(name, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk)
      return;
    if (!SetThreadDesktop(desk))
      return;
    switched = SwitchDesktop(desk) != FALSE;
  }
  ~TestDesktop() {
    if (switched)
      SwitchDesktop(orig);
    if (desk) {
      if (orig)
        SetThreadDesktop(orig);
      CloseDesktop(desk);
    }
  }
  bool ok() const { return switched; }
};

static void Check(bool ok, const char *name) {
  printf("%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok)
    g_failures++;
}

static std::wstring Join(const std::wstring &a, const std::wstring &b) {
  return a + L"\\" + b;
}

static HWND WaitWindow(const wchar_t *cls, DWORD ms) {
  DWORD start = GetTickCount();
  while (GetTickCount() - start < ms) {
    HWND h = FindWindowW(cls, nullptr);
    if (h)
      return h;
    Sleep(100);
  }
  return nullptr;
}

static void ForceForeground(HWND hwnd) {
  HWND fg = GetForegroundWindow();
  DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
  DWORD me = GetCurrentThreadId();
  DWORD targetTid = GetWindowThreadProcessId(hwnd, nullptr);
  if (fgTid && fgTid != me)
    AttachThreadInput(me, fgTid, TRUE);
  if (targetTid && targetTid != me)
    AttachThreadInput(me, targetTid, TRUE);
  ShowWindow(hwnd, SW_SHOW);
  SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
  BringWindowToTop(hwnd);
  SetForegroundWindow(hwnd);
  SetFocus(hwnd);
  if (targetTid && targetTid != me)
    AttachThreadInput(me, targetTid, FALSE);
  if (fgTid && fgTid != me)
    AttachThreadInput(me, fgTid, FALSE);
}

static void MoveAbs(int x, int y) {
  int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
  int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
  int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
  INPUT in = {};
  in.type = INPUT_MOUSE;
  in.mi.dx = (LONG)((LONGLONG)(x - vx) * 65535 / (vw > 1 ? vw - 1 : 1));
  in.mi.dy = (LONG)((LONGLONG)(y - vy) * 65535 / (vh > 1 ? vh - 1 : 1));
  in.mi.dwFlags =
      MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
  SendInput(1, &in, sizeof(in));
  Sleep(80);
}

static void ClickAt(int x, int y) {
  MoveAbs(x, y);
  INPUT in[2] = {};
  in[0].type = INPUT_MOUSE;
  in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
  in[1].type = INPUT_MOUSE;
  in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
  SendInput(2, in, sizeof(INPUT));
  Sleep(80);
}

static void RightClickAt(int x, int y) {
  MoveAbs(x, y);
  INPUT in[2] = {};
  in[0].type = INPUT_MOUSE;
  in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
  in[1].type = INPUT_MOUSE;
  in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
  SendInput(2, in, sizeof(INPUT));
}

static void ClickHere() {
  INPUT in[2] = {};
  in[0].type = INPUT_MOUSE;
  in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
  in[1].type = INPUT_MOUSE;
  in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
  SendInput(2, in, sizeof(INPUT));
  Sleep(80);
}

static void RelativeMoves(int dx, int dy, int count, int delayMs) {
  for (int i = 0; i < count; i++) {
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(INPUT));
    Sleep(delayMs);
  }
}

static void KeyStroke(BYTE vk, bool extended = false) {
  BYTE scan = (BYTE)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  DWORD flags = extended ? KEYEVENTF_EXTENDEDKEY : 0;
  INPUT in[2] = {};
  in[0].type = INPUT_KEYBOARD;
  in[0].ki.wVk = vk;
  in[0].ki.wScan = scan;
  in[0].ki.dwFlags = flags;
  in[1].type = INPUT_KEYBOARD;
  in[1].ki.wVk = vk;
  in[1].ki.wScan = scan;
  in[1].ki.dwFlags = flags | KEYEVENTF_KEYUP;
  SendInput(2, in, sizeof(INPUT));
  Sleep(60);
}

static void TypeLower(const wchar_t *s) {
  for (; *s; s++) {
    SHORT vks = VkKeyScanW(*s);
    if (vks == -1)
      continue;
    BYTE vk = (BYTE)(vks & 0xff);
    BYTE scan = (BYTE)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    INPUT in[2] = {};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = vk;
    in[0].ki.wScan = scan;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = vk;
    in[1].ki.wScan = scan;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
    Sleep(18);
  }
}

static bool Launch(const std::wstring &exe, const std::wstring &args,
                   const std::wstring &cwd, PROCESS_INFORMATION &pi) {
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  if (!g_desktopName.empty())
    si.lpDesktop = &g_desktopName[0];
  std::wstring cmd = L"\"" + exe + L"\"";
  if (!args.empty())
    cmd += L" " + args;
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  return CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, cwd.c_str(), &si, &pi) != FALSE;
}

static void StopProcess(HWND hwnd, PROCESS_INFORMATION &pi, UINT quitMsg) {
  if (hwnd && IsWindow(hwnd))
    SendMessageW(hwnd, quitMsg, 0, 0);
  if (pi.hProcess) {
    if (WaitForSingleObject(pi.hProcess, 3000) != WAIT_OBJECT_0)
      TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    pi.hProcess = nullptr;
    pi.hThread = nullptr;
  }
}

static std::wstring ReadAll(const std::wstring &path) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE)
    return L"";
  DWORD size = GetFileSize(h, nullptr);
  std::string data(size, 0);
  DWORD got = 0;
  ReadFile(h, data.empty() ? nullptr : &data[0], size, &got, nullptr);
  CloseHandle(h);
  return std::wstring(data.begin(), data.end());
}

static void ClearFile(const std::wstring &path) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h != INVALID_HANDLE_VALUE)
    CloseHandle(h);
}

static int CountLines(const std::wstring &text, const wchar_t *prefix) {
  int count = 0;
  size_t pos = 0;
  size_t n = wcslen(prefix);
  while (pos < text.size()) {
    if (text.compare(pos, n, prefix) == 0)
      count++;
    size_t end = text.find(L'\n', pos);
    if (end == std::wstring::npos)
      break;
    pos = end + 1;
  }
  return count;
}

static bool FindRecording(const std::wstring &dir, std::wstring &full,
                          std::wstring &name) {
  WIN32_FIND_DATAW fd = {};
  HANDLE h = FindFirstFileW(Join(dir, L"*.onty").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  int count = 0;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      count++;
      name = fd.cFileName;
      full = Join(dir, fd.cFileName);
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return count == 1;
}

static void ExerciseLibraryContextMenu(HWND app, const std::wstring &libIni) {
  RECT ar = {};
  GetWindowRect(app, &ar);
  int x = ar.left + 200;
  int y = ar.top + 238;
  WCHAR value[64] = L"";

  ForceForeground(app);
  Sleep(300);
  // A normal click on the title bar makes the app the active foreground window,
  // just as it is when a user right-clicks its list.
  ClickAt(ar.left + 200, ar.top + 30);
  Sleep(350);
  MoveAbs(x, y);
  RightClickAt(x, y);
  Sleep(450);
  KeyStroke(VK_HOME);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_RIGHT);
  Sleep(150);
  KeyStroke(VK_HOME);
  KeyStroke(VK_UP);
  KeyStroke(VK_RETURN);
  Sleep(500);
  GetPrivateProfileStringW(L"Library", L"continuous_0", L"", value, 64,
                           libIni.c_str());
  Check(wcscmp(value, L"1") == 0,
        "context menu sets a recording to loop forever");

  MoveAbs(x, y);
  RightClickAt(x, y);
  Sleep(450);
  KeyStroke(VK_HOME);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_RIGHT);
  Sleep(150);
  KeyStroke(VK_HOME);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_DOWN);
  KeyStroke(VK_RETURN);
  Sleep(500);
  GetPrivateProfileStringW(L"Library", L"loops_0", L"", value, 64,
                           libIni.c_str());
  WCHAR cont[16] = L"";
  GetPrivateProfileStringW(L"Library", L"continuous_0", L"", cont, 16,
                           libIni.c_str());
  Check(wcscmp(value, L"3") == 0 && wcscmp(cont, L"0") == 0,
        "context menu sets a recording to play 3 times");
}

int wmain(int argc, wchar_t **argv) {
  SetConsoleOutputCP(CP_UTF8);
  typedef BOOL(WINAPI * SetDpiCtx)(HANDLE);
  HMODULE user32 = GetModuleHandleW(L"user32.dll");
  auto setDpi = (SetDpiCtx)GetProcAddress(user32, "SetThreadDpiAwarenessContext");
  if (setDpi)
    setDpi((HANDLE)-4);

  if (argc < 4) {
    printf("usage: input_controller <workdir> <appExe> <targetExe>\n");
    return 2;
  }
  std::wstring work = argv[1];
  std::wstring appExe = argv[2];
  std::wstring targetExe = argv[3];
  TestDesktop testDesktop;
  if (!testDesktop.ok()) {
    printf("FAIL create/switch isolated test desktop (error %lu)\n",
           GetLastError());
    return 1;
  }
  std::wstring logPath = Join(work, L"target.log");
  std::wstring libDir = Join(work, L"recordings");
  ClearFile(logPath);

  PROCESS_INFORMATION targetPi = {};
  PROCESS_INFORMATION appPi = {};
  HWND target = nullptr, app = nullptr;
  std::wstring macroPath, macroName;
  bool ok = true;

  if (!Launch(targetExe, L"\"" + logPath + L"\"", work, targetPi)) {
    printf("FAIL launch target\n");
    return 1;
  }
  target = WaitWindow(L"OntyTaskInputTarget", 5000);
  if (!target) {
    printf("FAIL find target window\n");
    StopProcess(nullptr, targetPi, 0);
    return 1;
  }
  SetWindowPos(target, HWND_TOPMOST, 180, 180, 520, 360,
               SWP_SHOWWINDOW | SWP_NOACTIVATE);

  if (!Launch(appExe, L"", work, appPi)) {
    printf("FAIL launch app\n");
    StopProcess(target, targetPi, WM_CLOSE);
    return 1;
  }
  app = WaitWindow(L"OntyTaskMainQA", 5000);
  if (!app) {
    printf("FAIL find app window\n");
    StopProcess(target, targetPi, WM_CLOSE);
    StopProcess(nullptr, appPi, 0);
    return 1;
  }
  Sleep(900);
  SetWindowPos(app, nullptr, 1660, 500, 0, 0,
               SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  ForceForeground(target);
  Sleep(250);
  {
    RECT tr = {}, ar = {};
    GetWindowRect(target, &tr);
    GetWindowRect(app, &ar);
    POINT cp = {220, 160};
    ClientToScreen(target, &cp);
    HWND fg = GetForegroundWindow();
    wchar_t cls[128] = L"";
    if (fg)
      GetClassNameW(fg, cls, 128);
    wprintf(L"DIAG targetRect=%ld,%ld,%ld,%ld appRect=%ld,%ld,%ld,%ld click=%ld,%ld fg=%s\n",
            tr.left, tr.top, tr.right, tr.bottom, ar.left, ar.top, ar.right,
            ar.bottom, cp.x, cp.y, cls);
  }

  POINT targetPoint = {220, 160};
  ClientToScreen(target, &targetPoint);
  MoveAbs(targetPoint.x, targetPoint.y);
  Sleep(180);
  // Start recording through the same hotkey handler used by RegisterHotKey.
  SendMessageW(app, WM_HOTKEY, 1, 0);
  Sleep(450);
  RelativeMoves(4, -2, 10, 12);
  POINT clickPoint = {};
  GetCursorPos(&clickPoint);
  ClickHere();
  {
    POINT cp = {};
    GetCursorPos(&cp);
    HWND under = WindowFromPoint(cp);
    wchar_t cls[128] = L"";
    if (under)
      GetClassNameW(under, cls, 128);
    wprintf(L"DIAG cursor=%ld,%ld under=%s logBytes=%zu\n", cp.x, cp.y, cls,
            ReadAll(logPath).size());
  }
  TypeLower(L"ontytask123");
  Sleep(250);
  wprintf(L"DIAG afterTypingLogBytes=%zu\n", ReadAll(logPath).size());
  KeyStroke(VK_F12);
  Sleep(1200);

  Check(FindRecording(libDir, macroPath, macroName), "recording auto-saved to library");
  std::wstring macro = macroPath.empty() ? L"" : ReadAll(macroPath);
  Check(macro.find(L"\"events\"") != std::wstring::npos, "saved macro contains events");
  Check(macro.find(L"\"e\":\"mv\",\"rel\":1,\"x\":") != std::wstring::npos,
        "saved relative move stores its start coordinates");
  Check(macro.find(L"\"vk\":123") == std::wstring::npos, "F12 stop key excluded from macro");
  WCHAR val[64] = L"";
  GetPrivateProfileStringW(L"Library", L"checked_0", L"", val, 64,
                           Join(libDir, L"library.ini").c_str());
  Check(wcscmp(val, L"1") == 0, "new recording is checked for playback");
  std::wstring recordLog = ReadAll(logPath);
  if (CountLines(recordLog, L"DOWN ") != 1 ||
      CountLines(recordLog, L"KEY ") != 11) {
    printf("RECORD_LOG_BEGIN\n%ls\nRECORD_LOG_END\n", recordLog.c_str());
  }
  Check(CountLines(recordLog, L"DOWN ") == 1 &&
            CountLines(recordLog, L"KEY ") == 11,
        "real mouse click and keyboard input reached another app while recording");

  ClearFile(logPath);
  KeyStroke(VK_F10);
  Sleep(2600);
  std::wstring oneLoop = ReadAll(logPath);
  Check(CountLines(oneLoop, L"DOWN ") == 1 &&
            CountLines(oneLoop, L"KEY ") == 11,
        "F10 playback clicks and types into another app once by default");
  Sleep(600);
  Check(CountLines(ReadAll(logPath), L"DOWN ") == 1,
        "single-loop playback stops after one pass");

  std::wstring libIni = Join(libDir, L"library.ini");
  ExerciseLibraryContextMenu(app, libIni);

  StopProcess(app, appPi, WM_APP + 7);
  Sleep(250);
  if (macroName.empty()) {
    Check(false, "macro name available for loop tests");
  } else {
    WritePrivateProfileStringW(L"Library", L"checked_0", L"1", libIni.c_str());
    if (!Launch(appExe, L"", work, appPi)) {
      printf("FAIL relaunch app for loop count\n");
      ok = false;
    } else {
      app = WaitWindow(L"OntyTaskMainQA", 5000);
      Sleep(900);
      SetWindowPos(app, nullptr, 1660, 500, 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      ForceForeground(target);
      Sleep(250);
      ClearFile(logPath);
      KeyStroke(VK_F10);
      Sleep(4200);
      std::wstring threeLoops = ReadAll(logPath);
      Check(CountLines(threeLoops, L"DOWN ") == 3 &&
                CountLines(threeLoops, L"KEY ") == 33,
            "per-file loop count 3 plays three full passes");
      StopProcess(app, appPi, WM_APP + 7);
      Sleep(200);
    }
  }
  if (ok) {
    std::wstring appIni = Join(work, L"OntyTask.ini");
    WritePrivateProfileStringW(L"OntyTask", L"tray_enable", L"1",
                               appIni.c_str());
    WritePrivateProfileStringW(L"Library", L"loops_0", L"1", libIni.c_str());
    WritePrivateProfileStringW(L"Library", L"continuous_0", L"1", libIni.c_str());
    WritePrivateProfileStringW(L"Library", L"checked_0", L"1", libIni.c_str());
    if (!Launch(appExe, L"", work, appPi)) {
      printf("FAIL relaunch app for continuous loop\n");
    } else {
      app = WaitWindow(L"OntyTaskMainQA", 5000);
      Sleep(900);
      SetWindowPos(app, nullptr, 1660, 500, 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      ForceForeground(target);
      Sleep(250);
      ClearFile(logPath);
      KeyStroke(VK_F10);
      Sleep(1700);
      int runningDown = CountLines(ReadAll(logPath), L"DOWN ");
      Check(runningDown >= 2, "infinite loop keeps replaying until stopped");
      KeyStroke(VK_F12);
      Sleep(900);
      int stoppedA = CountLines(ReadAll(logPath), L"DOWN ");
      Sleep(900);
      int stoppedB = CountLines(ReadAll(logPath), L"DOWN ");
      Check(stoppedA == stoppedB, "F12 stops infinite playback promptly");
      // With tray icon enabled, the title-bar X must still exit the process.
      ForceForeground(app);
      Sleep(300);
      RECT ar = {};
      GetWindowRect(app, &ar);
      ClickAt(ar.right - 30, ar.top + 30);
      DWORD closed = WaitForSingleObject(appPi.hProcess, 3000);
      Check(closed == WAIT_OBJECT_0,
            "title-bar X exits the app even with tray icon enabled");
      if (closed == WAIT_OBJECT_0) {
        CloseHandle(appPi.hThread);
        CloseHandle(appPi.hProcess);
        appPi.hThread = nullptr;
        appPi.hProcess = nullptr;
        app = nullptr;
      } else {
        StopProcess(app, appPi, WM_APP + 7);
      }
      Sleep(200);
    }
    // Alt+F4 / WM_CLOSE uses the same close path and must not hide to tray.
    if (Launch(appExe, L"", work, appPi)) {
      app = WaitWindow(L"OntyTaskMainQA", 5000);
      if (app) {
        Sleep(500);
        PostMessageW(app, WM_CLOSE, 0, 0);
        DWORD closed = WaitForSingleObject(appPi.hProcess, 3000);
        Check(closed == WAIT_OBJECT_0,
              "WM_CLOSE exits the app even with tray icon enabled");
        if (closed == WAIT_OBJECT_0) {
          CloseHandle(appPi.hThread);
          CloseHandle(appPi.hProcess);
          appPi.hThread = nullptr;
          appPi.hProcess = nullptr;
          app = nullptr;
        } else {
          StopProcess(app, appPi, WM_APP + 7);
          app = nullptr;
        }
      } else {
        Check(false, "app restarts for WM_CLOSE test");
        StopProcess(nullptr, appPi, 0);
      }
    } else {
      Check(false, "app launches for WM_CLOSE test");
    }
  }

  SetForegroundWindow(target);
  StopProcess(target, targetPi, WM_CLOSE);
  printf("RESULT %s (%d failures)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
  return g_failures == 0 ? 0 : 1;
}
