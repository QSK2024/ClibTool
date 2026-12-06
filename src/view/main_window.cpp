#include "app.h"
#include "resource.h"
#include "image_view.h"
#include "pdf_view.h"
#include "rich_text.h"
#include "preview.h"
#include "docx_text.h"
#include "shared/clib_api.h"
#include "shared/strutil.h"

#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objidl.h>

#include <cstdio>
#include <algorithm>

AppState g_app;

Gdiplus::Bitmap* DecodeImageFromMemory(const void* data, size_t size)
{
    if (!data || size == 0) return nullptr;

    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hg) return nullptr;
    void* p = GlobalLock(hg);
    if (!p) { GlobalFree(hg); return nullptr; }
    memcpy(p, data, size);
    GlobalUnlock(hg);

    IStream* st = nullptr;
    if (FAILED(CreateStreamOnHGlobal(hg, TRUE, &st)) || !st) {
        GlobalFree(hg);
        return nullptr;
    }
    Gdiplus::Bitmap* src = Gdiplus::Bitmap::FromStream(st);
    st->Release();
    if (!src) return nullptr;

    Gdiplus::Bitmap* out = nullptr;
    if (src->GetLastStatus() == Gdiplus::Ok) {
        Gdiplus::Rect r(0, 0, (INT)src->GetWidth(), (INT)src->GetHeight());
        out = src->Clone(r, PixelFormat32bppPARGB);
    }
    delete src;
    return out;
}

