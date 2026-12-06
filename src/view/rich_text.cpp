#include "app.h"
#include "rich_text.h"

#include <richedit.h>

#include <string>
#include <vector>
#include <algorithm>

namespace {

/* Body text 10pt, code 9pt. RTF sizes are half-points. */
constexpr int kBodyHalfPt = 20;
constexpr int kCodeHalfPt = 18;

const char* kRtfHeader =
    "{\\rtf1\\ansi\\deff0"
    "{\\fonttbl{\\f0\\fnil\\fcharset134 Microsoft YaHei UI;}"
    "{\\f1\\fmodern\\fcharset0 Consolas;}}"
    "{\\colortbl ;\\red13\\green125\\blue138;\\red112\\green118\\blue124;"
    "\\red0\\green102\\blue204;}"
    "\\viewkind4\\uc1\\pard\\f0\\fs20 ";

void AppendEscaped(std::string& out, const std::wstring& s, size_t begin, size_t end)
{
    for (size_t i = begin; i < end; i++) {
        wchar_t c = s[i];
        switch (c) {
        case L'\\': out += "\\\\"; break;
        case L'{':  out += "\\{"; break;
        case L'}':  out += "\\}"; break;
        case L'\t': out += "\\tab "; break;
        case L'\r': case L'\n': out += ' '; break;
        default:
            if (c >= 0x20 && c < 0x7F) {
                out += (char)c;
            } else {
                short sc = (short)c;
                out += "\\u";
                out += std::to_string((int)sc);
                out += "?";
            }
        }
    }
}

/* Emits inline markdown spans of one line. */
void AppendInline(std::string& out, const std::wstring& line,
                  int baseHalfPt, bool boldAll, bool italicAll, bool grayAll)
{
    bool bold = boldAll, italic = italicAll, code = false, strike = false;

    auto stylePrefix = [&]() -> std::string {
        std::string p = "\\plain";
        if (code) p += "\\f1\\fs" + std::to_string(kCodeHalfPt) + "\\cf2 ";
        else {
            p += "\\f0\\fs" + std::to_string(baseHalfPt);
            p += grayAll ? "\\cf2 " : "\\cf0 ";
        }
        if (bold) p += "\\b ";
        if (italic) p += "\\i ";
        if (strike) p += "\\strike ";
        return p;
    };

    std::wstring buf;
    std::string prefix;
    bool prefixDirty = true;

    auto flush = [&]() {
        if (buf.empty()) return;
        if (prefixDirty) { prefix = stylePrefix(); prefixDirty = false; }
        out += prefix;
        AppendEscaped(out, buf, 0, buf.size());
        buf.clear();
    };

    size_t i = 0, n = line.size();
    while (i < n) {
        wchar_t c = line[i];
        if (c == L'\\' && i + 1 < n) {
            buf += line[i + 1];
            i += 2;
            continue;
        }
        if (c == L'*' && i + 1 < n && line[i + 1] == L'*') { flush(); bold = !bold; prefixDirty = true; i += 2; continue; }
        if (c == L'_' && i + 1 < n && line[i + 1] == L'_') { flush(); bold = !bold; prefixDirty = true; i += 2; continue; }
        if (c == L'*') { flush(); italic = !italic; prefixDirty = true; i++; continue; }
        if (c == L'`') { flush(); code = !code; prefixDirty = true; i++; continue; }
        if (c == L'~' && i + 1 < n && line[i + 1] == L'~') { flush(); strike = !strike; prefixDirty = true; i += 2; continue; }
        if (c == L'[') {
            size_t rb = line.find(L']', i + 1);
            if (rb != std::wstring::npos && rb + 1 < n && line[rb + 1] == L'(') {
                size_t rp = line.find(L')', rb + 2);
                if (rp != std::wstring::npos) {
                    flush();
                    std::wstring text = line.substr(i + 1, rb - i - 1);
                    std::wstring url = line.substr(rb + 2, rp - rb - 2);
                    out += "\\plain\\f0\\fs" + std::to_string(baseHalfPt) + "\\ul\\cf3 ";
                    AppendEscaped(out, text, 0, text.size());
                    if (url != text) {
                        out += " (";
                        AppendEscaped(out, url, 0, url.size());
                        out += ")";
                    }
                    out += ' ';
                    prefixDirty = true;
                    buf.clear();
                    i = rp + 1;
                    continue;
                }
            }
        }
        buf += c;
        i++;
    }
    flush();
}

bool IsHrLine(const std::wstring& t)
{
    if (t.size() < 3) return false;
    wchar_t c = t[0];
    if (c != L'-' && c != L'*' && c != L'_') return false;
    size_t count = 0;
    for (wchar_t ch : t) {
        if (ch == c) count++;
        else if (ch != L' ') return false;
    }
    return count >= 3;
}

bool IsTableSepLine(const std::wstring& t)
{
    bool hasDash = false;
    for (wchar_t ch : t) {
        if (ch == L'-') hasDash = true;
        else if (ch != L'|' && ch != L':' && ch != L' ') return false;
    }
    return hasDash;
}

void AppendCodeLine(std::string& out, const std::wstring& line)
{
    out += "\\pard\\f1\\fs18\\cf2 ";
    size_t lead = 0;
    while (lead < line.size() && line[lead] == L' ') lead++;
    for (size_t i = 0; i < lead / 4; i++) out += "\\tab ";
    AppendEscaped(out, line, lead, line.size());
    out += "\\par\n";
}

} // namespace

