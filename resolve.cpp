#include "core.h"
#include "patterns.h"
#include "resolve.h"
#include "output.h"

Dump g_dump;

// ---------------------------------------------------------------- قائمة الـpeds
static int CountValid(uint64_t arr, int cnt, int limit)
{
    const int n = cnt < limit ? cnt : limit;
    int hits = 0;
    for (int i = 0; i < n; ++i)
        if (VtInModule(Rd<uint64_t>(arr + (uint64_t)i * 0x10))) ++hits;
    return hits;
}

int Density(uint64_t arr, int cnt) { return CountValid(arr, cnt, 64); }

bool ValidList(uint64_t arr, int cnt)
{
    if (!IsHeap(arr) || cnt < 2 || cnt > 4096) return false;
    return CountValid(arr, cnt, 512) >= 2;
}

bool PedInList(uint64_t ped, uint64_t arr, int cnt)
{
    if (!ped || !arr || cnt <= 0) return false;
    const int n = cnt < 4096 ? cnt : 4096;
    for (int i = 0; i < n; ++i)
        if (Rd<uint64_t>(arr + (uint64_t)i * 0x10) == ped) return true;
    return false;
}

// العدّاد في atArray هو uint16 (count ثم capacity)، ولازم نجرّب 16 و32
static int ReadCount(uint64_t at, uint32_t cs)
{
    const uint16_t c16 = Rd<uint16_t>(at + cs);
    if (c16 >= 2 && c16 <= 4096) return c16;

    const int c32 = Rd<int>(at + cs);
    if (c32 >= 2 && c32 <= 4096) return c32;
    return 0;
}

void CollectCands(uint64_t ifc, std::vector<Cand>& out)
{
    if (!IsHeap(ifc)) return;
    for (uint32_t o = 0x80; o <= 0x240; o += 8)
    {
        const uint64_t arr = Rd<uint64_t>(ifc + o);
        for (uint32_t cs : { 8u, 0xCu })
        {
            const int cnt = ReadCount(ifc + o, cs);
            if (!cnt || !ValidList(arr, cnt)) continue;
            out.push_back({ o, o + cs, arr, cnt, Density(arr, cnt), false });
        }
        for (uint32_t cs : { 0u, 4u })
        {
            const int cnt = ReadCount(ifc + o + 0x1000, cs);
            if (!cnt || !ValidList(ifc + o, cnt)) continue;
            out.push_back({ o, o + 0x1000 + cs, ifc + o, cnt, Density(ifc + o, cnt), false });
        }
    }
}

bool PickListForPed(uint64_t ifc, uint64_t ped, PedList& out, uint32_t childOff)
{
    std::vector<Cand> c;
    CollectCands(ifc, c);
    if (c.empty()) return false;

    auto score = [](const Cand& k)
        {
            int s = k.valid * 4;
            if (k.off == 0x100 || k.off == 0xA0 || k.off == 0x90) s += 40;
            return s;
        };

    if (ped)
        for (Cand& k : c) k.hasPed = PedInList(ped, k.arr, k.cnt);

    const Cand* best = nullptr;
    for (const Cand& k : c)
        if (k.hasPed && (!best || score(k) > score(*best))) best = &k;

    bool weak = false;
    if (!best)
    {
        for (const Cand& k : c)
            if (!best || score(k) > score(*best)) best = &k;
        weak = true;
    }
    if (!best) return false;

    out.ifc = ifc; out.arr = best->arr; out.cnt = best->cnt;
    out.listOff = best->off; out.cntOff = best->cntOff; out.childOff = childOff;
    out.weak = weak;
    return true;
}

// الواجهة الحقيقية عندها الواجهتان 0x10 و0x18 كلتاهما بقوائم
bool PredReplay(uint64_t g)
{
    const uint64_t r = Rd<uint64_t>(g);
    if (!VtInModule(r)) return false;

    std::vector<Cand> a, b;
    CollectCands(Rd<uint64_t>(r + 0x10), a);
    CollectCands(Rd<uint64_t>(r + 0x18), b);
    return !a.empty() && !b.empty();
}

static bool TryChildren(uint64_t g, uint64_t ped, PedList& pl, bool membershipOnly, bool child18Only)
{
    const uint64_t r = Rd<uint64_t>(g);
    if (!VtInModule(r)) return false;

    for (uint32_t k : { 0x18u, 0x10u, 0x20u, 0x28u })
    {
        if (child18Only && k != 0x18) continue;
        if (!PickListForPed(Rd<uint64_t>(r + k), ped, pl, k)) continue;
        if (membershipOnly && pl.weak) continue;
        return true;
    }
    return false;
}

