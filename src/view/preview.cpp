#include "app.h"
#include "preview.h"
#include "image_view.h"
#include "pdf_view.h"
#include "rich_text.h"
#include "resource.h"
#include "shared/strutil.h"

#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>

#define WM_APP_PDF_CHANGED (WM_APP + 31)

namespace {

constexpr wchar_t kClass[] = L"CLibPreviewHost";

struct PrevState {
    HWND hImage = nullptr;
    HWND hRich = nullptr;
    HWND hPdf = nullptr;
    HWND hPdfPrev = nullptr;
    HWND hPdfNext = nullptr;
    HWND hPdfLabel = nullptr;
    int mode = PM_WELCOME;
};

PrevState* St(HWND h)
{
    return reinterpret_cast<PrevState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
}

void ShowOnly(PrevState* st, HWND keep)
{
    HWND all[] = { st->hImage, st->hRich, st->hPdf };
    for (HWND w : all) {
        if (w) ShowWindow(w, (w == keep) ? SW_SHOW : SW_HIDE);
    }
    bool pdfTools = (keep == st->hPdf);
    if (st->hPdfPrev) ShowWindow(st->hPdfPrev, pdfTools ? SW_SHOW : SW_HIDE);
    if (st->hPdfNext) ShowWindow(st->hPdfNext, pdfTools ? SW_SHOW : SW_HIDE);
    if (st->hPdfLabel) ShowWindow(st->hPdfLabel, pdfTools ? SW_SHOW : SW_HIDE);
}

void LayoutHost(HWND h)
{
    PrevState* st = St(h);
    if (!st) return;
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right, hgt = rc.bottom;

    if (st->mode == PM_PDF) {
        int barH = SL(34);
        int btnW = SL(84), btnH = SL(26);
        int x = 0, y = (barH - btnH) / 2;
        if (st->hPdfPrev) MoveWindow(st->hPdfPrev, x, y, btnW, btnH, TRUE);
        x += btnW + SL(8);
        if (st->hPdfLabel) MoveWindow(st->hPdfLabel, x, 0, SL(110), barH, TRUE);
        x += SL(110) + SL(4);
        if (st->hPdfNext) MoveWindow(st->hPdfNext, x, y, btnW, btnH, TRUE);
        int top = barH + SL(4);
        if (st->hPdf) MoveWindow(st->hPdf, 0, top, w, hgt - top, TRUE);
    } else {
        if (st->hImage) MoveWindow(st->hImage, 0, 0, w, hgt, TRUE);
        if (st->hRich) MoveWindow(st->hRich, 0, 0, w, hgt, TRUE);
        if (st->hPdf) MoveWindow(st->hPdf, 0, 0, w, hgt, TRUE);
    }
}

void RefreshPdfLabel(HWND host)
{
    PrevState* st = St(host);
    if (!st || !st->hPdfLabel || !st->hPdf) return;
    wchar_t buf[96];
    swprintf(buf, 96, T(S_PDF_PAGE_FMT), PdfViewPage(st->hPdf) + 1,
             PdfViewPageCount(st->hPdf));
    SetWindowTextW(st->hPdfLabel, buf);
}

void OnLinkClicked(HWND host, const ENLINK* link)
{
    PrevState* st = St(host);
    if (!st || !st->hRich) return;

    CHARRANGE cr = link->chrg;
    SendMessageW(st->hRich, EM_EXSETSEL, 0, (LPARAM)&cr);
    wchar_t buf[2048]{};
    SendMessageW(st->hRich, EM_GETSELTEXT, 0, (LPARAM)buf);
    std::wstring url(buf);
    if (url.empty()) return;
    if (url.find(L"://") == std::wstring::npos && url.rfind(L"www.", 0) != 0)
        return;
    if (url.rfind(L"www.", 0) == 0) url = L"https://" + url;
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    PrevState* st = St(h);

    switch (msg) {
    case WM_NCCREATE:
        return TRUE;

    case WM_CREATE: {
        auto* s = new PrevState();
        s->hImage = ImageViewCreate(h);
        s->hRich = RichCreate(h);
        s->hPdf = PdfViewCreate(h);

        HFONT f = g_app.fontUI;
        s->hPdfPrev = CreateWindowExW(0, L"BUTTON", T(S_PDF_PREV),
                                      WS_CHILD | BS_PUSHBUTTON,
                                      0, 0, 0, 0, h, (HMENU)IDC_PDF_PREV, g_app.inst, nullptr);
        s->hPdfNext = CreateWindowExW(0, L"BUTTON", T(S_PDF_NEXT),
                                      WS_CHILD | BS_PUSHBUTTON,
                                      0, 0, 0, 0, h, (HMENU)IDC_PDF_NEXT, g_app.inst, nullptr);
        s->hPdfLabel = CreateWindowExW(0, L"STATIC", L"1 / 1",
                                       WS_CHILD | SS_CENTER | SS_CENTERIMAGE,
                                       0, 0, 0, 0, h, (HMENU)IDC_PDF_LABEL, g_app.inst, nullptr);
        for (HWND w : { s->hPdfPrev, s->hPdfNext, s->hPdfLabel })
            if (w) SendMessageW(w, WM_SETFONT, (WPARAM)f, TRUE);

        for (HWND w : { s->hImage, s->hRich, s->hPdf, s->hPdfPrev, s->hPdfNext, s->hPdfLabel })
            if (w) DragAcceptFiles(w, TRUE);

        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)s);
        ShowOnly(s, s->hRich);
        s->mode = PM_WELCOME;
        return 0;
    }