bool RichLoadLibrary()
{
    static bool tried = false;
    static bool ok = false;
    if (!tried) {
        tried = true;
        ok = LoadLibraryW(L"Msftedit.dll") != nullptr;
    }
    return ok;
}

HWND RichCreate(HWND parent)
{
    if (!RichLoadLibrary()) return nullptr;
    HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                             WS_CHILD | ES_MULTILINE | ES_READONLY |
                             WS_VSCROLL | ES_AUTOVSCROLL | ES_NOHIDESEL,
                             0, 0, 0, 0, parent, nullptr, g_app.inst, nullptr);
    if (h) {
        SendMessageW(h, EM_AUTOURLDETECT, TRUE, 0);
        SendMessageW(h, EM_SETEVENTMASK, 0, ENM_LINK);
        SendMessageW(h, EM_SETBKGNDCOLOR, 0, (LPARAM)CLR_PANEL);
        SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(SL(14), SL(14)));
        LRESULT mask = SendMessageW(h, EM_GETEVENTMASK, 0, 0);
        SendMessageW(h, EM_SETEVENTMASK, 0, mask | ENM_LINK);
    }
    return h;
}

void RichSetText(HWND h, const std::string& rtf)
{
    if (!h) return;
    struct Ctx { const std::string* s; size_t pos; };
    Ctx c{ &rtf, 0 };
    EDITSTREAM es{};
    es.dwCookie = (DWORD_PTR)&c;
    es.pfnCallback = [](DWORD_PTR cookie, LPBYTE buf, LONG cb, LONG* pcb) -> DWORD {
        Ctx* ctx = reinterpret_cast<Ctx*>(cookie);
        size_t remain = ctx->s->size() - ctx->pos;
        size_t n = std::min(remain, (size_t)cb);
        if (n) memcpy(buf, ctx->s->data() + ctx->pos, n);
        ctx->pos += n;
        *pcb = (LONG)n;
        return 0;
    };
    SendMessageW(h, EM_STREAMIN, SF_RTF, (LPARAM)&es);
    SendMessageW(h, EM_SETSEL, 0, 0);
    SendMessageW(h, EM_SCROLLCARET, 0, 0);
}

std::string RtfWrapPlain(const std::wstring& text, bool centered)
{
    std::string out = kRtfHeader;
    size_t i = 0, n = text.size();
    while (i <= n) {
        size_t eol = text.find(L'\n', i);
        if (eol == std::wstring::npos) eol = n;
        size_t e = eol;
        if (e > i && text[e - 1] == L'\r') e--;

        out += centered ? "\\pard\\qc " : "\\pard ";
        AppendEscaped(out, text, i, e);
        out += "\\par\n";

        if (eol >= n) break;
        i = eol + 1;
    }
    out += "}";
    return out;
}