uint64_t ResolveReplay(uint64_t localPed, PedList& pl, bool verbose)
{
    std::vector<uint64_t> hits;
    CollectAll("ReplayInterface", 24, hits);
    if (verbose) Log("[i] replay sig hits = %zu", hits.size());

    std::vector<uint64_t> cands;
    for (uint64_t a : hits)
    {
        const uint64_t g = Rip(a, 3);
        if (g && VtInModule(Rd<uint64_t>(g))) cands.push_back(g);
    }

    for (int stage = 0; stage < 4; ++stage)
        for (uint64_t g : cands)
            if (TryChildren(g, localPed, pl, stage < 2, stage == 0 || stage == 2))
                return g;

    const uint64_t g = ScanPointers(true, [](uint64_t a) { return PredReplay(a); });
    if (!g) return 0;
    if (verbose) Log("[i] scan hit +0x%X", RVA(g));

    for (int stage = 0; stage < 4; ++stage)
        if (TryChildren(g, localPed, pl, stage < 2, stage == 0 || stage == 2))
            return g;
    return 0;
}

// ---------------------------------------------------------------- العالم والـped
bool PredWorld(uint64_t g)
{
    const uint64_t w = Rd<uint64_t>(g);
    if (!VtInModule(w)) return false;
    const uint64_t p = Rd<uint64_t>(w + 0x8);
    if (!VtInModule(p)) return false;
    float v[3];
    return RdVec3(p + 0x90, v) && IsVec3Ok(v);
}

uint64_t ResolveWorld()
{
    std::vector<uint64_t> hits;
    CollectAll("World", 8, hits);
    for (uint64_t h : hits)
    {
        const uint64_t g = Rip(h, 3);
        if (g && PredWorld(g)) return g;
    }
    return ScanPointers(true, PredWorld);
}

static uint64_t RefreshPed(uint64_t& world)
{
    if (world)
    {
        const uint64_t p = Rd<uint64_t>(Rd<uint64_t>(world) + 8);
        if (VtInModule(p)) return p;
    }
    world = ResolveWorld();
    if (!world) return 0;
    const uint64_t p = Rd<uint64_t>(Rd<uint64_t>(world) + 8);
    return VtInModule(p) ? p : 0;
}

uint64_t ResolveNavigation(uint64_t ped, const float pos[3])
{
    for (uint32_t off = 0x20; off <= 0x200; off += 8)
    {
        const uint64_t nav = Rd<uint64_t>(ped + off);
        if (!IsHeap(nav)) continue;
        float v[3];
        if (!RdVec3(nav + 0x50, v) || !IsVec3Ok(v)) continue;
        if (Dist3(v, pos) < 5.f) return off;
    }
    return 0;
}

uint64_t ResolvePedPos(uint64_t ped, uint64_t list, int cnt)
{
    float ref[3];
    const uint64_t nav = Rd<uint64_t>(ped + 0x30);
    const bool haveNav = IsHeap(nav) && RdVec3(nav + 0x50, ref) && IsVec3Ok(ref);

    float self[3];
    if (RdVec3(ped + 0x90, self) && IsVec3Ok(self) && (!haveNav || Dist3(self, ref) < 5.f))
        return 0x90;

    uint32_t best = 0; int bestHits = 0;
    for (uint32_t off = 0x20; off <= 0x400; off += 8)
    {
        float a[3];
        if (!RdVec3(ped + off, a) || !IsVec3Ok(a)) continue;
        if (haveNav && Dist3(a, ref) > 5.f) continue;

        int hits = 1;
        for (int i = 0; i < cnt && hits < 6; ++i)
        {
            const uint64_t o = Rd<uint64_t>(list + (uint64_t)i * 0x10);
            if (!IsHeap(o) || o == ped) continue;
            float b[3];
            if (!RdVec3(o + off, b) || !IsVec3Ok(b)) continue;
            if (Dist3(b, a) < 1500.f) ++hits;
        }
        if (hits > bestHits) { bestHits = hits; best = off; }
    }
    return bestHits >= 2 ? best : 0;
}

// ---------------------------------------------------------------- الحقول
uint64_t ResolveHealth(uint64_t ped, uint64_t& maxOut)
{
    uint64_t best = 0; int bestScore = -1;
    for (uint32_t off = 0x240; off <= 0x340; off += 4)
    {
        const float h = Rd<float>(ped + off), m = Rd<float>(ped + off + 4);
        if (!(h >= 1.f && h < 5000.f) || !(m > 1.f && m < 5000.f) || m < h - 1.f) continue;

        int score = 0;
        if (off >= 0x27C && off <= 0x288) score += 10;   // 0x280 هو الصح
        if (fabsf(h - m) < 0.5f) score += 4;
        if (fabsf(h - 200.f) < 60.f) score += 3;
        if (score > bestScore) { bestScore = score; best = off; }
    }
    if (best) maxOut = best + 4;
    return best;
}

uint64_t ResolveArmor(uint64_t ped)
{
    for (uint32_t off = 0x1400; off <= 0x1600; off += 4)
    {
        const float f = Rd<float>(ped + off);
        const int   i = Rd<int>(ped + off);
        if (!(f > 0.f && f <= 100.f) || i < 0 || i > 100) continue;
        if (fabsf(f - (float)i) > 0.5f) continue;
        return off;
    }
    return 0;
}