    case WM_NCDESTROY:
        delete st;
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        return 0;

    case WM_SIZE:
        LayoutHost(h);
        return 0;

    case WM_COMMAND:
        if (!st) break;
        switch (LOWORD(wp)) {
        case IDC_PDF_PREV:
            PdfViewGoto(st->hPdf, PdfViewPage(st->hPdf) - 1);
            RefreshPdfLabel(h);
            return 0;
        case IDC_PDF_NEXT:
            PdfViewGoto(st->hPdf, PdfViewPage(st->hPdf) + 1);
            RefreshPdfLabel(h);
            return 0;
        }
        break;

    case WM_SETTEXT: {
        /* canvas children do not need host repaint */
        return DefWindowProcW(h, msg, wp, lp);
    }

    case WM_APP_PDF_CHANGED:
        RefreshPdfLabel(h);
        return 0;

    case WM_NOTIFY: {
        auto* nm = (NMHDR*)lp;
        if (st && nm->hwndFrom == st->hRich && nm->code == EN_LINK) {
            auto* link = (ENLINK*)lp;
            if (link->msg == WM_LBUTTONUP) OnLinkClicked(h, link);
            return 0;
        }
        break;
    }

    case WM_DROPFILES:
        PostMessageW(g_app.hMain, WM_DROPFILES, wp, lp);
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, CLR_TEXT);
        static HBRUSH br = CreateSolidBrush(CLR_BG);
        return (LRESULT)br;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

void PreviewRegister(HINSTANCE inst)
{
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);
}

HWND PreviewCreate(HWND parent)
{
    return CreateWindowExW(0, kClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                           0, 0, 0, 0, parent, (HMENU)IDC_PREVIEW, g_app.inst, nullptr);
}

void PreviewShowWelcome()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    st->mode = PM_WELCOME;
    ShowOnly(st, st->hRich);
    LayoutHost(g_app.hPreview);
    RichSetPlain(st->hRich, T(S_WELCOME_PREVIEW), true);
    UpdateStatusBar();
}

void PreviewShowBitmap(Gdiplus::Bitmap* bmp)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    st->mode = PM_IMAGE;
    ShowOnly(st, st->hImage);
    LayoutHost(g_app.hPreview);
    ImageViewSet(st->hImage, bmp);
    UpdateStatusBar();
}

void PreviewShowText(const std::wstring& text)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    st->mode = PM_TEXT;
    ShowOnly(st, st->hRich);
    LayoutHost(g_app.hPreview);
    RichSetPlain(st->hRich, text, false);
    UpdateStatusBar();
}

