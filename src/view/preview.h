#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cstdint>

void PreviewRegister(HINSTANCE inst);
HWND PreviewCreate(HWND parent);

enum PrevMode { PM_WELCOME = 0, PM_IMAGE, PM_TEXT, PM_PDF };

void PreviewShowWelcome();
void PreviewShowBitmap(Gdiplus::Bitmap* bmp);
void PreviewShowText(const std::wstring& text);
void PreviewShowMarkdown(const std::wstring& md);
/* 0 ok, 1 pdfium missing, 2 load failed (message already displayed) */
int  PreviewOpenPdf(const std::vector<uint8_t>& bytes);

void PreviewFit();
void PreviewActual();
void PreviewZoomStep(int dir);
double PreviewZoom();          /* 0 when no zoomable content */
bool PreviewIsPdf();
int  PreviewPdfPage();
int  PreviewPdfPageCount();
void PreviewPdfGoto(int page);
int  PreviewMode();
bool PreviewForwardWheel(WPARAM wParam, LPARAM lParam);
void PreviewSetFocusCanvas();
void PreviewRefreshTexts();
