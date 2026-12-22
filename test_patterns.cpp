// Canli FiveM uzerinde pattern kesfi DOGRULAMASI.
// 0x00 = wildcard (rip-relative displacement gibi).
#include <windows.h>
#include <TlHelp32.h>
#include <psapi.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

#pragma comment(lib, "psapi.lib")

static HANDLE  g_h = nullptr;
static uintptr_t g_base = 0;
static DWORD  g_size = 0;

static uintptr_t FindSig(const std::vector<uint8_t>& sig)
{
    if (!g_base || sig.empty()) return 0;
    const DWORD CHUNK = 0x40000;        // 256 KB
    const DWORD OVER  = 64;
    std::vector<uint8_t> buf(CHUNK + OVER);

    for (DWORD off = 0; off + CHUNK < g_size; off += CHUNK) {
        const DWORD want = (off + CHUNK + OVER > g_size) ? (g_size - off) : (CHUNK + OVER);
        SIZE_T got = 0;
        if (!ReadProcessMemory(g_h, (LPCVOID)(g_base + off), buf.data(), want, &got)) continue;
        if (got < sig.size()) continue;

        const SIZE_T last = got - sig.size();
        for (SIZE_T i = 0; i <= last; i++) {
            bool ok = true;
            for (SIZE_T j = 0; j < sig.size(); j++) {
                if (sig[j] == 0x00) continue;      // WILDCARD
                if (buf[i + j] != sig[j]) { ok = false; break; }
            }
            if (ok) return g_base + off + i;
        }
    }
    return 0;
}

static uint64_t ResolveRIP(uintptr_t a, int opLen)
{
    if (!a) return 0;
    int32_t disp = 0;
    if (!ReadProcessMemory(g_h, (LPCVOID)(a + opLen), &disp, 4, nullptr)) return 0;
    return a + opLen + 4 + disp;
}

static void Report(const char* name, const std::vector<uint8_t>& sig, int opLen)
{
    const uintptr_t a = FindSig(sig);
    if (!a) { printf("  [ ] %-16s BULUNAMADI\n", name); return; }
    const uint64_t rip = ResolveRIP(a, opLen);
    uint64_t val = 0;
    if (rip) ReadProcessMemory(g_h, (LPCVOID)rip, &val, 8, nullptr);
    printf("  [x] %-16s sig=+0x%06X  rip=+0x%06X  okunan=0x%llX\n",
           name, (unsigned)(a - g_base), (unsigned)(rip - g_base), (unsigned long long)val);
}

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);

    DWORD pid = 0;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (Process32FirstW(s, &pe)) {
        do {
            char nm[260] = {};
            WideCharToMultiByte(CP_UTF8, 0, pe.szExeFile, -1, nm, 260, nullptr, nullptr);
            if (strstr(nm, "GTAProcess")) { pid = pe.th32ProcessID; break; }
        } while (Process32NextW(s, &pe));
    }
    CloseHandle(s);
    if (!pid) { printf("FiveM GTA process yok\n"); return 1; }

    g_h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!g_h) { printf("OpenProcess fail %lu\n", GetLastError()); return 2; }

    HMODULE mods[1024]; DWORD need = 0;
    EnumProcessModules(g_h, mods, sizeof mods, &need);
    char nm[MAX_PATH];
    for (int i = 0; i < (int)(need / sizeof(HMODULE)); i++) {
        MODULEINFO mi{};
        if (!GetModuleInformation(g_h, mods[i], &mi, sizeof(mi))) continue;
        GetModuleBaseNameA(g_h, mods[i], nm, MAX_PATH);
        if (strstr(nm, "GTAProcess")) {
            g_base = (uintptr_t)mi.lpBaseOfDll;
            g_size = mi.SizeOfImage;
            printf("modul: %s  base=0x%llX  size=0x%X\n\n", nm,
                   (unsigned long long)g_base, g_size);
        }
    }
    if (!g_base) { printf("modul yok\n"); return 3; }

    printf("PATRON KESIFI (0x00 = wildcard):\n\n");

    // 0x00'lar rip-relative displacement -> wildcard
    Report("World",   {0x48,0x8B,0x05, 0,0,0,0, 0x45, 0,0,0,0, 0x48,0x8B,0x48,0x08, 0x48,0x85,0xC9,0x74,0x07}, 3);
    Report("Replay",  {0x48,0x8D,0x0D, 0,0,0,0, 0x48,0x8B,0xD7,0xE8}, 3);
    Report("ViewPort",{0x48,0x8B,0x15, 0,0,0,0, 0x48,0x8D,0x2D, 0,0,0,0, 0x48,0x8B,0xCD}, 3);
    Report("Camera",  {0x48,0x8B,0x05, 0,0,0,0, 0x48,0x8B,0x98, 0,0,0,0, 0xEB}, 3);
    Report("BlipList",{0x4C,0x8D,0x05, 0,0,0,0, 0x0F,0xB7,0xC1}, 3);
    Report("Aiming",  {0x80,0x3D, 0,0,0,0,0, 0x74,0, 0x48,0x8B,0x05}, 2);
    Report("HandleBl",{0xF3,0x41,0x0F,0x10,0x19,0xF3,0x41,0x0F,0x10,0x41,0x04,0xF3,0x41,0x0F,0x10,0x51,0x08}, 0);
    Report("HeadingW",{0xF3,0x0F,0x11,0x00, 0xE4,0x03}, 0);
    Report("PitchW",  {0xF3,0x0F,0x11,0x00, 0xF8,0x02}, 0);
    Report("NativeTb",{0x48,0x8D,0x0D, 0,0,0,0, 0xE8, 0,0,0,0, 0x48,0x85,0xC0,0x75}, 3);

    // --- silent.cpp icindeki iki hook imzasi (0x00 = wildcard) ---
    Report("WaveShield",{0x48,0x83,0xEC,0x28, 0xE8, 0,0,0,0, 0x48,0x85,0xC0,0x74,0x11,
                         0x48,0x8B,0x80, 0xB8,0x10,0,0,0}, 0);
    Report("ImpactSpoof",{0x48,0x89,0x5C,0x24, 0, 0x57, 0x48,0x83,0xEC, 0, 0x33,0xDB,
                          0x48,0x8B,0xFA, 0x48,0x89,0x5A}, 0);

    // --- NativeInvoker (ghjgfcj projesinden) ---
    // Oyunun native cagri giris noktasi. Bulunursa oyun fonksiyonlarini
    // dogrudan cagirabiliriz (offset yazmadan).
    Report("NativeInv1",{0x48,0x8B,0x05, 0,0,0,0, 0x48,0x8B,0x48,0x08, 0x48,0x85,0xC9,0x74,0x0C}, 3);
    Report("NativeInv2",{0x48,0x8B,0x0D, 0,0,0,0, 0x48,0x8D,0x15, 0,0,0,0, 0xE8, 0,0,0,0, 0x48,0x8B,0xD8}, 3);
    Report("NativeInv3",{0x48,0x8B,0x05, 0,0,0,0, 0x48,0x8B,0x48,0x08, 0x48,0x85,0xC9,0x0F,0x84}, 3);

    CloseHandle(g_h);
    return 0;
}