void PreviewShowMarkdown(const std::wstring& md)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    st->mode = PM_TEXT;
    ShowOnly(st, st->hRich);
    LayoutHost(g_app.hPreview);
    RichSetMarkdown(st->hRich, md);
    UpdateStatusBar();
}

int PreviewOpenPdf(const std::vector<uint8_t>& bytes)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return 2;

    if (!PdfiumReady()) {
        st->mode = PM_TEXT;
        ShowOnly(st, st->hRich);
        LayoutHost(g_app.hPreview);
        RichSetPlain(st->hRich, T(S_PDF_MISSING), false);
        UpdateStatusBar();
        return 1;
    }

    int err = 0;
    int rc = PdfViewLoad(st->hPdf, bytes, &err);
    if (rc == 0) {
        st->mode = PM_PDF;
        ShowOnly(st, st->hPdf);
        LayoutHost(g_app.hPreview);
        RefreshPdfLabel(g_app.hPreview);
        UpdateStatusBar();
        return 0;
    }

    wchar_t msg[256];
    swprintf(msg, 256, T(S_PDF_FAIL_FMT), err);
    st->mode = PM_TEXT;
    ShowOnly(st, st->hRich);
    LayoutHost(g_app.hPreview);
    RichSetPlain(st->hRich, msg, false);
    UpdateStatusBar();
    return 2;
}

void PreviewFit()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    if (st->mode == PM_IMAGE) ImageViewFit(st->hImage);
    else if (st->mode == PM_PDF) PdfViewFit(st->hPdf);
}

void PreviewActual()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    if (st->mode == PM_IMAGE) ImageViewActual(st->hImage);
    else if (st->mode == PM_PDF) PdfViewActual(st->hPdf);
}

void PreviewZoomStep(int dir)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    if (st->mode == PM_IMAGE) ImageViewZoomStep(st->hImage, dir);
    else if (st->mode == PM_PDF) PdfViewZoomStep(st->hPdf, dir);
}

double PreviewZoom()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return 0.0;
    if (st->mode == PM_IMAGE) return ImageViewZoom(st->hImage);
    if (st->mode == PM_PDF) return PdfViewZoom(st->hPdf);
    return 0.0;
}

bool PreviewIsPdf()
{
    PrevState* st = St(g_app.hPreview);
    return st && st->mode == PM_PDF;
}

int PreviewPdfPage()
{
    PrevState* st = St(g_app.hPreview);
    return st ? PdfViewPage(st->hPdf) : 0;
}

int PreviewPdfPageCount()
{
    PrevState* st = St(g_app.hPreview);
    return st ? PdfViewPageCount(st->hPdf) : 0;
}

void PreviewPdfGoto(int page)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    PdfViewGoto(st->hPdf, page);
    RefreshPdfLabel(g_app.hPreview);
}

int PreviewMode()
{
    PrevState* st = St(g_app.hPreview);
    return st ? st->mode : PM_WELCOME;
}

bool PreviewForwardWheel(WPARAM wp, LPARAM lp)
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return false;
    if (st->mode == PM_IMAGE && st->hImage) {
        SendMessageW(st->hImage, WM_MOUSEWHEEL, wp, lp);
        return true;
    }
    if (st->mode == PM_PDF && st->hPdf) {
        SendMessageW(st->hPdf, WM_MOUSEWHEEL, wp, lp);
        return true;
    }
    return false;
}

void PreviewSetFocusCanvas()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    if (st->mode == PM_IMAGE) SetFocus(st->hImage);
    else if (st->mode == PM_PDF) SetFocus(st->hPdf);
    else if (st->mode == PM_TEXT) SetFocus(st->hRich);
}

void PreviewRefreshTexts()
{
    PrevState* st = St(g_app.hPreview);
    if (!st) return;
    if (st->hPdfPrev) SetWindowTextW(st->hPdfPrev, T(S_PDF_PREV));
    if (st->hPdfNext) SetWindowTextW(st->hPdfNext, T(S_PDF_NEXT));
    RefreshPdfLabel(g_app.hPreview);
    if (st->mode == PM_WELCOME) PreviewShowWelcome();
}
