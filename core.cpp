#include "core.h"

Globals G;

void Log(const char* fmt, ...)
{
    char b[2048];
    va_list ap; va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    printf("%s\n", b);
    if (G.log) { fprintf(G.log, "%s\n", b); fflush(G.log); }
}

bool RdBuf(uint64_t a, void* buf, size_t n)
{
    SIZE_T got = 0;
    return ReadProcessMemory(G.h, (LPCVOID)a, buf, n, &got) && got == n;
}
bool RdVec3(uint64_t a, float v[3]) { return RdBuf(a, v, 12); }

uint64_t Rip(uint64_t at, int opLen)
{
    const int32_t d = Rd<int32_t>(at + opLen);
    if (!d) return 0;
    return (uint64_t)(at + opLen + 4 + (int64_t)d);
}

bool VtInModule(uint64_t obj)
{
    if (!IsHeap(obj)) return false;
    return InModule(Rd<uint64_t>(obj));
}

bool IsVec3Ok(const float v[3])
{
    for (float f : { v[0], v[1], v[2] })
        if (!std::isfinite(f) || fabsf(f) > 1.0e5f) return false;
    const float l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    return l > 1.f && l < 1.0e8f;
}

float Dist3(const float a[3], const float b[3])
{
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

// مصفوفة CViewport: الأعمدة 1/2/3 متعامدة وطولها 1، والإزاحة في الصف الأخير قريبة من الكاميرا
bool IsViewMatrix(const float m[16], const float* near1)
{
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(m[i]) || fabsf(m[i]) > 1.0e6f) return false;

    const float a[3] = { m[1], m[5], m[9] };
    const float b[3] = { m[2], m[6], m[10] };
    const float c[3] = { m[3], m[7], m[11] };

    for (const float* v : { a, b, c })
    {
        const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l < 0.90f || l > 1.10f) return false;
    }
    const float d01 = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const float d02 = a[0] * c[0] + a[1] * c[1] + a[2] * c[2];
    const float d12 = b[0] * c[0] + b[1] * c[1] + b[2] * c[2];
    if (fabsf(d01) > 0.15f || fabsf(d02) > 0.15f || fabsf(d12) > 0.15f) return false;

    const float t[3] = { m[13], m[14], m[15] };
    if (!IsVec3Ok(t)) return false;
    if (near1 && Dist3(t, near1) > 500.f) return false;
    return true;
}

bool IsExec(uint64_t a)
{
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQueryEx(G.h, (LPCVOID)a, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD x = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (mbi.Protect & x) != 0;
}

// ---------------------------------------------------------------- التواقيع
struct Sig { std::vector<uint8_t> b, must; };

static bool ParseSig(const char* s, Sig& out)
{
    out.b.clear(); out.must.clear();
    for (const char* p = s; *p;)
    {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (*p == '?')
        {
            out.b.push_back(0); out.must.push_back(0);
            while (*p && *p != ' ') ++p;
            continue;
        }
        char* e = nullptr;
        const unsigned long v = strtoul(p, &e, 16);
        if (e == p || v > 0xFF) return false;
        out.b.push_back((uint8_t)v); out.must.push_back(1);
        p = e;
    }
    return out.b.size() >= 6;
}

// must = 1 يعني قارن، must = 0 يعني wildcard (هذا كان معكوساً عندك)
static inline bool MatchAt(const Sig& s, const uint8_t* p)
{
    for (size_t k = 0; k < s.b.size(); ++k)
        if (s.must[k] && p[k] != s.b[k]) return false;
    return true;
}

int FindAll(const char* sigStr, int maxHits, std::vector<uint64_t>& out)
{
    Sig s;
    if (!ParseSig(sigStr, s)) { Log("[-] bad sig: %s", sigStr); return 0; }

    const size_t n = s.b.size(), CH = 0x100000;
    ForEachRegion(false, [&](uint64_t start, uint64_t end)
        {
            if ((int)out.size() >= maxHits) return;
            std::vector<uint8_t> buf(CH + n);
            for (uint64_t a = start; a < end && (int)out.size() < maxHits; a += CH)
            {
                const size_t want = (size_t)std::min<uint64_t>(CH + n, end - a);
                SIZE_T got = 0;
                if (!ReadProcessMemory(G.h, (LPCVOID)a, buf.data(), want, &got) || got < n) continue;
                for (size_t i = 0; i + n <= got && (int)out.size() < maxHits; ++i)
                    if (MatchAt(s, buf.data() + i)) out.push_back(a + i);
            }
        });
    return (int)out.size();
}

uint64_t FindPrologue(uint64_t at)
{
    const uint64_t floor = at > 0x1000 ? at - 0x1000 : 0;
    for (uint64_t a = at; a > floor; --a)
    {
        const uint8_t c = Rd<uint8_t>(a);
        if (c == 0xCC && Rd<uint8_t>(a + 1) != 0xCC) return a + 1;
        if (Rd<uint8_t>(a - 1) == 0xC3 && c != 0xCC) return a;
        if (c == 0x48 && Rd<uint8_t>(a + 1) == 0x89 && Rd<uint8_t>(a + 2) == 0x5C && Rd<uint8_t>(a + 3) == 0x24) return a;
        if (c == 0x48 && Rd<uint8_t>(a + 1) == 0x8B && Rd<uint8_t>(a + 2) == 0xC4) return a;
        if (c == 0x40 && (Rd<uint8_t>(a + 1) == 0x53 || Rd<uint8_t>(a + 1) == 0x55)) return a;
        if (c == 0x48 && Rd<uint8_t>(a + 1) == 0x83 && Rd<uint8_t>(a + 2) == 0xEC) return a;
    }
    return 0;
}

bool HasXref(uint64_t start, uint64_t end, uint64_t target)
{
    for (uint64_t a = start; a + 7 < end; ++a)
    {
        const uint8_t o = Rd<uint8_t>(a), o2 = Rd<uint8_t>(a + 1);
        const bool mov = (o == 0x48 && (o2 == 0x8B || o2 == 0x8D || o2 == 0x89 || o2 == 0x39 || o2 == 0x3B));
        const bool mov4 = (o == 0x4C && (o2 == 0x8B || o2 == 0x8D));
        const bool cmp = (o == 0x80 || o == 0x38 || o == 0x39 || o == 0x3B);
        if (!mov && !mov4 && !cmp) continue;
        if (Rip(a, 2) == target) return true;
    }
    return false;
}

uint64_t ScanPointers(bool writableOnly, bool (*pred)(uint64_t))
{
    uint64_t found = 0;
    ForEachRegion(writableOnly, [&](uint64_t s, uint64_t e)
        {
            if (found) return;
            std::vector<uint8_t> buf(0x100000 + 8);
            for (uint64_t a = s; a < e && !found; a += 0x100000)
            {
                const size_t want = (size_t)std::min<uint64_t>(0x100000 + 8, e - a);
                SIZE_T got = 0;
                if (!ReadProcessMemory(G.h, (LPCVOID)a, buf.data(), want, &got) || got < 8) continue;
                for (size_t i = 0; i + 8 <= got; i += 8)
                {
                    uint64_t v = 0; memcpy(&v, buf.data() + i, 8);
                    if (IsHeap(v) && pred(a + i)) { found = a + i; break; }
                }
            }
        });
    return found;
}

// ---------------------------------------------------------------- العملية
static DWORD FindTarget()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    DWORD pid = 0;

    if (Process32FirstW(snap, &pe))
        do {
            char n[260] = {};
            WideCharToMultiByte(CP_UTF8, 0, pe.szExeFile, -1, n, sizeof(n), nullptr, nullptr);
            std::string s(n);
            std::transform(s.begin(), s.end(), s.begin(), ::tolower);
            if (s.find("process.exe") != std::string::npos && s.find("fivem") != std::string::npos)
            {
                pid = pe.th32ProcessID; break;
            }
        } while (Process32NextW(snap, &pe));

    CloseHandle(snap);
    return pid;
}

