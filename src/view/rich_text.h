#pragma once
#include <windows.h>
#include <string>

bool RichLoadLibrary();          /* msftedit.dll */
HWND RichCreate(HWND parent);

void RichSetText(HWND h, const std::string& rtf);
void RichSetPlain(HWND h, const std::wstring& text, bool centered = false);
void RichSetMarkdown(HWND h, const std::wstring& md);

std::string RtfWrapPlain(const std::wstring& text, bool centered);
std::string RtfFromMarkdown(const std::wstring& md);
