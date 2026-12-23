#pragma once
// offset_dumper 2026-12-23 15:13:31
// target : FiveM_b3889_GTAProcess.exe  build=3889  base=0x7FF6B0E10000  size=0x61D8000
// globals  : *(T*)(base + rva)   functions: cast + call
// iface    : r=*(base+ReplayInterface); ifc=*(r+PedInterfaceChild); arr=*(ifc+PedList)
// ped list : stride 0x10, entry 0 هو مؤشر الـped
#include <cstdint>
#include <cstddef>

namespace fivem
{
    inline constexpr int           kBuild     = 3889;
    inline constexpr const char*   kModule    = "FiveM_b3889_GTAProcess.exe";
    inline constexpr std::uint64_t kBuildHash = 0x6B65A96B9D3362F4ULL;

    inline std::uint64_t fnv1a(const std::uint8_t* p, std::size_t n, std::uint64_t h)
    {
        for (std::size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ULL; }
        return h;
    }

    inline std::uint64_t HashBuild(std::uintptr_t base, std::uint32_t size)
    {
        const auto* b = reinterpret_cast<const std::uint8_t*>(base);
        std::uint64_t h = 0xcbf29ce484222325ULL;
        h = fnv1a(b, 0x400, h);
        const std::uint32_t lfanew = *reinterpret_cast<const std::uint32_t*>(b + 0x3C);
        if (lfanew && lfanew < 0x400) { h = fnv1a(b + lfanew + 0x08, 4, h); h = fnv1a(b + lfanew + 0x40, 4, h); }
        h = fnv1a(b + 0x1000, 0x1000, h);
        h = fnv1a(reinterpret_cast<const std::uint8_t*>(&size), sizeof(size), h);
        return h;
    }

    namespace globals
    {
        inline constexpr std::uintptr_t World                = 0x2503A58;
        inline constexpr std::uintptr_t ReplayInterface      = 0x1F6B828;
        inline constexpr std::uintptr_t ViewPort             = 0x1F6B320;
        // Camera               UNVERIFIED
        // BlipList             UNVERIFIED
        // PlayerAimingAt       UNVERIFIED
        // bIsPlayerAiming      UNVERIFIED
    }

    namespace functions
    {
        inline constexpr std::uintptr_t HandleBullet         = 0x103231A;
    }

    namespace viewport
    {
        inline constexpr std::uintptr_t ViewMatrix           = 0x4EC;
    }

    namespace iface
    {
        inline constexpr std::uintptr_t PedInterfaceVtable   = 0xFFFF81CCE7045D11;
        inline constexpr std::uintptr_t PedInterfaceChild    = 0x18;
        inline constexpr std::uintptr_t PedList              = 0x88;
        inline constexpr std::uintptr_t PedListMax           = 0x108C;
    }

    namespace cam
    {
        // ActiveCam            UNVERIFIED
    }

    namespace ped
    {
        inline constexpr std::uintptr_t Position             = 0x90;
        inline constexpr std::uintptr_t Navigation           = 0x30;
        inline constexpr std::uintptr_t Health               = 0x26C;
        inline constexpr std::uintptr_t MaxHealth            = 0x270;
        inline constexpr std::uintptr_t Armor                = 0x150C;
        inline constexpr std::uintptr_t PlayerInfo           = 0x10A8;
        inline constexpr std::uintptr_t FragInsNmGTA         = 0x1430;
        inline constexpr std::uintptr_t WeaponManager        = 0x10B8;  // UNVERIFIED
    }

    namespace playerinfo
    {
        inline constexpr std::uintptr_t NetId                = 0xE8;
        inline constexpr std::uintptr_t Name                 = 0x100;
    }

    namespace vehicle
    {
        inline constexpr std::uintptr_t Vehicle              = 0xDD0;
        // VehicleInterface     UNVERIFIED
    }

    namespace net
    {
        // عينة للسشن، أعد الدامب كل سشن
        enum class NetId : std::uint32_t
        {
            None = 0,
        };
    }

} // namespace fivem
