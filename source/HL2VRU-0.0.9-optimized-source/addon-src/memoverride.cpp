#include "tier0/memalloc.h"
#include <new>
#include <string.h>

static void *Alloc(size_t size)
{
    return g_pMemAlloc->Alloc(size);
}

extern "C"
{
void *malloc(size_t size)
{
    return Alloc(size);
}

void free(void *memory)
{
    if (memory)
        g_pMemAlloc->Free(memory);
}

void *realloc(void *memory, size_t size)
{
    return memory ? g_pMemAlloc->Realloc(memory, size) : Alloc(size);
}

void *calloc(size_t count, size_t size)
{
    if (size && count > (size_t)-1 / size)
        return nullptr;
    size_t bytes = count * size;
    void *memory = Alloc(bytes);
    if (memory)
        memset(memory, 0, bytes);
    return memory;
}

void *_malloc_base(size_t size)
{
    return Alloc(size);
}

void _free_base(void *memory)
{
    free(memory);
}

void *_realloc_base(void *memory, size_t size)
{
    return realloc(memory, size);
}

void *_calloc_base(size_t count, size_t size)
{
    return calloc(count, size);
}

void *_recalloc_base(void *memory, size_t count, size_t size)
{
    if (size && count > (size_t)-1 / size)
        return nullptr;
    size_t bytes = count * size;
    if (!memory)
        return calloc(count, size);
    size_t oldBytes = g_pMemAlloc->GetSize(memory);
    void *result = realloc(memory, bytes);
    if (result && bytes > oldBytes)
        memset((char *)result + oldBytes, 0, bytes - oldBytes);
    return result;
}

size_t _msize_base(void *memory) noexcept
{
    return g_pMemAlloc->GetSize(memory);
}

size_t _msize(void *memory)
{
    return _msize_base(memory);
}

size_t msize(void *memory)
{
    return _msize_base(memory);
}

void *_heap_alloc(size_t size)
{
    return Alloc(size);
}

void *__cdecl _nh_malloc(size_t size, int)
{
    return Alloc(size);
}

int _heapchk()
{
    return g_pMemAlloc->heapchk();
}

int _heapmin()
{
    return 1;
}

int __cdecl _heap_init()
{
    return g_pMemAlloc != nullptr;
}

void __cdecl _heap_term()
{
}
}

void *__cdecl operator new(size_t size)
{
    return Alloc(size);
}

void *__cdecl operator new[](size_t size)
{
    return Alloc(size);
}

void __cdecl operator delete(void *memory)
{
    free(memory);
}

void __cdecl operator delete[](void *memory)
{
    free(memory);
}

void __cdecl operator delete(void *memory, size_t)
{
    free(memory);
}

void __cdecl operator delete[](void *memory, size_t)
{
    free(memory);
}
