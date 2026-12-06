#include "app.h"
#include "resource.h"
#include "shared/ctl.h"

#include <commctrl.h>
#include <objidl.h>

namespace {

INT_PTR CALLBACK LangDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM)
{
    switch (msg) {
    case WM_INITDIALOG:
        SetWindowTextW(dlg, T(S_LANG_DLG_TITLE));
        SetDlgItemTextW(dlg, -1, T(S_LANG_DLG_TEXT));
        SetDlgItemTextW(dlg, IDC_LANG_ZH, L"中文");
        SetDlgItemTextW(dlg, IDC_LANG_EN, L"English");
        SendDlgItemMessageW(dlg, IDC_LANG_ZH, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
        SetFocus(GetDlgItem(dlg, IDC_LANG_ZH));
        return FALSE;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_LANG_ZH: EndDialog(dlg, (INT_PTR)LANG_ZH); return TRUE;
        case IDC_LANG_EN: EndDialog(dlg, (INT_PTR)LANG_EN); return TRUE;
        case IDCANCEL: EndDialog(dlg, (INT_PTR)-1); return TRUE;
        }
        break;

    case WM_CLOSE:
        EndDialog(dlg, (INT_PTR)-1);
        return TRUE;
    }
    return FALSE;
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int)
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    /* Console sub-commands (v1 compatibility): pack / extract / preview / list */
    if (argc >= 2 && IsCtlCommand(argv[1]))
        return RunCtl(argc, argv);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &gsi, nullptr) != Gdiplus::Ok)
        return 1;

    SetLang(DetectSystemLang());
    Lang pref = LANG_ZH;
    if (LoadLangPref(&pref)) {
        SetLang(pref);
    } else {
        INT_PTR r = DialogBoxParamW(inst, MAKEINTRESOURCEW(IDD_LANG), nullptr,
                                    LangDlgProc, 0);
        Lang chosen = (r == LANG_ZH || r == LANG_EN) ? (Lang)r : DetectSystemLang();
        SetLang(chosen);
        SaveLangPref(chosen);
    }

    const wchar_t* initial = nullptr;
    if (argc >= 2 && argv[1][0]) initial = argv[1];

    int rc = RunGui(inst, initial);

    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    LocalFree(argv);
    return rc;
}
