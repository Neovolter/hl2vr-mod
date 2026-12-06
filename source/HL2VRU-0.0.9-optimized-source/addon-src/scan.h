#pragma once
#include <stdint.h>

struct ModuleInfo
{
    uint8_t *base = nullptr;
    uint32_t size = 0;
    uint8_t *text = nullptr;
    uint32_t textSize = 0;
    bool Load(const char *name);
    bool InText(const void *p) const { return (const uint8_t *)p >= text && (const uint8_t *)p < text + textSize; }
};

// pattern: "55 8B EC ?? ..." ; returns nullptr unless exactly one match
uint8_t *FindUnique(const ModuleInfo &m, const char *pattern, int *count = nullptr);
// find an ASCII string (with terminating zero) in the module image
uint8_t *FindString(const ModuleInfo &m, const char *s);
// within [from, from+len) find "push imm32" of value; returns address of the push
uint8_t *FindPushImm(uint8_t *from, int len, uint32_t value);
// first E8 call after 'from' (within len); returns call target
uint8_t *NextCallTarget(uint8_t *from, int len, uint8_t **callSite = nullptr);
// primary vtable (subobject offset 0) of a class via MSVC RTTI, e.g. ".?AVCHL2_VRPlayer@@"
void **FindVtableRTTI(const ModuleInfo &m, const char *mangled);
// index of function 'fn' inside vtable (searches first maxEntries); -1 if absent
int VtableIndexOf(void **vtable, void *fn, int maxEntries);