namespace {

constexpr wchar_t kMainClass[] = L"CLibMainWnd";

enum AttachKind { AK_IMAGE, AK_PDF, AK_DOCX, AK_MARKDOWN, AK_TEXT, AK_OTHER };

HACCEL g_accel = nullptr;

HFONT MakeFont(int pt, int weight, const wchar_t* face)
{
    return CreateFontW(-MulDiv(pt, g_app.dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

void CreateFonts()
{
    g_app.fontUI = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
    g_app.fontUIBold = MakeFont(9, FW_BOLD, L"Microsoft YaHei UI");
    g_app.fontSmall = MakeFont(9, FW_NORMAL, L"Microsoft YaHei UI");
}

bool EqualsIgnoreCase(const std::string& a, const char* b)
{
    return _stricmp(a.c_str(), b) == 0;
}

bool IsBuiltinEntry(const std::string& name)
{
    return EqualsIgnoreCase(name, "info.txt") ||
           EqualsIgnoreCase(name, "real.jpg") ||
           EqualsIgnoreCase(name, "pin.png");
}

AttachKind KindOfName(const std::wstring& name)
{
    std::wstring ext = su::PathExtLower(name);
    static const wchar_t* images[] = { L".jpg", L".jpeg", L".png", L".bmp", L".gif", L".tif", L".tiff", L".ico" };
    static const wchar_t* texts[] = {
        L".txt", L".log", L".csv", L".tsv", L".json", L".xml", L".yml", L".yaml",
        L".ini", L".cfg", L".c", L".h", L".cpp", L".hpp", L".py", L".js", L".ts",
        L".html", L".htm", L".css", L".sh", L".bat", L".ps1", L".cmake", L".go", L".rs"
    };
    for (auto e : images) if (ext == e) return AK_IMAGE;
    if (ext == L".pdf") return AK_PDF;
    if (ext == L".docx" || ext == L".docm") return AK_DOCX;
    if (ext == L".md" || ext == L".markdown") return AK_MARKDOWN;
    for (auto e : texts) if (ext == e) return AK_TEXT;
    if (ext.empty()) return AK_TEXT;
    return AK_OTHER;
}

void UpdateTitle()
{
    wchar_t buf[260];
    if (g_app.filePath.empty()) {
        SetWindowTextW(g_app.hMain, T(S_TITLE));
    } else {
        swprintf(buf, 260, T(S_TITLE_FILE_FMT),
                 su::PathFileName(g_app.filePath));
        SetWindowTextW(g_app.hMain, buf);
    }
}

void UpdateAttachCaption()
{
    wchar_t buf[96];
    swprintf(buf, 96, T(S_CAP_ATTACH_FMT), (int)g_app.attachments.size());
    SetWindowTextW(g_app.hAttachCap, buf);
}

void EnableTabs()
{
    EnableWindow(g_app.hTabPhoto, g_app.bmpReal != nullptr);
    EnableWindow(g_app.hTabPin, g_app.bmpPin != nullptr);
    EnableWindow(g_app.hTabAttach, !g_app.attachments.empty());
    bool attOk = g_app.mode == VM_ATTACH &&
                 g_app.attachSel >= 0 &&
                 g_app.attachSel < (int)g_app.attachments.size();
    EnableWindow(g_app.hBtnOpenExt, attOk);
    EnableWindow(g_app.hBtnExport, attOk);
}

void RefreshUiTextsImpl()
{
    SetWindowTextW(g_app.hInfoCap, T(S_CAP_INFO));
    SetWindowTextW(g_app.hBtnOpenExt, T(S_BTN_OPEN_EXT));
    SetWindowTextW(g_app.hBtnExport, T(S_BTN_EXPORT));
    SetWindowTextW(g_app.hTabPhoto, T(S_TAB_PHOTO));
    SetWindowTextW(g_app.hTabPin, T(S_TAB_PIN));
    SetWindowTextW(g_app.hTabAttach, T(S_TAB_ATTACH));
    if (!g_app.arc) SetWindowTextW(g_app.hInfoEdit, T(S_WELCOME_INFO));
    UpdateAttachCaption();
    UpdateTitle();
    UpdateStatusBar();
}

int ReadEntryBytes(const std::string& nameUtf8, std::vector<uint8_t>& out)
{
    out.clear();
    if (!g_app.arc) return CLIB_ERR_ARGS;
    void* buf = nullptr;
    size_t sz = 0;
    int rc = clib.ReadEntryByName(g_app.arc, nameUtf8.c_str(), &buf, &sz);
    if (rc != CLIB_OK) return rc;
    out.assign((uint8_t*)buf, (uint8_t*)buf + sz);
    clib.FreeMem(buf);
    return CLIB_OK;
}

void ShowAttachmentPreview()
{
    delete g_app.bmpAttach;
    g_app.bmpAttach = nullptr;
    g_app.attachIsImage = false;

    int idx = g_app.attachSel;
    if (idx < 0 || idx >= (int)g_app.attachments.size()) {
        PreviewShowWelcome();
        return;
    }

    const AttachItem& item = g_app.attachments[idx];
    std::vector<uint8_t> bytes;
    if (ReadEntryBytes(item.nameUtf8, bytes) != CLIB_OK) {
        PreviewShowText(L"—");
        return;
    }

    switch (KindOfName(item.nameW)) {
    case AK_IMAGE: {
        g_app.bmpAttach = DecodeImageFromMemory(bytes.data(), bytes.size());
        if (g_app.bmpAttach) {
            g_app.attachIsImage = true;
            PreviewShowBitmap(g_app.bmpAttach);
        } else {
            PreviewShowText(L"无法解码该图片 / cannot decode this image");
        }
        break;
    }
    case AK_PDF:
        PreviewOpenPdf(bytes);
        break;
    case AK_DOCX: {
        std::wstring text;
        if (DocxExtractText(bytes, text))
            PreviewShowText(text);
        else
            PreviewShowText(T(S_DOCX_FAIL));
        break;
    }
    case AK_MARKDOWN: {
        std::wstring md = su::NormalizeNewlines(
            su::DecodeTextSmart(bytes.data(), bytes.size()));
        PreviewShowMarkdown(md);
        break;
    }
    case AK_TEXT: {
        std::wstring text = su::NormalizeNewlines(
            su::DecodeTextSmart(bytes.data(), bytes.size()));
        if (text.empty()) text = L"(empty)";
        PreviewShowText(text);
        break;
    }
    default: {
        wchar_t buf[512];
        swprintf(buf, 512, T(S_OTHER_FMT), item.nameW.c_str(),
                 su::FormatSize(item.size).c_str());
        PreviewShowText(buf);
        break;
    }
    }
    UpdateStatusBar();
}

int CurrentAttachmentIndex()
{
    return (g_app.mode == VM_ATTACH) ? g_app.attachSel : -1;
}

bool SelectedAttachmentBytes(std::vector<uint8_t>& bytes, AttachItem* item)
{
    int idx = CurrentAttachmentIndex();
    if (idx < 0 || idx >= (int)g_app.attachments.size()) return false;
    if (ReadEntryBytes(g_app.attachments[idx].nameUtf8, bytes) != CLIB_OK) return false;
    if (item) *item = g_app.attachments[idx];
    return true;
}

void DoOpenDialog()
{
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hMain;
    ofn.lpstrFilter = T(S_OPEN_FILTER);
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrTitle = T(S_OPEN_DLG_TITLE);
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) OpenClibFile(file);
}

void DoExtractAll()
{
    if (!g_app.arc) return;
    BROWSEINFOW bi{};
    bi.hwndOwner = g_app.hMain;
    bi.lpszTitle = T(S_EXTRACT_DLG_TITLE);
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (!idl) return;
    wchar_t dir[MAX_PATH]{};
    bool got = SHGetPathFromIDListW(idl, dir);
    CoTaskMemFree(idl);
    if (!got) return;

    wchar_t err[512] = L"";
    int n = clib.EntryCount(g_app.arc);
    int rc = clib.ExtractAllW(g_app.filePath.c_str(), dir, err, 512);
    wchar_t msg[1024];
    if (rc == CLIB_OK) {
        swprintf(msg, 1024, T(S_EXTRACT_OK_FMT), n, dir);
        MessageBoxW(g_app.hMain, msg, T(S_TITLE), MB_OK | MB_ICONINFORMATION);
    } else {
        swprintf(msg, 1024, T(S_EXTRACT_FAIL_FMT), err);
        MessageBoxW(g_app.hMain, msg, T(S_TITLE), MB_OK | MB_ICONERROR);
    }
}

void DoExportAttachment()
{
    std::vector<uint8_t> bytes;
    AttachItem item;
    if (!SelectedAttachmentBytes(bytes, &item)) return;

    wchar_t file[MAX_PATH * 2]{};
    wcsncpy(file, item.nameW.c_str(), MAX_PATH * 2 - 1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hMain;
    ofn.lpstrFilter = L"*.*\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrTitle = T(S_EXPORT_DLG_TITLE);
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY;
    if (!GetSaveFileNameW(&ofn)) return;

    bool ok = su::WriteWholeFileW(file, bytes.data(), bytes.size());
    wchar_t msg[1024];
    if (ok) {
        swprintf(msg, 1024, T(S_EXPORT_OK_FMT), file);
        MessageBoxW(g_app.hMain, msg, T(S_TITLE), MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(g_app.hMain, T(S_EXPORT_FAIL_FMT), T(S_TITLE), MB_OK | MB_ICONERROR);
    }
}

std::wstring SanitizeFileName(const std::wstring& name)
{
    std::wstring out = name;
    for (auto& c : out) {
        if (c == L'<' || c == L'>' || c == L':' || c == L'"' || c == L'/' ||
            c == L'\\' || c == L'|' || c == L'?' || c == L'*')
            c = L'_';
    }
    if (out.empty()) out = L"attachment";
    return out;
}

void DoOpenExternal()
{
    std::vector<uint8_t> bytes;
    AttachItem item;
    if (!SelectedAttachmentBytes(bytes, &item)) return;

    wchar_t tmp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"CLibTool\\" +
                       SanitizeFileName(su::PathFileNameStr(g_app.filePath));
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);

    std::wstring full = dir + L"\\" + SanitizeFileName(item.nameW);
    if (!su::WriteWholeFileW(full.c_str(), bytes.data(), bytes.size())) {
        MessageBoxW(g_app.hMain, T(S_EXPORT_FAIL_FMT), T(S_TITLE), MB_OK | MB_ICONERROR);
        return;
    }
    ShellExecuteW(g_app.hMain, L"open", full.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
}

void DoAbout()
{
    MessageBoxW(g_app.hMain, T(S_ABOUT), T(S_ABOUT_TITLE), MB_OK | MB_ICONINFORMATION);
}

void SwitchLanguage(Lang target)
{
    if (GetLang() == target) return;
    SetLang(target);
    SaveLangPref(target);
    RebuildMenu();
    RefreshUiTextsImpl();
    PreviewRefreshTexts();
    UpdateStatusBar();
}

LRESULT CALLBACK ChildSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                               UINT_PTR, DWORD_PTR)
{
    if (msg == WM_MOUSEWHEEL) {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT pr;
        if (g_app.hPreview && GetWindowRect(g_app.hPreview, &pr) && PtInRect(&pr, pt)) {
            if (PreviewForwardWheel(wp, lp)) return 0;
        }
    }
    if (msg == WM_DROPFILES) {
        PostMessageW(g_app.hMain, WM_DROPFILES, wp, lp);
        return 0;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

bool InSplitterZone(int x)
{
    HDC dc = GetDC(g_app.hMain);
    ReleaseDC(g_app.hMain, dc);
    int leftPx = SL(g_app.leftW);
    int gap = SL(6);
    return x >= leftPx - SL(3) && x <= leftPx + gap + SL(3);
}

} // namespace

/* ------------------------ public API ------------------------ */

void UpdateStatusBar()
{
    if (!g_app.hStatus) return;

    wchar_t p0[300] = L"";
    wchar_t p1[400] = L"";
    wchar_t p2[100] = L"";

    if (g_app.filePath.empty()) {
        wcsncpy(p0, T(S_ST_NONE), 299);
    } else {
        wcsncpy(p0, su::PathFileName(g_app.filePath), 299);
    }

    if (g_app.arc) {
        if (g_app.mode == VM_PHOTO && g_app.bmpReal) {
            swprintf(p1, 400, L"real.jpg  ·  %d × %d",
                     (int)g_app.bmpReal->GetWidth(), (int)g_app.bmpReal->GetHeight());
        } else if (g_app.mode == VM_PIN && g_app.bmpPin) {
            swprintf(p1, 400, L"pin.png  ·  %d × %d",
                     (int)g_app.bmpPin->GetWidth(), (int)g_app.bmpPin->GetHeight());
        } else if (g_app.mode == VM_ATTACH &&
                   g_app.attachSel >= 0 && g_app.attachSel < (int)g_app.attachments.size()) {
            const AttachItem& it = g_app.attachments[g_app.attachSel];
            swprintf(p1, 400, T(S_ST_ITEM_FMT), it.nameW.c_str(),
                     su::FormatSize(it.size).c_str());
        }
    }

    double zoom = PreviewZoom();
    if (zoom > 0)
        swprintf(p2, 100, T(S_ST_ZOOM_FMT), (int)(zoom * 100.0 + 0.5));

    SendMessageW(g_app.hStatus, SB_SETTEXTW, 0, (LPARAM)p0);
    SendMessageW(g_app.hStatus, SB_SETTEXTW, 1, (LPARAM)p1);
    SendMessageW(g_app.hStatus, SB_SETTEXTW, 2, (LPARAM)p2);
}

void LayoutAll()
{
    if (!g_app.hMain) return;
    RECT rc;
    GetClientRect(g_app.hMain, &rc);
    if (rc.right <= 0) return;

    SendMessageW(g_app.hStatus, WM_SIZE, 0, 0);
    RECT sr{};
    GetWindowRect(g_app.hStatus, &sr);
    MapWindowPoints(HWND_DESKTOP, g_app.hMain, (POINT*)&sr, 2);
    int statusH = sr.bottom - sr.top;

    int M = SL(10), capH = SL(18), gap = SL(6), tabH = SL(30);
    int top = M;
    int bottom = rc.bottom - statusH - M;

    int leftPx = SL(g_app.leftW);
    int minLeft = SL(215), maxLeft = std::max(minLeft, (int)rc.right - SL(330));
    if (leftPx < minLeft) leftPx = minLeft;
    if (leftPx > maxLeft) leftPx = maxLeft;
    g_app.leftW = (int)(leftPx / g_app.scale + 0.5);

    MoveWindow(g_app.hInfoCap, M, top, leftPx - M, capH, TRUE);
    int infoTop = top + capH + SL(2);

    int attachListH = SL(g_app.attachListH);
    int btnH = SL(26);
    int attachBlock = attachListH + capH + SL(2) + SL(6) + btnH;
    int infoH = (bottom - infoTop) - attachBlock - gap;
    int minInfoH = SL(70);
    if (infoH < minInfoH) infoH = minInfoH;

    MoveWindow(g_app.hInfoEdit, M, infoTop, leftPx - M, infoH, TRUE);
    int attachCapTop = infoTop + infoH + gap;
    MoveWindow(g_app.hAttachCap, M, attachCapTop, leftPx - M, capH, TRUE);
    int listTop = attachCapTop + capH + SL(2);
    MoveWindow(g_app.hAttachList, M, listTop, leftPx - M, attachListH, TRUE);
    int btnTop = listTop + attachListH + SL(6);
    int bw = (leftPx - M - gap) / 2;
    MoveWindow(g_app.hBtnOpenExt, M, btnTop, bw, btnH, TRUE);
    MoveWindow(g_app.hBtnExport, M + bw + gap, btnTop, leftPx - M - bw - gap, btnH, TRUE);

    int rx = leftPx + gap;
    int rw = rc.right - rx - M;
    MoveWindow(g_app.hTabPhoto, rx, top, SL(88), tabH, TRUE);
    MoveWindow(g_app.hTabPin, rx + SL(92), top, SL(88), tabH, TRUE);
    MoveWindow(g_app.hTabAttach, rx + SL(184), top, SL(88), tabH, TRUE);
    int pvTop = top + tabH + gap;
    MoveWindow(g_app.hPreview, rx, pvTop, rw, bottom - pvTop, TRUE);

    int parts[3] = { SL(260), SL(590), -1 };
    SendMessageW(g_app.hStatus, SB_SETPARTS, 3, (LPARAM)parts);

    UpdateStatusBar();
}

void CloseClib()
{
    if (g_app.arc) {
        clib.Close(g_app.arc);
        g_app.arc = nullptr;
    }
    delete g_app.bmpReal;
    g_app.bmpReal = nullptr;
    delete g_app.bmpPin;
    g_app.bmpPin = nullptr;
    delete g_app.bmpAttach;
    g_app.bmpAttach = nullptr;
    g_app.attachments.clear();
    g_app.attachSel = -1;
    g_app.attachIsImage = false;
    g_app.filePath.clear();
    g_app.mode = VM_NONE;

    if (g_app.hAttachList) SendMessageW(g_app.hAttachList, LB_RESETCONTENT, 0, 0);
    if (g_app.hInfoEdit) SetWindowTextW(g_app.hInfoEdit, L"");
    UpdateTitle();
    UpdateAttachCaption();
    EnableTabs();
    SendMessageW(g_app.hTabPhoto, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(g_app.hTabPin, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(g_app.hTabAttach, BM_SETCHECK, BST_UNCHECKED, 0);
}

void SetViewMode(int mode)
{
    if (mode == VM_PHOTO && !g_app.bmpReal) mode = VM_NONE;
    if (mode == VM_PIN && !g_app.bmpPin) mode = VM_NONE;
    if (mode == VM_ATTACH && g_app.attachments.empty()) mode = VM_NONE;

    g_app.mode = mode;
    SendMessageW(g_app.hTabPhoto, BM_SETCHECK,
                 mode == VM_PHOTO ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hTabPin, BM_SETCHECK,
                 mode == VM_PIN ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hTabAttach, BM_SETCHECK,
                 mode == VM_ATTACH ? BST_CHECKED : BST_UNCHECKED, 0);

    if (mode == VM_PHOTO) {
        PreviewShowBitmap(g_app.bmpReal);
    } else if (mode == VM_PIN) {
        PreviewShowBitmap(g_app.bmpPin);
    } else if (mode == VM_ATTACH) {
        ShowAttachmentPreview();
    } else {
        PreviewShowWelcome();
    }
    EnableTabs();
    UpdateStatusBar();
}

void OpenClibFile(const std::wstring& path)
{
    std::wstring dllErr;
    if (!clib.Load(&dllErr)) {
        MessageBoxW(g_app.hMain, T(S_ERR_NO_CORE), T(S_TITLE), MB_OK | MB_ICONERROR);
        return;
    }

    CloseClib();

    void* arc = nullptr;
    int rc = clib.OpenW(path.c_str(), &arc);
    if (rc != CLIB_OK) {
        wchar_t msg[1024];
        swprintf(msg, 1024, T(S_ERR_OPEN_FMT), path.c_str(),
                 L"文件损坏或不是有效的 clib 包 / corrupt or invalid clib file");
        MessageBoxW(g_app.hMain, msg, T(S_TITLE), MB_OK | MB_ICONERROR);
        SetViewMode(VM_NONE);
        SetWindowTextW(g_app.hInfoEdit, T(S_WELCOME_INFO));
        return;
    }
    g_app.arc = arc;
    g_app.filePath = path;

    int n = clib.EntryCount(arc);
    for (int i = 0; i < n; i++) {
        char name[512] = "";
        uint64_t size = 0;
        if (clib.EntryInfo(arc, i, name, 512, &size) != CLIB_OK) continue;
        if (IsBuiltinEntry(name)) continue;
        AttachItem item;
        item.nameUtf8 = name;
        item.nameW = su::Utf8ToWide(name);
        item.size = size;
        g_app.attachments.push_back(std::move(item));
    }

    for (auto& it : g_app.attachments) {
        std::wstring line = it.nameW + L"    (" + su::FormatSize(it.size) + L")";
        SendMessageW(g_app.hAttachList, LB_ADDSTRING, 0, (LPARAM)line.c_str());
    }
    UpdateAttachCaption();

    std::vector<uint8_t> bytes;
    if (ReadEntryBytes("info.txt", bytes) == CLIB_OK) {
        g_app.infoText = su::NormalizeNewlines(
            su::DecodeTextSmart(bytes.data(), bytes.size()));
        SetWindowTextW(g_app.hInfoEdit, g_app.infoText.c_str());
    } else {
        SetWindowTextW(g_app.hInfoEdit, T(S_NO_INFO));
    }

    bytes.clear();
    if (ReadEntryBytes("real.jpg", bytes) == CLIB_OK)
        g_app.bmpReal = DecodeImageFromMemory(bytes.data(), bytes.size());
    bytes.clear();
    if (ReadEntryBytes("pin.png", bytes) == CLIB_OK)
        g_app.bmpPin = DecodeImageFromMemory(bytes.data(), bytes.size());

    UpdateTitle();
    EnableTabs();

    if (g_app.bmpReal) {
        SetViewMode(VM_PHOTO);
    } else if (g_app.bmpPin) {
        SetViewMode(VM_PIN);
    } else if (!g_app.attachments.empty()) {
        g_app.attachSel = 0;
        SendMessageW(g_app.hAttachList, LB_SETCURSEL, 0, 0);
        SetViewMode(VM_ATTACH);
    } else {
        SetViewMode(VM_NONE);
        SetWindowTextW(g_app.hInfoEdit, g_app.infoText.c_str());
    }
    UpdateStatusBar();
}

void RebuildMenu()
{
    HMENU m = CreateMenu();

    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_OPEN, T(S_MENU_OPEN));
    AppendMenuW(file, MF_STRING, IDM_EXTRACT, T(S_MENU_EXTRACT));
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_EXIT, T(S_MENU_EXIT));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)file, T(S_MENU_FILE));

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_FIT, T(S_MENU_FIT));
    AppendMenuW(view, MF_STRING, IDM_ACTUAL, T(S_MENU_ACTUAL));
    AppendMenuW(view, MF_STRING, IDM_ZOOM_IN, T(S_MENU_ZOOMIN));
    AppendMenuW(view, MF_STRING, IDM_ZOOM_OUT, T(S_MENU_ZOOMOUT));
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    HMENU langMenu = CreatePopupMenu();
    AppendMenuW(langMenu, MF_STRING, IDM_LANG_ZH, T(S_LANG_ZH));
    AppendMenuW(langMenu, MF_STRING, IDM_LANG_EN, T(S_LANG_EN));
    CheckMenuRadioItem(langMenu, IDM_LANG_ZH, IDM_LANG_EN,
                       GetLang() == LANG_ZH ? IDM_LANG_ZH : IDM_LANG_EN,
                       MF_BYCOMMAND);
    AppendMenuW(view, MF_POPUP, (UINT_PTR)langMenu, T(S_MENU_LANG));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)view, T(S_MENU_VIEW));

