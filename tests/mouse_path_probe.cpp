#include <windows.h>
#include <mmsystem.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

struct TestDesktop {
  HDESK orig = nullptr;
  HDESK desk = nullptr;
  std::wstring name;
  bool switched = false;
  TestDesktop() {
    orig = GetThreadDesktop(GetCurrentThreadId());
    wchar_t buf[64];
    swprintf_s(buf, L"OntyTaskPathQA_%lu", GetCurrentProcessId());
    name = buf;
    desk = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL,
                          nullptr);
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
};

static double NowMs() {
  static LARGE_INTEGER freq = []() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f;
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart * 1000.0 / (double)freq.QuadPart;
}

static HWND WaitWindow(const wchar_t *cls, DWORD ms) {
  DWORD start = GetTickCount();
  while (GetTickCount() - start < ms) {
    HWND h = FindWindowW(cls, nullptr);
    if (h)
      return h;
    Sleep(50);
  }
  return nullptr;
}

int wmain(int argc, wchar_t **argv) {
  if (argc < 4) {
    printf("usage: mouse_path_probe <workdir> <appExe> <durationMs> [startX startY]\n");
    return 2;
  }
  std::wstring work = argv[1];
  std::wstring appExe = argv[2];
  int duration = _wtoi(argv[3]);
  int startX = argc > 4 ? _wtoi(argv[4]) : 1200;
  int startY = argc > 5 ? _wtoi(argv[5]) : 900;
  TestDesktop desktop;
  if (!desktop.switched) {
    printf("FAIL desktop\n");
    return 1;
  }
  typedef BOOL(WINAPI * SetDpiCtx)(HANDLE);
  auto setDpi = (SetDpiCtx)GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                          "SetThreadDpiAwarenessContext");
  if (setDpi)
    setDpi((HANDLE)-4);
  timeBeginPeriod(1);
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  si.lpDesktop = &desktop.name[0];
  PROCESS_INFORMATION pi = {};
  std::wstring cmd = L"\"" + appExe + L"\"";
  std::vector<wchar_t> cb(cmd.begin(), cmd.end());
  cb.push_back(0);
  if (!CreateProcessW(appExe.c_str(), cb.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, work.c_str(), &si, &pi)) {
    printf("FAIL launch app\n");
    return 1;
  }
  HWND app = WaitWindow(L"OntyTaskMainQA", 5000);
  if (!app) {
    printf("FAIL window\n");
    TerminateProcess(pi.hProcess, 0);
    return 1;
  }
  Sleep(900);
  SetCursorPos(startX, startY);
  Sleep(120);
  POINT p0 = {};
  GetCursorPos(&p0);
  printf("START cursor=(%ld,%ld)\n", p0.x, p0.y);

  DWORD t0 = GetTickCount();
  SendMessageW(app, WM_HOTKEY, 2, 0); // play
  POINT prev = p0;
  double maxJump[16] = {};
  long long maxAt[16] = {};
  double sampleStart = NowMs();
  int lastReport = -1;
  while ((int)(GetTickCount() - t0) < duration) {
    POINT p = {};
    GetCursorPos(&p);
    double jump = std::sqrt((double)(p.x - prev.x) * (p.x - prev.x) +
                            (double)(p.y - prev.y) * (p.y - prev.y));
    int bucket = (int)((NowMs() - sampleStart) / 500.0);
    if (bucket >= 0 && bucket < 16 && jump > maxJump[bucket]) {
      maxJump[bucket] = jump;
      maxAt[bucket] = (long long)(NowMs() - sampleStart);
    }
    int report = (int)((GetTickCount() - t0) / 200);
    if (report != lastReport) {
      lastReport = report;
      printf("T=%4d ms cursor=(%ld,%ld)\n", report * 200, p.x, p.y);
    }
    prev = p;
    Sleep(2);
  }
  for (int b = 0; b < (duration + 499) / 500 && b < 16; b++) {
    printf("BUCKET %d-%d ms maxJump=%.1f at=%lld ms\n", b * 500,
           (b + 1) * 500, maxJump[b], maxAt[b]);
  }
  SendMessageW(app, WM_HOTKEY, 3, 0); // stop
  Sleep(250);
  SendMessageW(app, WM_APP + 7, 0, 0);
  if (WaitForSingleObject(pi.hProcess, 2500) != WAIT_OBJECT_0)
    TerminateProcess(pi.hProcess, 0);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  timeEndPeriod(1);
  return 0;
}
