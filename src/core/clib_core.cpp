#include "clib_core.h"
#include "../../third_party/miniz/miniz.h"

#include <windows.h>
#include <shlobj.h>
#include <vector>
#include <string>
#include <cstring>
#include <cwchar>

namespace {

struct ArcHandle {
    std::vector<uint8_t> file;
    mz_zip_archive zip;
    bool zipOk = false;
};

std::wstring Utf8ToWide(const char* s)
{
    if (!s || !*s) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

bool ReadWholeFileW(const wchar_t* path, std::vector<uint8_t>& out, DWORD* errOut)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (errOut) *errOut = GetLastError(); return false; }

    LARGE_INTEGER li{};
    if (!GetFileSizeEx(h, &li) || li.QuadPart > (LONGLONG)(SIZE_MAX / 2)) {
        CloseHandle(h);
        if (errOut) *errOut = ERROR_INVALID_PARAMETER;
        return false;
    }
    out.resize((size_t)li.QuadPart);
    size_t done = 0;
    while (done < out.size()) {
        size_t remain = out.size() - done;
        DWORD chunk = (DWORD)(remain < (1u << 30) ? remain : (1u << 30));
        DWORD got = 0;
        if (!ReadFile(h, out.data() + done, chunk, &got, nullptr) || got == 0) {
            CloseHandle(h);
            if (errOut) *errOut = GetLastError();
            return false;
        }
        done += got;
    }
    CloseHandle(h);
    return true;
}

bool WriteWholeFileW(const wchar_t* path, const void* data, size_t size, DWORD* errOut)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (errOut) *errOut = GetLastError(); return false; }
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t done = 0;
    while (done < size) {
        size_t remain = size - done;
        DWORD chunk = (DWORD)(remain < (1u << 30) ? remain : (1u << 30));
        DWORD wrote = 0;
        if (!WriteFile(h, p + done, chunk, &wrote, nullptr) || wrote == 0) {
            CloseHandle(h);
            if (errOut) *errOut = GetLastError();
            return false;
        }
        done += wrote;
    }
    CloseHandle(h);
    return true;
}

void SetErr(std::wstring* err, wchar_t* errBuf, int errCap, const wchar_t* msg)
{
    if (err) *err = msg;
    if (errBuf && errCap > 0) {
        wcsncpy(errBuf, msg ? msg : L"", (size_t)errCap - 1);
        errBuf[errCap - 1] = 0;
    }
}

/* Returns a sanitized relative path for extraction, or empty on traversal risk. */
std::wstring SanitizeEntryName(const char* nameUtf8)
{
    std::wstring w = Utf8ToWide(nameUtf8);
    for (auto& ch : w) if (ch == L'/') ch = L'\\';
    if (w.empty() || w.find(L':') != std::wstring::npos) return std::wstring();
    size_t i = 0;
    while (i <= w.size()) {
        size_t sep = w.find(L'\\', i);
        std::wstring seg = w.substr(i, sep == std::wstring::npos ? std::wstring::npos : sep - i);
        if (seg == L"..") return std::wstring();
        if (sep == std::wstring::npos) break;
        i = sep + 1;
    }
    return w;
}

int OpenArchiveInternal(const wchar_t* path, ArcHandle** out, std::wstring* err)
{
    if (!path || !out) return CLIB_ERR_ARGS;
    *out = nullptr;

    auto* arc = new (std::nothrow) ArcHandle();
    if (!arc) return CLIB_ERR_NOMEM;

    DWORD werr = 0;
    if (!ReadWholeFileW(path, arc->file, &werr)) {
        wchar_t buf[128];
        swprintf(buf, 128, L"读取文件失败 (error %lu)", werr);
        if (err) *err = buf;
        delete arc;
        return CLIB_ERR_IO;
    }
    memset(&arc->zip, 0, sizeof(arc->zip));
    if (!mz_zip_reader_init_mem(&arc->zip, arc->file.data(), arc->file.size(), 0)) {
        if (err) *err = L"文件损坏或不是有效的 clib 包";
        delete arc;
        return CLIB_ERR_FORMAT;
    }
    arc->zipOk = true;
    *out = arc;
    return CLIB_OK;
}