bool ValidPlayerInfo(uint64_t pi, uint32_t nameOff, uint32_t idOff, int* idOut)
{
    if (!VtInModule(pi)) return false;

    char name[32] = {};
    if (!RdBuf(pi + nameOff, name, sizeof(name) - 1)) return false;
    int printable = 0;
    for (int i = 0; i < 24 && name[i]; ++i)
        if (name[i] >= 0x20 && name[i] < 0x7F) ++printable;
    if (printable < 1) return false;

    const int id = Rd<int>(pi + idOff);
    if (id <= 0 || id > 1023) return false;
    if (idOut) *idOut = id;
    return true;
}

bool ResolvePlayerInfo(uint64_t ped, uint64_t list, int cnt,
    uint64_t& piOff, uint32_t& nameOff, uint32_t& idOff)
{
    for (uint32_t off = 0x1000; off <= 0x1200; off += 8)
    {
        const uint64_t pi = Rd<uint64_t>(ped + off);
        if (!IsHeap(pi)) continue;

        for (uint32_t no : { 0x100u, 0x20u, 0x18u })
            for (uint32_t io : { 0xE8u, 0x88u, 0x98u })
            {
                int id = 0;
                if (!ValidPlayerInfo(pi, no, io, &id)) continue;

                int dup = 0;
                for (int i = 0; i < cnt && dup < 2; ++i)
                {
                    const uint64_t o = Rd<uint64_t>(list + (uint64_t)i * 0x10);
                    if (!IsHeap(o) || o == ped) continue;
                    const uint64_t op = Rd<uint64_t>(o + off);
                    if (IsHeap(op) && Rd<int>(op + io) == id) ++dup;
                }
                if (dup) continue;

                piOff = off; nameOff = no; idOff = io;
                return true;
            }
    }
    return false;
}

uint64_t ResolveFrag(uint64_t ped)
{
    for (uint32_t off = 0x1000; off <= 0x1600; off += 8)
    {
        const uint64_t p = Rd<uint64_t>(ped + off);
        if (!IsHeap(p)) continue;
        const uint64_t q = Rd<uint64_t>(p + 0x68);
        if (!IsHeap(q)) continue;
        if (!IsHeap(Rd<uint64_t>(q + 0x178))) continue;
        return off;
    }
    return 0;
}

uint64_t ResolveWeaponMgr(uint64_t ped)
{
    for (uint32_t off = 0x1000; off <= 0x1200; off += 8)
    {
        const uint64_t wm = Rd<uint64_t>(ped + off);
        if (!IsHeap(wm)) continue;
        const uint64_t wp = Rd<uint64_t>(wm + 0x20);
        if (!IsHeap(wp)) continue;
        const uint32_t hash = Rd<uint32_t>(wp + 0x10);
        if (hash >= 0x01D00000 && hash <= 0x1FFFFFFF) return off;
    }
    return 0;
}

uint64_t ResolveVehicle(uint64_t ped)
{
    for (uint32_t off = 0xC00; off <= 0xE00; off += 8)
    {
        const uint64_t v = Rd<uint64_t>(ped + off);
        if (!VtInModule(v)) continue;
        const uint64_t nav = Rd<uint64_t>(v + 0x30);
        if (!IsHeap(nav)) continue;
        float p[3];
        if (!RdVec3(nav + 0x50, p) || !IsVec3Ok(p)) continue;
        return off;
    }
    return 0;
}

uint64_t ResolveVehicleIface(uint64_t vehicle, PedList& pl)
{
    if (!g_dump.rva[K_ReplayInterface]) return 0;
    const uint64_t r = Rd<uint64_t>(G.base + g_dump.rva[K_ReplayInterface]);
    if (!VtInModule(r)) return 0;
    for (uint32_t k : { 0x10u, 0x18u, 0x20u })
    {
        PedList t{};
        if (PickListForPed(Rd<uint64_t>(r + k), vehicle, t, k)) { pl = t; return k; }
    }
    return 0;
}

// ---------------------------------------------------------------- الفيوبورت والكاميرا
bool VmOk(uint64_t vp, uint64_t mOff, const float* pedPos, bool soft)
{
    float m[16];
    if (!RdBuf(vp + mOff, m, sizeof(m))) return false;
    if (!IsViewMatrix(m, pedPos)) return false;

    if (soft)
    {
        const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        if (sw > 0 && sh > 0)
        {
            const float x = m[1] * pedPos[0] + m[5] * pedPos[1] + m[9] * pedPos[2] + m[13];
            const float y = m[2] * pedPos[0] + m[6] * pedPos[1] + m[10] * pedPos[2] + m[14];
            const float z = m[3] * pedPos[0] + m[7] * pedPos[1] + m[11] * pedPos[2] + m[15];
            if (z > 0.1f)
            {
                const float iz = 1.f / z;
                const float sx = sw * 0.5f + (x * iz) * sw * 0.5f;
                const float sy = sh * 0.5f - (y * iz) * sh * 0.5f;
                if (fabsf(sx - sw * 0.5f) > sw * 0.35f || fabsf(sy - sh * 0.5f) > sh * 0.35f)
                    return false;
            }
        }
    }
    return true;
}

bool FindVmOff(uint64_t vp, const float* pedPos, uint64_t& out)
{
    for (int strict = 1; strict >= 0; --strict)
        for (uint64_t mo = 0x100; mo <= 0x3000; mo += 4)
            if (VmOk(vp, mo, pedPos, strict == 0)) { out = mo; return true; }
    return false;
}

