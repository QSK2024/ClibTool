#pragma once
#include <windows.h>
#include <gdiplus.h>

void ImageViewRegister(HINSTANCE inst);
HWND ImageViewCreate(HWND parent);
void ImageViewSet(HWND h, Gdiplus::Bitmap* bmp); /* bmp lifetime owned by caller */
void ImageViewClear(HWND h);
void ImageViewFit(HWND h);
void ImageViewActual(HWND h);
void ImageViewZoomStep(HWND h, int dir);
double ImageViewZoom(HWND h);
