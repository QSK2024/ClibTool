#include "app.h"

namespace {

const wchar_t* kZh[S_STR_COUNT] = {
    /* S_TITLE */              L"CLib 查看器 v2.0",
    /* S_TITLE_FILE_FMT */     L"CLib 查看器 v2.0 — %ls",
    /* S_MENU_FILE */          L"文件(&F)",
    /* S_MENU_OPEN */          L"打开(&O)...\tCtrl+O",
    /* S_MENU_EXTRACT */       L"解压全部(&E)...",
    /* S_MENU_EXIT */          L"退出(&X)",
    /* S_MENU_VIEW */          L"视图(&V)",
    /* S_MENU_FIT */           L"适应窗口(&F)",
    /* S_MENU_ACTUAL */        L"原始大小(&A)\tCtrl+0",
    /* S_MENU_ZOOMIN */        L"放大(&I)\tCtrl+=",
    /* S_MENU_ZOOMOUT */       L"缩小(&O)\tCtrl+-",
    /* S_MENU_LANG */          L"语言 / Language(&L)",
    /* S_LANG_ZH */            L"中文",
    /* S_LANG_EN */            L"English",
    /* S_MENU_ATTACH */        L"附件(&A)",
    /* S_MENU_ATTACH_OPEN */   L"用系统程序打开(&O)",
    /* S_MENU_ATTACH_EXPORT */ L"导出附件(&S)...",
    /* S_MENU_HELP */          L"帮助(&H)",
    /* S_MENU_ABOUT */         L"关于(&A)",
    /* S_CAP_INFO */           L"元件资料 · info.txt",
    /* S_CAP_ATTACH_FMT */     L"附件 (%d)",
    /* S_BTN_OPEN_EXT */       L"用系统程序打开",
    /* S_BTN_EXPORT */         L"导出...",
    /* S_TAB_PHOTO */          L"实物图",
    /* S_TAB_PIN */            L"引脚图",
    /* S_TAB_ATTACH */         L"附件",
    /* S_ST_NONE */            L"未打开文件",
    /* S_ST_ITEM_FMT */        L"%ls  ·  %ls",
    /* S_ST_ZOOM_FMT */        L"缩放 %d%%",
    /* S_WELCOME_INFO */
    L"欢迎使用 CLib 查看器 v2.0\r\n"
    L"\r\n"
    L"· 按 Ctrl+O 或点击「文件 → 打开」，选择 .clib 文件\r\n"
    L"· 也可以直接把 .clib 文件拖进窗口\r\n"
    L"· 左侧查看 info.txt 资料，右侧查看实物图 / 引脚图\r\n"
    L"· 包内可附带 PDF、Word、Markdown、图片等附件，\r\n"
    L"  点击左下角列表即可预览\r\n"
    L"\r\n"
    L"CLib 本质是 ZIP 压缩包，内含 info.txt、real.jpg、\r\n"
    L"pin.png 以及若干附件。",
    /* S_WELCOME_PREVIEW */
    L"将 .clib 文件拖到这里\r\n\r\n或按 Ctrl+O 打开",
    /* S_NO_INFO */            L"（该包内没有 info.txt）",
    /* S_NO_IMAGE_FMT */       L"包内没有 %ls 图片",
    /* S_PDF_MISSING */
    L"未找到 pdfium.dll，无法内置预览 PDF。\r\n\r\n"
    L"请将 pdfium.dll 放到程序目录后重新打开，\r\n"
    L"或点击左下角「用系统程序打开」。",
    /* S_PDF_FAIL_FMT */       L"PDF 打开失败（错误码 %d）。",
    /* S_DOCX_FAIL */          L"Word 文档解析失败，可尝试用系统程序打开。",
    /* S_OTHER_FMT */
    L"「%ls」\r\n大小：%ls\r\n\r\n"
    L"该类型文件暂不支持内置预览。\r\n"
    L"可点击左下角「用系统程序打开」，或「导出...」保存到磁盘。",
    /* S_ERR_OPEN_FMT */       L"无法打开文件：\r\n%ls\r\n\r\n%ls",
    /* S_EXTRACT_OK_FMT */     L"已解压 %d 个文件到：\r\n%ls",
    /* S_EXTRACT_FAIL_FMT */   L"解压失败：\r\n%ls",
    /* S_EXPORT_OK_FMT */      L"已导出到：\r\n%ls",
    /* S_EXPORT_FAIL_FMT */    L"导出失败，无法写入目标文件。",
    /* S_ABOUT_TITLE */        L"关于 CLib 查看器",
    /* S_ABOUT */
    L"CLib 查看器 v2.0\r\n"
    L"元器件资料与附件查看工具\r\n\r\n"
    L"© 2026 Old Orange INC\r\n"
    L"GitHub: github.com/QSK2024/ClibTool\r\n\r\n"
    L"PDF 渲染：PDFium (BSD-3-Clause)\r\n"
    L"压缩库：miniz (MIT)\r\n"
    L"界面：原生 Win32 + GDI+",
    /* S_OPEN_DLG_TITLE */     L"打开 CLib 文件",
    /* S_OPEN_FILTER */        L"CLib 文件 (*.clib)\0*.clib\0所有文件 (*.*)\0*.*\0",
    /* S_EXTRACT_DLG_TITLE */  L"选择解压位置",
    /* S_EXPORT_DLG_TITLE */   L"导出附件",
    /* S_LANG_DLG_TITLE */     L"选择语言 / Select Language",
    /* S_LANG_DLG_TEXT */      L"请选择界面语言\r\nPlease select your language:",
    /* S_PDF_PREV */           L"上一页",
    /* S_PDF_NEXT */           L"下一页",
    /* S_PDF_PAGE_FMT */       L"第 %d / %d 页",
    /* S_ERR_NO_CORE */
    L"无法加载 CLibCore.dll。\r\n请确认它与本程序位于同一目录。",
};

const wchar_t* kEn[S_STR_COUNT] = {
    L"CLib Viewer v2.0",
    L"CLib Viewer v2.0 — %ls",
    L"&File",
    L"&Open...\tCtrl+O",
    L"&Extract All...",
    L"E&xit",
    L"&View",
    L"&Fit to Window",
    L"&Actual Size\tCtrl+0",
    L"Zoom &In\tCtrl+=",
    L"Zoom &Out\tCtrl+-",
    L"&Language / 语言",
    L"中文 (Chinese)",
    L"English",
    L"&Attachments",
    L"&Open with Default App",
    L"&Save Attachment...",
    L"&Help",
    L"&About",
    L"Component Info · info.txt",
    L"Attachments (%d)",
    L"Open with Default App",
    L"Export...",
    L"Photo",
    L"Pinout",
    L"Attachment",
    L"No file opened",
    L"%ls  ·  %ls",
    L"Zoom %d%%",
    L"Welcome to CLib Viewer v2.0\r\n"
    L"\r\n"
    L"· Press Ctrl+O or use File → Open to pick a .clib file\r\n"
    L"· You can also drag & drop a .clib file into this window\r\n"
    L"· Left side shows info.txt; right side shows photo / pinout\r\n"
    L"· Packages may embed attachments such as PDF, Word,\r\n"
    L"  Markdown or images — click one in the list to preview\r\n"
    L"\r\n"
    L"CLib files are standard ZIP archives containing info.txt,\r\n"
    L"real.jpg, pin.png and optional attachments.",
    L"Drop a .clib file here\r\n\r\nor press Ctrl+O to open",
    L"(No info.txt in this package)",
    L"%ls is not in this package",
    L"pdfium.dll was not found, so PDF preview is unavailable.\r\n\r\n"
    L"Put pdfium.dll next to the program and reopen, or use\r\n"
    L"\"Open with Default App\" below.",
    L"Failed to open PDF (error code %d).",
    L"Failed to parse this Word document. Try opening it with the system app.",
    L"\"%ls\"\r\nSize: %ls\r\n\r\n"
    L"This file type has no built-in preview.\r\n"
    L"Use \"Open with Default App\" or \"Export...\" below.",
    L"Cannot open file:\r\n%ls\r\n\r\n%ls",
    L"Extracted %d file(s) to:\r\n%ls",
    L"Extraction failed:\r\n%ls",
    L"Saved to:\r\n%ls",
    L"Failed to write the destination file.",
    L"About CLib Viewer",
    L"CLib Viewer v2.0\r\n"
    L"Component resource & attachment viewer\r\n\r\n"
    L"© 2026 Old Orange INC\r\n"
    L"GitHub: github.com/QSK2024/ClibTool\r\n\r\n"
    L"PDF rendering: PDFium (BSD-3-Clause)\r\n"
    L"Compression: miniz (MIT)\r\n"
    L"UI: native Win32 + GDI+",
    L"Open CLib File",
    L"CLib Files (*.clib)\0*.clib\0All Files (*.*)\0*.*\0",
    L"Select Extract Destination",
    L"Save Attachment",
    L"Select Language / 选择语言",
    L"Please select your language\r\n请选择界面语言:",
    L"Previous",
    L"Next",
    L"Page %d of %d",
    L"Cannot load CLibCore.dll.\r\nPlease make sure it sits next to this program.",
};

Lang g_lang = LANG_ZH;

#define LANG_KEY L"Software\\QSK2024\\CLibTool"

} // namespace