uint64_t ResolveViewPort(const float* pedPos, uint64_t& vmOff)
{
    std::vector<uint64_t> hits;
    CollectAll("ViewPort", 8, hits);
    for (uint64_t h : hits)
    {
        const uint64_t g = Rip(h, 3);
        if (!g) continue;
        const uint64_t vp = Rd<uint64_t>(g);
        if (!VtInModule(vp)) continue;
        if (FindVmOff(vp, pedPos, vmOff)) return g;
    }

    return ScanPointers(true, [](uint64_t g)
        {
            const uint64_t vp = Rd<uint64_t>(g);
            if (!VtInModule(vp)) return false;
            uint64_t mo = 0;
            return FindVmOff(vp, g_dump.pedPos, mo);
        });
}

bool CameraOk(uint64_t g, const float pedPos[3], uint32_t* camOff)
{
    const uint64_t dir = Rd<uint64_t>(g);
    if (!VtInModule(dir)) return false;

    for (uint32_t off = 0x100; off <= 0x800; off += 8)
    {
        const uint64_t cam = Rd<uint64_t>(dir + off);
        if (!VtInModule(cam)) continue;
        float c[3];
        if (!RdVec3(cam + 0x60, c) || !IsVec3Ok(c)) continue;
        if (Dist3(c, pedPos) > 300.f) continue;
        if (camOff) *camOff = off;
        return true;
    }
    return false;
}

uint64_t ResolveCamera(const float* pedPos, uint32_t& camOff)
{
    std::vector<uint64_t> hits;
    CollectAll("Camera", 8, hits);
    for (uint64_t h : hits)
    {
        const uint64_t g = Rip(h, 3);
        if (g && CameraOk(g, pedPos, &camOff)) return g;
    }
    return ScanPointers(true, [](uint64_t g) { return CameraOk(g, g_dump.pedPos, nullptr); });
}

// ---------------------------------------------------------------- البلاب / التصويب / الرصاص
bool ValidBlipList(uint64_t g)
{
    if (!InModule(g)) return false;
    int vt = 0;
    for (int i = 0; i < 2000 && vt < 32; ++i)
        if (VtInModule(Rd<uint64_t>(g + (uint64_t)i * 8))) ++vt;
    return vt >= 5;
}

uint64_t ResolveBlipList()
{
    std::vector<uint64_t> hits;
    CollectAll("BlipList", 8, hits);
    for (uint64_t h : hits)
    {
        const uint64_t g = Rip(h, 3);
        if (g && ValidBlipList(g)) return g;
    }
    return 0;
}

void ResolveAiming(uint64_t list, int cnt, uint64_t& aimFlag, uint64_t& aimAt)
{
    std::vector<uint64_t> hits;
    CollectAll("Aiming", 8, hits);
    for (uint64_t h : hits)
    {
        const uint64_t g1 = Rip(h, 2), g2 = Rip(h + 9, 3);
        if (!g1 || !g2 || !InModule(g1) || !InModule(g2)) continue;
        if (Rd<uint8_t>(g1) > 1) continue;

        const uint64_t at = Rd<uint64_t>(g2);
        if (at && !PedInList(at, list, cnt)) continue;

        aimFlag = g1; aimAt = g2;
        return;
    }
}

uint64_t ResolveHandleBullet(uint64_t aimAt)
{
    std::vector<uint64_t> hits;
    CollectAll("HandleBullet", 12, hits);

    uint64_t loose = 0;
    for (uint64_t h : hits)
    {
        if (!IsExec(h)) continue;
        const uint64_t start = FindPrologue(h);
        if (!start || start >= h) continue;
        if (!loose) loose = start;
        if (aimAt && HasXref(start, h + 0x400, aimAt)) return start;
    }
    return loose;
}

// ---------------------------------------------------------------- فاحصات المفاتيح
struct Frame
{
    uint64_t ped = 0, listPed = 0, list = 0, ifc = 0, vp = 0;
    int cnt = 0;
    bool havePos = false;
    float pedPos[3] = {};
    float* pos() const { return const_cast<float*>(pedPos); }
};

using CheckFn = bool (*)(uint64_t rva, const Frame&);

