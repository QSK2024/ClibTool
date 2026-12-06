#pragma once
#include <string>

/* True if argv[1] names a console sub-command (pack/extract/preview/list/help). */
bool IsCtlCommand(const wchar_t* arg);

/* Runs the console tool. Attaches to the parent console when launched from
   cmd; allocates a fresh one when double-clicked. Returns process exit code. */
int RunCtl(int argc, wchar_t** argv);
