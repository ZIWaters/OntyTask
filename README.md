# OntyTask 键鼠录制修改版

基于 [Agzes/OntyTask](https://github.com/Agzes/OntyTask)（上游提交
`30c2c06633bbad1f6fc54969e622dfb32c6673cd`，GPL-3.0）修改的 Windows
键鼠录制与回放工具。本仓库是个人维护的修改版，保留 OntyTask 的名称和
原有键鼠录制/点击器功能，并增加录制文件库、默认管理员运行、F10/F12
播放控制、界面缩放与回放稳定性修复。

## 下载

- Windows x64 构建包：[OntyTask-v0.3.4-win-x64.zip](https://github.com/ZIWaters/OntyTask/releases/download/v.0.3.4/OntyTask-v0.3.4-win-x64.zip)
- 发布页面：[Releases · ZIWaters/OntyTask](https://github.com/ZIWaters/OntyTask/releases)
- GitHub 仓库只存放源码；可执行文件、使用说明和许可证在 Release 压缩包中提供。

## 相对上游的主要修改

- 默认界面缩放改为 **200%**，首次启动默认简体中文；主窗口逻辑宽度由 `250`
  提高到 `375`（1.5 倍）。列表等需要宽度的区域随之扩展，标题栏、状态栏中
  不需要拉伸的控件保留原尺寸，右侧自然留空或由右对齐控件占用。
- 程序清单改为 `requireAdministrator`，启动时由 Windows 提示以管理员身份运行。
- 默认全局热键：**F10 播放、F12 停止**；录制快捷键为 `Ctrl+Shift+Alt+R`。
  当 F10/F12 已被其他程序注册时，使用全局键盘钩子与按键状态轮询作为后备。
- 主工具栏下方新增“录制文件”列表：
  - 点击标题栏展开/折叠，记住展开状态与滚动位置。
  - 最小高度为单行记录高度的 2.5 倍（85 逻辑像素），最大高度为 6.5 倍
    （221 逻辑像素）：内容不足时顶部对齐、下方留空；超出后用滚轮逐行查看。
  - 每个文件带复选框，可勾选多个文件依次播放；每个文件可单独设置循环。
  - 单击文件名载入当前宏；右键支持播放此项、循环 1/2/3/5/10 次、自定义次数、
    一直循环（F12 停止）、勾选、删除、定位、刷新和打开文件夹等。
  - 录制结束后自动保存到 `recordings\录制_YYYYMMDD_HHMMSS.onty`，并自动勾选。
- 回放使用 `SendInput` 注入；F12 可中断当前无限循环或整个勾选队列。
- 录制库元数据使用 UTF-16LE，文件名不受系统 ANSI 代码页影响。
- 主界面正文与标签统一为 6pt（与“暂无录制文件，点击录制开始”一致）；
  点击器设置单元格高度为 44 逻辑像素，标签与数值分行显示，修复文字挤压。
- 标题栏右上角“×”及 `WM_CLOSE`（如 Alt+F4）始终真正退出程序；退出前会保存
  正在进行的录制并停止回放/点击器。最小化按钮与托盘图标行为保持独立。
- 修复“先鼠标移动 A、再单击”的回放瞬移：新录制会保存移动起点坐标；旧录制
  文件中没有起点的相对移动会以当前光标为起点平滑修正到单击坐标，不再先跳到
  单击位置再回跳。按住鼠标期间的拖动/3D 镜头仍使用相对注入。
- 补充简体中文、英文、俄文翻译与翻译表。

## 使用

1. 解压 Release 中的 Windows 压缩包，运行 `OntyTask.exe`，在 UAC 提示中选择“是”。
2. 点击红色圆点或按 `Ctrl+Shift+Alt+R` 开始录制，按 `F12` 或再次按录制快捷键停止。
3. 在“录制文件”列表中勾选文件，按 `F10` 播放；按 `F12` 停止。
4. 右键某个录制文件设置循环次数或“一直循环（F12 停止）”。
5. 配置文件、录制文件均位于 exe 同目录（`OntyTask.ini`、`recordings\`），绿色免安装。

完整操作说明见 Release 压缩包中的 `使用说明.txt`。

## 从源码构建

Visual Studio 工程 `OntyTask.vcxproj` 保持可用（需要 C++20 桌面工作负载）。

仓库自带便携 LLVM-MinGW 时，可直接运行：

```powershell
.\scripts\build_ontytask.ps1
```

脚本默认把最终程序写入 `build\OntyTask.exe`，中间文件写入 `build-mingw\`。
也可以用环境变量 `LLVM_MINGW_BIN` 指定其他 LLVM-MinGW 的 `bin` 目录。
`build-mingw\`、`build\`、`tools\` 和 `docs\` 不纳入 Git 提交。

## 自动测试

`tests/input_target.cpp` 与 `tests/input_controller.cpp` 构成端到端测试：
在独立测试桌面上启动接收窗口，真实模拟键鼠输入并验证另一个应用收到的点击、
按键、循环次数与停止行为。覆盖：

- 录制后自动保存到录制库并默认勾选；
- 新录制保存相对移动的起点坐标，移动+单击回放不瞬移；
- F12 停止键不写入录制文件；
- F10 默认单次播放、每文件 3 次循环、无限循环；
- F12 停止无限循环；
- 右键菜单设置“一直循环”和“3 次”；
- 启用托盘图标时，标题栏 X 与 `WM_CLOSE` 都会真正退出进程；
- 列表折叠/复选框等界面验证。

测试副本（`scripts\build_ontytask.ps1 -TestVariant`）额外定义
`ONTYTASK_ALLOW_INJECTED_RECORD`、`ONTYTASK_ALLOW_INJECTED_HOTKEYS` 与
`ONTYTASK_QA_BUILD` 三个 QA 宏，正式构建不会定义它们。

## 许可与致谢

- 上游项目：Agzes/OntyTask，GPL-3.0；原始 `LICENSE`、`CREDITS.md` 保持不变。
- 修改版同样按 GPL-3.0 分发，详见 [LICENSE](LICENSE)。
- 便携 LLVM-MinGW 仅用于本地构建，不是运行时依赖。