static bool chkWorld(uint64_t r, const Frame&) { return r && VtInModule(Rd<uint64_t>(G.base + r)); }
static bool chkReplay(uint64_t r, const Frame&) { return r && PredReplay(G.base + r); }
static bool chkVp(uint64_t r, const Frame& f)
{
    if (!r || !f.havePos) return false;
    const uint64_t vp = Rd<uint64_t>(G.base + r);
    uint64_t mo = 0;
    return VtInModule(vp) && FindVmOff(vp, f.pos(), mo);
}
static bool chkVm(uint64_t r, const Frame& f)
{
    return r && f.vp && f.havePos && VmOk(f.vp, r, f.pos(), true);
}
static bool chkCam(uint64_t r, const Frame& f)
{
    return r && f.havePos && CameraOk(G.base + r, f.pos(), nullptr);
}
static bool chkBlip(uint64_t r, const Frame&) { return r && ValidBlipList(G.base + r); }
static bool chkAimFlag(uint64_t r, const Frame&)
{
    return r && InModule(G.base + r) && Rd<uint8_t>(G.base + r) <= 1;
}
static bool chkAimAt(uint64_t r, const Frame& f)
{
    const uint64_t g = G.base + r;
    return r && InModule(g) && (!f.ped || PedInList(Rd<uint64_t>(g), f.list, f.cnt));
}
static bool chkBullet(uint64_t r, const Frame&)
{
    const uint64_t a = G.base + r;
    return r && IsExec(a) && FindPrologue(a + 0x40) != 0;
}
static bool chkPos(uint64_t r, const Frame& f)
{
    float v[3];
    return r && f.ped && RdVec3(f.ped + r, v) && IsVec3Ok(v);
}
static bool chkHealth(uint64_t r, const Frame& f)
{
    const float h = f.ped ? Rd<float>(f.ped + r) : 0.f;
    return r && h > 0.f && h < 5000.f;
}
static bool chkMaxHealth(uint64_t r, const Frame& f)
{
    const float m = f.ped ? Rd<float>(f.ped + r) : 0.f;
    return r && m > 1.f && m < 5000.f;
}
static bool chkArmor(uint64_t r, const Frame& f)
{
    const float a = f.ped ? Rd<float>(f.ped + r) : -1.f;
    return r && a >= 0.f && a <= 100.f;
}
static bool chkPi(uint64_t r, const Frame& f)
{
    if (!r || !f.ped) return false;
    const uint64_t pi = Rd<uint64_t>(f.ped + r);
    return ValidPlayerInfo(pi, (uint32_t)g_dump.rva[K_Name], (uint32_t)g_dump.rva[K_NetId], nullptr);
}
static bool chkNetId(uint64_t r, const Frame& f)
{
    if (!r || !f.ped) return false;
    const uint64_t pi = Rd<uint64_t>(f.ped + g_dump.rva[K_PlayerInfo]);
    const int id = IsHeap(pi) ? Rd<int>(pi + r) : 0;
    if (id <= 0 || id > 1023) return false;

    for (int i = 0; i < f.cnt; ++i)
    {
        const uint64_t o = Rd<uint64_t>(f.list + (uint64_t)i * 0x10);
        if (!IsHeap(o) || o == f.ped) continue;
        const uint64_t op = Rd<uint64_t>(o + g_dump.rva[K_PlayerInfo]);
        if (IsHeap(op) && Rd<int>(op + r) == id) return false;
    }
    return true;
}
static bool chkName(uint64_t r, const Frame& f)
{
    if (!r || !f.ped) return false;
    const uint64_t pi = Rd<uint64_t>(f.ped + g_dump.rva[K_PlayerInfo]);
    return IsHeap(pi) && ValidPlayerInfo(pi, (uint32_t)r, (uint32_t)g_dump.rva[K_NetId], nullptr);
}
static bool chkFrag(uint64_t r, const Frame& f) { return r && f.ped && ResolveFrag(f.ped) == r; }
static bool chkWm(uint64_t r, const Frame& f) { return r && f.ped && ResolveWeaponMgr(f.ped) == r; }
static bool chkNav(uint64_t r, const Frame& f)
{
    if (!r || !f.ped) return false;
    const uint64_t nav = Rd<uint64_t>(f.ped + r);
    float v[3];
    return IsHeap(nav) && RdVec3(nav + 0x50, v) && IsVec3Ok(v);
}
static bool chkList(uint64_t r, const Frame& f)
{
    PedList pl{};
    const uint32_t child = (uint32_t)g_dump.rva[K_PedInterfaceChild];
    return r && f.ifc && PickListForPed(f.ifc, f.listPed, pl, child) && pl.listOff == r;
}
static bool chkListMax(uint64_t r, const Frame& f)
{
    PedList pl{};
    const uint32_t child = (uint32_t)g_dump.rva[K_PedInterfaceChild];
    return r && f.ifc && PickListForPed(f.ifc, f.listPed, pl, child) && pl.cntOff == r;
}
static bool chkChild(uint64_t r, const Frame& f)
{
    PedList pl{};
    return r && f.ifc && PickListForPed(f.ifc, f.listPed, pl, (uint32_t)r) && pl.childOff == r;
}
static bool chkVt(uint64_t r, const Frame& f)
{
    return r && f.ifc && (Rd<uint64_t>(f.ifc) - G.base) == r;
}
static bool chkCamOff(uint64_t r, const Frame& f)
{
    if (!r || !f.havePos || !g_dump.rva[K_Camera]) return false;
    const uint64_t g = G.base + g_dump.rva[K_Camera];
    uint32_t o = 0;
    return CameraOk(g, f.pos(), &o) && o == r;
}
static bool chkVehicle(uint64_t r, const Frame& f) { return r && f.ped && ResolveVehicle(f.ped) == r; }
static bool chkVehicleIface(uint64_t r, const Frame& f)
{
    if (!r || !f.ped || !g_dump.rva[K_Vehicle]) return false;
    const uint64_t v = Rd<uint64_t>(f.ped + g_dump.rva[K_Vehicle]);
    return VtInModule(v) && r == 0x10;
}