    HMENU att = CreatePopupMenu();
    AppendMenuW(att, MF_STRING, IDM_ATT_OPEN, T(S_MENU_ATTACH_OPEN));
    AppendMenuW(att, MF_STRING, IDM_ATT_EXPORT, T(S_MENU_ATTACH_EXPORT));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)att, T(S_MENU_ATTACH));

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_ABOUT, T(S_MENU_ABOUT));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)help, T(S_MENU_HELP));

    SetMenu(g_app.hMain, m);
    DrawMenuBar(g_app.hMain);
}

void RefreshUiTexts()
{
    RebuildMenu();
    RefreshUiTextsImpl();
    PreviewRefreshTexts();
}

/* ------------------------ window proc ------------------------ */

namespace {

void CreateChildren(HWND h)
{
    HINSTANCE inst = g_app.inst;
    HFONT ui = g_app.fontUI, bold = g_app.fontUIBold;

    g_app.hInfoCap = CreateWindowExW(0, L"STATIC", T(S_CAP_INFO),
        WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, h, (HMENU)IDC_INFO_CAP, inst, nullptr);

    g_app.hInfoEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", T(S_WELCOME_INFO),
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP |
        ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_NOHIDESEL,
        0, 0, 0, 0, h, (HMENU)IDC_INFO_EDIT, inst, nullptr);

