#include "app.h"
#include "zoom.h"
#include "pdf_view.h"
#include "../../third_party/pdfium/include/fpdfview.h"

#include <windowsx.h>

#include <cmath>
#include <cstring>
#include <algorithm>

/* Posted to the preview host when page/pagecount/zoom changes. */
#define WM_APP_PDF_CHANGED (WM_APP + 31)

namespace {

constexpr wchar_t kClass[] = L"CLibPdfView";

struct PdfApi {
    HMODULE dll = nullptr;
    bool tried = false;
    bool ok = false;

    decltype(&FPDF_InitLibrary)      Init = nullptr;
    decltype(&FPDF_DestroyLibrary)   Destroy = nullptr;
    decltype(&FPDF_LoadMemDocument64) LoadMemDoc64 = nullptr;
    decltype(&FPDF_GetLastError)     GetLastErrorFn = nullptr;
    decltype(&FPDF_CloseDocument)    CloseDoc = nullptr;
    decltype(&FPDF_GetPageCount)     GetPageCount = nullptr;
    decltype(&FPDF_LoadPage)         LoadPage = nullptr;
    decltype(&FPDF_ClosePage)        ClosePage = nullptr;
    decltype(&FPDF_GetPageWidthF)    GetPageWidthF = nullptr;
    decltype(&FPDF_GetPageHeightF)   GetPageHeightF = nullptr;
    decltype(&FPDFBitmap_CreateEx)   BitmapCreateEx = nullptr;
    decltype(&FPDFBitmap_Destroy)    BitmapDestroy = nullptr;
    decltype(&FPDF_RenderPageBitmap) RenderPage = nullptr;
};

PdfApi g_pdf;

bool LoadPdfium()
{
    if (g_pdf.tried) return g_pdf.ok;
    g_pdf.tried = true;

    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    size_t sep = dir.find_last_of(L"\\/");
    if (sep != std::wstring::npos) dir.resize(sep + 1);

    HMODULE mod = LoadLibraryW((dir + L"pdfium.dll").c_str());
    if (!mod) mod = LoadLibraryW(L"pdfium.dll");
    if (!mod) return false;

    g_pdf.Init           = (decltype(g_pdf.Init))GetProcAddress(mod, "FPDF_InitLibrary");
    g_pdf.Destroy        = (decltype(g_pdf.Destroy))GetProcAddress(mod, "FPDF_DestroyLibrary");
    g_pdf.LoadMemDoc64   = (decltype(g_pdf.LoadMemDoc64))GetProcAddress(mod, "FPDF_LoadMemDocument64");
    g_pdf.GetLastErrorFn = (decltype(g_pdf.GetLastErrorFn))GetProcAddress(mod, "FPDF_GetLastError");
    g_pdf.CloseDoc       = (decltype(g_pdf.CloseDoc))GetProcAddress(mod, "FPDF_CloseDocument");
    g_pdf.GetPageCount   = (decltype(g_pdf.GetPageCount))GetProcAddress(mod, "FPDF_GetPageCount");
    g_pdf.LoadPage       = (decltype(g_pdf.LoadPage))GetProcAddress(mod, "FPDF_LoadPage");
    g_pdf.ClosePage      = (decltype(g_pdf.ClosePage))GetProcAddress(mod, "FPDF_ClosePage");
    g_pdf.GetPageWidthF  = (decltype(g_pdf.GetPageWidthF))GetProcAddress(mod, "FPDF_GetPageWidthF");
    g_pdf.GetPageHeightF = (decltype(g_pdf.GetPageHeightF))GetProcAddress(mod, "FPDF_GetPageHeightF");
    g_pdf.BitmapCreateEx = (decltype(g_pdf.BitmapCreateEx))GetProcAddress(mod, "FPDFBitmap_CreateEx");
    g_pdf.BitmapDestroy  = (decltype(g_pdf.BitmapDestroy))GetProcAddress(mod, "FPDFBitmap_Destroy");
    g_pdf.RenderPage     = (decltype(g_pdf.RenderPage))GetProcAddress(mod, "FPDF_RenderPageBitmap");

    if (!g_pdf.Init || !g_pdf.LoadMemDoc64 || !g_pdf.CloseDoc || !g_pdf.GetPageCount ||
        !g_pdf.LoadPage || !g_pdf.ClosePage || !g_pdf.GetPageWidthF || !g_pdf.GetPageHeightF ||
        !g_pdf.BitmapCreateEx || !g_pdf.BitmapDestroy || !g_pdf.RenderPage) {
        FreeLibrary(mod);
        return false;
    }

    g_pdf.Init();
    g_pdf.dll = mod;
    g_pdf.ok = true;
    return true;
}

struct PdfState {
    std::vector<uint8_t> data;
    FPDF_DOCUMENT doc = nullptr;
    int pageCount = 0;
    int page = 0;
    FPDF_PAGE curPage = nullptr;
    double nominalW = 0, nominalH = 0;  /* 96-dpi display pixels at 100% */
    std::vector<uint8_t> pix;
    int pixW = 0, pixH = 0;
    Gdiplus::Bitmap* bmp = nullptr;
    double maxZoom = 8.0;
    ZoomState z;
    bool dragging = false;
    POINT dragPt{};
    double dragOffX = 0, dragOffY = 0;
};

PdfState* St(HWND h)
{
    return reinterpret_cast<PdfState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
}

void ReleaseBitmap(PdfState* st)
{
    delete st->bmp;
    st->bmp = nullptr;
    st->pixW = st->pixH = 0;
}

void UnloadPage(PdfState* st)
{
    if (st->curPage) {
        g_pdf.ClosePage(st->curPage);
        st->curPage = nullptr;
    }
}

void LoadPage(PdfState* st, int page)
{
    UnloadPage(st);
    if (!st->doc) return;
    if (page < 0) page = 0;
    if (page >= st->pageCount) page = st->pageCount - 1;
    st->page = page;
    st->curPage = g_pdf.LoadPage(st->doc, page);
    if (st->curPage) {
        double wpt = g_pdf.GetPageWidthF(st->curPage);
        double hpt = g_pdf.GetPageHeightF(st->curPage);
        st->nominalW = wpt * 96.0 / 72.0;
        st->nominalH = hpt * 96.0 / 72.0;
        double m = 4096.0 / std::max(st->nominalW, 1.0);
        double m2 = sqrt(12.0 * 1024 * 1024 / std::max(st->nominalW * st->nominalH, 1.0));
        st->maxZoom = std::min(8.0, std::min(m, m2));
        if (st->maxZoom < 0.05) st->maxZoom = 0.05;
    }
}

void Render(PdfState* st)
{
    if (!st->curPage || st->nominalW <= 0) return;
    ReleaseBitmap(st);

    double z = std::min(st->z.zoom, st->maxZoom);
    int w = (int)lround(st->nominalW * z);
    int h = (int)lround(st->nominalH * z);
    w = std::max(1, std::min(w, 4096));
    h = std::max(1, std::min(h, 4096));

    st->pix.resize((size_t)w * h * 4);
    memset(st->pix.data(), 0xFF, st->pix.size());

    FPDF_BITMAP fb = g_pdf.BitmapCreateEx(w, h, FPDFBitmap_BGRA, st->pix.data(), w * 4);
    if (fb) {
        g_pdf.RenderPage(fb, st->curPage, 0, 0, w, h, 0, FPDF_ANNOT);
        g_pdf.BitmapDestroy(fb);
    }
    /* force opaque alpha */
    uint8_t* px = st->pix.data();
    size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) px[i * 4 + 3] = 255;

