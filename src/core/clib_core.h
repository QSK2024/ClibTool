#pragma once
#include <stdint.h>
#include <stddef.h>

#if defined(CLIB_CORE_EXPORTS)
#define CLIB_API __declspec(dllexport)
#elif defined(CLIB_NO_DECLSPEC)
#define CLIB_API
#else
#define CLIB_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---- error codes ---- */
#define CLIB_OK          0
#define CLIB_ERR_ARGS    1
#define CLIB_ERR_IO      2
#define CLIB_ERR_FORMAT  3
#define CLIB_ERR_NOTFOUND 4
#define CLIB_ERR_NOMEM   5

CLIB_API const wchar_t* CLib_Version(void);

/* ---------- archive reader (whole file in memory, Unicode-safe) ---------- */

/* Opens a .clib file. On success returns CLIB_OK and stores an opaque handle. */
CLIB_API int CLib_OpenW(const wchar_t* path, void** outArc);
CLIB_API void CLib_Close(void* arc);

CLIB_API int CLib_EntryCount(void* arc);
/* Writes the UTF-8 entry name into nameUtf8 (NUL terminated) and its size. */
CLIB_API int CLib_EntryInfo(void* arc, int index, char* nameUtf8, int nameCap, uint64_t* size);
/* Returned buffer is allocated with malloc; release with CLib_FreeMem. */
CLIB_API int CLib_ReadEntryByIndex(void* arc, int index, void** outBuf, size_t* outSize);
CLIB_API int CLib_ReadEntryByName(void* arc, const char* nameUtf8, void** outBuf, size_t* outSize);

/* ---------- zip-in-memory helper (for docx/epub/xlsx readers) ---------- */

CLIB_API int CLib_ZipReadEntryMem(const void* zipData, size_t zipSize,
                                  const char* nameUtf8, void** outBuf, size_t* outSize);

/* ---------- pack / extract ---------- */

/* arcNames are the names stored inside the archive (ASCII/UTF-8);
   sources are on-disk paths (UTF-16). */
CLIB_API int CLib_PackW(const wchar_t* const* sources, const char* const* arcNames, int count,
                        const wchar_t* outputPath, wchar_t* err, int errCap);
CLIB_API int CLib_ExtractAllW(const wchar_t* clibPath, const wchar_t* destDir,
                              wchar_t* err, int errCap);

CLIB_API void CLib_FreeMem(void* mem);

/* ---------- v1 API compatibility (ANSI paths → CP_ACP) ---------- */

CLIB_API int CLib_Pack(const char* infoPath, const char* jpgPath, const char* pngPath, const char* outClib);
CLIB_API int CLib_Extract(const char* clibPath, const char* destDir);
CLIB_API char* CLib_ReadInfoInMem(const char* clibPath);
CLIB_API void* CLib_ReadFileInMem(const char* clibPath, const char* innerFileName, size_t* outSize);
CLIB_API void CLib_FreeString(char* str);

#ifdef __cplusplus
}
#endif