    g_app.hAttachCap = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, h, (HMENU)IDC_ATTACH_CAP, inst, nullptr);

    g_app.hAttachList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 0, 0, h, (HMENU)IDC_ATTACH_LIST, inst, nullptr);

    g_app.hBtnOpenExt = CreateWindowExW(0, L"BUTTON", T(S_BTN_OPEN_EXT),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0, h, (HMENU)IDC_BTN_OPEN_EXT, inst, nullptr);
    g_app.hBtnExport = CreateWindowExW(0, L"BUTTON", T(S_BTN_EXPORT),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0, h, (HMENU)IDC_BTN_EXPORT, inst, nullptr);

    auto tabStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE;
    g_app.hTabPhoto = CreateWindowExW(0, L"BUTTON", T(S_TAB_PHOTO), tabStyle,
        0, 0, 0, 0, h, (HMENU)IDC_TAB_PHOTO, inst, nullptr);
    g_app.hTabPin = CreateWindowExW(0, L"BUTTON", T(S_TAB_PIN), tabStyle,
        0, 0, 0, 0, h, (HMENU)IDC_TAB_PIN, inst, nullptr);
    g_app.hTabAttach = CreateWindowExW(0, L"BUTTON", T(S_TAB_ATTACH), tabStyle,
        0, 0, 0, 0, h, (HMENU)IDC_TAB_ATTACH, inst, nullptr);

    g_app.hPreview = PreviewCreate(h);

    g_app.hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"",
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, h, (HMENU)IDC_STATUS, inst, nullptr);

    for (HWND w : { g_app.hInfoCap, g_app.hAttachCap })
        SendMessageW(w, WM_SETFONT, (WPARAM)bold, TRUE);
    for (HWND w : { g_app.hInfoEdit, g_app.hAttachList, g_app.hBtnOpenExt,
                    g_app.hBtnExport, g_app.hTabPhoto, g_app.hTabPin,
                    g_app.hTabAttach, g_app.hStatus })
        SendMessageW(w, WM_SETFONT, (WPARAM)ui, TRUE);

    SetWindowSubclass(g_app.hInfoEdit, ChildSubclass, 1, 0);
    SetWindowSubclass(g_app.hAttachList, ChildSubclass, 2, 0);

    DragAcceptFiles(h, TRUE);
    DragAcceptFiles(g_app.hInfoEdit, TRUE);
    DragAcceptFiles(g_app.hAttachList, TRUE);
    DragAcceptFiles(g_app.hPreview, TRUE);

    EnableTabs();
    PreviewShowWelcome();
    UpdateAttachCaption();
}