void CloseArchiveInternal(ArcHandle* arc)
{
    if (!arc) return;
    if (arc->zipOk) mz_zip_reader_end(&arc->zip);
    delete arc;
}

int ReadEntryByIndexInternal(ArcHandle* arc, int index, void** outBuf, size_t* outSize)
{
    if (!arc || !outBuf || !outSize) return CLIB_ERR_ARGS;
    *outBuf = nullptr;
    *outSize = 0;

    mz_zip_archive_file_stat st;
    if (!mz_zip_reader_file_stat(&arc->zip, (mz_uint)index, &st)) return CLIB_ERR_ARGS;
    if (st.m_uncomp_size == 0) {
        *outBuf = malloc(1);  /* non-null empty buffer */
        return *outBuf ? CLIB_OK : CLIB_ERR_NOMEM;
    }
    void* buf = malloc(st.m_uncomp_size);
    if (!buf) return CLIB_ERR_NOMEM;
    if (!mz_zip_reader_extract_to_mem(&arc->zip, (mz_uint)index, buf, st.m_uncomp_size, 0)) {
        free(buf);
        return CLIB_ERR_FORMAT;
    }
    *outBuf = buf;
    *outSize = st.m_uncomp_size;
    return CLIB_OK;
}

} // namespace

extern "C" {

CLIB_API const wchar_t* CLib_Version(void)
{
    return L"CLibCore 2.0.0";
}

CLIB_API int CLib_OpenW(const wchar_t* path, void** outArc)
{
    ArcHandle* arc = nullptr;
    int rc = OpenArchiveInternal(path, &arc, nullptr);
    if (rc == CLIB_OK) *outArc = arc;
    return rc;
}

CLIB_API void CLib_Close(void* arc)
{
    CloseArchiveInternal(static_cast<ArcHandle*>(arc));
}

CLIB_API int CLib_EntryCount(void* arc)
{
    if (!arc) return 0;
    return (int)mz_zip_reader_get_num_files(&static_cast<ArcHandle*>(arc)->zip);
}

CLIB_API int CLib_EntryInfo(void* arc, int index, char* nameUtf8, int nameCap, uint64_t* size)
{
    if (!arc || !nameUtf8 || nameCap <= 0) return CLIB_ERR_ARGS;
    auto* a = static_cast<ArcHandle*>(arc);
    mz_zip_archive_file_stat st;
    if (!mz_zip_reader_file_stat(&a->zip, (mz_uint)index, &st)) return CLIB_ERR_ARGS;
    strncpy(nameUtf8, st.m_filename, (size_t)nameCap - 1);
    nameUtf8[nameCap - 1] = 0;
    if (size) *size = st.m_uncomp_size;
    return CLIB_OK;
}

CLIB_API int CLib_ReadEntryByIndex(void* arc, int index, void** outBuf, size_t* outSize)
{
    return ReadEntryByIndexInternal(static_cast<ArcHandle*>(arc), index, outBuf, outSize);
}

CLIB_API int CLib_ReadEntryByName(void* arc, const char* nameUtf8, void** outBuf, size_t* outSize)
{
    if (!arc || !nameUtf8) return CLIB_ERR_ARGS;
    auto* a = static_cast<ArcHandle*>(arc);
    int idx = mz_zip_reader_locate_file(&a->zip, nameUtf8, nullptr, 0);
    if (idx < 0) return CLIB_ERR_NOTFOUND;
    return ReadEntryByIndexInternal(a, idx, outBuf, outSize);
}

CLIB_API int CLib_ZipReadEntryMem(const void* zipData, size_t zipSize,
                                  const char* nameUtf8, void** outBuf, size_t* outSize)
{
    if (!zipData || !zipSize || !nameUtf8 || !outBuf || !outSize) return CLIB_ERR_ARGS;
    *outBuf = nullptr;
    *outSize = 0;

    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_mem(&zip, zipData, zipSize, 0)) return CLIB_ERR_FORMAT;

    int rc = CLIB_ERR_NOTFOUND;
    int idx = mz_zip_reader_locate_file(&zip, nameUtf8, nullptr, 0);
    if (idx >= 0) {
        mz_zip_archive_file_stat st;
        if (mz_zip_reader_file_stat(&zip, (mz_uint)idx, &st)) {
            size_t sz = st.m_uncomp_size;
            void* buf = malloc(sz ? sz : 1);
            if (!buf) rc = CLIB_ERR_NOMEM;
            else if (mz_zip_reader_extract_to_mem(&zip, (mz_uint)idx, buf, sz, 0)) {
                *outBuf = buf;
                *outSize = sz;
                rc = CLIB_OK;
            } else {
                free(buf);
                rc = CLIB_ERR_FORMAT;
            }
        }
    }
    mz_zip_reader_end(&zip);
    return rc;
}