static CheckFn const kChecks[K_Count] = {
    chkWorld, chkReplay, chkVp, chkCam, chkBlip, chkAimAt, chkAimFlag, chkBullet, chkVm,
    chkVt, chkChild, chkList, chkListMax, chkCamOff,
    chkPos, chkNav, chkHealth, chkMaxHealth, chkArmor, chkPi, chkNetId, chkName,
    chkFrag, chkWm, chkVehicle, chkVehicleIface
};

// جدول واجهة للطباعة التلقائية عند WEAK
static void DumpIface(uint64_t g, uint64_t ped)
{
    const uint64_t r = Rd<uint64_t>(g);
    if (!VtInModule(r)) { Log("   vtable BAD"); return; }

    for (uint32_t k : { 0x10u, 0x18u, 0x20u, 0x28u })
    {
        const uint64_t ifc = Rd<uint64_t>(r + k);
        Log("   child +0x%X -> 0x%llX %s", k, HEX(ifc), IsHeap(ifc) ? "" : "(not heap)");
        if (!IsHeap(ifc)) continue;

        for (uint32_t o = 0x80; o <= 0x240; o += 8)
        {
            const uint64_t arr = Rd<uint64_t>(ifc + o);
            if (!IsHeap(arr)) continue;
            for (uint32_t cs : { 8u, 0xCu })
            {
                const int cnt = ReadCount(ifc + o, cs);
                if (!cnt) continue;
                const int valid = CountValid(arr, cnt, 256);
                if (valid < 1) continue;
                Log("      o=0x%X cs=0x%X cnt=%d valid=%d ped=%s", o, cs, cnt, valid,
                    ped && PedInList(ped, arr, cnt) ? "YES" : "no");
            }
        }
    }
}

int RunProbe(uint64_t replayRva)
{
    uint64_t world = ResolveWorld();
    const uint64_t ped = world ? Rd<uint64_t>(Rd<uint64_t>(world) + 8) : 0;
    Log("[i] world=%s localPed=%s", world ? "ok" : "FAIL", VtInModule(ped) ? "ok" : "FAIL");

    const uint64_t g = G.base + replayRva;
    Log("[i] global +0x%llX -> 0x%llX", HEX(replayRva), HEX(Rd<uint64_t>(g)));
    DumpIface(g, ped);
    return 0;
}

