#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <cstdint>

namespace su {

inline std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

inline std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

/* UTF-8 first, fall back to the ANSI codepage (GBK on Chinese systems).
   Strips a UTF-8 BOM. */
inline std::wstring DecodeTextSmart(const void* data, size_t size)
{
    if (!data || !size) return std::wstring();
    const char* p = static_cast<const char*>(data);
    size_t n = size;
    if (n >= 3 && (uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) {
        p += 3; n -= 3;
    }
    if (!n) return std::wstring();
    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)n, nullptr, 0);
    if (wlen > 0) {
        std::wstring w((size_t)wlen, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)n, &w[0], wlen);
        return w;
    }
    wlen = MultiByteToWideChar(CP_ACP, 0, p, (int)n, nullptr, 0);
    if (wlen <= 0) return std::wstring();
    std::wstring w((size_t)wlen, L'\0');
    MultiByteToWideChar(CP_ACP, 0, p, (int)n, &w[0], wlen);
    return w;
}

inline std::wstring NormalizeNewlines(std::wstring w)
{
    std::wstring out;
    out.reserve(w.size() + w.size() / 16);
    for (size_t i = 0; i < w.size(); i++) {
        wchar_t c = w[i];
        if (c == L'\r') {
            if (i + 1 < w.size() && w[i + 1] == L'\n') i++;
            out += L"\r\n";
        } else if (c == L'\n') {
            out += L"\r\n";
        } else {
            out += c;
        }
    }
    return out;
}

inline const wchar_t* PathFileName(const std::wstring& path)
{
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path.c_str() : path.c_str() + p + 1;
}

inline std::wstring PathFileNameStr(const std::wstring& path)
{
    return std::wstring(PathFileName(path));
}

inline std::wstring PathExtLower(const std::wstring& path)
{
    size_t p = path.find_last_of(L'.');
    size_t sep = path.find_last_of(L"\\/");
    if (p == std::wstring::npos) return std::wstring();
    if (sep != std::wstring::npos && p < sep) return std::wstring();
    std::wstring ext = path.substr(p);
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);
    return ext;
}

inline std::wstring FormatSize(uint64_t bytes)
{
    wchar_t buf[64];
    if (bytes >= 1024ull * 1024 * 1024)
        swprintf(buf, 64, L"%.2f GB", (double)bytes / (1024.0 * 1024 * 1024));
    else if (bytes >= 1024ull * 1024)
        swprintf(buf, 64, L"%.1f MB", (double)bytes / (1024.0 * 1024));
    else if (bytes >= 1024)
        swprintf(buf, 64, L"%.1f KB", (double)bytes / 1024.0);
    else
        swprintf(buf, 64, L"%llu B", (unsigned long long)bytes);
    return buf;
}

inline bool ReadWholeFileW(const wchar_t* path, std::vector<uint8_t>& out)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li{};
    if (!GetFileSizeEx(h, &li) || li.QuadPart > (LONGLONG)(SIZE_MAX / 2)) {
        CloseHandle(h);
        return false;
    }
    out.resize((size_t)li.QuadPart);
    size_t done = 0;
    bool ok = true;
    while (done < out.size()) {
        size_t remain = out.size() - done;
        DWORD chunk = (DWORD)(remain < (1u << 30) ? remain : (1u << 30));
        DWORD got = 0;
        if (!ReadFile(h, out.data() + done, chunk, &got, nullptr) || got == 0) { ok = false; break; }
        done += got;
    }
    CloseHandle(h);
    return ok;
}

inline bool WriteWholeFileW(const wchar_t* path, const void* data, size_t size)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        size_t remain = size - done;
        DWORD chunk = (DWORD)(remain < (1u << 30) ? remain : (1u << 30));
        DWORD wrote = 0;
        if (!WriteFile(h, p + done, chunk, &wrote, nullptr) || wrote == 0) { ok = false; break; }
        done += wrote;
    }
    CloseHandle(h);
    return ok;
}

} // namespace su
