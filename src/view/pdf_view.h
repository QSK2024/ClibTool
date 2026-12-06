#pragma once
#include <windows.h>
#include <vector>
#include <cstdint>

bool PdfiumReady();                /* pdfium.dll present & loaded */
void PdfViewRegister(HINSTANCE inst);
HWND PdfViewCreate(HWND parent);
/* 0 = ok, 1 = pdfium missing, 2 = load failed (err gets FPDF error code) */
int  PdfViewLoad(HWND h, const std::vector<uint8_t>& bytes, int* err);
void PdfViewClear(HWND h);
void PdfViewFit(HWND h);
void PdfViewActual(HWND h);
void PdfViewZoomStep(HWND h, int dir);
double PdfViewZoom(HWND h);
int  PdfViewPage(HWND h);
int  PdfViewPageCount(HWND h);
void PdfViewGoto(HWND h, int page);
