#include "clib_api.h"

ClibApi clib;

bool ClibApi::Load(std::wstring* err)
{
    if (dll) return true;

    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    size_t sep = dir.find_last_of(L"\\/");
    if (sep != std::wstring::npos) dir.resize(sep + 1);
    std::wstring dllPath = dir + L"CLibCore.dll";

    HMODULE mod = LoadLibraryW(dllPath.c_str());
    if (!mod) {
        if (err) *err = dllPath;
        return false;
    }

    Version          = (decltype(Version))GetProcAddress(mod, "CLib_Version");
    OpenW            = (decltype(OpenW))GetProcAddress(mod, "CLib_OpenW");
    Close            = (decltype(Close))GetProcAddress(mod, "CLib_Close");
    EntryCount       = (decltype(EntryCount))GetProcAddress(mod, "CLib_EntryCount");
    EntryInfo        = (decltype(EntryInfo))GetProcAddress(mod, "CLib_EntryInfo");
    ReadEntryByIndex = (decltype(ReadEntryByIndex))GetProcAddress(mod, "CLib_ReadEntryByIndex");
    ReadEntryByName  = (decltype(ReadEntryByName))GetProcAddress(mod, "CLib_ReadEntryByName");
    ZipReadEntryMem  = (decltype(ZipReadEntryMem))GetProcAddress(mod, "CLib_ZipReadEntryMem");
    PackW            = (decltype(PackW))GetProcAddress(mod, "CLib_PackW");
    ExtractAllW      = (decltype(ExtractAllW))GetProcAddress(mod, "CLib_ExtractAllW");
    FreeMem          = (decltype(FreeMem))GetProcAddress(mod, "CLib_FreeMem");

    if (!Version || !OpenW || !Close || !EntryCount || !EntryInfo ||
        !ReadEntryByIndex || !ReadEntryByName || !ZipReadEntryMem ||
        !PackW || !ExtractAllW || !FreeMem) {
        FreeLibrary(mod);
        dll = nullptr;
        if (err) *err = L"CLibCore.dll 导出函数缺失 / exports missing";
        return false;
    }

    dll = mod;
    return true;
}
