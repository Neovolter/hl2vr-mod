#include "scan.h"
#include <windows.h>
#include <string.h>
#include <vector>

bool ModuleInfo::Load(const char *name)
{
    HMODULE h = GetModuleHandleA(name);
    if (!h)
        return false;
    base = (uint8_t *)h;
    auto dos = (IMAGE_DOS_HEADER *)base;
    auto nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    size = nt->OptionalHeader.SizeOfImage;
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
    {
        if (!memcmp(sec[i].Name, ".text", 5))
        {
            text = base + sec[i].VirtualAddress;
            textSize = sec[i].Misc.VirtualSize;
        }
    }
    return text != nullptr;
}

static void Parse(const char *p, std::vector<int> &out)
{
    while (*p)
    {
        while (*p == ' ') p++;
        if (!*p) break;
        if (p[0] == '?') { out.push_back(-1); p += (p[1] == '?') ? 2 : 1; continue; }
        out.push_back((int)strtoul(p, nullptr, 16));
        p += 2;
    }
}

uint8_t *FindUnique(const ModuleInfo &m, const char *pattern, int *count)
{
    std::vector<int> pat;
    Parse(pattern, pat);
    uint8_t *found = nullptr;
    int n = 0;
    if (!m.text || pat.empty()) { if (count) *count = 0; return nullptr; }
    uint8_t *end = m.text + m.textSize - pat.size();
    int first = pat[0];
    for (uint8_t *p = m.text; p <= end; p++)
    {
        if (first >= 0 && *p != first) continue;
        size_t k = 1;
        for (; k < pat.size(); k++)
            if (pat[k] >= 0 && p[k] != pat[k]) break;
        if (k == pat.size()) { n++; found = p; if (n > 1) break; }
    }
    if (count) *count = n;
    return n == 1 ? found : nullptr;
}

uint8_t *FindString(const ModuleInfo &m, const char *s)
{
    size_t l = strlen(s) + 1;
    for (uint8_t *p = m.base; p + l < m.base + m.size; p++)
    {
        if (*p == (uint8_t)s[0] && !memcmp(p, s, l) && (p == m.base || p[-1] == 0))
            return p;
    }
    return nullptr;
}

uint8_t *FindPushImm(uint8_t *from, int len, uint32_t value)
{
    for (int i = 0; i < len - 5; i++)
        if (from[i] == 0x68 && *(uint32_t *)(from + i + 1) == value)
            return from + i;
    return nullptr;
}

uint8_t *NextCallTarget(uint8_t *from, int len, uint8_t **callSite)
{
    for (int i = 0; i < len - 5; i++)
    {
        if (from[i] == 0xE8)
        {
            if (callSite) *callSite = from + i;
            return from + i + 5 + *(int32_t *)(from + i + 1);
        }
    }
    return nullptr;
}

void **FindVtableRTTI(const ModuleInfo &m, const char *mangled)
{
    uint8_t *td = FindString(m, mangled);
    if (!td)
        return nullptr;
    uint32_t tdVa = (uint32_t)(td - 8);
    // CompleteObjectLocator: signature(0) offset(0) cdOffset pTypeDescriptor pClassHierarchy
    for (uint8_t *p = m.base; p + 20 < m.base + m.size; p += 4)
    {
        if (*(uint32_t *)(p + 12) != tdVa || *(uint32_t *)p != 0 || *(uint32_t *)(p + 4) != 0)
            continue;
        uint32_t col = (uint32_t)p;
        for (uint8_t *q = m.base; q + 8 < m.base + m.size; q += 4)
        {
            if (*(uint32_t *)q == col && m.InText(*(void **)(q + 4)))
                return (void **)(q + 4);
        }
    }
    return nullptr;
}

int VtableIndexOf(void **vtable, void *fn, int maxEntries)
{
    __try
    {
        for (int i = 0; i < maxEntries; i++)
            if (vtable[i] == fn) return i;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return -1;
}
