#pragma once
#define CLIB_NO_DECLSPEC
#include "../core/clib_core.h"
#include <windows.h>
#include <string>

/* Dynamic loader for CLibCore.dll (looked up next to the exe). */
struct ClibApi {
    HMODULE dll = nullptr;

    decltype(&CLib_Version)          Version = nullptr;
    decltype(&CLib_OpenW)            OpenW = nullptr;
    decltype(&CLib_Close)            Close = nullptr;
    decltype(&CLib_EntryCount)       EntryCount = nullptr;
    decltype(&CLib_EntryInfo)        EntryInfo = nullptr;
    decltype(&CLib_ReadEntryByIndex) ReadEntryByIndex = nullptr;
    decltype(&CLib_ReadEntryByName)  ReadEntryByName = nullptr;
    decltype(&CLib_ZipReadEntryMem)  ZipReadEntryMem = nullptr;
    decltype(&CLib_PackW)            PackW = nullptr;
    decltype(&CLib_ExtractAllW)      ExtractAllW = nullptr;
    decltype(&CLib_FreeMem)          FreeMem = nullptr;

    bool IsLoaded() const { return dll != nullptr; }
    /* Returns false and fills err on failure. */
    bool Load(std::wstring* err);
};

extern ClibApi clib;
