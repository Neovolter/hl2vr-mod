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
    if (count) *count = 0;

    const size_t patternSize = pat.size();
    if (!m.text || patternSize == 0 || patternSize > m.textSize)
        return nullptr;

    size_t anchor = 0;
    while (anchor < patternSize && pat[anchor] < 0)
        ++anchor;
    if (anchor == patternSize)
        return nullptr; // An all-wildcard pattern cannot be unique.

    const uint8_t expected = (uint8_t)pat[anchor];
    uint8_t *candidate = m.text + anchor;
    uint8_t *const last = m.text + (m.textSize - patternSize) + anchor;
    uint8_t *found = nullptr;
    int hits = 0;
    while (candidate <= last)
    {
        candidate = (uint8_t *)memchr(candidate, expected, (size_t)(last - candidate) + 1);
        if (!candidate)
            break;

        uint8_t *start = candidate - anchor;
        size_t i = 0;
        for (; i < patternSize; ++i)
            if (pat[i] >= 0 && start[i] != (uint8_t)pat[i])
                break;
        if (i == patternSize)
        {
            found = start;
            if (++hits > 1)
                break;
        }
        ++candidate;
    }

    if (count) *count = hits;
    return hits == 1 ? found : nullptr;
}

uint8_t *FindString(const ModuleInfo &m, const char *s)
{
    if (!m.base || !s)
        return nullptr;
    const size_t length = strlen(s) + 1;
    if (length > m.size)
        return nullptr;

    uint8_t *candidate = m.base;
    uint8_t *const last = m.base + (m.size - length);
    while (candidate <= last)
    {
        candidate = (uint8_t *)memchr(candidate, (uint8_t)s[0], (size_t)(last - candidate) + 1);
        if (!candidate)
            return nullptr;
        if (!memcmp(candidate, s, length) && (candidate == m.base || candidate[-1] == 0))
            return candidate;
        ++candidate;
    }
    return nullptr;
}

uint8_t *FindPushImm(uint8_t *from, int len, uint32_t value)
{
    for (int i = 0; from && i <= len - 5; i++)
        if (from[i] == 0x68 && *(uint32_t *)(from + i + 1) == value)
            return from + i;
    return nullptr;
}

uint8_t *NextCallTarget(uint8_t *from, int len, uint8_t **callSite)
{
    for (int i = 0; from && i <= len - 5; i++)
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