void RichSetPlain(HWND h, const std::wstring& text, bool centered)
{
    RichSetText(h, RtfWrapPlain(text, centered));
}

void RichSetMarkdown(HWND h, const std::wstring& md)
{
    RichSetText(h, RtfFromMarkdown(md));
}

std::string RtfFromMarkdown(const std::wstring& md)
{
    std::string out = kRtfHeader;

    /* split into lines */
    std::vector<std::wstring> lines;
    size_t i = 0, n = md.size();
    while (i <= n) {
        size_t eol = md.find(L'\n', i);
        if (eol == std::wstring::npos) eol = n;
        std::wstring line = md.substr(i, eol - i);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        lines.push_back(line);
        if (eol >= n) break;
        i = eol + 1;
    }

    bool inCode = false;
    for (const auto& line : lines) {
        std::wstring trimmed = line;
        while (!trimmed.empty() && (trimmed.front() == L' ' || trimmed.front() == L'\t'))
            trimmed.erase(trimmed.begin());

        /* fenced code block */
        if (trimmed.rfind(L"```", 0) == 0) {
            inCode = !inCode;
            if (inCode) out += "\\pard\\sb80\\sa40 ";
            out += "\\par\n";
            continue;
        }
        if (inCode) {
            AppendCodeLine(out, line);
            continue;
        }

        if (trimmed.empty()) {
            out += "\\pard\\par\n";
            continue;
        }

        /* headings */
        if (trimmed[0] == L'#') {
            size_t level = 0;
            while (level < trimmed.size() && level < 6 && trimmed[level] == L'#') level++;
            if (level > 0 && level < trimmed.size() && trimmed[level] == L' ') {
                static const int sizes[6] = { 36, 32, 28, 26, 24, 24 };
                int halfPt = sizes[level - 1];
                out += "\\pard\\sb200\\sa80\\keepn ";
                size_t start = level;
                while (start < trimmed.size() && trimmed[start] == L' ') start++;
                AppendInline(out, trimmed.substr(start), halfPt, true, false, false);
                out += "\\par\n";
                out += "\\pard\\sb0\\sa0 ";
                continue;
            }
        }

        /* horizontal rule */
        if (IsHrLine(trimmed)) {
            out += "\\pard\\cf2 ";
            for (int k = 0; k < 28; k++) out += "\\u9472?";
            out += "\\cf0\\par\n";
            continue;
        }

        /* skip table separator rows */
        if (trimmed[0] == L'|' && IsTableSepLine(trimmed)) continue;

        /* table rows: strip pipes, cells separated by tabs */
        if (trimmed[0] == L'|') {
            std::wstring row = trimmed;
            if (!row.empty() && row.front() == L'|') row.erase(row.begin());
            if (!row.empty() && row.back() == L'|') row.pop_back();
            for (auto& ch : row) if (ch == L'|') ch = L'\t';
            out += "\\pard\\sb10\\sa10 ";
            AppendInline(out, row, kBodyHalfPt, false, false, false);
            out += "\\par\n";
            continue;
        }

        /* blockquote */
        if (trimmed[0] == L'>') {
            std::wstring content = trimmed.substr(1);
            if (!content.empty() && content[0] == L' ') content.erase(content.begin());
            out += "\\pard\\li360\\ri240\\cf2 ";
            AppendInline(out, content, kBodyHalfPt, false, true, true);
            out += "\\par\n";
            continue;
        }

        /* bullets */
        if (trimmed.size() >= 2 && (trimmed[0] == L'-' || trimmed[0] == L'*' || trimmed[0] == L'+')
            && trimmed[1] == L' ') {
            out += "\\pard\\li360\\fi-360\\sb20\\sa20 \\bullet\\tab ";
            AppendInline(out, trimmed.substr(2), kBodyHalfPt, false, false, false);
            out += "\\par\n";
            continue;
        }

        out += "\\pard\\sb20\\sa20 ";
        AppendInline(out, line, kBodyHalfPt, false, false, false);
        out += "\\par\n";
    }

    out += "}";
    return out;
}
