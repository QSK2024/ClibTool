#pragma once
#include <windows.h>

struct ZoomState {
    double zoom = 1.0;
    double offX = 0.0;
    double offY = 0.0;
    bool fit = true;
};

inline double ZoomClamp(double z)
{
    if (z < 0.05) return 0.05;
    if (z > 8.0) return 8.0;
    return z;
}

inline void ZoomFit(ZoomState& z, int cw, int ch, double iw, double ih, double pad)
{
    if (iw <= 0 || ih <= 0) return;
    double availW = cw - 2 * pad, availH = ch - 2 * pad;
    if (availW < 10) availW = 10;
    if (availH < 10) availH = 10;
    double f = availW / iw;
    double fy = availH / ih;
    if (fy < f) f = fy;
    f = ZoomClamp(f);
    z.zoom = f;
    z.offX = (cw - iw * f) / 2.0;
    z.offY = (ch - ih * f) / 2.0;
    z.fit = true;
}

inline void ZoomActual(ZoomState& z, int cw, int ch, double iw, double ih)
{
    z.zoom = 1.0;
    z.offX = (cw - iw) / 2.0;
    z.offY = (ch - ih) / 2.0;
    z.fit = false;
}

/* Zooms keeping the point under (cx, cy) client coords fixed. */
inline void ZoomAt(ZoomState& z, int cx, int cy, double factor)
{
    double ix = ((double)cx - z.offX) / z.zoom;
    double iy = ((double)cy - z.offY) / z.zoom;
    z.zoom = ZoomClamp(z.zoom * factor);
    z.offX = (double)cx - ix * z.zoom;
    z.offY = (double)cy - iy * z.zoom;
    z.fit = false;
}
