#include "docx_text.h"
#include "shared/clib_api.h"
#include "shared/strutil.h"

#include <string>
#include <cctype>

namespace {

bool IsNameChar(char c)
{
    return isalnum((unsigned char)c) || c == '_' || c == ':' || c == '-';
}

std::string DecodeXmlEntities(const std::string& in)
{
    std::string out;
    out.reserve(in.size());
    size_t i = 0, n = in.size();
    while (i < n) {
        if (in[i] != '&') { out += in[i++]; continue; }
        size_t semi = in.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) { out += in[i++]; continue; }
        std::string ent = in.substr(i + 1, semi - i - 1);
        if (ent == "amp") out += '&';
        else if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (!ent.empty() && ent[0] == '#') {
            uint32_t cp = 0;
            if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X')) {
                for (size_t k = 2; k < ent.size(); k++) {
                    char c = ent[k];
                    if (!isxdigit((unsigned char)c)) { cp = 0; break; }
                    cp = cp * 16 + (uint32_t)(isdigit((unsigned char)c) ? c - '0' : (tolower(c) - 'a' + 10));
                }
            } else {
                for (size_t k = 1; k < ent.size(); k++) {
                    char c = ent[k];
                    if (!isdigit((unsigned char)c)) { cp = 0; break; }
                    cp = cp * 10 + (uint32_t)(c - '0');
                }
            }
            if (cp >= 0x20) {
                /* encode as UTF-8 */
                if (cp < 0x80) out += (char)cp;
                else if (cp < 0x800) {
                    out += (char)(0xC0 | (cp >> 6));
                    out += (char)(0x80 | (cp & 0x3F));
                } else if (cp < 0x10000) {
                    out += (char)(0xE0 | (cp >> 12));
                    out += (char)(0x80 | ((cp >> 6) & 0x3F));
                    out += (char)(0x80 | (cp & 0x3F));
                } else if (cp < 0x110000) {
                    out += (char)(0xF0 | (cp >> 18));
                    out += (char)(0x80 | ((cp >> 12) & 0x3F));
                    out += (char)(0x80 | ((cp >> 6) & 0x3F));
                    out += (char)(0x80 | (cp & 0x3F));
                }
            }
        } else {
            out += in.substr(i, semi - i + 1);
        }
        i = semi + 1;
    }
    return out;
}

} // namespace

bool DocxExtractText(const std::vector<uint8_t>& docx, std::wstring& outText)
{
    outText.clear();
    if (docx.empty() || !clib.IsLoaded()) return false;

    void* xml = nullptr;
    size_t xmlSize = 0;
    if (clib.ZipReadEntryMem(docx.data(), docx.size(), "word/document.xml", &xml, &xmlSize) != CLIB_OK)
        return false;

    std::string s((const char*)xml, xmlSize);
    clib.FreeMem(xml);

    std::string text;
    text.reserve(xmlSize / 8);
    bool inText = false;
    size_t i = 0, n = s.size();

    while (i < n) {
        char c = s[i];
        if (c == '<') {
            size_t gt = s.find('>', i + 1);
            if (gt == std::string::npos) break;
            std::string tag = s.substr(i + 1, gt - i - 1);
            i = gt + 1;

            bool closing = !tag.empty() && tag[0] == '/';
            size_t k = closing ? 1 : 0;
            std::string name;
            while (k < tag.size() && IsNameChar(tag[k])) name += tag[k++];

            if (name == "w:t") {
                inText = !closing;
            } else if (name == "w:tab") {
                text += '\t';
            } else if (name == "w:br" || name == "w:cr") {
                text += '\n';
            } else if (name == "w:p" && closing) {
                text += '\n';
            } else if (name == "w:tc" && closing) {
                text += '\t';
            }
            continue;
        }
        if (inText) {
            size_t lt = s.find('<', i);
            if (lt == std::string::npos) lt = n;
            text.append(s, i, lt - i);
            i = lt;
        } else {
            i++;
        }
    }

    std::string decoded = DecodeXmlEntities(text);
    outText = su::NormalizeNewlines(su::Utf8ToWide(decoded));
    /* squeeze runs of blank paragraphs into one */
    for (int guard = 0; guard < 3; guard++) {
        size_t p = 0;
        while ((p = outText.find(L"\r\n\r\n\r\n", p)) != std::wstring::npos)
            outText.replace(p, 6, L"\r\n\r\n");
    }
    if (outText.empty()) outText = L"（文档为空 / empty document）";
    return true;
}
