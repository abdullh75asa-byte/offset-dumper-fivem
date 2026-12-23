#include "output.h"

const char* const kKeyName[K_Count] = {
    "World", "ReplayInterface", "ViewPort", "Camera", "BlipList",
    "PlayerAimingAt", "bIsPlayerAiming", "HandleBullet", "ViewMatrix",
    "PedInterfaceVtable", "PedInterfaceChild", "PedList", "PedListMax", "ActiveCam",
    "Position", "Navigation", "Health", "MaxHealth", "Armor", "PlayerInfo",
    "NetId", "Name", "FragInsNmGTA", "WeaponManager", "Vehicle", "VehicleInterface"
};

const char* const kKeyNs[K_Count] = {
    "globals", "globals", "globals", "globals", "globals",
    "globals", "globals", "functions", "viewport",
    "iface", "iface", "iface", "iface", "cam",
    "ped", "ped", "ped", "ped", "ped", "ped",
    "playerinfo", "playerinfo", "ped", "ped", "vehicle", "vehicle"
};

const bool kKeyIsFn[K_Count] = { false, false, false, false, false, false, false, true };

void WriteJson(const Dump& d, const char* path)
{
    FILE* f = nullptr; fopen_s(&f, path, "w");
    if (!f) { Log("[-] ما أقدر أكتب %s", path); return; }

    SYSTEMTIME st{}; GetLocalTime(&st);
    fprintf(f, "{\n  \"meta\": {\n    \"module\": \"%s\",\n    \"build\": %d,\n", G.module, G.build);
    fprintf(f, "    \"imagebase\": \"0x%llX\",\n    \"size\": \"0x%X\",\n", HEX(G.base), G.size);
    fprintf(f, "    \"buildhash\": \"0x%016llX\",\n", HEX(HashBuild()));
    fprintf(f, "    \"when\": \"%04u-%02u-%02u %02u:%02u:%02u\",\n",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    fprintf(f, "    \"verified\": %d, \"total\": %d\n  },\n", d.verified, (int)K_Count);

    for (int i = 0; i < K_Count; ++i)
        fprintf(f, "  \"%s\": { \"rva\": \"0x%llX\", \"verified\": %s },\n",
            kKeyName[i], HEX(d.rva[i]), d.ok[i] ? "true" : "false");
    fprintf(f, "  \"_end\": 0\n}\n");
    fclose(f);
    Log("[+] كتبت %s", path);
}

void WriteHeader(const Dump& d, uint64_t list, int cnt, uint32_t nameOff,
    uint32_t idOff, uint32_t piOff, const char* path)
{
    FILE* f = nullptr; fopen_s(&f, path, "w");
    if (!f) { Log("[-] ما أقدر أكتب %s", path); return; }

    SYSTEMTIME st{}; GetLocalTime(&st);
    fprintf(f, "#pragma once\n// offset_dumper %04u-%02u-%02u %02u:%02u:%02u\n",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    fprintf(f, "// target : %s  build=%d  base=0x%llX  size=0x%X\n",
        G.module, G.build, HEX(G.base), G.size);
    fprintf(f, "// globals  : *(T*)(base + rva)   functions: cast + call\n");
    fprintf(f, "// iface    : r=*(base+ReplayInterface); ifc=*(r+PedInterfaceChild); arr=*(ifc+PedList)\n");
    fprintf(f, "// ped list : stride 0x10, entry 0 هو مؤشر الـped\n");
    fprintf(f, "#include <cstdint>\n#include <cstddef>\n\nnamespace fivem\n{\n");
    fprintf(f, "    inline constexpr int           kBuild     = %d;\n", G.build);
    fprintf(f, "    inline constexpr const char*   kModule    = \"%s\";\n", G.module);
    fprintf(f, "    inline constexpr std::uint64_t kBuildHash = 0x%016llXULL;\n\n", HEX(HashBuild()));

    fprintf(f, "    inline std::uint64_t fnv1a(const std::uint8_t* p, std::size_t n, std::uint64_t h)\n"
        "    {\n        for (std::size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ULL; }\n"
        "        return h;\n    }\n\n");
    fprintf(f, "    inline std::uint64_t HashBuild(std::uintptr_t base, std::uint32_t size)\n    {\n"
        "        const auto* b = reinterpret_cast<const std::uint8_t*>(base);\n"
        "        std::uint64_t h = 0xcbf29ce484222325ULL;\n"
        "        h = fnv1a(b, 0x400, h);\n"
        "        const std::uint32_t lfanew = *reinterpret_cast<const std::uint32_t*>(b + 0x3C);\n"
        "        if (lfanew && lfanew < 0x400) { h = fnv1a(b + lfanew + 0x08, 4, h); h = fnv1a(b + lfanew + 0x40, 4, h); }\n"
        "        h = fnv1a(b + 0x1000, 0x1000, h);\n"
        "        h = fnv1a(reinterpret_cast<const std::uint8_t*>(&size), sizeof(size), h);\n"
        "        return h;\n    }\n\n");

    for (const char* ns : { "globals", "functions", "viewport", "iface", "cam",
                            "ped", "playerinfo", "vehicle" })
    {
        fprintf(f, "    namespace %s\n    {\n", ns);
        for (int i = 0; i < K_Count; ++i)
        {
            if (strcmp(kKeyNs[i], ns) != 0) continue;
            if (!d.rva[i]) { fprintf(f, "        // %-20s UNVERIFIED\n", kKeyName[i]); continue; }
            fprintf(f, "        inline constexpr std::uintptr_t %-20s = 0x%llX;%s\n",
                kKeyName[i], HEX(d.rva[i]), d.ok[i] ? "" : "  // UNVERIFIED");
        }
        fprintf(f, "    }\n\n");
    }

    fprintf(f, "    namespace net\n    {\n        // عينة للسشن، أعد الدامب كل سشن\n"
        "        enum class NetId : std::uint32_t\n        {\n");

    int emitted = 0;
    std::unordered_set<int> seen;
    for (int i = 0; i < cnt && i < 512; ++i)
    {
        const uint64_t ped = Rd<uint64_t>(list + (uint64_t)i * 0x10);
        if (!VtInModule(ped) || !piOff) continue;
        const uint64_t pi = Rd<uint64_t>(ped + piOff);
        if (!IsHeap(pi)) continue;

        const int id = Rd<int>(pi + idOff);
        if (id <= 0 || id > 0xFFFF || !seen.insert(id).second) continue;

        char name[32] = {};
        RdBuf(pi + nameOff, name, sizeof(name) - 1);
        for (char& c : name) if (c && (c < 0x20 || c > 0x7E)) c = '_';
        if (!name[0]) strcpy_s(name, "unknown");
        fprintf(f, "            Player_%d = %d,   // %s\n", ++emitted, id, name);
    }
    if (!emitted) fprintf(f, "            None = 0,\n");
    fprintf(f, "        };\n    }\n\n} // namespace fivem\n");
    fclose(f);
    Log("[+] كتبت %s", path);
}

std::string ReadWholeFile(const char* p)
{
    std::string s; FILE* f = nullptr; fopen_s(&f, p, "rb");
    if (!f) return s;
    char b[4096]; size_t n = 0;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

uint64_t JsonRva(const std::string& all, const char* key)
{
    const std::string k = std::string("\"") + key + "\"";
    size_t p = all.find(k);
    if (p == std::string::npos) return 0;
    p = all.find("\"rva\"", p);
    if (p == std::string::npos) return 0;
    p = all.find(':', p);
    if (p == std::string::npos) return 0;
    ++p;
    while (p < all.size() && (all[p] == ' ' || all[p] == '"')) ++p;
    return (uint64_t)_strtoui64(all.c_str() + p, nullptr, 0);
}