// ---------------------------------------------------------------- التشغيل
int RunDump(bool strict, int minVerified)
{
    uint64_t world = 0, ped = 0;
    for (int t = 0; t < 60; ++t)
    {
        world = ResolveWorld();
        if (world)
        {
            ped = Rd<uint64_t>(Rd<uint64_t>(world) + 8);
            if (VtInModule(ped)) break;
            world = ped = 0;
        }
        Log("[i] انتظار العالم/البد المحلي %d/60", t + 1);
        Sleep(1000);
    }
    if (!ped) { Log("[-] ما فيه بد محلي - إيقاف"); return 1; }
    Log("[+] World = +0x%X", RVA(world));

    PedList pl{};
    uint64_t replay = 0;
    for (int t = 0; !replay && t < 20; ++t)
    {
        replay = ResolveReplay(ped, pl, t == 0);
        if (!replay) { Log("[i] ما تطابق ReplayInterface %d/20", t + 1); Sleep(800); }
    }
    if (!replay) { Log("[-] ReplayInterface غير موجود - إيقاف"); return 1; }
    Log("[+] ReplayInterface = +0x%X child=+0x%X list=+0x%X cnt=%d%s",
        RVA(replay), pl.childOff, pl.listOff, pl.cnt, pl.weak ? "  WEAK" : "");
    if (pl.weak) DumpIface(replay, ped);

    g_dump.rva[K_World] = world - G.base;
    g_dump.rva[K_ReplayInterface] = replay - G.base;
    g_dump.rva[K_PedInterfaceChild] = pl.childOff;
    g_dump.rva[K_PedList] = pl.listOff;
    g_dump.rva[K_PedListMax] = pl.cntOff;
    g_dump.rva[K_PedInterfaceVt] = pl.ifc ? Rd<uint64_t>(pl.ifc) - G.base : 0;

    ped = RefreshPed(world);
    if (!ped) { Log("[-] البد ضاع - إيقاف"); return 1; }
    g_dump.rva[K_World] = world - G.base;

    bool st = false;
    uint64_t t = 0;

    t = 0;
    Consensus("Position", [&](uint64_t& o) { o = ResolvePedPos(ped, pl.arr, pl.cnt); return o != 0; }, t, st);
    if (!t) { Log("[-] Position غير محلول - إيقاف"); return 1; }
    g_dump.rva[K_Position] = t; g_dump.ok[K_Position] = st;
    RdVec3(ped + t, g_dump.pedPos);

    t = 0;
    Consensus("Navigation", [&](uint64_t& o) { o = ResolveNavigation(ped, g_dump.pedPos); return o != 0; }, t, st);
    g_dump.rva[K_Navigation] = t; g_dump.ok[K_Navigation] = st;

    uint64_t maxHp = 0;
    t = 0;
    Consensus("Health", [&](uint64_t& o) { o = ResolveHealth(ped, maxHp); return o != 0; }, t, st);
    if (!t)
    {
        const float h = Rd<float>(ped + 0x280), m = Rd<float>(ped + 0x284);
        if (h > 0.f && h < 5000.f && m > 0.f && m < 5000.f) { t = 0x280; maxHp = 0x284; st = false; }
    }
    g_dump.rva[K_Health] = t; g_dump.ok[K_Health] = st;
    g_dump.rva[K_MaxHealth] = maxHp; g_dump.ok[K_MaxHealth] = st && maxHp != 0;

    t = 0;
    Consensus("Armor", [&](uint64_t& o) { o = ResolveArmor(ped); return o != 0; }, t, st);
    if (!t) { const float a = Rd<float>(ped + 0x150C); if (a >= 0.f && a <= 100.f) { t = 0x150C; st = false; } }
    g_dump.rva[K_Armor] = t; g_dump.ok[K_Armor] = st;

    uint64_t piOff = 0; uint32_t nameOff = 0, idOff = 0;
    t = 0;
    Consensus("PlayerInfo", [&](uint64_t& o)
        { return ResolvePlayerInfo(ped, pl.arr, pl.cnt, piOff, nameOff, idOff) ? (o = piOff, true) : false; },
        t, st);
    g_dump.rva[K_PlayerInfo] = t; g_dump.ok[K_PlayerInfo] = st;
    g_dump.rva[K_NetId] = idOff; g_dump.ok[K_NetId] = st && idOff != 0;
    g_dump.rva[K_Name] = nameOff; g_dump.ok[K_Name] = st && nameOff != 0;

    t = 0;
    Consensus("FragInsNmGTA", [&](uint64_t& o) { o = ResolveFrag(ped); return o != 0; }, t, st);
    g_dump.rva[K_FragInsNmGTA] = t; g_dump.ok[K_FragInsNmGTA] = st;

    t = 0;
    Consensus("WeaponManager", [&](uint64_t& o) { o = ResolveWeaponMgr(ped); return o != 0; }, t, st);
    if (!t) { const uint64_t wm = Rd<uint64_t>(ped + 0x10B8); if (IsHeap(wm)) { t = 0x10B8; st = false; } }
    g_dump.rva[K_WeaponManager] = t; g_dump.ok[K_WeaponManager] = st;

    uint64_t vmOff = 0;
    t = 0;
    Consensus("ViewPort", [&](uint64_t& o) { o = ResolveViewPort(g_dump.pedPos, vmOff); return o != 0; }, t, st);
    g_dump.rva[K_ViewPort] = (t && vmOff) ? t - G.base : 0;
    g_dump.ok[K_ViewPort] = st && vmOff != 0;
    g_dump.rva[K_ViewMatrix] = vmOff;
    g_dump.ok[K_ViewMatrix] = st && vmOff != 0;

    uint32_t camOff = 0;
    t = 0;
    Consensus("Camera", [&](uint64_t& o) { o = ResolveCamera(g_dump.pedPos, camOff); return o != 0; }, t, st);
    g_dump.rva[K_Camera] = (t && camOff) ? t - G.base : 0;
    g_dump.ok[K_Camera] = st && camOff != 0;
    g_dump.rva[K_ActiveCam] = camOff;
    g_dump.ok[K_ActiveCam] = st && camOff != 0;

    t = 0;
    Consensus("BlipList", [&](uint64_t& o) { o = ResolveBlipList(); return o != 0; }, t, st);
    g_dump.rva[K_BlipList] = t ? t - G.base : 0;
    g_dump.ok[K_BlipList] = st;

    uint64_t aimF = 0, aimA = 0;
    ResolveAiming(pl.arr, pl.cnt, aimF, aimA);
    g_dump.rva[K_bIsPlayerAiming] = aimF ? aimF - G.base : 0;
    g_dump.ok[K_bIsPlayerAiming] = aimF != 0;
    g_dump.rva[K_PlayerAimingAt] = aimA ? aimA - G.base : 0;
    g_dump.ok[K_PlayerAimingAt] = aimA != 0;

    uint64_t hb = 0;
    Consensus("HandleBullet", [&](uint64_t& o) { o = ResolveHandleBullet(aimA); return o != 0; }, hb, st);
    g_dump.rva[K_HandleBullet] = hb ? hb - G.base : 0;
    g_dump.ok[K_HandleBullet] = st;

    t = 0;
    Consensus("Vehicle", [&](uint64_t& o) { o = ResolveVehicle(ped); return o != 0; }, t, st);
    g_dump.rva[K_Vehicle] = t; g_dump.ok[K_Vehicle] = st;
    if (st)
    {
        const uint64_t v = Rd<uint64_t>(ped + t);
        PedList vl{};
        g_dump.rva[K_VehicleIface] = ResolveVehicleIface(v, vl);
        g_dump.ok[K_VehicleIface] = g_dump.rva[K_VehicleIface] != 0;
    }

    // تحقق: 3 محاولات لكل مفتاح، وعلى بد طازج في الجولة الثانية
    for (int round = 0; round < 2; ++round)
    {
        if (round)
        {
            const uint64_t np = RefreshPed(world);
            if (np) ped = np;
            g_dump.rva[K_World] = world - G.base;
            if (ped) RdVec3(ped + g_dump.rva[K_Position], g_dump.pedPos);
        }

        Frame f{};
        f.ped = ped; f.list = pl.arr; f.ifc = pl.ifc; f.cnt = pl.cnt;
        f.listPed = pl.weak ? 0 : ped;
        f.havePos = true;
        memcpy(f.pos(), g_dump.pedPos, 12);
        f.vp = g_dump.rva[K_ViewPort] ? Rd<uint64_t>(G.base + g_dump.rva[K_ViewPort]) : 0;

        g_dump.verified = 0;
        for (int i = 0; i < K_Count; ++i)
        {
            g_dump.ok[i] = false;
            if (!g_dump.rva[i]) continue;
            for (int a = 0; a < 3; ++a)
            {
                if (!kChecks[i] || kChecks[i](g_dump.rva[i], f)) { g_dump.ok[i] = true; break; }
                Sleep(60);
            }
            if (g_dump.ok[i]) ++g_dump.verified;
        }
        if (g_dump.verified == K_Count) break;
    }

    WriteJson(g_dump, "build_offsets.json");
    WriteHeader(g_dump, pl.arr, pl.cnt, nameOff, idOff, (uint32_t)piOff, "offsets.hpp");

    Log("\n--- %d/%d محقق ---", g_dump.verified, (int)K_Count);
    for (int i = 0; i < K_Count; ++i)
        if (g_dump.rva[i])
            Log("%-20s +0x%llX%s", kKeyName[i], HEX(g_dump.rva[i]), g_dump.ok[i] ? "" : "  غير محقق");

    const int need = minVerified ? minVerified : (strict ? K_Count : 0);
    if (need && g_dump.verified < need) { Log("[-] محقق %d والمطلوب %d", g_dump.verified, need); return 1; }
    return 0;
}