const wchar_t* T(StrId id)
{
    if (id < 0 || id >= S_STR_COUNT) return L"";
    return (g_lang == LANG_ZH) ? kZh[id] : kEn[id];
}

Lang GetLang() { return g_lang; }

void SetLang(Lang lang)
{
    g_lang = (lang == LANG_EN) ? LANG_EN : LANG_ZH;
}

Lang DetectSystemLang()
{
    LANGID ui = GetUserDefaultUILanguage();
    return (PRIMARYLANGID(ui) == LANG_CHINESE) ? LANG_ZH : LANG_EN;
}

bool LoadLangPref(Lang* out)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, LANG_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    wchar_t val[16]{};
    DWORD size = sizeof(val) - sizeof(wchar_t);
    DWORD type = 0;
    LONG rc = RegQueryValueExW(key, L"Lang", nullptr, &type, (LPBYTE)val, &size);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || type != REG_SZ) return false;
    if (!_wcsicmp(val, L"zh")) { *out = LANG_ZH; return true; }
    if (!_wcsicmp(val, L"en")) { *out = LANG_EN; return true; }
    return false;
}

void SaveLangPref(Lang lang)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, LANG_KEY, 0, nullptr, 0, KEY_WRITE,
                        nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    const wchar_t* val = (lang == LANG_EN) ? L"en" : L"zh";
    RegSetValueExW(key, L"Lang", 0, REG_SZ, (const BYTE*)val,
                   (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}
