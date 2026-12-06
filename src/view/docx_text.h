#pragma once
#include <string>
#include <vector>
#include <cstdint>

/* Extracts readable text from a .docx/.docm package held in memory. */
bool DocxExtractText(const std::vector<uint8_t>& docx, std::wstring& outText);
