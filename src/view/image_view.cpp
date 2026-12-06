#include "app.h"
#include "zoom.h"
#include "image_view.h"

#include <windowsx.h>

#include <cmath>
#include <algorithm>

namespace {

constexpr wchar_t kClass[] = L"CLibImgView";

struct ImgState {
    Gdiplus::Bitmap* bmp = nullptr;
    ZoomState z;
    bool dragging = false;
    POINT dragPt{};
    double dragOffX = 0, dragOffY = 0;
};

ImgState* St(HWND h)
{
    return reinterpret_cast<ImgState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
}

void DrawChecker(HDC dc, const RECT& rc)
{
    int tile = SL(12);
    if (tile < 8) tile = 8;
    HBRUSH b1 = CreateSolidBrush(RGB(244, 245, 248));
    HBRUSH b2 = CreateSolidBrush(RGB(234, 237, 241));
    for (int y = 0; y < rc.bottom; y += tile) {
        for (int x = 0; x < rc.right; x += tile) {
            RECT r{ x, y, std::min(x + tile, (int)rc.right), std::min(y + tile, (int)rc.bottom) };
            FillRect(dc, &r, ((x / tile + y / tile) & 1) ? b2 : b1);
        }
    }
    DeleteObject(b1);
    DeleteObject(b2);
}

void PaintAll(HWND h, HDC hdc)
{
    ImgState* st = St(h);
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP hb = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, hb);

    DrawChecker(mem, rc);

    if (st && st->bmp) {
        double iw = (double)st->bmp->GetWidth();
        double ih = (double)st->bmp->GetHeight();
        float dx = (float)floor(st->z.offX);
        float dy = (float)floor(st->z.offY);
        float dw = (float)(iw * st->z.zoom);
        float dh = (float)(ih * st->z.zoom);
        {
            Gdiplus::Graphics g(mem);
            g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            g.SetInterpolationMode(st->z.zoom >= 2.0
                                   ? Gdiplus::InterpolationModeNearestNeighbor
                                   : Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(st->bmp, Gdiplus::RectF(dx, dy, dw, dh));
        }
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(200, 205, 210));
        HGDIOBJ oldPen = SelectObject(mem, pen);
        HGDIOBJ oldBr = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, (int)dx, (int)dy, (int)(dx + dw) + 1, (int)(dy + dh) + 1);
        SelectObject(mem, oldBr);
        SelectObject(mem, oldPen);
        DeleteObject(pen);
    } else {
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, CLR_GRAY);
        HGDIOBJ oldFont = SelectObject(mem, g_app.fontUI);
        RECT tr = rc;
        DrawTextW(mem, L"—", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(mem, oldFont);
    }

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(hb);
    DeleteDC(mem);
}

void FitNow(HWND h)
{
    ImgState* st = St(h);
    if (!st || !st->bmp) return;
    RECT rc;
    GetClientRect(h, &rc);
    ZoomFit(st->z, rc.right, rc.bottom,
            (double)st->bmp->GetWidth(), (double)st->bmp->GetHeight(), SL(18));
    InvalidateRect(h, nullptr, FALSE);
    UpdateStatusBar();
}

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    ImgState* st = St(h);

    switch (msg) {
    case WM_NCCREATE:
        return TRUE;

    case WM_CREATE: {
        auto* s = new ImgState();
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)s);
        return 0;
    }

    case WM_NCDESTROY:
        delete st;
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
        if (st && st->bmp && st->z.fit) FitNow(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;

    case WM_MOUSEWHEEL: {
        if (!st || !st->bmp) return 0;
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(h, &pt);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        double factor = pow(1.2, delta / 120.0);
        ZoomAt(st->z, pt.x, pt.y, factor);
        InvalidateRect(h, nullptr, FALSE);
        UpdateStatusBar();
        return 0;
    }

    case WM_LBUTTONDOWN: {
        if (!st || !st->bmp) return 0;
        SetFocus(h);
        SetCapture(h);
        st->dragging = true;
        st->dragPt = POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        st->dragOffX = st->z.offX;
        st->dragOffY = st->z.offY;
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!st || !st->dragging) return 0;
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        st->z.offX = st->dragOffX + (x - st->dragPt.x);
        st->z.offY = st->dragOffY + (y - st->dragPt.y);
        st->z.fit = false;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }

    case WM_LBUTTONUP: {
        if (st && st->dragging) {
            st->dragging = false;
            ReleaseCapture();
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        if (!st || !st->bmp) return 0;
        if (st->z.fit) {
            RECT rc;
            GetClientRect(h, &rc);
            ZoomActual(st->z, rc.right, rc.bottom,
                       (double)st->bmp->GetWidth(), (double)st->bmp->GetHeight());
            InvalidateRect(h, nullptr, FALSE);
            UpdateStatusBar();
        } else {
            FitNow(h);
        }
        return 0;
    }

    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT && st && st->bmp) {
            SetCursor(LoadCursorW(nullptr, st->dragging ? IDC_SIZEALL : IDC_HAND));
            return TRUE;
        }
        break;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

void ImageViewRegister(HINSTANCE inst)
{
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClass;
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);
}

HWND ImageViewCreate(HWND parent)
{
    return CreateWindowExW(0, kClass, L"", WS_CHILD | WS_CLIPCHILDREN,
                           0, 0, 0, 0, parent, nullptr, g_app.inst, nullptr);
}

void ImageViewSet(HWND h, Gdiplus::Bitmap* bmp)
{
    ImgState* st = St(h);
    if (!st) return;
    st->bmp = bmp;
    if (bmp) FitNow(h);
    else InvalidateRect(h, nullptr, FALSE);
}

void ImageViewClear(HWND h)
{
    ImageViewSet(h, nullptr);
}

void ImageViewFit(HWND h)
{
    if (St(h) && St(h)->bmp) FitNow(h);
}

void ImageViewActual(HWND h)
{
    ImgState* st = St(h);
    if (!st || !st->bmp) return;
    RECT rc;
    GetClientRect(h, &rc);
    ZoomActual(st->z, rc.right, rc.bottom,
               (double)st->bmp->GetWidth(), (double)st->bmp->GetHeight());
    InvalidateRect(h, nullptr, FALSE);
    UpdateStatusBar();
}

void ImageViewZoomStep(HWND h, int dir)
{
    ImgState* st = St(h);
    if (!st || !st->bmp) return;
    RECT rc;
    GetClientRect(h, &rc);
    double factor = (dir > 0) ? 1.25 : 1.0 / 1.25;
    ZoomAt(st->z, rc.right / 2, rc.bottom / 2, factor);
    InvalidateRect(h, nullptr, FALSE);
    UpdateStatusBar();
}

double ImageViewZoom(HWND h)
{
    ImgState* st = St(h);
    return (st && st->bmp) ? st->z.zoom : 0.0;
}