CLIB_API int CLib_PackW(const wchar_t* const* sources, const char* const* arcNames, int count,
                        const wchar_t* outputPath, wchar_t* err, int errCap)
{
    if (!sources || !arcNames || count <= 0 || !outputPath) {
        SetErr(nullptr, err, errCap, L"参数无效");
        return CLIB_ERR_ARGS;
    }

    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_writer_init_heap(&zip, 0, 64 * 1024)) {
        SetErr(nullptr, err, errCap, L"无法初始化压缩器");
        return CLIB_ERR_NOMEM;
    }

    int rc = CLIB_OK;
    for (int i = 0; i < count; i++) {
        std::vector<uint8_t> data;
        DWORD werr = 0;
        if (!ReadWholeFileW(sources[i], data, &werr)) {
            std::wstring msg = L"无法读取素材文件：";
            msg += sources[i];
            SetErr(nullptr, err, errCap, msg.c_str());
            rc = CLIB_ERR_IO;
            break;
        }
        if (!mz_zip_writer_add_mem(&zip, arcNames[i], data.data(), data.size(), MZ_BEST_COMPRESSION)) {
            SetErr(nullptr, err, errCap, L"写入压缩包失败");
            rc = CLIB_ERR_FORMAT;
            break;
        }
    }

    void* outData = nullptr;
    size_t outSize = 0;
    if (rc == CLIB_OK) {
        if (!mz_zip_writer_finalize_heap_archive(&zip, &outData, &outSize)) {
            SetErr(nullptr, err, errCap, L"压缩包定稿失败");
            rc = CLIB_ERR_FORMAT;
        }
    }
    mz_zip_writer_end(&zip);

    if (rc == CLIB_OK) {
        DWORD werr = 0;
        if (!WriteWholeFileW(outputPath, outData, outSize, &werr)) {
            wchar_t buf[160];
            swprintf(buf, 160, L"无法写入输出文件 (error %lu)", werr);
            SetErr(nullptr, err, errCap, buf);
            rc = CLIB_ERR_IO;
        }
    }
    if (outData) mz_free(outData);
    return rc;
}

