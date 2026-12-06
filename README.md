# CLib Tool v2.0 | CLib 元器件库资源管理工具


## 1. Overview | 一、项目介绍

**English**

CLib Tool v2.0 is the graphical upgrade of the self-made CLib component resource packer. A `.clib` file is a standard ZIP archive (rename it and any ZIP tool can open it) that bundles an electronic component's `info.txt` datasheet, `real.jpg` real-object photo and `pin.png` pinout diagram, plus any number of extra attachments (PDF, Word, Markdown, text, images...).

v2.0 ships a native Win32 + GDI+ viewer: double-click a `.clib` and the window shows the info text on the left and Photo / Pinout / Attachments on the right, with zoom, pan, PDF paging, Office-text extraction and Markdown rendering. The Chinese/English UI can be chosen on first launch and switched anytime. The v1 command line (pack / extract / preview) is fully preserved and a dedicated console tool is included.

**中文**

CLib Tool v2.0 是自制元器件资源打包工具的图形化升级版。`.clib` 文件本质是标准 ZIP 压缩包（改后缀即可用任意解压软件打开），内部固定收纳元器件的 `info.txt` 资料、`real.jpg` 实拍图、`pin.png` 引脚图，并支持追加任意附件（PDF、Word、Markdown、文本、图片等）。

v2.0 提供原生 Win32 + GDI+ 图形查看器：双击 `.clib` 打开窗口，左侧显示资料文本，右侧为 实物图 / 引脚图 / 附件 三个页签，支持缩放、平移、PDF 分页、Word 正文提取与 Markdown 渲染。中英双语界面首次启动可选、菜单内随时切换。v1 命令行用法（pack / extract / preview）完整保留，并附独立控制台程序。

---

## 2. Binaries | 二、程序组成

**English**

| File | Role |
| --- | --- |
| `CLibTool.exe` | GUI viewer (double-click a `.clib`); also dispatches v1-style CLI commands |
| `CLibCtl.exe` | Console tool: `pack` / `extract` / `preview` / `list` |
| `CLibCore.dll` | Core library: ZIP read/write, entry search, pack/extract, v1 API compatibility |
| `pdfium.dll` | PDF rendering engine loaded dynamically by the viewer (optional) |

All files must stay in the same folder. Total footprint is about 10 MB.

**中文**

| 文件 | 作用 |
| --- | --- |
| `CLibTool.exe` | 图形查看器（双击 `.clib` 打开）；同时兼容 v1 命令行子命令 |
| `CLibCtl.exe` | 控制台工具：`pack` / `extract` / `preview` / `list` |
| `CLibCore.dll` | 核心库：ZIP 读写、条目检索、打包/解压、v1 接口兼容 |
| `pdfium.dll` | PDF 渲染引擎，查看器按需动态加载（可缺省） |

四个文件必须放在同一目录，总体积约 10 MB。

---

## 3. Internal Format | 三、包内部格式

**English**

- `info.txt`: component description / parameter sheet (UTF-8, BOM optional; legacy ANSI/GBK auto-detected)
- `real.jpg`: real-object photo
- `pin.png`: pinout diagram
- any additional entries: attachments shown in the Attachments tab

**中文**

- `info.txt`：元器件文字说明、参数台账（UTF-8，兼容带 BOM / 旧版 ANSI/GBK 自动识别）
- `real.jpg`：元器件实拍图
- `pin.png`：引脚定义示意图
- 其余任意条目：作为附件显示在「附件」页签

---

## 4. GUI Usage | 四、图形界面使用

**English**

- Open: double-click a `.clib`, drag & drop onto the window, or File → Open / Ctrl+O
- Zoom: mouse wheel; double-click toggles fit ↔ 100%; View menu: Fit (F) / Actual (Ctrl+0) / Zoom In (Ctrl+=) / Zoom Out (Ctrl+-)
- Pan: drag with the left mouse button
- Attachments: click a list row to preview. PDF has 上一页/下一页 toolbar; `.docx` shows extracted text; `.md` is rendered (headings, bold, code, lists, quotes, links); images decode inline; unknown types show a hint card
- Attachment actions: "Open with Default App" (extracts to %TEMP%) or "Export..."
- Language: View → Language / 语言, remembered in the registry (`HKCU\Software\QSK2024\CLibTool`)

**中文**

- 打开：双击 `.clib`、拖放到窗口、或 文件 → 打开 / Ctrl+O
- 缩放：滚轮缩放；双击在 适应窗口 ↔ 100% 间切换；视图菜单：适应窗口(F) / 原始大小(Ctrl+0) / 放大(Ctrl+=) / 缩小(Ctrl+-)
- 平移：按住左键拖动
- 附件：点击列表预览。PDF 带 上一页/下一页 工具栏；`.docx` 提取正文显示；`.md` 渲染标题/粗体/代码/列表/引用/链接；图片直接解码；未知格式显示提示卡片
- 附件操作：「用系统程序打开」（解压到 %TEMP%）与「导出...」
- 语言：视图 → 语言 / Language，选择结果保存在注册表 `HKCU\Software\QSK2024\CLibTool`

---

## 5. Command Line | 五、命令行

**English**

```bash
CLibCtl.exe pack info.txt real.jpg pin.png out.clib [extra attachments...]
CLibCtl.exe extract target.clib output_dir
CLibCtl.exe preview target.clib      # info text + entry list, no disk writes
CLibCtl.exe list target.clib
```

`CLibTool.exe pack|extract|preview|list ...` behaves identically (v1 compatibility). Set `CLIB_NO_PAUSE=1` to suppress the press-any-key prompt in scripts.

**中文**

