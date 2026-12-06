#include "ctl.h"
#include "clib_api.h"
#include "strutil.h"

#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

using su::Utf8ToWide;
using su::WideToUtf8;

namespace {

bool g_ownConsole = false;

void RebindStdStreams()
{
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    freopen_s(&f, "CONIN$", "r", stdin);
}

void SetupConsole()
{
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    bool hasConsole = hOut && hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &mode) != 0;
    bool redirected = hOut && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) != FILE_TYPE_CHAR;
    if (!hasConsole && !redirected) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            RebindStdStreams();
        } else if (AllocConsole()) {
            g_ownConsole = true;
            RebindStdStreams();
        } else {
            return;
        }
    }
    if (hasConsole || g_ownConsole) {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
    }
}

void P(const std::wstring& text)
{
    std::string u = WideToUtf8(text);
    fputs(u.c_str(), stdout);
    fputc('\n', stdout);
}

void PauseIfOwnConsole()
{
    if (!g_ownConsole) return;
    if (GetEnvironmentVariableW(L"CLIB_NO_PAUSE", nullptr, 0) > 0) return;
    P(L"按任意键退出... | Press any key to exit...");
    (void)getchar();
}

void PrintUsage()
{
    P(L"==== CLib 打包/解压工具 v2.0 | CLib Pack/Extract Tool v2.0 ====");
    P(L"用法 | Usage：");
    P(L"  CLibCtl.exe pack info.txt real.jpg pin.png out.clib [附件... | extra files...]");
    P(L"  CLibCtl.exe extract xxx.clib 输出目录 | output_dir");
    P(L"  CLibCtl.exe preview xxx.clib");
    P(L"  CLibCtl.exe list xxx.clib");
    P(L"说明 | Notes：");
    P(L"  · 前三个素材固定以 info.txt / real.jpg / pin.png 存入包内");
    P(L"    The first three files are stored as info.txt / real.jpg / pin.png");
    P(L"  · pack 可追加任意附件文件（PDF / Word / Markdown / 图片等）");
    P(L"    pack accepts extra attachment files (PDF / Word / Markdown / images...)");
}

bool IEquals(const wchar_t* a, const wchar_t* b)
{
    return _wcsicmp(a, b) == 0;
}

int CmdPack(int argc, wchar_t** argv)
{
    if (argc < 6) {
        P(L"pack 参数错误！| Invalid pack arguments!");
        P(L"示例 | Example: CLibCtl.exe pack info.txt real.jpg pin.png out.clib [extra...]");
        return 2;
    }

    std::vector<const wchar_t*> sources;
    std::vector<std::string> nameStore;
    std::vector<const char*> names;

    for (int i = 2; i <= 4; i++) sources.push_back(argv[i]);
    nameStore.push_back("info.txt");
    nameStore.push_back("real.jpg");
    nameStore.push_back("pin.png");

    for (int i = 6; i < argc; i++) {
        std::wstring base = su::PathFileNameStr(argv[i]);
        if (base.empty()) continue;
        sources.push_back(argv[i]);
        nameStore.push_back(WideToUtf8(base));
    }
    for (auto& n : nameStore) names.push_back(n.c_str());

    wchar_t err[512] = L"";
    int rc = clib.PackW(sources.data(), names.data(), (int)sources.size(), argv[5], err, 512);
    if (rc == CLIB_OK) {
        P(std::wstring(L"✅打包成功 | Pack success: ") + argv[5]);
        return 0;
    }
    P(std::wstring(L"❌打包失败 | Pack failed, code: ") + std::to_wstring(rc) +
      L"  " + err);
    return rc;
}

int CmdExtract(int argc, wchar_t** argv)
{
    if (argc != 4) {
        P(L"extract 参数错误！| Invalid extract arguments!");
        return 2;
    }
    wchar_t err[512] = L"";
    int rc = clib.ExtractAllW(argv[2], argv[3], err, 512);
    if (rc == CLIB_OK) {
        P(L"✅解压成功 | Extract success");
        return 0;
    }
    P(std::wstring(L"❌解压失败 | Extract failed, code: ") + std::to_wstring(rc) + L"  " + err);
    return rc;
}