static bool GetMainModule(DWORD pid, uint64_t& base)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return false;

    MODULEENTRY32W me{}; me.dwSize = sizeof(me);
    bool ok = false;
    if (Module32FirstW(snap, &me))
    {
        base = (uint64_t)me.modBaseAddr;
        WideCharToMultiByte(CP_UTF8, 0, me.szModule, -1, G.module, sizeof(G.module), nullptr, nullptr);
        ok = true;
    }
    CloseHandle(snap);
    return ok;
}

static uint32_t RealSize(uint64_t base)
{
    uint32_t total = 0;
    uint64_t addr = base;
    MEMORY_BASIC_INFORMATION mbi{};

    while (VirtualQueryEx(G.h, (LPCVOID)addr, &mbi, sizeof(mbi)))
    {
        if ((uint64_t)mbi.AllocationBase != base || mbi.Type != MEM_IMAGE) break;
        const uint64_t end = (uint64_t)mbi.BaseAddress + mbi.RegionSize;
        total = (uint32_t)(end - base);
        if (total > 0x40000000) break;
        addr = end;
    }
    return total;
}

bool Attach()
{
    G.pid = FindTarget();
    if (!G.pid) { Log("[-] FiveM_GTAProcess غير موجود - ادخل سيرفر واطلع بشخصية"); return false; }

    G.h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, G.pid);
    if (!G.h) { Log("[-] OpenProcess فشل (شغّل كمسؤول)"); return false; }

    if (!GetMainModule(G.pid, G.base)) { Log("[-] ما لقيت الموديول"); return false; }
    G.size = RealSize(G.base);

    const char* p = strstr(G.module, "_b");
    G.build = p ? atoi(p + 2) : 0;

    Log("[i] %s build=%d pid=%lu base=0x%llX size=0x%X",
        G.module, G.build, G.pid, HEX(G.base), G.size);
    return G.base && G.size >= 0x1000000;
}

// ---------------------------------------------------------------- بصمة البيلد
static uint64_t Fnv1a(const void* d, size_t n, uint64_t h = 0xcbf29ce484222325ULL)
{
    const uint8_t* p = (const uint8_t*)d;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}

uint64_t HashBuild()
{
    uint8_t hdr[0x400] = {};
    if (!RdBuf(G.base, hdr, sizeof(hdr))) return 0;

    uint64_t h = Fnv1a(hdr, sizeof(hdr));
    const uint32_t lfanew = *(const uint32_t*)(hdr + 0x3C);
    if (lfanew && lfanew < 0x400)
    {
        h = Fnv1a(hdr + lfanew + 0x08, 4, h);
        h = Fnv1a(hdr + lfanew + 0x40, 4, h);
    }
    uint8_t text[0x1000] = {};
    if (RdBuf(G.base + 0x1000, text, sizeof(text))) h = Fnv1a(text, sizeof(text), h);
    h = Fnv1a(&G.size, sizeof(G.size), h);
    return h;
}