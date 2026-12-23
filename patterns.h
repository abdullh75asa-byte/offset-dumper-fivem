// patterns.h — كل توقيع في مكان واحد، مع بدائل مرتبة لكل هدف.
#pragma once
#include "core.h"

struct Pattern { const char* target; const char* sigs[4]; };

inline constexpr Pattern kPatterns[] = {
    { "World",{
        "48 8B 05 ? ? ? ? 48 8B 48 08 48 85 C9 74 07",
        "48 8B 05 ? ? ? ? 48 8B 88 ? ? ? ? 48 85 C9",
        nullptr, nullptr } },
    { "ReplayInterface",{
        "48 8D 0D ? ? ? ? 48 8B D7 E8",
        "48 8D 15 ? ? ? ? 48 8B CB E8",
        nullptr, nullptr } },
    { "ViewPort",{
        "48 8B 15 ? ? ? ? 48 8D 2D ? ? ? ? 48 8B CD",
        "48 8B 0D ? ? ? ? 48 8D 15 ? ? ? ? E8",
        nullptr, nullptr } },
    { "Camera",{
        "48 8B 05 ? ? ? ? 48 8B 98 ? ? ? ? EB",
        "48 8B 05 ? ? ? ? 48 8B 88 ? ? ? ? EB",
        nullptr, nullptr } },
    { "BlipList",{
        "4C 8D 05 ? ? ? ? 0F B7 C1",
        "4C 8D 05 ? ? ? ? 41 0F B7",
        nullptr, nullptr } },
    { "Aiming",{
        "80 3D ? ? ? ? 00 74 ? 48 8B 05",
        nullptr, nullptr, nullptr } },
    { "HandleBullet",{
        "F3 41 0F 10 19 F3 41 0F 10 41 04 F3 41 0F 10 51 08",
        "F3 0F 10 19 F3 0F 10 41 04 F3 0F 10 51 08",
        nullptr, nullptr } },
};

// أول نتيجة عبر كل البدائل
static bool FindTarget(const char* target, uint64_t& hit)
{
    for (const Pattern& p : kPatterns)
    {
        if (strcmp(p.target, target) != 0) continue;
        for (const char* sig : p.sigs)
        {
            if (!sig) break;
            std::vector<uint64_t> hits;
            if (FindAll(sig, 24, hits) > 0) { hit = hits[0]; return true; }
        }
    }
    return false;
}

// كل النتائج عبر كل البدائل
static void CollectAll(const char* target, int max, std::vector<uint64_t>& out)
{
    for (const Pattern& p : kPatterns)
    {
        if (strcmp(p.target, target) != 0) continue;
        for (const char* sig : p.sigs) { if (!sig) break; FindAll(sig, max, out); }
    }
}