LRESULT CALLBACK MainWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_app.hMain = h;
        CreateChildren(h);
        RebuildMenu();
        return 0;

    case WM_SIZE:
        LayoutAll();
        return 0;

    case WM_ERASEBKGND: {
        HDC dc = (HDC)wp;
        RECT rc;
        GetClientRect(h, &rc);
        static HBRUSH br = CreateSolidBrush(CLR_BG);
        FillRect(dc, &rc, br);
        return 1;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, CLR_TEXT);
        static HBRUSH br = CreateSolidBrush(CLR_BG);
        return (LRESULT)br;
    }

    case WM_GETMINMAXINFO: {
        auto* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = SL(780);
        mmi->ptMinTrackSize.y = SL(520);
        return 0;
    }

    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;
        UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; i++) {
            wchar_t path[MAX_PATH * 2]{};
            if (DragQueryFileW(drop, i, path, MAX_PATH * 2)) {
                std::wstring ext = su::PathExtLower(path);
                if (ext == L".clib") {
                    OpenClibFile(path);
                    break;
                }
            }
        }
        DragFinish(drop);
        return 0;
    }

    case WM_INITMENUPOPUP: {
        HMENU menu = (HMENU)wp;
        bool loaded = g_app.arc != nullptr;
        EnableMenuItem(menu, IDM_EXTRACT, loaded ? MF_ENABLED : MF_GRAYED);
        int pm = PreviewMode();
        bool zoomable = (pm == PM_IMAGE || pm == PM_PDF);
        for (UINT id : { (UINT)IDM_FIT, (UINT)IDM_ACTUAL, (UINT)IDM_ZOOM_IN, (UINT)IDM_ZOOM_OUT })
            EnableMenuItem(menu, id, zoomable ? MF_ENABLED : MF_GRAYED);
        bool attOk = CurrentAttachmentIndex() >= 0;
        for (UINT id : { (UINT)IDM_ATT_OPEN, (UINT)IDM_ATT_EXPORT })
            EnableMenuItem(menu, id, attOk ? MF_ENABLED : MF_GRAYED);
        return 0;
    }

    case WM_COMMAND: {
        UINT id = LOWORD(wp);
        switch (id) {
        case IDM_OPEN: DoOpenDialog(); return 0;
        case IDM_EXTRACT: DoExtractAll(); return 0;
        case IDM_EXIT: PostMessageW(h, WM_CLOSE, 0, 0); return 0;
        case IDM_FIT: PreviewFit(); return 0;
        case IDM_ACTUAL: PreviewActual(); return 0;
        case IDM_ZOOM_IN: PreviewZoomStep(+1); return 0;
        case IDM_ZOOM_OUT: PreviewZoomStep(-1); return 0;
        case IDM_LANG_ZH: SwitchLanguage(LANG_ZH); return 0;
        case IDM_LANG_EN: SwitchLanguage(LANG_EN); return 0;
        case IDM_ATT_OPEN:
        case IDC_BTN_OPEN_EXT: DoOpenExternal(); return 0;
        case IDM_ATT_EXPORT:
        case IDC_BTN_EXPORT: DoExportAttachment(); return 0;
        case IDM_ABOUT: DoAbout(); return 0;
        case IDC_TAB_PHOTO:
            SetViewMode(VM_PHOTO);
            PreviewSetFocusCanvas();
            return 0;
        case IDC_TAB_PIN:
            SetViewMode(VM_PIN);
            PreviewSetFocusCanvas();
            return 0;
        case IDC_TAB_ATTACH:
            if (g_app.attachSel < 0 && !g_app.attachments.empty()) {
                g_app.attachSel = 0;
                SendMessageW(g_app.hAttachList, LB_SETCURSEL, 0, 0);
            }
            SetViewMode(VM_ATTACH);
            PreviewSetFocusCanvas();
            return 0;
        case IDC_ATTACH_LIST:
            if (HIWORD(wp) == LBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_app.hAttachList, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (int)g_app.attachments.size()) {
                    g_app.attachSel = sel;
                    if (g_app.mode == VM_ATTACH) {
                        ShowAttachmentPreview();
                        EnableTabs();
                        UpdateStatusBar();
                    } else {
                        SetViewMode(VM_ATTACH);
                    }
                }
            }
            return 0;
        }
        break;
    }

    case WM_NOTIFY: {
        break;
    }

    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp);
        if (g_app.arc && InSplitterZone(x)) {
            g_app.splitterDrag = 1;
            SetCapture(h);
            return 0;
        }
        break;
    }

    case WM_MOUSEMOVE:
        if (g_app.splitterDrag) {
            int x = GET_X_LPARAM(lp);
            double logical = x / g_app.scale;
            if (logical < 215) logical = 215;
            RECT rc;
            GetClientRect(h, &rc);
            double maxL = rc.right / g_app.scale - 330;
            if (maxL < 215) maxL = 215;
            if (logical > maxL) logical = maxL;
            g_app.leftW = (int)logical;
            LayoutAll();
            return 0;
        }
        break;

    case WM_LBUTTONUP:
        if (g_app.splitterDrag) {
            g_app.splitterDrag = 0;
            ReleaseCapture();
            return 0;
        }
        break;

    case WM_SETCURSOR: {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        if (LOWORD(lp) == HTCLIENT && InSplitterZone(pt.x)) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
            return TRUE;
        }
        break;
    }

    case WM_CLOSE:
        CloseClib();
        DestroyWindow(h);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

