#include <windows.h>
#include <cstdio>

int main() {
  DWORD tid = GetCurrentThreadId();
  HDESK orig = GetThreadDesktop(tid);
  HDESK desk = CreateDesktopW(L"OntyTaskQAProbe", nullptr, nullptr, 0,
                              GENERIC_ALL, nullptr);
  printf("orig=%p desk=%p err=%lu\n", orig, desk, GetLastError());
  if (!desk)
    return 1;
  BOOL sw = SwitchDesktop(desk);
  printf("switchTo=%d err=%lu\n", sw, GetLastError());
  Sleep(400);
  BOOL back = SwitchDesktop(orig);
  printf("switchBack=%d err=%lu\n", back, GetLastError());
  CloseDesktop(desk);
  return (sw && back) ? 0 : 2;
}