    st->bmp = new Gdiplus::Bitmap(w, h, w * 4, PixelFormat32bppPARGB, st->pix.data());
    st->pixW = w;
    st->pixH = h;
}

void FitNow(HWND h)
{
    PdfState* st = St(h);
    if (!st || !st->curPage) return;
    RECT rc;
    GetClientRect(h, &rc);
    ZoomFit(st->z, rc.right, rc.bottom, st->nominalW, st->nominalH, SL(16));
    if (st->z.zoom > st->maxZoom) st->z.zoom = st->maxZoom;
    if (st->z.zoom < 0.05) st->z.zoom = 0.05;
    st->z.offX = (rc.right - st->nominalW * st->z.zoom) / 2.0;
    st->z.offY = (rc.bottom - st->nominalH * st->z.zoom) / 2.0;
    Render(st);
    InvalidateRect(h, nullptr, FALSE);
}

void NotifyHost(HWND h)
{
    PdfState* st = St(h);
    if (!st) return;
    SendMessageW(GetParent(h), WM_APP_PDF_CHANGED, (WPARAM)st->page, (LPARAM)st->pageCount);
}

void PaintAll(HWND h, HDC hdc)
{
    PdfState* st = St(h);
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP hb = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, hb);

    RECT full{ 0, 0, rc.right, rc.bottom };
    FillRect(mem, &full, (HBRUSH)GetStockObject(WHITE_BRUSH));
    HBRUSH border = CreateSolidBrush(RGB(225, 228, 232));
    RECT edge{ 0, 0, rc.right, rc.bottom };
    FrameRect(mem, &edge, border);
    DeleteObject(border);

    if (st && st->bmp) {
        float dx = (float)floor(st->z.offX);
        float dy = (float)floor(st->z.offY);
        {
            Gdiplus::Graphics g(mem);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
            g.DrawImage(st->bmp, dx, dy);
        }
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(205, 209, 214));
        HGDIOBJ oldPen = SelectObject(mem, pen);
        HGDIOBJ oldBr = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, (int)dx, (int)dy, (int)dx + st->pixW + 1, (int)dy + st->pixH + 1);
        SelectObject(mem, oldBr);
        SelectObject(mem, oldPen);
        DeleteObject(pen);
    }

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(hb);
    DeleteDC(mem);
}

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    PdfState* st = St(h);

    switch (msg) {
    case WM_NCCREATE:
        return TRUE;

    case WM_CREATE: {
        auto* s = new PdfState();
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)s);
        return 0;
    }

    case WM_NCDESTROY:
        if (st) {
            UnloadPage(st);
            if (st->doc) g_pdf.CloseDoc(st->doc);
            ReleaseBitmap(st);
            delete st;
        }
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        PaintAll(h, hdc);
        EndPaint(h, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_SIZE:
        if (st && st->curPage && st->z.fit) FitNow(h);
        else InvalidateRect(h, nullptr, FALSE);
        return 0;

    case WM_MOUSEWHEEL: {
        if (!st || !st->curPage) return 0;
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(h, &pt);
        double factor = pow(1.2, GET_WHEEL_DELTA_WPARAM(wp) / 120.0);
        ZoomAt(st->z, pt.x, pt.y, factor);
        if (st->z.zoom > st->maxZoom) {
            st->z.zoom = st->maxZoom;
        }
        Render(st);
        InvalidateRect(h, nullptr, FALSE);
        NotifyHost(h);
        UpdateStatusBar();
        return 0;
    }

    case WM_LBUTTONDOWN:
        if (!st || !st->curPage) return 0;
        SetFocus(h);
        SetCapture(h);
        st->dragging = true;
        st->dragPt = POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        st->dragOffX = st->z.offX;
        st->dragOffY = st->z.offY;
        return 0;

    case WM_MOUSEMOVE:
        if (!st || !st->dragging) return 0;
        st->z.offX = st->dragOffX + (GET_X_LPARAM(lp) - st->dragPt.x);
        st->z.offY = st->dragOffY + (GET_Y_LPARAM(lp) - st->dragPt.y);
        st->z.fit = false;
        InvalidateRect(h, nullptr, FALSE);
        return 0;

    case WM_LBUTTONUP:
        if (st && st->dragging) {
            st->dragging = false;
            ReleaseCapture();
        }
        return 0;

    case WM_LBUTTONDBLCLK:
        if (!st || !st->curPage) return 0;
        if (st->z.fit) {
            RECT rc;
            GetClientRect(h, &rc);
            st->z.zoom = 1.0;
            st->z.offX = (rc.right - st->nominalW) / 2.0;
            st->z.offY = (rc.bottom - st->nominalH) / 2.0;
            st->z.fit = false;
            Render(st);
            InvalidateRect(h, nullptr, FALSE);
            NotifyHost(h);
            UpdateStatusBar();
        } else {
            FitNow(h);
            NotifyHost(h);
            UpdateStatusBar();
        }
        return 0;

    case WM_KEYDOWN:
        if (!st || !st->curPage) break;
        if (wp == VK_PRIOR || wp == VK_NEXT || wp == VK_HOME || wp == VK_END) {
            int target = st->page;
            if (wp == VK_PRIOR) target--;
            else if (wp == VK_NEXT) target++;
            else if (wp == VK_HOME) target = 0;
            else target = st->pageCount - 1;
            PdfViewGoto(h, target);
            return 0;
        }
        break;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && st && st->curPage) {
            SetCursor(LoadCursorW(nullptr, st->dragging ? IDC_SIZEALL : IDC_HAND));
            return TRUE;
        }
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