int RunGui(HINSTANCE inst, const wchar_t* initialFile)
{
    g_app.inst = inst;

    HDC dc = GetDC(nullptr);
    g_app.dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    if (g_app.dpi <= 0) g_app.dpi = 96;
    g_app.scale = g_app.dpi / 96.0;
    g_app.leftW = 335;
    g_app.attachListH = 132;

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    CreateFonts();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kMainClass;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(101));
    wc.hIconSm = wc.hIcon;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&wc);

    ImageViewRegister(inst);
    PdfViewRegister(inst);
    PreviewRegister(inst);

    HWND hwnd = CreateWindowExW(0, kMainClass, T(S_TITLE),
                                WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, SL(1100), SL(720),
                                nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;

    RECT rc;
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(hwnd, nullptr, (sx - w) / 2, (sy - hgt) / 2, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    if (initialFile && *initialFile) OpenClibFile(initialFile);

    ACCEL accels[] = {
        { FVIRTKEY | FCONTROL, 'O', IDM_OPEN },
        { FVIRTKEY, 'F', IDM_FIT },
        { FVIRTKEY | FCONTROL, '0', IDM_ACTUAL },
        { FVIRTKEY | FCONTROL, VK_OEM_PLUS, IDM_ZOOM_IN },
        { FVIRTKEY | FCONTROL, VK_OEM_MINUS, IDM_ZOOM_OUT },
    };
    g_accel = CreateAcceleratorTableW(accels, 5);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!TranslateAcceleratorW(hwnd, g_accel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g_accel) DestroyAcceleratorTable(g_accel);
    return (int)msg.wParam;
}