CLIB_API int CLib_ExtractAllW(const wchar_t* clibPath, const wchar_t* destDir,
                              wchar_t* err, int errCap)
{
    if (!clibPath || !destDir) {
        SetErr(nullptr, err, errCap, L"参数无效");
        return CLIB_ERR_ARGS;
    }

    std::wstring tmpErr;
    ArcHandle* arc = nullptr;
    int rc = OpenArchiveInternal(clibPath, &arc, &tmpErr);
    if (rc != CLIB_OK) {
        SetErr(nullptr, err, errCap, tmpErr.c_str());
        return rc;
    }

    std::wstring dest(destDir);
    for (auto& c : dest) if (c == L'/') c = L'\\';
    wchar_t fullPath[32767];
    DWORD n = GetFullPathNameW(dest.c_str(), 32767, fullPath, nullptr);
    if (n > 0 && n < 32767) dest.assign(fullPath, n);

    int code = SHCreateDirectoryExW(nullptr, dest.c_str(), nullptr);
    if (code != ERROR_SUCCESS && code != ERROR_ALREADY_EXISTS && code != ERROR_FILE_EXISTS) {
        CloseArchiveInternal(arc);
        SetErr(nullptr, err, errCap, L"无法创建输出目录");
        return CLIB_ERR_IO;
    }

    int total = (int)mz_zip_reader_get_num_files(&arc->zip);
    for (int i = 0; i < total && rc == CLIB_OK; i++) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&arc->zip, (mz_uint)i, &st)) continue;
        if (mz_zip_reader_is_file_a_directory(&arc->zip, (mz_uint)i)) continue;

        std::wstring rel = SanitizeEntryName(st.m_filename);
        if (rel.empty()) continue;

        std::wstring full = dest;
        if (!full.empty() && full.back() != L'\\') full += L'\\';
        full += rel;

        size_t sep = full.find_last_of(L'\\');
        if (sep != std::wstring::npos) {
            std::wstring parent = full.substr(0, sep);
            SHCreateDirectoryExW(nullptr, parent.c_str(), nullptr);
        }

        void* buf = nullptr;
        size_t sz = 0;
        if (ReadEntryByIndexInternal(arc, i, &buf, &sz) != CLIB_OK) { rc = CLIB_ERR_FORMAT; break; }
        DWORD werr = 0;
        bool ok = WriteWholeFileW(full.c_str(), buf, sz, &werr);
        free(buf);
        if (!ok) {
            std::wstring msg = L"写入文件失败：";
            msg += full;
            SetErr(nullptr, err, errCap, msg.c_str());
            rc = CLIB_ERR_IO;
        }
    }

    CloseArchiveInternal(arc);
    return rc;
}

CLIB_API void CLib_FreeMem(void* mem)
{
    free(mem);
}

/* ---------- v1 API compatibility ---------- */

static std::wstring AnsiToWide(const char* s)
{
    if (!s) return std::wstring();
    int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, -1, &w[0], n);
    return w;
}

CLIB_API int CLib_Pack(const char* infoPath, const char* jpgPath, const char* pngPath, const char* outClib)
{
    std::wstring wInfo = AnsiToWide(infoPath), wJpg = AnsiToWide(jpgPath);
    std::wstring wPng = AnsiToWide(pngPath), wOut = AnsiToWide(outClib);
    const wchar_t* srcs[3] = { wInfo.c_str(), wJpg.c_str(), wPng.c_str() };
    const char* names[3] = { "info.txt", "real.jpg", "pin.png" };
    return CLib_PackW(srcs, names, 3, wOut.c_str(), nullptr, 0);
}

CLIB_API int CLib_Extract(const char* clibPath, const char* destDir)
{
    std::wstring wClib = AnsiToWide(clibPath), wDest = AnsiToWide(destDir);
    return CLib_ExtractAllW(wClib.c_str(), wDest.c_str(), nullptr, 0);
}

CLIB_API char* CLib_ReadInfoInMem(const char* clibPath)
{
    std::wstring wClib = AnsiToWide(clibPath);
    void* arc = nullptr;
    if (CLib_OpenW(wClib.c_str(), &arc) != CLIB_OK) return nullptr;
    void* buf = nullptr;
    size_t sz = 0;
    int rc = CLib_ReadEntryByName(arc, "info.txt", &buf, &sz);
    CLib_Close(arc);
    if (rc != CLIB_OK) return nullptr;
    char* s = (char*)realloc(buf, sz + 1);
    if (!s) { free(buf); return nullptr; }
    s[sz] = 0;
    return s;
}

CLIB_API void* CLib_ReadFileInMem(const char* clibPath, const char* innerFileName, size_t* outSize)
{
    if (!outSize) return nullptr;
    *outSize = 0;
    std::wstring wClib = AnsiToWide(clibPath);
    void* arc = nullptr;
    if (CLib_OpenW(wClib.c_str(), &arc) != CLIB_OK) return nullptr;
    void* buf = nullptr;
    size_t sz = 0;
    int rc = CLib_ReadEntryByName(arc, innerFileName, &buf, &sz);
    CLib_Close(arc);
    if (rc != CLIB_OK) return nullptr;
    *outSize = sz;
    return buf;
}

CLIB_API void CLib_FreeString(char* str)
{
    free(str);
}

} // extern "C"
