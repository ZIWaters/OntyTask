#include "core/config.h"
#include "engine/engine.h"
#include "lang/lang.h"
#include "ui/statusbar.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

Config g_cfg = {};
HWND g_hwnd = nullptr;
HINSTANCE g_hInst = nullptr;
std::vector<std::wstring> g_recentFiles;

void StatusShow(const wchar_t *, UINT) {}
void StatusPersistent(const wchar_t *) {}
void StatusUpdate(const wchar_t *) {}
void StatusProgress(double) {}
void StatusRelayout() {}
void StatusHide() {}
bool StatusIsPersistent() { return false; }
bool StatusVisible() { return false; }
const wchar_t *L(int) { return L""; }

int wmain(int argc, wchar_t **argv) {
  if (argc < 2)
    return 2;
  g_cfg.speed = 1;
  g_cfg.loops = 1;
  g_cfg.continuous = 0;
  if (!Engine_Load(argv[1])) {
    wprintf(L"LOAD_FAIL\n");
    return 1;
  }
  wprintf(L"LOAD_OK events=%zu\n", g_events.size());

  g_events.clear();
  MAc mv;
  mv.type = A_MOVE;
  mv.delay = 5;
  mv.x = 1234;
  mv.y = 567;
  mv.relative = true;
  mv.path.push_back({3, 4});
  mv.path.push_back({(WORD)-2, 1});
  mv.pdelays.push_back(10);
  mv.pdelays.push_back(20);
  g_events.push_back(mv);
  std::string json;
  if (!Engine_ToJson(json) || json.find("\"x\":1234") == std::string::npos ||
      json.find("\"y\":567") == std::string::npos) {
    printf("ROUNDTRIP_FAIL no move start coordinates in JSON\n");
    return 1;
  }
  g_events.clear();
  if (!Engine_FromJson(json) || g_events.size() != 1 ||
      g_events[0].type != A_MOVE || g_events[0].x != 1234 ||
      g_events[0].y != 567 || g_events[0].path.size() != 2) {
    printf("ROUNDTRIP_FAIL load mismatch\n");
    return 1;
  }
  printf("ROUNDTRIP_OK move-start=(%ld,%ld)\n", g_events[0].x, g_events[0].y);
  return 0;
}
