// core.h — الحالة المشتركة، قراءة الذاكرة، الفحوصات البنيوية، تمشيط المناطق، محرك التواقيع
#pragma once
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX                 // يمنع ماكرو max/min من كسر std::max / std::min
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <unordered_set>

#define HEX(x) ((unsigned long long)(x))
#define RVA(x) ((unsigned)((x) - G.base))

struct Globals
{
    HANDLE   h = nullptr;
    uint64_t base = 0;
    uint32_t size = 0;
    DWORD    pid = 0;
    int      build = 0;
    char     module[128] = {};
    FILE* log = nullptr;
};
extern Globals G;

void Log(const char* fmt, ...);

template <class T> bool Rd(uint64_t a, T& out)
{
    SIZE_T got = 0;
    return ReadProcessMemory(G.h, (LPCVOID)a, &out, sizeof(T), &got) && got == sizeof(T);
}
template <class T> T Rd(uint64_t a) { T v{}; Rd(a, v); return v; }
bool RdBuf(uint64_t a, void* buf, size_t n);
bool RdVec3(uint64_t a, float v[3]);
uint64_t Rip(uint64_t at, int opLen);

inline bool IsHeap(uint64_t p) { return p > 0x10000 && p < 0x0000700000000000ULL; }
inline bool InModule(uint64_t p) { return p >= G.base && p < G.base + G.size; }
bool VtInModule(uint64_t obj);
bool IsVec3Ok(const float v[3]);
float Dist3(const float a[3], const float b[3]);
bool IsViewMatrix(const float m[16], const float* near1);
bool IsExec(uint64_t a);

// تمشيط مناطق الموديول فقط، مع احترام الحماية
template <class Fn> void ForEachRegion(bool writableOnly, Fn fn)
{
    uint64_t addr = G.base;
    const uint64_t end = G.base + G.size;
    MEMORY_BASIC_INFORMATION mbi{};

    while (addr < end && VirtualQueryEx(G.h, (LPCVOID)addr, &mbi, sizeof(mbi)))
    {
        const uint64_t rbase = (uint64_t)mbi.BaseAddress;
        const uint64_t rend = rbase + (uint64_t)mbi.RegionSize;
        addr = rend;
        if (rbase < G.base || rbase >= end) continue;
        if ((uint64_t)mbi.AllocationBase != G.base) continue;
        if (mbi.State != MEM_COMMIT) continue;
        if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) continue;

        const DWORD w = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        const DWORD r = w | PAGE_READONLY | PAGE_EXECUTE_READ | PAGE_EXECUTE;
        if (writableOnly ? !(mbi.Protect & w) : !(mbi.Protect & r)) continue;

        fn(rbase, rend < end ? rend : end);
    }
}

int  FindAll(const char* sigStr, int maxHits, std::vector<uint64_t>& out);
uint64_t FindPrologue(uint64_t at);
bool HasXref(uint64_t start, uint64_t end, uint64_t target);
uint64_t ScanPointers(bool writableOnly, bool (*pred)(uint64_t));

bool Attach();
uint64_t HashBuild();

// إجماع: نفس القيمة مرتين قبل القبول
template <class F>
bool Consensus(const char* name, F fn, uint64_t& out, bool& stable)
{
    uint64_t got[4] = {};
    int okc = 0;

    for (int t = 0; t < 4 && okc < 2; ++t)
    {
        uint64_t v = 0;
        if (fn(v) && v)
        {
            bool dup = false;
            for (int i = 0; i < okc; ++i) if (got[i] == v) dup = true;
            if (!dup) got[okc++] = v;
        }
        if (okc < 2) Sleep(120);
    }
    if (!okc) { Log("[-] %-18s unresolved", name); return false; }

    out = got[0];
    stable = okc >= 2 && got[0] == got[1];
    Log("%s %-18s +0x%X%s", stable ? "[OK]" : "[!!]", name, RVA(out), stable ? "" : "  unstable");
    return true;
}