int RunHeader(const char* jsonPath)
{
    const std::string all = ReadWholeFile(jsonPath);
    if (all.size() < 20) { Log("[-] ما أقدر أقرأ %s", jsonPath); return 2; }

    Dump d;
    for (int i = 0; i < K_Count; ++i)
    {
        d.rva[i] = JsonRva(all, kKeyName[i]);
        d.ok[i] = d.rva[i] != 0;
        if (d.ok[i]) ++d.verified;
    }
    WriteHeader(d, 0, 0, (uint32_t)d.rva[K_Name], (uint32_t)d.rva[K_NetId],
        (uint32_t)d.rva[K_PlayerInfo], "offsets.hpp");
    return 0;
}

int RunVerify(const char* jsonPath)
{
    const std::string all = ReadWholeFile(jsonPath);
    if (all.size() < 20) { Log("[-] ما أقدر أقرأ %s", jsonPath); return 2; }

    const size_t bp = all.find("\"build\":");
    const int storedBuild = bp == std::string::npos ? 0 : atoi(all.c_str() + bp + 8);

    int pass = 0, fail = 0;
    auto rep = [&](const char* n, bool ok)
        { ok ? ++pass : ++fail; Log("%s %s", ok ? "[PASS]" : "[FAIL]", n); };

    rep("Build", storedBuild == G.build);
    if (storedBuild != G.build) Log("[!] الملف لبيلد %d والعملية %d", storedBuild, G.build);

    Frame f{};
    const uint64_t w = JsonRva(all, "World");
    if (w && chkWorld(w, f))
    {
        f.ped = Rd<uint64_t>(Rd<uint64_t>(G.base + w) + 8);
        const uint64_t pos = JsonRva(all, "Position");
        f.havePos = pos && f.ped && RdVec3(f.ped + pos, f.pos()) && IsVec3Ok(f.pos());
    }
    rep("World", f.ped != 0);

    const uint64_t r = JsonRva(all, "ReplayInterface");
    rep("ReplayInterface", r && PredReplay(G.base + r));

    if (r)
    {
        const uint32_t child = (uint32_t)JsonRva(all, "PedInterfaceChild");
        f.ifc = child ? Rd<uint64_t>(G.base + r + child) : 0;
        if (f.ifc)
        {
            PedList pl{};
            if (PickListForPed(f.ifc, f.ped, pl, child))
            {
                f.list = pl.arr; f.cnt = pl.cnt; f.listPed = pl.weak ? 0 : f.ped;
            }
        }
    }
    rep("PedList", f.list != 0);
    rep("LocalPedInList", f.list && f.ped && PedInList(f.ped, f.list, f.cnt));

    for (int i = 0; i < K_Count; ++i)
    {
        const uint64_t rv = JsonRva(all, kKeyName[i]);
        if (!rv) { rep(kKeyName[i], false); continue; }
        rep(kKeyName[i], kChecks[i] ? kChecks[i](rv, f) : true);
    }

    Log("\nالنتيجة: %d ناجح / %d فاشل", pass, fail);
    return fail ? 1 : 0;
}