int OpenAndReport(const wchar_t* path, void** arcOut)
{
    int rc = clib.OpenW(path, arcOut);
    if (rc != CLIB_OK) {
        P(L"❌无法打开文件 | Cannot open file, code: " + std::to_wstring(rc));
        return rc;
    }
    return 0;
}

int CmdList(int argc, wchar_t** argv)
{
    if (argc != 3) {
        P(L"list 参数错误！| Invalid list arguments!");
        return 2;
    }
    void* arc = nullptr;
    int rc = OpenAndReport(argv[2], &arc);
    if (rc) return rc;

    int n = clib.EntryCount(arc);
    P(L"条目数 | Entries: " + std::to_wstring(n));
    for (int i = 0; i < n; i++) {
        char name[512] = "";
        uint64_t sz = 0;
        clib.EntryInfo(arc, i, name, 512, &sz);
        P(L"  " + std::to_wstring(i) + L"  " + su::FormatSize(sz) + L"  " + Utf8ToWide(name));
    }
    clib.Close(arc);
    return 0;
}

int CmdPreview(int argc, wchar_t** argv)
{
    if (argc != 3) {
        P(L"preview 参数错误！| Invalid preview arguments!");
        return 2;
    }
    void* arc = nullptr;
    int rc = OpenAndReport(argv[2], &arc);
    if (rc) return rc;

    P(L"-----控制台预览 | Console Preview-----");
    void* infoBuf = nullptr;
    size_t infoSize = 0;
    if (clib.ReadEntryByName(arc, "info.txt", &infoBuf, &infoSize) == CLIB_OK) {
        P(L"info.txt:");
        std::wstring w = su::NormalizeNewlines(su::DecodeTextSmart(infoBuf, infoSize));
        std::string u = WideToUtf8(w);
        fputs(u.c_str(), stdout);
        fputc('\n', stdout);
        clib.FreeMem(infoBuf);
    } else {
        P(L"（包内没有 info.txt | no info.txt）");
    }

    int n = clib.EntryCount(arc);
    for (int i = 0; i < n; i++) {
        char name[512] = "";
        uint64_t sz = 0;
        clib.EntryInfo(arc, i, name, 512, &sz);
        P(L"  " + Utf8ToWide(name) + L" : " + su::FormatSize(sz));
    }
    clib.Close(arc);
    return 0;
}

} // namespace

bool IsCtlCommand(const wchar_t* arg)
{
    if (!arg) return false;
    return IEquals(arg, L"pack") || IEquals(arg, L"extract") ||
           IEquals(arg, L"preview") || IEquals(arg, L"list") ||
           IEquals(arg, L"help") || IEquals(arg, L"-h") ||
           IEquals(arg, L"--help") || IEquals(arg, L"/?") || IEquals(arg, L"?");
}

int RunCtl(int argc, wchar_t** argv)
{
    SetupConsole();

    std::wstring dllErr;
    if (!clib.Load(&dllErr)) {
        P(L"[错误] 同目录找不到 CLibCore.dll 或版本不匹配 | ERROR: CLibCore.dll not found / mismatch");
        P(dllErr);
        PauseIfOwnConsole();
        return 1;
    }

    int rc = 0;
    if (argc < 2) {
        PrintUsage();
        PauseIfOwnConsole();
        return 0;
    }

    const wchar_t* cmd = argv[1];
    if (IsCtlCommand(cmd)) {
        if (IEquals(cmd, L"pack"))          rc = CmdPack(argc, argv);
        else if (IEquals(cmd, L"extract"))  rc = CmdExtract(argc, argv);
        else if (IEquals(cmd, L"preview"))  rc = CmdPreview(argc, argv);
        else if (IEquals(cmd, L"list"))     rc = CmdList(argc, argv);
        else { PrintUsage(); rc = 0; }
    } else {
        P(L"未知命令 | Unknown command");
        PrintUsage();
        rc = 2;
    }

    PauseIfOwnConsole();
    return rc;
}