```bash
CLibCtl.exe pack info.txt real.jpg pin.png 输出.clib [附加附件...]
CLibCtl.exe extract 目标.clib 输出目录
CLibCtl.exe preview 目标.clib        # 仅内存读取 info 与条目列表，不写盘
CLibCtl.exe list 目标.clib
```

`CLibTool.exe pack|extract|preview|list ...` 与 v1 行为一致（向后兼容）。脚本中可设 `CLIB_NO_PAUSE=1` 关闭按键暂停。

---

## 6. DLL API | 六、动态库接口

**English**

v2 API (all `__declspec(dllexport)`, C linkage, see `src/core/clib_core.h`):

- `CLib_OpenW` / `CLib_Close`: open archive by Unicode path
- `CLib_EntryCount` / `CLib_EntryInfo`: enumerate entries (UTF-8 name + size)
- `CLib_ReadEntryByIndex` / `CLib_ReadEntryByName`: read entry into memory
- `CLib_ZipReadEntryMem`: read an entry from an in-memory ZIP buffer (used for `.docx`)
- `CLib_PackW`: pack files + attachment list to a `.clib`
- `CLib_ExtractAllW`: extract all entries to a directory
- `CLib_FreeMem`: release buffers
- `CLib_Version`

v1 API kept for compatibility: `CLib_Pack`, `CLib_Extract`, `CLib_ReadInfoInMem`, `CLib_ReadFileInMem`, `CLib_FreeString`, `CLib_FreeMem`. Return value 0 means success.

**中文**

v2 接口（`__declspec(dllexport)`、C 调用约定，声明见 `src/core/clib_core.h`）：

- `CLib_OpenW` / `CLib_Close`：按 Unicode 路径打开/关闭包
- `CLib_EntryCount` / `CLib_EntryInfo`：枚举条目（UTF-8 名称 + 大小）
- `CLib_ReadEntryByIndex` / `CLib_ReadEntryByName`：内存读取条目
- `CLib_ZipReadEntryMem`：从内存 ZIP 缓冲区读取条目（.docx 解析使用）
- `CLib_PackW`：打包素材与附件为 `.clib`
- `CLib_ExtractAllW`：解压全部条目到目录
- `CLib_FreeMem`：释放内存
- `CLib_Version`

v1 接口保持兼容：`CLib_Pack`、`CLib_Extract`、`CLib_ReadInfoInMem`、`CLib_ReadFileInMem`、`CLib_FreeString`、`CLib_FreeMem`。返回 0 表示成功。

---

## 7. Build | 七、编译

**English**

MinGW64 (g++ 16), from the repository root:

```bash
build.bat
```

which runs, in order:

```bash
windres -I src/view src/view/app.rc -O coff -o build/app_res.o
windres -I src/view src/view/ctl.rc -O coff -o build/ctl_res.o
g++ -std=c++17 -O2 -DUNICODE -D_UNICODE -DCLIB_CORE_EXPORTS -shared \
    -Isrc -Ithird_party/pdfium/include \
    src/core/clib_core.cpp third_party/miniz/miniz.c src/core/CLibCore.def \
    -o dist/CLibCore.dll -static -lshell32
g++ ... -municode -mwindows src/view/*.cpp src/shared/*.cpp build/app_res.o \
    -o dist/CLibTool.exe -static -lgdiplus -lcomctl32 -lcomdlg32 -lshell32 -lole32
g++ ... -municode src/ctl_main.cpp src/shared/ctl.cpp src/shared/clib_api.cpp \
    build/ctl_res.o -o dist/CLibCtl.exe -static
copy third_party\pdfium\bin\pdfium.dll dist\
```

**中文**

使用 MinGW64（g++ 16），在项目根目录执行：

```bash
build.bat
```

脚本按顺序完成：资源编译（windres）→ `CLibCore.dll` → `CLibTool.exe`（GUI）→ `CLibCtl.exe`（控制台）→ 拷贝 `pdfium.dll` 到 `dist\`。

---

## 8. Installer | 八、安装包

**English**

```
"D:\Inno Setup 7\ISCC.exe" installer\clibtool2.iss
```

Output: `installer/output/CLib-Setup-v2.0.exe` (Chinese + English wizard, `.clib` file association, optional desktop icon).

Self-signing (no trusted CA): create a code-signing certificate in the current-user store, then:

```
signtool sign /sha1 <thumbprint> /fd SHA256 dist\*.exe dist\*.dll installer\output\CLib-Setup-v2.0.exe
```

**中文**

```
"D:\Inno Setup 7\ISCC.exe" installer\clibtool2.iss
```

产物：`installer/output/CLib-Setup-v2.0.exe`（中英双语安装向导、`.clib` 文件关联、可选桌面图标）。

自签名（非受信任根）：在 当前用户 证书库生成代码签名证书后：

```
signtool sign /sha1 <证书指纹> /fd SHA256 dist\*.exe dist\*.dll installer\output\CLib-Setup-v2.0.exe
```

---

## 9. Notes | 九、注意事项

**English**

- Windows x64 only
- `CLibTool.exe`, `CLibCtl.exe`, `CLibCore.dll` and `pdfium.dll` must live in the same directory
- Pointers returned by memory-reading functions must be released with the matching free function
- `.docx` preview extracts body text only; legacy `.doc` is not parsed (use Open with Default App)
- Third-party licenses: see `THIRD_PARTY_LICENSES.txt`

**中文**

- 仅支持 Windows x64
- `CLibTool.exe`、`CLibCtl.exe`、`CLibCore.dll`、`pdfium.dll` 必须在同一目录
- 内存读取返回的指针必须用对应释放函数归还
- `.docx` 仅预览正文文本；旧版 `.doc` 不解析（可用系统程序打开）
- 第三方许可详见 `THIRD_PARTY_LICENSES.txt`
