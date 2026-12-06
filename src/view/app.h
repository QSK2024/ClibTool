#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cstdint>

/* ---------------- language ---------------- */

enum Lang { LANG_ZH = 0, LANG_EN = 1 };
Lang DetectSystemLang();
bool LoadLangPref(Lang* out);
void SaveLangPref(Lang lang);

/* ---------------- localized strings ---------------- */

enum StrId {
    S_TITLE,
    S_TITLE_FILE_FMT,
    S_MENU_FILE, S_MENU_OPEN, S_MENU_EXTRACT, S_MENU_EXIT,
    S_MENU_VIEW, S_MENU_FIT, S_MENU_ACTUAL, S_MENU_ZOOMIN, S_MENU_ZOOMOUT,
    S_MENU_LANG, S_LANG_ZH, S_LANG_EN,
    S_MENU_ATTACH, S_MENU_ATTACH_OPEN, S_MENU_ATTACH_EXPORT,
    S_MENU_HELP, S_MENU_ABOUT,
    S_CAP_INFO, S_CAP_ATTACH_FMT, S_BTN_OPEN_EXT, S_BTN_EXPORT,
    S_TAB_PHOTO, S_TAB_PIN, S_TAB_ATTACH,
    S_ST_NONE, S_ST_ITEM_FMT, S_ST_ZOOM_FMT,
    S_WELCOME_INFO, S_WELCOME_PREVIEW,
    S_NO_INFO, S_NO_IMAGE_FMT,
    S_PDF_MISSING, S_PDF_FAIL_FMT, S_DOCX_FAIL, S_OTHER_FMT,
    S_ERR_OPEN_FMT, S_EXTRACT_OK_FMT, S_EXTRACT_FAIL_FMT,
    S_EXPORT_OK_FMT, S_EXPORT_FAIL_FMT,
    S_ABOUT_TITLE, S_ABOUT,
    S_OPEN_DLG_TITLE, S_OPEN_FILTER, S_EXTRACT_DLG_TITLE, S_EXPORT_DLG_TITLE,
    S_LANG_DLG_TITLE, S_LANG_DLG_TEXT,
    S_PDF_PREV, S_PDF_NEXT, S_PDF_PAGE_FMT,
    S_ERR_NO_CORE,
    S_STR_COUNT
};

const wchar_t* T(StrId id);
Lang GetLang();
void SetLang(Lang lang);

/* ---------------- app state ---------------- */

enum ViewMode { VM_NONE = 0, VM_PHOTO, VM_PIN, VM_ATTACH };

struct AttachItem {
    std::wstring nameW;
    std::string nameUtf8;
    uint64_t size = 0;
};

struct AppState {
    HINSTANCE inst = nullptr;
    HWND hMain = nullptr;
    HWND hInfoCap = nullptr;
    HWND hInfoEdit = nullptr;
    HWND hAttachCap = nullptr;
    HWND hAttachList = nullptr;
    HWND hBtnOpenExt = nullptr;
    HWND hBtnExport = nullptr;
    HWND hTabPhoto = nullptr;
    HWND hTabPin = nullptr;
    HWND hTabAttach = nullptr;
    HWND hPreview = nullptr;
    HWND hStatus = nullptr;

    void* arc = nullptr;
    std::wstring filePath;
    std::wstring infoText;
    Gdiplus::Bitmap* bmpReal = nullptr;
    Gdiplus::Bitmap* bmpPin = nullptr;
    Gdiplus::Bitmap* bmpAttach = nullptr;
    std::vector<AttachItem> attachments;
    int mode = VM_NONE;
    int attachSel = -1;
    bool attachIsImage = false;

    int dpi = 96;
    double scale = 1.0;
    HFONT fontUI = nullptr;
    HFONT fontUIBold = nullptr;
    HFONT fontSmall = nullptr;

    int leftW = 330;          /* logical 96-dpi units */
    int attachListH = 130;    /* logical */
    int splitterDrag = 0;
};

extern AppState g_app;

/* theme */
constexpr COLORREF CLR_BG      = RGB(246, 247, 249);
constexpr COLORREF CLR_PANEL   = RGB(255, 255, 255);
constexpr COLORREF CLR_TEXT    = RGB(33, 37, 41);
constexpr COLORREF CLR_GRAY    = RGB(118, 124, 130);
constexpr COLORREF CLR_ACCENT  = RGB(13, 125, 138);

/* logical (96-dpi) -> physical pixels */
inline int SL(int v) { return (int)(v * g_app.scale + 0.5); }

/* ---------------- main window api ---------------- */

void LayoutAll();
void UpdateStatusBar();
void OpenClibFile(const std::wstring& path);
void CloseClib();
void SetViewMode(int mode);
void RebuildMenu();
void RefreshUiTexts();
int  RunGui(HINSTANCE inst, const wchar_t* initialFile);

/* ---------------- helpers shared by modules ---------------- */

Gdiplus::Bitmap* DecodeImageFromMemory(const void* data, size_t size);