bool PdfiumReady()
{
    return LoadPdfium();
}

void PdfViewRegister(HINSTANCE inst)
{
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClass;
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);
}

HWND PdfViewCreate(HWND parent)
{
    return CreateWindowExW(0, kClass, L"", WS_CHILD | WS_CLIPCHILDREN,
                           0, 0, 0, 0, parent, nullptr, g_app.inst, nullptr);
}

int PdfViewLoad(HWND h, const std::vector<uint8_t>& bytes, int* err)
{
    if (err) *err = 0;
    if (!LoadPdfium()) return 1;
    PdfState* st = St(h);
    if (!st) return 2;

    UnloadPage(st);
    if (st->doc) {
        g_pdf.CloseDoc(st->doc);
        st->doc = nullptr;
    }
    ReleaseBitmap(st);
    st->data = bytes;

    st->doc = g_pdf.LoadMemDoc64(st->data.data(), (size_t)st->data.size(), nullptr);
    if (!st->doc) {
        if (err && g_pdf.GetLastErrorFn) *err = g_pdf.GetLastErrorFn();
        return 2;
    }
    st->pageCount = g_pdf.GetPageCount(st->doc);
    if (st->pageCount <= 0) {
        g_pdf.CloseDoc(st->doc);
        st->doc = nullptr;
        return 2;
    }
    LoadPage(st, 0);
    FitNow(h);
    NotifyHost(h);
    return 0;
}

void PdfViewClear(HWND h)
{
    PdfState* st = St(h);
    if (!st) return;
    UnloadPage(st);
    if (st->doc) {
        g_pdf.CloseDoc(st->doc);
        st->doc = nullptr;
    }
    ReleaseBitmap(st);
    st->data.clear();
    st->pageCount = 0;
    st->page = 0;
    InvalidateRect(h, nullptr, FALSE);
}

void PdfViewFit(HWND h)
{
    FitNow(h);
    NotifyHost(h);
    UpdateStatusBar();
}

void PdfViewActual(HWND h)
{
    PdfState* st = St(h);
    if (!st || !st->curPage) return;
    RECT rc;
    GetClientRect(h, &rc);
    st->z.zoom = 1.0;
    st->z.offX = (rc.right - st->nominalW) / 2.0;
    st->z.offY = (rc.bottom - st->nominalH) / 2.0;
    st->z.fit = false;
    Render(st);
    InvalidateRect(h, nullptr, FALSE);
    NotifyHost(h);
    UpdateStatusBar();
}

void PdfViewZoomStep(HWND h, int dir)
{
    PdfState* st = St(h);
    if (!st || !st->curPage) return;
    RECT rc;
    GetClientRect(h, &rc);
    ZoomAt(st->z, rc.right / 2, rc.bottom / 2, dir > 0 ? 1.25 : 1.0 / 1.25);
    if (st->z.zoom > st->maxZoom) st->z.zoom = st->maxZoom;
    Render(st);
    InvalidateRect(h, nullptr, FALSE);
    NotifyHost(h);
    UpdateStatusBar();
}

double PdfViewZoom(HWND h)
{
    PdfState* st = St(h);
    return (st && st->curPage) ? st->z.zoom : 0.0;
}

int PdfViewPage(HWND h)
{
    PdfState* st = St(h);
    return st ? st->page : 0;
}

int PdfViewPageCount(HWND h)
{
    PdfState* st = St(h);
    return st ? st->pageCount : 0;
}

void PdfViewGoto(HWND h, int page)
{
    PdfState* st = St(h);
    if (!st || !st->doc) return;
    if (page < 0 || page >= st->pageCount || page == st->page) return;
    LoadPage(st, page);
    if (st->z.fit) FitNow(h);
    else {
        Render(st);
        InvalidateRect(h, nullptr, FALSE);
    }
    NotifyHost(h);
    UpdateStatusBar();
}
