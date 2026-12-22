#include <windows.h>
#include <tlhelp32.h>
#include <cctype>
#include "Fivem.hpp"
#include <fstream>
#include <filesystem>
#include <unordered_map>
#include <sstream>
#include <psapi.h>
#include <regex>
#include <thread>
#include "Utils/Math/Vectors/Vector3D.hpp"
#include "simplemath.h"
#include "GTADefines.hpp"
#include "cheat/Main/Features/esp.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include "cheat/Main/Options.hpp"
#include <unordered_set>
#include <algorithm>
#include <wininet.h>
#include "cheat/Main/Features/playernames.hpp"

#pragma comment(lib, "wininet.lib")

struct PedBarFix {
	int id;
	float health;
	float armor;
	int hZero = 0;
	int aZero = 0;
	float maxHp = 100.f;
};

std::vector<PedBarFix> pedBarFix;

void CheatLog(const char* msg);

namespace
{
	using namespace Cheat;
	inline bool IsHeapPointer(uint64_t p)
	{
		return p > 0x10000 && p < 0x0000700000000000ULL;
	}

	bool IsValidReplayGlobal(uint64_t globalAddr, uint64_t modBase, uint32_t modSize)
	{
		if (!globalAddr || !modBase || !modSize) return false;

		const uint64_t replay = M_base::mem::Read<uint64_t>(globalAddr);
		if (!IsHeapPointer(replay)) return false;

		const uint64_t pedInterface = M_base::mem::Read<uint64_t>(replay + 0x18);
		if (!IsHeapPointer(pedInterface)) return false;

		const uint64_t pedList = M_base::mem::Read<uint64_t>(pedInterface + 0x100);
		if (!IsHeapPointer(pedList)) return false;

		for (int i = 0; i < 16; ++i)
		{
			const uint64_t ped = M_base::mem::Read<uint64_t>(pedList + (uint64_t)i * 0x10);
			if (!IsHeapPointer(ped)) continue;

			const uint64_t vtable = M_base::mem::Read<uint64_t>(ped);
			if (vtable >= modBase && vtable < modBase + modSize)
				return true;
		}
		return false;
	}

	uint64_t FindReplayGlobalNear(uint64_t modBase, uint32_t modSize,
		uint64_t center, uint64_t radius)
	{
		if (!modBase || !modSize || !center) return 0;

		uint64_t lo = (center > radius) ? (center - radius) : modBase;
		uint64_t hi = center + radius;
		if (lo < modBase) lo = modBase;
		if (hi > modBase + modSize) hi = modBase + modSize;
		lo &= ~7ULL;
		hi &= ~7ULL;
		if (hi <= lo) return 0;

		const HANDLE h = M_base::mem::GetAttachedHandle();
		if (!h) return 0;

		const size_t CHUNK = 0x100000;
		std::vector<uint8_t> buf(CHUNK + 8);

		for (uint64_t addr = lo; addr < hi; addr += CHUNK)
		{
			const size_t want = (size_t)std::min<uint64_t>(CHUNK + 8, hi - addr);
			SIZE_T got = 0;
			if (!ReadProcessMemory(h, (LPCVOID)addr, buf.data(), want, &got) || got < 8)
				continue;

			const size_t count = got / 8;
			for (size_t i = 0; i < count; ++i)
			{
				uint64_t value = 0;
				std::memcpy(&value, buf.data() + i * 8, sizeof(value));
				if (!IsHeapPointer(value)) continue;

				const uint64_t globalAddr = addr + i * 8;
				if (IsValidReplayGlobal(globalAddr, modBase, modSize))
					return globalAddr;
			}
		}
		return 0;
	}

	// ============================================================
	//  BUILD PROFIL TABLOSU
	//
	//  Her satir: build numarasi + modul isaretcileri + struct
	//  offsetleri. Initialize() tek bir dongu ile uygular; build
	//  blogu kopyalamaya gerek yok.
	// ============================================================
	struct BuildProfile
	{
		int build;
		eGAME_VERSION ver;
		uint32_t World, Replay, ViewPort, Camera, Aiming, AimingAt, Bullet, Blip;
		uint32_t Freecam, Invisible, Gravity, SyncTree;
		uint32_t EntType, Armor, PlayerInfo, NetId, WeaponMgr, Frag, CfgFlags, MaxHp;
		uint32_t LastVeh, Driver, DoorLock, Handling, EngineHp, VehState, Stamina, VisFlag, PSpeed;
		uint32_t BoneMgr;
	};

	static const BuildProfile kProfiles[] =
	{
		{ 2060, GAME_VERSION_GTA_b2060, 0x24C8858,0x1EC3828,0x1F6A7E0,0x1F6B940,0x2B958CC,0x1F5EB20,0xFCE6EC,0x1F4F940,
		  0,0,0,0x118786C, 0x10B8,0x14E0,0x10A8,0x78,0x10D8,0x1400,0x1414,0x2A0, 0xD28,0xC68,0x1390,0x938,0x910,0x94A,0xCD4,0x142C,0xCF0, 0x430 },
		{ 2189, GAME_VERSION_GTA_b2189, 0x24E6D90,0x1EE18A8,0x1F888C0,0x1F89768,0x2BC0FCC,0x1F7CBD0,0xFE2154,0x1F6EF80,
		  0,0,0,0x1120D30, 0x10B8,0x14E0,0x10C8,0x78,0x10D8,0x1400,0x1414,0x2A0, 0xD30,0xC68,0x1390,0x938,0x910,0x94A,0xCD4,0x142C,0xCF0, 0x430 },
		{ 2372, GAME_VERSION_GTA_b2372, 0x252DCD8,0x1F05208,0x1F9E9F0,0x1F9F898,0x2BF7CF0,0x1FACDE0,0xFE7EF8,0x1F9FFA0,
		  0,0,0,0x1120D30, 0x10B8,0x14E0,0x10C8,0x88,0x10D8,0x1400,0x1414,0x2A0, 0xD30,0xC68,0x1390,0x938,0x910,0x94A,0xCD4,0x142C,0xCF0, 0x430 },
		{ 2545, GAME_VERSION_GTA_b2545, 0x25667E8,0x1F2E7A8,0x1FD6F70,0x1FD7E18,0x2C32630,0x1FE5360,0xFF1B40,0x1F4F940,
		  0,0,0,0x118786C, 0x10B8,0x1530,0x10A8,0x88,0x10D8,0x1450,0x1464,0x2A0, 0xD30,0xC68,0x1390,0x938,0x910,0x94A,0xCF4,0x147C,0xCF0, 0x430 },
		{ 2612, GAME_VERSION_GTA_b2612, 0x2567DB0,0x1F77EF0,0x1FD8570,0x1FD9418,0x2C33DB0,0x1FE6960,0xFF340C,0x1FDDD20,
		  0,0,0,0x1120D30, 0x10B8,0x1530,0x10C8,0x88,0x10D8,0x1450,0x1464,0x2A0, 0xD30,0xC68,0x1390,0x938,0x910,0x94A,0xCF4,0x147C,0xCF0, 0x430 },
		{ 2699, GAME_VERSION_GTA_b2699, 0x26684D8,0x20304C8,0x20D8C90,0x20D9B38,0x2DA1950,0x20E6CC0,0xFF9D90,0x20E1420,
		  0,0x6A46EE,0,0x1120D30, 0x10B8,0x1530,0x10C8,0x88,0x10D8,0x1450,0x1464,0x2A0, 0xD30,0xC68,0x1390,0x938,0x910,0x94A,0xCF4,0x147C,0xCF0, 0x430 },
		{ 2802, GAME_VERSION_GTA_b2802, 0x254D448,0x1F5B820,0x1FBC100,0x1FBCFA8,0x2CA3594,0x1FCA160,0xFF716C,0x1FBD6E0,
		  0,0x6A46EE,0,0x1120D30, 0x1098,0x1530,0x10A8,0x88,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC48,0x1370,0x938,0x910,0x94A,0xCF4,0x145C,0xCF0, 0x410 },
		{ 2944, GAME_VERSION_GTA_b2944, 0x257BEA0,0x1F42068,0x1FEAAC0,0x1FEB968,0x2CE2A94,0x1FF8AF0,0x1003F80,0x1FF3130,
		  0,0x6A46EE,0,0x118786C, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC48,0x1370,0x918,0x910,0x92A,0xCF4,0x145C,0xD40, 0x430 },
		{ 3095, GAME_VERSION_GTA_b3095, 0x2593320,0x1F58B58,0x20019E0,0x20025B8,0x2D3839C,0x200FA10,0x100F5A4,0x2002888,
		  0,0x6A46EE,0,0x118786C, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC98,0x1370,0x960,0x910,0x972,0xCF4,0x145C,0xD40, 0x430 },
		{ 3258, GAME_VERSION_GTA_b3258, 0x25B14B0,0x1FBD4F0,0x201DBA0,0x201ED50,0x2D3839C,0x202C8D0,0x101A660,0x2023400,
		  0x2552741,0x6A46EE,0xC8C,0x1198558, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC90,0x13C0,0x960,0x910,0x972,0xCF4,0x145C,0xD50, 0x430 },
		{ 3323, GAME_VERSION_GTA_b3323, 0x25C15B0,0x1F85458,0x202DC50,0x202EB48,0x2D3839C,0x200FA10,0x1026CB0,0x20333E0,
		  0,0x6A51DA,0,0x1198558, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC90,0x13C0,0x960,0x910,0x972,0xCF4,0x145C,0xD40, 0x430 },
		{ 3407, GAME_VERSION_GTA_b3407, 0x25D7108,0x1F9A9D8,0x20431C0,0x20440C8,0x2D3839C,0x200FA10,0x102FF8C,0x20440C8,
		  0x27BD43,0x6AC2DA,0xC9C,0x1198558, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC90,0x13C0,0x960,0x910,0x972,0xCF4,0x145C,0xD50, 0x430 },
		{ 3570, GAME_VERSION_GTA_b3570, 0x25EC580,0x1FB0418,0x2058BA0,0x2059A48,0x2D3839C,0x200FA10,0x102D550,0x2061870,
		  0x27D653,0x6AE372,0xC9C,0x118786C, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC90,0x13C0,0x960,0x910,0x972,0xCF4,0x145C,0xD50, 0x430 },
		{ 3751, GAME_VERSION_GTA_b3751, 0x2603908,0,0x206C060,0x206D1C0,0x2D3839C,0x200FA10,0x102B560,0x206D600,
		  0,0x6AE372,0xC9C,0x118786C, 0x1098,0x150C,0x10A8,0xE8,0x10B8,0x1430,0x1444,0x284, 0xD10,0xC90,0x13C0,0x960,0x910,0x972,0xCF4,0x145C,0xD50, 0x430 },
	};
}

namespace Cheat
{
	int initializetime = 0;
	uint64_t ModuleBase = 0;

	void CFiveFramework::ApplyClassicLayout()
	{
		PedPos = 0x90;
		PedHealth = 0x280;
		PedGodFlag = 0x2C;
		PedInvisFlag = 0x189;
		VehPos = 0x90;
		VehHealth = 0x280;
		ViewMatrix = 0x24C;
		PedListOff = 0x100;
		PedMaxOff = 0x108;
		PedInterfaceOff = 0x18;
		VehInterfaceOff = 0x10;
		VehListOff = 0x180;
		VehMaxOff = 0x188;
	}

	// ============================================================
	//  ApplyBuildFallback - kullanicinin dokumunden gelen set
	//
	//  Build listede yoksa 3407 yerine BU kullanilir: dokum daha
	//  yeni ve CPed/CVehicle yerlesimi farkli (Position 0x28 gibi).
	//  build_offsets.json varsa ustune yazar.
	// ============================================================
	void CFiveFramework::ApplyBuildFallback()
	{
		GameBuild = GAME_VERSION_CUSTOM;
		if (!ModuleBase) return;

		World = ModuleBase + 0x603D440;
		ReplayInterface = ModuleBase + 0x1EC2BB8;
		ViewPort = ModuleBase + 0x1F6BF00;
		Camera = ModuleBase + 0x1F6C480;
		HandleBullet = ModuleBase + 0x1032380;
		BlipList = ModuleBase + 0x1A258EC;
		bIsPlayerAiming = ModuleBase + 0x2D3839C;
		PlayerAimingAt = ModuleBase + 0x200FA10;
		Freecam_offset = 0;

		// --- CPed / CVehicle yerlesimi (dokum) ---
		PedPos = 0x28;
		PedHealth = 0x2A4;
		MaxHealth = 0x2A8;
		Armor = 0xDA0;
		PlayerInfo = 0x28C;
		LastVehicle = 0xD04;
		WeaponManager = 0x10B4;
		VehPos = 0x30;
		VehHealth = 0x290;
		EngineHealth = 0x28C;
		Handling = 0x7DC;
		VehInterfaceOff = 0x58;
		PedInterfaceOff = 0x18;
		ViewMatrix = 0x24C0;

		// --- degismeyen / dokumde olmayan ---
		EntityType = 0x1098;
		BoneManager = 0x430;
		PlayerNetID = 0xE8;
		FragInsNmGTA = 0x1430;
		ConfigFlags = 0x1444;
		Driver = 0xC90;
		DoorLock = 0x13C0;
		VehicleState = 0x972;
		Stamina = 0xCF4;
		VisibleFlag = 0x145C;
		PlayerSpeed = 0xD50;
		gravity = 0xC9C;
		invisible = 0x6AE372;
		SyncTree = 0x118786C;
		VehDynComp = 0x50;
		DynCompCollider = 0x50;
		ColliderVelocity = 0x70;
		VehTransformFwd = 0x70;
	}

	void CFiveFramework::Initialize()
	{
		if (Build_Found && ModuleBase && ReplayInterface)
			return;

		HKEY hKey;
		WCHAR Buffer[MAX_PATH];
		DWORD BufferSize = sizeof(Buffer);
		if (SafeCall(RegOpenKeyEx)(HKEY_CURRENT_USER, xorstr_(L"SOFTWARE\\CitizenFX\\FiveM"), 0, KEY_READ, &hKey) == ERROR_SUCCESS)
		{
			if (RegQueryValueEx(hKey, xorstr_(L"Last Run Location"), NULL, NULL, (LPBYTE)Buffer, &BufferSize) == ERROR_SUCCESS)
			{
				std::string BasePath = M_base::Misc::Wstring2String(std::wstring(Buffer));
				if (!BasePath.empty())
				{
					FivemFolder = BasePath;
					iniPath = BasePath + xorstr_("CitizenFX.ini");
				}
			}
			SafeCall(RegCloseKey)(hKey);
		}

		std::wifstream iniFile(iniPath);
		if (!iniFile.is_open())
			return;

		std::wstring line;
		std::wstring savedBuildNumber;
		while (std::getline(iniFile, line))
		{
			if (line.find(xorstr_(L"SavedBuildNumber")) != std::wstring::npos)
			{
				size_t pos = line.find(L"=");
				if (pos != std::wstring::npos)
				{
					savedBuildNumber = line.substr(pos + 1);
					break;
				}
			}
		}
		iniFile.close();

		if (savedBuildNumber.empty())
			return;

		// ============================================================
		//  PID + ModuleBase BIR KEZ, build zincirinden ONCE
		// ============================================================
		Pid = GetGTAPID();
		if (!Pid) { CheatLog("init: FiveM process yok"); return; }

		ModuleName = GetProcessName(Pid);
		{
			std::string low = ModuleName;
			std::transform(low.begin(), low.end(), low.begin(), ::tolower);
			if (low.find("gameprocess.exe") == std::string::npos &&
				low.find("gtaprocess.exe") == std::string::npos)
			{
				CheatLog(("init: yanlis process: " + ModuleName).c_str());
				Pid = 0;
				return;
			}
		}

		ModuleBase = M_base::mem::GetModuleBaseByName(Pid, M_base::Misc::String2WString(ModuleName));
		if (!ModuleBase) { CheatLog("init: ModuleBase okunamadi"); Pid = 0; return; }

		buildNumber = GetBuild(Pid);
		{
			char b[64];
			snprintf(b, sizeof(b), "init: build=%d base=+0x%llX", buildNumber, (unsigned long long)ModuleBase);
			CheatLog(b);
		}

		ApplyClassicLayout();

		const BuildProfile* hit = nullptr;
		for (const auto& p : kProfiles)
			if (p.build == buildNumber) { hit = &p; break; }

		if (hit)
		{
			GameBuild = hit->ver;
			World = hit->World ? ModuleBase + hit->World : 0;
			ReplayInterface = hit->Replay ? ModuleBase + hit->Replay : 0;
			ViewPort = hit->ViewPort ? ModuleBase + hit->ViewPort : 0;
			Camera = hit->Camera ? ModuleBase + hit->Camera : 0;
			bIsPlayerAiming = hit->Aiming ? ModuleBase + hit->Aiming : 0;
			PlayerAimingAt = hit->AimingAt ? ModuleBase + hit->AimingAt : 0;
			HandleBullet = hit->Bullet ? ModuleBase + hit->Bullet : 0;
			BlipList = hit->Blip ? ModuleBase + hit->Blip : 0;
			Freecam_offset = hit->Freecam;
			invisible = hit->Invisible;
			gravity = hit->Gravity;
			SyncTree = hit->SyncTree;

			EntityType = hit->EntType;
			Armor = hit->Armor;
			PlayerInfo = hit->PlayerInfo;
			PlayerNetID = hit->NetId;
			WeaponManager = hit->WeaponMgr;
			FragInsNmGTA = hit->Frag;
			ConfigFlags = hit->CfgFlags;
			MaxHealth = hit->MaxHp;
			LastVehicle = hit->LastVeh;
			Driver = hit->Driver;
			DoorLock = hit->DoorLock;
			Handling = hit->Handling;
			EngineHealth = hit->EngineHp;
			VehicleState = hit->VehState;
			Stamina = hit->Stamina;
			VisibleFlag = hit->VisFlag;
			PlayerSpeed = hit->PSpeed;
			BoneManager = hit->BoneMgr;

			Build_Found = true;
		}
		else
		{
			ApplyBuildFallback();
			Build_Found = true;
			char dbg[224];
			snprintf(dbg, sizeof(dbg),
				"build %d listede yok -> dokum fallback'i kullanildi. ESP yanlissa "
				"build_offsets.json ile duzelt.", buildNumber);
			CheatLog(dbg);
		}

		if (!Build_Found) return;

		// JSON: kullanici dosyasi her zaman kazanir
		LoadOverridesFromJson();

		ScanForOffsets();

		// ReplayInterface sart
		if (!ReplayInterface)
		{
			const uint32_t ms = (uint32_t)M_base::mem::GetRealModuleSize(ModuleBase);
			uint64_t rHit = 0;
			if (ms && ViewPort && ViewPort > 0xA8788)
				rHit = FindReplayGlobalNear(ModuleBase, ms, ViewPort - 0xA8788, 0x20000);
			if (!rHit && ms && ViewPort && ViewPort > 0x606B0)
				rHit = FindReplayGlobalNear(ModuleBase, ms, ViewPort - 0x606B0, 0x20000);
			if (!rHit && ms)
				rHit = FindReplayGlobalNear(ModuleBase, ms, ModuleBase + 0x1F80000, 0x300000);
			if (rHit) ReplayInterface = rHit;
		}

		if (!World || !ViewPort || !Camera || !ReplayInterface)
		{
			CheatLog("init: kritik isaretci eksik -> yeniden denenecek");
			Build_Found = false;
			return;
		}

		M_base::mem::AttachProces(Pid);
		if (!M_base::mem::GetAttachedHandle())
		{
			CheatLog("init: AttachProcess basarisiz");
			Build_Found = false;
			return;
		}

		InitializeServerInfo();
	}

	void CFiveFramework::LoadOverridesFromJson()
	{
		std::ifstream f("build_offsets.json");
		if (!f.is_open()) return;

		std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		f.close();
		if (all.size() < 10) return;

		int applied = 0;
		auto grab = [&](const char* key, uintptr_t& target, bool absolute) {
			const std::string k = std::string("\"") + key + "\"";
			size_t p = all.find(k);
			if (p == std::string::npos) return;
			p = all.find(':', p);
			if (p == std::string::npos) return;
			++p;
			while (p < all.size() && (all[p] == ' ' || all[p] == '"')) ++p;
			const uintptr_t v = (uintptr_t)_strtoui64(all.c_str() + p, nullptr, 0);
			if (!v) return;
			target = absolute ? ModuleBase + v : v;
			++applied;
			};

		// mutlak adresler
		grab("World", World, true);
		grab("Camera", Camera, true);
		grab("ViewPort", ViewPort, true);
		grab("ReplayInterface", ReplayInterface, true);
		grab("bIsPlayerAiming", bIsPlayerAiming, true);
		grab("PlayerAimingAt", PlayerAimingAt, true);
		grab("HandleBullet", HandleBullet, true);
		grab("BlipList", BlipList, true);

		// struct offsetleri (duz sayi)
		grab("PedPos", PedPos, false);
		grab("PedHealth", PedHealth, false);
		grab("PedGodFlag", PedGodFlag, false);
		grab("PedInvisFlag", PedInvisFlag, false);
		grab("Armor", Armor, false);
		grab("PlayerInfo", PlayerInfo, false);
		grab("MaxHealth", MaxHealth, false);
		grab("LastVehicle", LastVehicle, false);
		grab("WeaponManager", WeaponManager, false);
		grab("FragInsNmGTA", FragInsNmGTA, false);
		grab("ConfigFlags", ConfigFlags, false);
		grab("VehPos", VehPos, false);
		grab("VehHealth", VehHealth, false);
		grab("EngineHealth", EngineHealth, false);
		grab("Handling", Handling, false);
		grab("Driver", Driver, false);
		grab("DoorLock", DoorLock, false);
		grab("ViewMatrix", ViewMatrix, false);
		grab("PedListOff", PedListOff, false);
		grab("PedInterfaceOff", PedInterfaceOff, false);
		grab("VehInterfaceOff", VehInterfaceOff, false);

		if (applied > 0)
		{
			char b[96];
			snprintf(b, sizeof(b), "build_offsets.json: %d deger uygulandi", applied);
			CheatLog(b);
		}
	}

	bool CFiveFramework::ScanForOffsets()
	{
		if (!Pid || !ModuleBase) return false;

		M_base::mem::AttachProces(Pid);

		uint32_t modSize = 0;
		{
			const HANDLE h = M_base::mem::GetAttachedHandle();
			if (h)
			{
				HMODULE mods[1024]; DWORD need = 0;
				if (EnumProcessModules(h, mods, sizeof(mods), &need))
				{
					const int cnt = (int)(need / sizeof(HMODULE));
					for (int i = 0; i < cnt; i++)
					{
						MODULEINFO mi{};
						if (!GetModuleInformation(h, mods[i], &mi, sizeof(mi))) continue;
						if ((uint64_t)mi.lpBaseOfDll == ModuleBase)
						{
							modSize = mi.SizeOfImage;
							break;
						}
					}
				}
			}
		}
		if (!modSize)
		{
			CheatLog("scan: modul boyutu okunamadi, atlandi");
			return false;
		}

		const uint64_t b = ModuleBase;
		int found = 0;

		auto scan = [&](const char* name, const std::vector<uint8_t>& sig,
			int opLen, uintptr_t& out) -> bool {

				if (out) return false;

				const uintptr_t a = M_base::mem::FindSignature(sig, b, modSize);
				if (!a) return false;
				const uintptr_t r = (uintptr_t)M_base::mem::ResolveRIPRel(a, opLen);
				if (!r) return false;
				out = r;
				++found;
				char m[96];
				snprintf(m, sizeof(m), "scan: %-14s +0x%X", name, (unsigned)(r - b));
				CheatLog(m);
				return true;
			};

		scan("World", { 0x48,0x8B,0x05,0,0,0,0, 0x45,0,0,0,0, 0x48,0x8B,0x48,0x08, 0x48,0x85,0xC9,0x74,0x07 }, 3, World);
		scan("ReplayIfc", { 0x48,0x8D,0x0D,0,0,0,0, 0x48,0x8B,0xD7,0xE8 }, 3, ReplayInterface);
		scan("Camera", { 0x48,0x8B,0x05,0,0,0,0, 0x48,0x8B,0x98,0,0,0,0, 0xEB }, 3, Camera);
		scan("BlipList", { 0x4C,0x8D,0x05,0,0,0,0, 0x0F,0xB7,0xC1 }, 3, BlipList);
		scan("ViewPort", { 0x48,0x8B,0x15,0,0,0,0, 0x48,0x8D,0x2D,0,0,0,0, 0x48,0x8B,0xCD }, 3, ViewPort);

		{
			const uintptr_t a = M_base::mem::FindSignature(
				{ 0x80,0x3D,0,0,0,0,0, 0x74,0, 0x48,0x8B,0x05 }, b, modSize);
			if (a) {
				const uintptr_t r1 = (uintptr_t)M_base::mem::ResolveRIPRel(a, 2);
				const uintptr_t r2 = (uintptr_t)M_base::mem::ResolveRIPRel(a + 9, 3);
				if (r1 && !bIsPlayerAiming) { bIsPlayerAiming = r1; ++found; }
				if (r2 && !PlayerAimingAt) { PlayerAimingAt = r2; ++found; }
			}
		}
		{
			const uintptr_t a = M_base::mem::FindSignature(
				{ 0xF3,0x41,0x0F,0x10,0x19,0xF3,0x41,0x0F,0x10,0x41,0x04,0xF3,0x41,0x0F,0x10,0x51,0x08 },
				b, modSize);
			if (a && !HandleBullet) { HandleBullet = a; ++found; }
		}

		auto resolveStructOffset = [&](const char* name,
			const std::vector<uint8_t>& sig, int dispOff, uint64_t& out) {

				const uintptr_t a = M_base::mem::FindSignature(sig, b, modSize);
				if (!a) return;

				const int32_t disp = M_base::mem::Read<int32_t>(a + dispOff);
				if (disp <= 0x100 || disp > 0x8000) return;

				out = (uint64_t)disp;
				++found;
				char m[128];
				snprintf(m, sizeof(m), "scan: %-14s +0x%X (IMZA)", name, (unsigned)out);
				CheatLog(m);
			};

		resolveStructOffset("VehDoorLock",
			{ 0x74,0x00,0x83,0xB9,0,0,0,0,0x00,0x75,0x00,0x45,0x84,0xF6 }, 4, DoorLock);
		resolveStructOffset("VehEngineHP",
			{ 0xF3,0x0F,0x11,0x80,0,0,0,0,0x48,0x8B,0x87,0,0,0,0,0xF3,0x0F,0x10,0x05 }, 4, EngineHealth);
		resolveStructOffset("VehHandling",
			{ 0x48,0x8B,0x83,0,0,0,0,0x8B,0xD5,0x48,0x89,0x44,0x24,0x00,0x4C,0x89,0x74,0x24 }, 3, Handling);
		resolveStructOffset("VehDriver",
			{ 0x4C,0x8B,0x94,0xC7,0,0,0,0,0xEB,0x00,0x4D,0x8B,0xD6,0x41,0x8A,0x82 }, 4, Driver);
		resolveStructOffset("VehFix2",
			{ 0xF3,0x0F,0x10,0x80,0,0,0,0,0xF3,0x0F,0x10,0x89,0,0,0,0,0x0F,0x28,0xDA }, 4, VehFix2);
		resolveStructOffset("VehFix3",
			{ 0xF3,0x0F,0x10,0xB8,0,0,0,0,0x8B,0x81 }, 4, VehFix3);
		resolveStructOffset("VehFix4",
			{ 0x8A,0x87,0,0,0,0,0xC0,0xE8,0x00,0x88,0x82,0,0,0,0,
			 0x8A,0x87,0,0,0,0,0xC0,0xE8,0x00,0x41,0x22,0xC6,
			 0x88,0x82,0,0,0,0,0x48,0x8B,0x87 }, 2, VehFix4);

		if (!IsValidReplayGlobal(ReplayInterface, b, modSize))
		{
			const uint64_t previous = ReplayInterface;
			ReplayInterface = 0;

			uint64_t hit = 0;
			if (ViewPort && ViewPort > 0xA8788)
				hit = FindReplayGlobalNear(b, modSize, ViewPort - 0xA8788, 0x20000);
			if (!hit && ViewPort && ViewPort > 0x606B0)
				hit = FindReplayGlobalNear(b, modSize, ViewPort - 0x606B0, 0x20000);
			if (!hit)
				hit = FindReplayGlobalNear(b, modSize, b + 0x1F80000, 0x300000);

			if (hit)
			{
				ReplayInterface = hit;
				++found;
				char m[128];
				snprintf(m, sizeof(m), "scan: ReplayIfc +0x%X (YAPI)", (unsigned)(hit - b));
				CheatLog(m);
			}
			else
			{
				char m[128];
				snprintf(m, sizeof(m), "scan: ReplayIfc BULUNAMADI (eski +0x%X)",
					(unsigned)(previous ? previous - b : 0));
				CheatLog(m);
			}
		}

		char om[256];
		snprintf(om, sizeof(om),
			"offsets: World=+0x%X ViewPort=+0x%X Camera=+0x%X BlipList=+0x%X Bullet=+0x%X ReplayIfc=+0x%X",
			(unsigned)(World ? World - b : 0), (unsigned)(ViewPort ? ViewPort - b : 0),
			(unsigned)(Camera ? Camera - b : 0), (unsigned)(BlipList ? BlipList - b : 0),
			(unsigned)(HandleBullet ? HandleBullet - b : 0), (unsigned)(ReplayInterface ? ReplayInterface - b : 0));
		CheatLog(om);

		return found > 0;
	}

	std::string CFiveFramework::GetProcessName(DWORD processID) {
		HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processID);
		if (!hProcess) return xorstr_("Unknown");

		char processName[MAX_PATH] = "<Unknown>";
		GetModuleBaseNameA(hProcess, NULL, processName, sizeof(processName) / sizeof(char));

		CloseHandle(hProcess);
		return std::string(processName);
	}

	uintptr_t CFiveFramework::GetRemoteModuleHandle(DWORD dwProcessId, const wchar_t* szModuleName) {
		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, dwProcessId);
		if (hSnapshot == INVALID_HANDLE_VALUE) return 0;

		MODULEENTRY32 me32 = { sizeof(MODULEENTRY32) };
		if (Module32First(hSnapshot, &me32)) {
			do {
				if (_wcsicmp(me32.szModule, szModuleName) == 0) {
					CloseHandle(hSnapshot);
					return reinterpret_cast<uintptr_t>(me32.hModule);
				}
			} while (Module32Next(hSnapshot, &me32));
		}
		CloseHandle(hSnapshot);
		return 0;
	}

	int CFiveFramework::GetGTAPID() {
		HANDLE hProcessSnap;
		PROCESSENTRY32 pe32;
		int result = 0;

		hProcessSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if (hProcessSnap == INVALID_HANDLE_VALUE) return 0;

		pe32.dwSize = sizeof(PROCESSENTRY32);
		if (!Process32First(hProcessSnap, &pe32)) {
			CloseHandle(hProcessSnap);
			return 0;
		}

		do {
			char buffer[260] = { 0 };
			int converted = WideCharToMultiByte(CP_UTF8, 0, pe32.szExeFile, -1, buffer, 260, NULL, NULL);
			if (converted == 0) continue;

			std::string exeName = buffer;
			std::transform(exeName.begin(), exeName.end(), exeName.begin(), ::tolower);

			if (exeName.find("fivem") == 0 &&
				(exeName.find(xorstr_("gameprocess.exe")) != std::string::npos ||
					exeName.find(xorstr_("gtaprocess.exe")) != std::string::npos)) {
				result = static_cast<int>(pe32.th32ProcessID);
				break;
			}
		} while (Process32Next(hProcessSnap, &pe32));

		CloseHandle(hProcessSnap);
		return result;
	}

	int CFiveFramework::GetBuild(int Pid_) {
		HANDLE hProcess = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, Pid_);
		if (!hProcess) return 0;

		HMODULE hMods[1024];
		DWORD cbNeeded;
		uintptr_t baseAddress = 0;

		if (EnumProcessModules(hProcess, hMods, sizeof(hMods), &cbNeeded)) {
			baseAddress = reinterpret_cast<uintptr_t>(hMods[0]);
		}
		else {
			CloseHandle(hProcess);
			return 0;
		}

		MODULEINFO moduleInfo;
		if (!GetModuleInformation(hProcess, hMods[0], &moduleInfo, sizeof(moduleInfo))) {
			CloseHandle(hProcess);
			return 0;
		}

		std::string prefix = xorstr_("_SubProcess_game_");
		std::string suffix = xorstr_(".bin");

		const size_t CHUNK_SIZE = 4096;
		char* buffer = new char[CHUNK_SIZE + prefix.length()];

		const size_t ONE_MB = 1024 * 1024;
		const size_t HUNDRED_MB = 100 * ONE_MB;

		size_t maxSearchSize = HUNDRED_MB;
		if (static_cast<size_t>(moduleInfo.SizeOfImage) < maxSearchSize)
			maxSearchSize = static_cast<size_t>(moduleInfo.SizeOfImage);

		int result = 0;

		for (size_t offset = 0; offset < maxSearchSize; offset += CHUNK_SIZE) {
			SIZE_T bytesRead = 0;
			memset(buffer, 0, CHUNK_SIZE + prefix.length());

			if (!ReadProcessMemory(hProcess, (LPCVOID)(baseAddress + offset), buffer, CHUNK_SIZE, &bytesRead) || bytesRead == 0)
				continue;

			std::string chunk(buffer, bytesRead);

			size_t prefixPos = chunk.find(prefix);
			if (prefixPos != std::string::npos) {
				std::string extendedChunk = chunk;

				if (prefixPos + prefix.length() + 20 > bytesRead) {
					char extraBuffer[1024] = { 0 };
					SIZE_T extraBytesRead = 0;
					if (ReadProcessMemory(hProcess, (LPCVOID)(baseAddress + offset + bytesRead),
						extraBuffer, sizeof(extraBuffer), &extraBytesRead) && extraBytesRead > 0)
						extendedChunk.append(extraBuffer, extraBytesRead);
				}

				size_t suffixPos = extendedChunk.find(suffix, prefixPos);
				if (suffixPos != std::string::npos && suffixPos > prefixPos) {
					size_t versionStart = prefixPos + prefix.length();
					std::string versionStr = extendedChunk.substr(versionStart, suffixPos - versionStart);

					std::string numericPart;
					for (char c : versionStr) {
						if (std::isdigit(c)) numericPart += c;
						else break;
					}

					if (!numericPart.empty()) {
						try { result = std::stoi(numericPart); break; }
						catch (...) {}
					}
				}
			}
		}

		delete[] buffer;
		CloseHandle(hProcess);
		return result;
	}

	void CFiveFramework::InitializeServerInfo()
	{
		if (FivemFolder.empty() || CrashoMetryLocation.empty())
		{
			HKEY hKey;
			WCHAR Buffer[MAX_PATH];
			DWORD BufferSize = sizeof(Buffer);
			if (SafeCall(RegOpenKeyEx)(HKEY_CURRENT_USER, xorstr_(L"SOFTWARE\\CitizenFX\\FiveM"), 0, KEY_READ, &hKey) == ERROR_SUCCESS)
			{
				if (RegQueryValueEx(hKey, xorstr_(L"Last Run Location"), NULL, NULL, (LPBYTE)Buffer, &BufferSize) == ERROR_SUCCESS)
				{
					std::string BasePath = M_base::Misc::Wstring2String(std::wstring(Buffer));
					if (!BasePath.empty())
					{
						FivemFolder = BasePath;
						CrashoMetryLocation = BasePath + xorstr_("data\\cache\\crashometry");
					}
				}
				SafeCall(RegCloseKey)(hKey);
			}
		}

		RefreshServerAddress();

		static bool isnameinit = false;
		if (ServerIp.size() > 4 && !isnameinit)
		{
			isnameinit = true;
			std::thread([&]() { this->UpdateNamesThread(); }).detach();
		}
	}

	bool CFiveFramework::RefreshServerAddress()
	{
		std::string oldIp = ServerIp;
		std::string oldPort = ServerPort;

		if (!CrashoMetryLocation.empty())
		{
			std::ifstream Crashometry(CrashoMetryLocation, std::ios::binary);
			if (Crashometry.is_open())
			{
				std::string RawText((std::istreambuf_iterator<char>(Crashometry)), std::istreambuf_iterator<char>());
				if (!RawText.empty())
				{
					auto crashVal = [&](const char* key) -> std::string {
						size_t want = strlen(key);
						size_t i = 0;
						while (i + 8 <= RawText.size())
						{
							uint32_t kl = 0, vl = 0;
							memcpy(&kl, RawText.data() + i, 4); i += 4;
							memcpy(&vl, RawText.data() + i, 4); i += 4;
							if (kl == 0 || kl > 256 || vl > 8192) break;
							if (i + kl + vl > RawText.size()) break;
							if (kl == want && memcmp(RawText.data() + i, key, want) == 0)
							{
								std::string v(RawText.data() + i + kl, vl);
								size_t s = 0;
								while (s < v.size() && (v[s] == '\0' || v[s] == ' ')) ++s;
								while (!v.empty() && (v.back() == '\0' || v.back() == ' ')) v.pop_back();
								return s < v.size() ? v.substr(s) : std::string();
							}
							i += kl + vl;
						}
						return std::string();
						};

					std::string hostport = crashVal("last_server");

					if (hostport.empty())
					{
						std::string url = crashVal("last_server_url");
						if (!url.empty())
						{
							size_t scheme = url.find("://");
							std::string h = (scheme == std::string::npos) ? url : url.substr(scheme + 3);
							size_t slash = h.find('/');
							if (slash != std::string::npos) h = h.substr(0, slash);
							hostport = h;
						}
					}

					if (hostport.find("cfx.re") != std::string::npos)
					{
						std::string loc = M_base::Misc::ResolveHttpRedirect(
							M_base::Misc::String2WString("https://" + hostport));
						if (!loc.empty())
						{
							size_t scheme = loc.find("://");
							std::string h = (scheme == std::string::npos) ? loc : loc.substr(scheme + 3);
							size_t slash = h.find('/');
							if (slash != std::string::npos) h = h.substr(0, slash);
							hostport = h;
						}
						else hostport.clear();
					}

					size_t colon = hostport.find_last_of(':');
					if (colon != std::string::npos && colon + 1 < hostport.size())
					{
						std::string port = hostport.substr(colon + 1);
						bool digits = !port.empty();
						for (char c : port) if (c < '0' || c > '9') { digits = false; break; }
						if (digits)
						{
							ServerIp = hostport.substr(0, colon);
							ServerPort = port;
						}
					}
				}
			}
		}

		bool changed = (ServerIp != oldIp || ServerPort != oldPort);
		if (changed)
		{
			char buf[192];
			snprintf(buf, sizeof(buf), "ServerInfo: SWITCHED to '%s:%s'", ServerIp.c_str(), ServerPort.c_str());
			CheatLog(buf);
		}
		return changed;
	}

	float CFiveFramework::ImVec2Distance(const ImVec2& a, const ImVec2& b) {
		return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
	}

	ImVec2 CFiveFramework::WorldToScreen2(Vector3D Pos)
	{
		if (!pViewPort)
		{
			pViewPort = M_base::mem::Read<uint64_t>(ViewPort);
			if (!pViewPort) return ImVec2(0, 0);
		}

		Matrix4x4 ViewMatrixM = M_base::mem::Read<Matrix4x4>(pViewPort + ViewMatrix);
		ViewMatrixM.TransposeThisMatrix();

		Vector4D VecX(ViewMatrixM._21, ViewMatrixM._22, ViewMatrixM._23, ViewMatrixM._24);
		Vector4D VecY(ViewMatrixM._31, ViewMatrixM._32, ViewMatrixM._33, ViewMatrixM._34);
		Vector4D VecZ(ViewMatrixM._41, ViewMatrixM._42, ViewMatrixM._43, ViewMatrixM._44);

		Vector3D ScreenPos;
		ScreenPos.x = (VecX.x * Pos.x) + (VecX.y * Pos.y) + (VecX.z * Pos.z) + VecX.w;
		ScreenPos.y = (VecY.x * Pos.x) + (VecY.y * Pos.y) + (VecY.z * Pos.z) + VecY.w;
		ScreenPos.z = (VecZ.x * Pos.x) + (VecZ.y * Pos.y) + (VecZ.z * Pos.z) + VecZ.w;

		ScreenPos.z = 1.0f / ScreenPos.z;
		ScreenPos.x *= ScreenPos.z;
		ScreenPos.y *= ScreenPos.z;

		ScreenPos.x += ImGui::GetIO().DisplaySize.x / 2 + float(0.5f * ScreenPos.x * ImGui::GetIO().DisplaySize.x + 0.5f);
		ScreenPos.y = ImGui::GetIO().DisplaySize.y / 2 - float(0.5f * ScreenPos.y * ImGui::GetIO().DisplaySize.y + 0.5f);

		return ImVec2(ScreenPos.x, ScreenPos.y);
	}

	ImVec2 CFiveFramework::WorldToScreen(Vector3D Pos)
	{
		if (!pViewPort)
		{
			pViewPort = M_base::mem::Read<uint64_t>(ViewPort);
			if (!pViewPort) return ImVec2(0, 0);
		}

		Matrix4x4 ViewMatrixM = M_base::mem::Read<Matrix4x4>(pViewPort + ViewMatrix);
		ViewMatrixM.TransposeThisMatrix();

		Vector4D VecX(ViewMatrixM._21, ViewMatrixM._22, ViewMatrixM._23, ViewMatrixM._24);
		Vector4D VecY(ViewMatrixM._31, ViewMatrixM._32, ViewMatrixM._33, ViewMatrixM._34);
		Vector4D VecZ(ViewMatrixM._41, ViewMatrixM._42, ViewMatrixM._43, ViewMatrixM._44);

		Vector3D ScreenPos;
		ScreenPos.x = (VecX.x * Pos.x) + (VecX.y * Pos.y) + (VecX.z * Pos.z) + VecX.w;
		ScreenPos.y = (VecY.x * Pos.x) + (VecY.y * Pos.y) + (VecY.z * Pos.z) + VecY.w;
		ScreenPos.z = (VecZ.x * Pos.x) + (VecZ.y * Pos.y) + (VecZ.z * Pos.z) + VecZ.w;

		if (ScreenPos.z <= 0.1f) return ImVec2(0, 0);

		ScreenPos.z = 1.0f / ScreenPos.z;
		ScreenPos.x *= ScreenPos.z;
		ScreenPos.y *= ScreenPos.z;

		ScreenPos.x += ImGui::GetIO().DisplaySize.x / 2 + float(0.5f * ScreenPos.x * ImGui::GetIO().DisplaySize.x + 0.5f);
		ScreenPos.y = ImGui::GetIO().DisplaySize.y / 2 - float(0.5f * ScreenPos.y * ImGui::GetIO().DisplaySize.y + 0.5f);

		return ImVec2(ScreenPos.x, ScreenPos.y);
	}

	void CFiveFramework::CacheW2S()
	{
		m_w2sReady = false;
		if (!pViewPort)
		{
			pViewPort = M_base::mem::Read<uint64_t>(ViewPort);
			if (!pViewPort) return;
		}
		Matrix4x4 ViewMatrixM = M_base::mem::Read<Matrix4x4>(pViewPort + ViewMatrix);
		ViewMatrixM.TransposeThisMatrix();
		m_w2s[0] = ViewMatrixM._21; m_w2s[1] = ViewMatrixM._22; m_w2s[2] = ViewMatrixM._23; m_w2s[3] = ViewMatrixM._24;
		m_w2s[4] = ViewMatrixM._31; m_w2s[5] = ViewMatrixM._32; m_w2s[6] = ViewMatrixM._33; m_w2s[7] = ViewMatrixM._34;
		m_w2s[8] = ViewMatrixM._41; m_w2s[9] = ViewMatrixM._42; m_w2s[10] = ViewMatrixM._43; m_w2s[11] = ViewMatrixM._44;
		m_w2sReady = true;
	}

	ImVec2 CFiveFramework::WorldToScreenC(Vector3D Pos)
	{
		if (!m_w2sReady) return WorldToScreen(Pos);

		Vector3D s;
		s.x = m_w2s[0] * Pos.x + m_w2s[1] * Pos.y + m_w2s[2] * Pos.z + m_w2s[3];
		s.y = m_w2s[4] * Pos.x + m_w2s[5] * Pos.y + m_w2s[6] * Pos.z + m_w2s[7];
		s.z = m_w2s[8] * Pos.x + m_w2s[9] * Pos.y + m_w2s[10] * Pos.z + m_w2s[11];

		if (s.z <= 0.1f) return ImVec2(0, 0);

		s.z = 1.0f / s.z;
		s.x *= s.z;
		s.y *= s.z;

		s.x += ImGui::GetIO().DisplaySize.x / 2 + float(0.5f * s.x * ImGui::GetIO().DisplaySize.x + 0.5f);
		s.y = ImGui::GetIO().DisplaySize.y / 2 - float(0.5f * s.y * ImGui::GetIO().DisplaySize.y + 0.5f);
		return ImVec2(s.x, s.y);
	}

	float CalcDist(ImVec2 pos1, ImVec2 pos2)
	{
		float dx = pos2.x - pos1.x;
		float dy = pos2.y - pos1.y;
		return std::sqrt(dx * dx + dy * dy);
	}

	bool DeadCheck(Entity& Peds, Vector3D HeadPos, Vector3D ChestPos)
	{
		if ((HeadPos.x == 0.f && HeadPos.y == 0.f && HeadPos.z == 0.f) ||
			(ChestPos.x == 0.f && ChestPos.y == 0.f && ChestPos.z == 0.f))
		{
			Peds.Dead = false;
			return false;
		}

		float HDiff = std::abs(HeadPos.z - ChestPos.z);

		if (HDiff < 0.03f) { Peds.Dead = true; return true; }
		Peds.Dead = false;
		return false;
	}

	static void ResolveBars(int netId, float rawH, float rawA, bool deadPosture, float& outH, float& outA,
		int& outMax, float realMax)
	{
		float effH = rawH - 100.f;

		if (pedBarFix.size() > 512) pedBarFix.clear();

		PedBarFix* f = nullptr;
		for (auto& item : pedBarFix) if (item.id == netId) { f = &item; break; }
		if (!f) { pedBarFix.push_back({ netId, (effH > 0.f ? effH : 0.f), (rawA > 0.f ? rawA : 0.f), 0, 0, 100.f }); f = &pedBarFix.back(); }

		if (realMax > 1.f && realMax < 5000.f)
		{
			if (f->maxHp < 1.f) f->maxHp = realMax;
			else if (fabsf(f->maxHp - realMax) > 1.f && effH > 1.f) f->maxHp = realMax;
		}
		const float denom = (f->maxHp > 1.f) ? f->maxHp : 100.f;

		if (effH > 0.f) f->hZero = 0;
		else if (f->hZero < 3) f->hZero++;

		const bool dead = (deadPosture || f->hZero >= 3);
		const float target = dead ? 0.f : (effH > 0.f ? effH : f->health);

		f->health = (f->health < 0.f) ? target : (f->health + (target - f->health) * 0.35f);
		if (std::fabs(f->health - target) < 0.5f) f->health = target;

		outH = f->health;
		outMax = (int)(denom + 0.5f);

		if (rawA > 0.f) f->aZero = 0;
		else if (f->aZero < 3) f->aZero++;

		const bool deadA = (deadPosture || f->aZero >= 3);
		const float targetA = deadA ? 0.f : (rawA > 0.f ? rawA : f->armor);

		f->armor = (f->armor < 0.f) ? targetA : (f->armor + (targetA - f->armor) * 0.35f);
		if (std::fabs(f->armor - targetA) < 0.5f) f->armor = targetA;

		outA = f->armor;
	}

	const float PI = 3.14159265358979323846f;

	float RAD2DEG(float radians) { return radians * (180.0f / PI); }

	int loop1 = 900;
	int loop2 = 1;
	int loop3 = 100;
	int loop4 = 10;
	int loop5 = 30;
	int loop6 = 900;

	int RefreshThreshold = 600;
	int RefreshThreshold2 = 80;

	int LastValidEntities = 0;
	bool vischeck = false;
	std::unordered_map<uint32_t, int> LastHealth;
	std::unordered_map<uint32_t, int> LastArmor;
	std::unordered_map<uint32_t, int> Azero;

	bool CFiveFramework::UpdateEntityList()
	{
		++loop1; ++loop2; ++loop3; ++loop4; ++loop5;

		if (loop1 > RefreshThreshold)
		{
			loop1 = 0;
			LockLists.lock();

			if (!ReplayInterface || !World || !ViewPort || !Camera)
			{
				LockLists.unlock(); return false;
			}

			if (!ReplayInterface)
			{
				static DWORD lastReplayTry = 0;
				const DWORD nowTick = GetTickCount();
				if (nowTick - lastReplayTry > 3000)
				{
					lastReplayTry = nowTick;
					const uint32_t ms = (uint32_t)M_base::mem::GetRealModuleSize(ModuleBase);
					if (ms)
					{
						uint64_t hit = 0;
						if (ViewPort && ViewPort > 0xA8788)
							hit = FindReplayGlobalNear(ModuleBase, ms, ViewPort - 0xA8788, 0x20000);
						if (!hit && ViewPort && ViewPort > 0x606B0)
							hit = FindReplayGlobalNear(ModuleBase, ms, ViewPort - 0x606B0, 0x20000);
						if (hit)
						{
							ReplayInterface = hit;
							char m[128];
							snprintf(m, sizeof(m), "lazy: ReplayIfc +0x%X", (unsigned)(hit - ModuleBase));
							CheatLog(m);
						}
					}
				}
			}

			pReplayInterface = (CReplayInterface*)M_base::mem::Read<uint64_t>(ReplayInterface);
			if (!pReplayInterface) { LockLists.unlock(); return false; }

			pPedInterface = pReplayInterface->PedInterface();
			if (!pPedInterface || !pPedInterface->PedList()) { LockLists.unlock(); return false; }

			pWorld = (CWorld*)M_base::mem::Read<uint64_t>(World);
			if (!pWorld) { LockLists.unlock(); return false; }

			pCamGameplayDirector = (CCamGameplayDirector*)M_base::mem::Read<uint64_t>(Camera);

			pLocalPlayer = pWorld->LocalPlayer();
			auto localplayer = C_Five.GetLocalPlayerInfo();
			auto localpos = localplayer.WorldPos;

			EntityList.clear();
			CacheW2S();
			int dbgSlots = 0, dbgNonNull = 0, dbgWithInfo = 0, dbgAdded = 0;
			bool dbgLocalFound = false;

			for (size_t i = 0; i < 256; i++)
			{
				++dbgSlots;
				try
				{
					CPed* Ped = pPedInterface->PedList()->Ped(i);
					if (!Ped) continue;
					++dbgNonNull;

					uintptr_t PInfo = M_base::mem::Read<uintptr_t>(Ped + PlayerInfo);
					if (PInfo) ++dbgWithInfo;

					PedStaticInfo StaticInfo;
					StaticInfo.Ped = Ped;
					StaticInfo.iIndex = i;
					StaticInfo.bIsLocalPlayer = (Ped == pLocalPlayer);

					auto NetId = PInfo ? ((CPlayerInfo*)PInfo)->GetPlayerID() : 0;
					StaticInfo.NetId = NetId;

					Entity CurrentEntity;
					CurrentEntity.StaticInfo = StaticInfo;
					CurrentEntity.StaticInfo.Name = PlayerNames::GetPedName(Ped);
					CurrentEntity.Cordinates = Ped->GetCoordinate();
					CurrentEntity.PedLocation = WorldToScreenC(CurrentEntity.Cordinates);

					Vector3D HeadVEC = GetBonePosVec3(CurrentEntity, SKEL_Head);
					Vector3D LeftfootVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Foot);
					Vector3D RightfootVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Foot);
					Vector3D NeckVEC = GetBonePosVec3(CurrentEntity, SKEL_Neck_1);
					Vector3D ChestVEC = GetBonePosVec3(CurrentEntity, SKEL_Spine3);

					const Vector3D root = CurrentEntity.Cordinates;
					auto badBone = [&](const Vector3D& v) {
						if (!(v.x == v.x && v.y == v.y && v.z == v.z)) return true;
						const float dx = v.x - root.x, dy = v.y - root.y, dz = v.z - root.z;
						return (dx * dx + dy * dy + dz * dz) > 9.0f;
						};

					if (badBone(HeadVEC))  HeadVEC = GetBone(CurrentEntity, 0);
					if (badBone(HeadVEC))  HeadVEC = root + Vector3D(0.f, 0.f, 0.9f);
					if (badBone(ChestVEC)) ChestVEC = HeadVEC - Vector3D(0.f, 0.f, 0.45f);
					if (badBone(NeckVEC))  NeckVEC = HeadVEC - Vector3D(0.f, 0.f, 0.15f);
					if (badBone(LeftfootVEC))  LeftfootVEC = root;
					if (badBone(RightfootVEC)) RightfootVEC = root;

					CurrentEntity.HeadVEC = HeadVEC;
					CurrentEntity.LeftFootVEC = LeftfootVEC;
					CurrentEntity.RightFootVEC = RightfootVEC;
					CurrentEntity.NeckVEC = NeckVEC;
					CurrentEntity.ChestVEC = ChestVEC;

					bool is_invisible = M_base::mem::Read<BYTE>(Ped + PedGodFlag) == 0x1;
					CurrentEntity.Visible = Ped->IsVisible() || is_invisible;

					CurrentEntity.HeadPos = WorldToScreenC(HeadVEC);
					CurrentEntity.LeftFootPos = WorldToScreenC(LeftfootVEC);
					CurrentEntity.RightFootPos = WorldToScreenC(RightfootVEC);
					CurrentEntity.NeckPos = WorldToScreenC(NeckVEC);
					CurrentEntity.ChestPos = WorldToScreenC(ChestVEC);

					bool deadP = DeadCheck(CurrentEntity, HeadVEC, ChestVEC);
					const float realMax = (float)Ped->GetMaxHealth();
					if (realMax > 1.f && realMax < 5000.f)
						CurrentEntity.MaxHealth = (int)realMax;

					ResolveBars((int)NetId, Ped->GetHealth(), Ped->GetArmor(), deadP,
						CurrentEntity.Health, CurrentEntity.Armor, CurrentEntity.MaxHealth, realMax);

					CurrentEntity.Distance = localpos.DistTo(CurrentEntity.Cordinates);

					auto friendIt = NetIdFriendList.find(NetId);
					if (friendIt != NetIdFriendList.end()) {
						CurrentEntity.IsFriend = friendIt->second;
						CurrentEntity.StaticInfo.IsFriend = CurrentEntity.IsFriend;
						FriendList[Ped] = CurrentEntity.IsFriend;
					}
					else {
						CurrentEntity.IsFriend = FriendList[Ped];
						if (CurrentEntity.IsFriend) NetIdFriendList[NetId] = true;
						CurrentEntity.StaticInfo.IsFriend = CurrentEntity.IsFriend;
					}

					if (CurrentEntity.StaticInfo.bIsLocalPlayer) {
						LocalPlayerInfo.Ped = Ped;
						LocalPlayerInfo.iIndex = i;
						LocalPlayerInfo.PInfo = PInfo;
						LocalPlayerInfo.WorldPos = CurrentEntity.Cordinates;
						LocalPlayerInfo.ScreenPos = WorldToScreenC(CurrentEntity.Cordinates);
						dbgLocalFound = true;
					}

					EntityList.push_back(CurrentEntity);
					++dbgAdded;
				}
				catch (...) { continue; }
			}

			{
				static DWORD lastDbg = 0;
				const DWORD nowDbg = GetTickCount();
				if (nowDbg - lastDbg > 5000)
				{
					lastDbg = nowDbg;
					char dm[256];
					snprintf(dm, sizeof(dm),
						"peds: slots=%d nonNull=%d withInfo=%d added=%d local=%d ReplayIfc=%llX",
						dbgSlots, dbgNonNull, dbgWithInfo, dbgAdded, dbgLocalFound ? 1 : 0,
						(unsigned long long)ReplayInterface);
					CheatLog(dm);
				}
			}

			{
				std::vector<VehicleInfo> localVehicles;
				if (pReplayInterface) {
					CVehicleInterface* pVehicleInterface = pReplayInterface->VehicleInterface();
					if (pVehicleInterface) {
						CVehicleList* pVehicles = pVehicleInterface->VehicleList();
						if (pVehicles) {
							uint64_t vehicleCount = pVehicleInterface->VehicleMaximum();
							localVehicles.reserve(vehicleCount < 256 ? vehicleCount : 256);
							for (size_t i = 0; i < vehicleCount && i < 256; i++) {
								try {
									CVehicle* Vehicle = pVehicles->Vehicle(i);
									if (!Vehicle) continue;

									VehicleInfo CurrentVehicle;
									CurrentVehicle.Vehicle = Vehicle;
									CurrentVehicle.ModelInfo = Vehicle->GetModelInfo();
									CurrentVehicle.iIndex = i;
									CurrentVehicle.Cordinates = Vehicle->GetCoordinate();
									CurrentVehicle.Distance = localpos.DistTo(CurrentVehicle.Cordinates);
									CurrentVehicle.Health = Vehicle->GetHealth();
									CurrentVehicle.LockState = Vehicle->Is_Locked((uint64_t)Vehicle);
									CurrentVehicle.Driver = Vehicle->Has_Driver((uint64_t)Vehicle);
									CurrentVehicle.randomId = i;

									if (CurrentVehicle.ModelInfo) {
										CurrentVehicle.Name = M_base::mem::ReadProcessMemoryString(CurrentVehicle.ModelInfo + 0x298, 24);
										if (CurrentVehicle.Name.size() > 24) continue;
									}
									else CurrentVehicle.Name = "Unknown_Vehicle";

									localVehicles.push_back(std::move(CurrentVehicle));
								}
								catch (...) { continue; }
							}
						}
					}
				}
				LockLists2.lock();
				VehicleList.swap(localVehicles);
				LockLists2.unlock();
			}

			LockLists.unlock();
			return true;
		}

		if (loop4 > 10)
		{
			loop4 = 0;
			int validEntities = 0;
			LockLists.lock();
			for (const auto& CurrentEntity : EntityList)
				if (CurrentEntity.StaticInfo.Ped && CurrentEntity.StaticInfo.NetId != -1)
					validEntities++;

			if (validEntities >= 70) { RefreshThreshold = 700; RefreshThreshold2 = 120; }
			else if (validEntities >= 40) { RefreshThreshold = 400; RefreshThreshold2 = 70; }
			else if (validEntities >= 20) { RefreshThreshold = 200; RefreshThreshold2 = 40; }
			else if (validEntities >= 11) { RefreshThreshold = 150; RefreshThreshold2 = 25; }
			else { RefreshThreshold = 100; RefreshThreshold2 = 20; }

			if (LastValidEntities - validEntities >= 10) { loop1 = RefreshThreshold; loop3 = RefreshThreshold2; }
			LastValidEntities = validEntities;
			LockLists.unlock();
		}

		if (loop5 > 30)
		{
			auto localplayer = C_Five.GetLocalPlayerInfo();
			auto localpos = localplayer.WorldPos;
			loop5 = 0;
			LockLists2.lock();
			for (auto& CurrentVeh : VehicleList)
			{
				auto Vehicle = CurrentVeh.Vehicle;
				CurrentVeh.Cordinates = Vehicle->GetCoordinate();
				CurrentVeh.Distance = localpos.DistTo(CurrentVeh.Cordinates);
				CurrentVeh.Health = M_base::mem::Read<float>(Vehicle + VehHealth);
			}
			LockLists2.unlock();
			LockLists.lock();
			for (auto& CurrentEntity : EntityList)
				CurrentEntity.Distance = localpos.DistTo(CurrentEntity.Cordinates);
			LockLists.unlock();
			return false;
		}

		if (loop3 > RefreshThreshold2)
		{
			loop3 = 0;
			LockLists.lock();
			for (auto& CurrentEntity : EntityList) {
				CPed* Ped = CurrentEntity.StaticInfo.Ped;
				if (!Ped) continue;
				Vector3D HVEC = GetBonePosVec3(CurrentEntity, SKEL_Head);
				Vector3D CVEC = GetBonePosVec3(CurrentEntity, SKEL_Spine3);
				bool t = DeadCheck(CurrentEntity, HVEC, CVEC);
				if (g_Options.ESP.ArmorBar || g_Options.ESP.HealthBar)
				{
					const float realMax = (float)Ped->GetMaxHealth();
					CurrentEntity.MaxHealth = (realMax > 1.f && realMax < 5000.f) ? (int)realMax : 100;
					ResolveBars((int)CurrentEntity.StaticInfo.NetId, Ped->GetHealth(), Ped->GetArmor(), t,
						CurrentEntity.Health, CurrentEntity.Armor, CurrentEntity.MaxHealth, realMax);
				}
				CurrentEntity.Cordinates = Ped->GetCoordinate();
				bool is_invisible = M_base::mem::Read<BYTE>(Ped + PedGodFlag) == 0x1;
				CurrentEntity.Visible = Ped->IsVisible() || is_invisible;
			}
			LockLists.unlock();
			return false;
		}

		if (loop2 > 0)
		{
			loop2 = 0;
			bool needSkeleton = g_Options.ESP.Skeleton;
			CacheW2S();
			LockLists.lock();
			for (auto& CurrentEntity : EntityList) {
				CPed* Ped = CurrentEntity.StaticInfo.Ped;
				if (!Ped) continue;
				CurrentEntity.Cordinates = Ped->GetCoordinate();
				CurrentEntity.PedLocation = WorldToScreenC(CurrentEntity.Cordinates);
				Vector3D HeadVEC = GetBonePosVec3(CurrentEntity, SKEL_Head);
				Vector3D LeftfootVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Foot);
				Vector3D RightfootVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Foot);
				Vector3D NeckVEC = GetBonePosVec3(CurrentEntity, SKEL_Neck_1);
				Vector3D ChestVEC = GetBonePosVec3(CurrentEntity, SKEL_Spine3);

				const Vector3D root = CurrentEntity.Cordinates;
				auto badBone = [&](const Vector3D& v) {
					if (!(v.x == v.x && v.y == v.y && v.z == v.z)) return true;
					const float dx = v.x - root.x, dy = v.y - root.y, dz = v.z - root.z;
					return (dx * dx + dy * dy + dz * dz) > 9.0f;
					};

				if (badBone(HeadVEC))  HeadVEC = GetBone(CurrentEntity, 0);
				if (badBone(HeadVEC))  HeadVEC = root + Vector3D(0.f, 0.f, 0.9f);
				if (badBone(ChestVEC)) ChestVEC = HeadVEC - Vector3D(0.f, 0.f, 0.45f);
				if (badBone(NeckVEC))  NeckVEC = HeadVEC - Vector3D(0.f, 0.f, 0.15f);
				if (badBone(LeftfootVEC))  LeftfootVEC = root;
				if (badBone(RightfootVEC)) RightfootVEC = root;

				const float lerpFactor = 0.6f;
				auto LerpVec3 = [](const Vector3D& prev, const Vector3D& curr, float t) -> Vector3D {
					return Vector3D(prev.x + (curr.x - prev.x) * t, prev.y + (curr.y - prev.y) * t, prev.z + (curr.z - prev.z) * t);
					};

				if (CurrentEntity.HasPrevBones) {
					CurrentEntity.HeadVEC = LerpVec3(CurrentEntity.PrevHeadVEC, HeadVEC, lerpFactor);
					CurrentEntity.NeckVEC = LerpVec3(CurrentEntity.PrevNeckVEC, NeckVEC, lerpFactor);
					CurrentEntity.LeftFootVEC = LerpVec3(CurrentEntity.PrevL_FootVEC, LeftfootVEC, lerpFactor);
					CurrentEntity.RightFootVEC = LerpVec3(CurrentEntity.PrevR_FootVEC, RightfootVEC, lerpFactor);
				}
				else {
					CurrentEntity.HeadVEC = HeadVEC;
					CurrentEntity.NeckVEC = NeckVEC;
					CurrentEntity.LeftFootVEC = LeftfootVEC;
					CurrentEntity.RightFootVEC = RightfootVEC;
				}

				CurrentEntity.PrevHeadVEC = HeadVEC;
				CurrentEntity.PrevNeckVEC = NeckVEC;
				CurrentEntity.PrevL_FootVEC = LeftfootVEC;
				CurrentEntity.PrevR_FootVEC = RightfootVEC;
				CurrentEntity.HasPrevBones = true;

				CurrentEntity.ChestVEC = ChestVEC;
				CurrentEntity.HeadPos = WorldToScreenC(CurrentEntity.HeadVEC);
				CurrentEntity.LeftFootPos = WorldToScreenC(CurrentEntity.LeftFootVEC);
				CurrentEntity.RightFootPos = WorldToScreenC(CurrentEntity.RightFootVEC);
				CurrentEntity.NeckPos = WorldToScreenC(CurrentEntity.NeckVEC);
				CurrentEntity.ChestPos = WorldToScreenC(ChestVEC);

				if (needSkeleton) {
					Vector3D pelvisRaw = GetBonePosVec3(CurrentEntity, SKEL_Pelvis);
					if (CurrentEntity.HasPrevBones && CurrentEntity.PrevPelvisVEC.x != 0)
						CurrentEntity.PelvisVEC = LerpVec3(CurrentEntity.PrevPelvisVEC, pelvisRaw, lerpFactor);
					else
						CurrentEntity.PelvisVEC = pelvisRaw;
					CurrentEntity.PrevPelvisVEC = pelvisRaw;

					CurrentEntity.L_UpperArmVEC = GetBonePosVec3(CurrentEntity, SKEL_L_UpperArm);
					CurrentEntity.L_ForearmVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Forearm);
					CurrentEntity.L_HandVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Hand);
					CurrentEntity.R_UpperArmVEC = GetBonePosVec3(CurrentEntity, SKEL_R_UpperArm);
					CurrentEntity.R_ForearmVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Forearm);
					CurrentEntity.R_HandVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Hand);
					CurrentEntity.L_ThighVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Thigh);
					CurrentEntity.L_CalfVEC = GetBonePosVec3(CurrentEntity, SKEL_L_Calf);
					CurrentEntity.R_ThighVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Thigh);
					CurrentEntity.R_CalfVEC = GetBonePosVec3(CurrentEntity, SKEL_R_Calf);
				}

				pLocalPlayer = pWorld->LocalPlayer();
				CurrentEntity.StaticInfo.bIsLocalPlayer = (Ped == pLocalPlayer);
				if (CurrentEntity.StaticInfo.bIsLocalPlayer) {
					LocalPlayerInfo.WorldPos = CurrentEntity.Cordinates;
					LocalPlayerInfo.ScreenPos = WorldToScreenC(CurrentEntity.Cordinates);
				}
			}
			LockLists.unlock();
			return false;
		}
		return false;
	}

	Vector3D CFiveFramework::GetClosestHitBox(Entity Ped)
	{
		Vector3D ClosestBone = { 0, 0, 0 };
		float ClosestDistance = FLT_MAX;

		if (!pCamGameplayDirector)
		{
			Vector3D h = Ped.HeadVEC;
			return h;
		}

		auto FollowPedCamera = pCamGameplayDirector->GetFollowPedCamera();
		if (!FollowPedCamera) { Vector3D h = Ped.HeadVEC; return h; }

		Vector3D CrossPos = FollowPedCamera->GetCrosshairPosition();
		ImVec2 CrosshairScr = WorldToScreen2(CrossPos);

		struct BoneData { Vector3D worldPos; unsigned int boneMask; };
		BoneData bones[] = {
			{ Ped.HeadVEC, SKEL_Head },{ Ped.NeckVEC, SKEL_Neck_1 },{ Ped.ChestVEC, SKEL_Spine3 },
			{ Ped.LeftFootVEC, SKEL_L_Foot },{ Ped.RightFootVEC, SKEL_R_Foot },
			{ GetBonePosVec3(Ped, SKEL_Pelvis), SKEL_Pelvis },
			{ GetBonePosVec3(Ped, SKEL_Spine_Root), SKEL_Spine_Root },
			{ GetBonePosVec3(Ped, SKEL_Spine0), SKEL_Spine0 },
			{ GetBonePosVec3(Ped, SKEL_Spine1), SKEL_Spine1 },
			{ GetBonePosVec3(Ped, SKEL_Spine2), SKEL_Spine2 },
			{ GetBonePosVec3(Ped, SKEL_L_Clavicle), SKEL_L_Clavicle },
			{ GetBonePosVec3(Ped, SKEL_R_Clavicle), SKEL_R_Clavicle },
			{ GetBonePosVec3(Ped, SKEL_L_UpperArm), SKEL_L_UpperArm },
			{ GetBonePosVec3(Ped, SKEL_R_UpperArm), SKEL_R_UpperArm },
			{ GetBonePosVec3(Ped, SKEL_L_Forearm), SKEL_L_Forearm },
			{ GetBonePosVec3(Ped, SKEL_R_Forearm), SKEL_R_Forearm },
			{ GetBonePosVec3(Ped, SKEL_L_Hand), SKEL_L_Hand },
			{ GetBonePosVec3(Ped, SKEL_R_Hand), SKEL_R_Hand },
			{ GetBonePosVec3(Ped, SKEL_L_Thigh), SKEL_L_Thigh },
			{ GetBonePosVec3(Ped, SKEL_R_Thigh), SKEL_R_Thigh },
			{ GetBonePosVec3(Ped, SKEL_L_Calf), SKEL_L_Calf },
			{ GetBonePosVec3(Ped, SKEL_R_Calf), SKEL_R_Calf },
			{ GetBonePosVec3(Ped, SKEL_L_Toe0), SKEL_L_Toe0 },
			{ GetBonePosVec3(Ped, SKEL_R_Toe0), SKEL_R_Toe0 },
			{ GetBonePosVec3(Ped, MH_L_Elbow), MH_L_Elbow },
			{ GetBonePosVec3(Ped, MH_R_Elbow), MH_R_Elbow },
			{ GetBonePosVec3(Ped, MH_L_Knee), MH_L_Knee },
			{ GetBonePosVec3(Ped, MH_R_Knee), MH_R_Knee },
			{ GetBonePosVec3(Ped, IK_L_Foot), IK_L_Foot },
			{ GetBonePosVec3(Ped, IK_R_Foot), IK_R_Foot },
			{ GetBonePosVec3(Ped, IK_Head), IK_Head },
			{ GetBonePosVec3(Ped, FACIAL_facialRoot), FACIAL_facialRoot },
		};

		for (const auto& bone : bones)
		{
			if (bone.worldPos.x == 0 && bone.worldPos.y == 0 && bone.worldPos.z == 0) continue;
			ImVec2 boneScr = WorldToScreen(bone.worldPos);
			if (boneScr.x <= 0 || boneScr.y <= 0) continue;
			float distance = CalcDist(CrosshairScr, boneScr);
			if (distance < ClosestDistance) { ClosestDistance = distance; ClosestBone = bone.worldPos; }
		}

		if (ClosestBone.x == 0 && ClosestBone.y == 0 && ClosestBone.z == 0)
			ClosestBone = Ped.HeadVEC;

		return ClosestBone;
	}

	bool CFiveFramework::FindClosestEntity(float Fov, int MaxDistance, bool vischeck_, Entity* Output,
		bool ignoreDead, bool ignoreInvisible, bool ignoreFriends, bool ignoreNPC)
	{
		Entity Closest;
		float ClosestScreenDistance = FLT_MAX;
		bool Found = false;
		auto localplayer = C_Five.GetLocalPlayerInfo();
		Vector3D localPlayerPos = localplayer.WorldPos;

		ImVec2 Center(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
		float displayW = ImGui::GetIO().DisplaySize.x;
		float displayH = ImGui::GetIO().DisplaySize.y;

		LockLists.lock();
		for (const Entity& Current : EntityList)
		{
			try {
				if (Current.StaticInfo.bIsLocalPlayer) continue;
				if (ignoreDead && Current.Dead) continue;
				if (ignoreFriends && Current.IsFriend) continue;
				if (ignoreNPC && Current.StaticInfo.bIsNPC) continue;
				if (ignoreInvisible && !Current.Visible) continue;
				if (vischeck_ && !Current.Visible) continue;

				float WorldDistance = Current.Cordinates.DistTo(localPlayerPos);
				if (WorldDistance > MaxDistance) continue;

				ImVec2 HeadScreen = WorldToScreen(Current.HeadVEC);
				if (HeadScreen.x <= 0 || HeadScreen.y <= 0 || HeadScreen.x >= displayW || HeadScreen.y >= displayH) continue;

				float QuickScreenDistance = ImVec2Distance(HeadScreen, Center);
				if (QuickScreenDistance > Fov * 2.0f) continue;

				Vector3D ClosestBone = GetClosestHitBox(Current);
				ImVec2 ClosestBoneScreen = WorldToScreen(ClosestBone);
				if (ClosestBoneScreen.x <= 0 || ClosestBoneScreen.y <= 0 ||
					ClosestBoneScreen.x >= displayW || ClosestBoneScreen.y >= displayH) continue;

				float ScreenDistance = ImVec2Distance(ClosestBoneScreen, Center);
				if (ScreenDistance > Fov) continue;

				if (ScreenDistance < ClosestScreenDistance) {
					ClosestScreenDistance = ScreenDistance;
					Closest = Current;
					Found = true;
				}
			}
			catch (...) { continue; }
		}
		LockLists.unlock();

		if (Found) *Output = Closest;
		return Found;
	}

	Vector3D CFiveFramework::GetBone(Entity Ped, int Bone)
	{
		uintptr_t ped = reinterpret_cast<uintptr_t>(Ped.StaticInfo.Ped);
		if (!Ped.StaticInfo.Ped) return Vector3D(0, 0, 0);

		Matrix4x4 matrix = M_base::mem::Read<Matrix4x4>(ped + 0x60);
		if (Bone < 0) return Vector3D(0, 0, 0);

		Vector3D bone;
		if (GameBuild > 11) {
			switch (Bone) {
			case 0: bone = M_base::mem::Read<Vector3D>(ped + 0x410); break;
			case 1: bone = M_base::mem::Read<Vector3D>(ped + 0x420); break;
			case 2: bone = M_base::mem::Read<Vector3D>(ped + 0x430); break;
			default: bone = M_base::mem::Read<Vector3D>(ped + (0x410 + 0x10 * Bone)); break;
			}
		}
		else {
			switch (Bone) {
			case 0: bone = M_base::mem::Read<Vector3D>(ped + 0x430); break;
			case 1: bone = M_base::mem::Read<Vector3D>(ped + 0x440); break;
			case 2: bone = M_base::mem::Read<Vector3D>(ped + 0x450); break;
			default: bone = M_base::mem::Read<Vector3D>(ped + (0x430 + Bone * 0x10)); break;
			}
		}

		float x = bone.x * matrix._11 + bone.y * matrix._21 + bone.z * matrix._31 + matrix._41;
		float y = bone.x * matrix._12 + bone.y * matrix._22 + bone.z * matrix._32 + matrix._42;
		float z = bone.x * matrix._13 + bone.y * matrix._23 + bone.z * matrix._33 + matrix._43;
		return Vector3D(x, y, z);
	}

	Vector3D GetBonePosByInstFragAndID(uint64_t crSkeletonData, unsigned int BoneID)
	{
		Matrix4x4 v4 = M_base::mem::Read<Matrix4x4>(M_base::mem::Read<uint64_t>(crSkeletonData + 0x8));
		Matrix4x4 Result = M_base::mem::Read<Matrix4x4>(M_base::mem::Read<uint64_t>(crSkeletonData + 0x18) + (BoneID << 6));

		Vector3D vec1(v4._11, v4._12, v4._13);
		Vector3D vec2(v4._21, v4._22, v4._23);
		Vector3D vec3(v4._31, v4._32, v4._33);
		Vector3D vec4(v4._41, v4._42, v4._43);
		Vector3D vec5(Result._41, Result._42, Result._43);

		return Vector3D(
			vec1.x * vec5.x + vec4.x + vec2.x * vec5.y + vec3.x * vec5.z,
			vec1.y * vec5.x + vec4.y + vec2.y * vec5.y + vec3.y * vec5.z,
			vec1.z * vec5.x + vec4.z + vec2.z * vec5.y + vec3.z * vec5.z);
	}

	Vector3D CFiveFramework::GetBonePosVec3(Entity Ped, unsigned int Mask)
	{
		if (!Ped.StaticInfo.Ped) return Vector3D(0, 0, 0);

		uint64_t FragInstNMGta = M_base::mem::Read<uint64_t>(Ped.StaticInfo.Ped + FragInsNmGTA);
		if (FragInstNMGta)
		{
			Ped.StaticInfo.crSkeletonData = M_base::mem::Read<uint64_t>(M_base::mem::Read<uint64_t>(FragInstNMGta + 0x68) + 0x178);
			if (!Ped.StaticInfo.crSkeletonData) return Vector3D(0, 0, 0);

			auto it = Ped.StaticInfo.MaskToBoneId.find(Mask);
			if (it == Ped.StaticInfo.MaskToBoneId.end())
			{
				unsigned int BoneId = 0;
				if (GetPedBoneIndex(Ped, Mask, BoneId) && BoneId)
				{
					Ped.StaticInfo.MaskToBoneId[Mask] = BoneId;
					return GetBonePosByInstFragAndID(Ped.StaticInfo.crSkeletonData, BoneId);
				}
			}
			else return GetBonePosByInstFragAndID(Ped.StaticInfo.crSkeletonData, it->second);
		}
		return Vector3D(0, 0, 0);
	}

	bool CFiveFramework::GetPedBoneIndex(Entity Ped, unsigned int Mask, unsigned int& newIdx)
	{
		uint64_t crSkeletonData = M_base::mem::Read<uint64_t>(Ped.StaticInfo.crSkeletonData);
		if (!crSkeletonData) return false;

		if (M_base::mem::Read<int16_t>(crSkeletonData + 0x1A))
		{
			uint16_t v1 = M_base::mem::Read<uint16_t>(crSkeletonData + 0x18);
			if (v1)
			{
				int64_t v2 = M_base::mem::Read<int64_t>(crSkeletonData + 0x10);
				int Count = 0;
				for (int64_t i = M_base::mem::Read<int64_t>(v2 + 0x8 * (Mask % v1)); ; i = M_base::mem::Read<int64_t>(i + 0x8))
				{
					Count++;
					if (!i || i >= 0xCCCCCCCCCCCCCC || Count > 3) return false;

					int v5 = M_base::mem::Read<int>(i);
					if (Mask == v5) { newIdx = M_base::mem::Read<int>(i + 0x4); return true; }
				}
			}
		}
		else if (Mask < M_base::mem::Read<uint64_t>(crSkeletonData + 0x5E))
		{
			newIdx = Mask;
			return true;
		}
		return false;
	}

	void CFiveFramework::CameraMove(Vector3D WorldPosition, int SmoothHorizontal, int SmoothVertical)
	{
		auto FollowPedCamera = pCamGameplayDirector ? pCamGameplayDirector->GetFollowPedCamera() : nullptr;
		if (!FollowPedCamera) return;

		Vector3D crosspos = FollowPedCamera->GetCrosshairPosition();
		Vector3D ViewAngles = FollowPedCamera->GetViewAngles();

		Vector3D Direction = WorldPosition - crosspos;
		float Distance = Direction.Length();
		if (Distance < 0.001f) return;

		Vector3D AimAngles = { Direction.x / Distance, Direction.y / Distance, Direction.z / Distance };
		Vector3D CamDelta = AimAngles - ViewAngles;
		Vector3D FinalAngles = ViewAngles;

		if (SmoothHorizontal > 0) {
			FinalAngles.x += CamDelta.x / (float)SmoothHorizontal;
			FinalAngles.y += CamDelta.y / (float)SmoothHorizontal;
		}
		else {
			FinalAngles.x += CamDelta.x;
			FinalAngles.y += CamDelta.y;
		}

		if (SmoothVertical > 0) FinalAngles.z += CamDelta.z / (float)SmoothVertical;
		else FinalAngles.z += CamDelta.z;

		FollowPedCamera->SetViewAngles(FinalAngles);
		FollowPedCamera->SetThirdpersonViewAngles(FinalAngles);
	}

	int getPt(int n1, int n2, float perc) { return n1 + static_cast<int>((n2 - n1) * perc); }
	int getRnd(int min, int max) { return (rand() % (max - min)) + min; }

	Vector3D CFiveFramework::GetPt(Vector3D A, Vector3D B, float t) {
		return { A.x + t * (B.x - A.x), A.y + t * (B.y - A.y), A.z + t * (B.z - A.z) };
	}

	void CFiveFramework::HumanizedAim(Vector3D WorldPosition)
	{
		if (!pCamGameplayDirector) return;
		auto FollowPedCamera = pCamGameplayDirector->GetFollowPedCamera();
		if (!FollowPedCamera) return;

		Vector3D crosspos = FollowPedCamera->GetCrosshairPosition();
		Vector3D ViewAngles = FollowPedCamera->GetViewAngles();

		Vector3D Direction = WorldPosition - crosspos;
		float Distance = Direction.Length();
		if (Distance < 0.001f) return;

		Vector3D AimAngles = { Direction.x / Distance, Direction.y / Distance, Direction.z / Distance };
		Vector3D CamDelta = AimAngles - ViewAngles;

		Vector3D PInicial = ViewAngles;
		Vector3D PMedio1 = PInicial + (CamDelta * getRnd(0.2f, 0.4f));
		Vector3D PMedio2 = PInicial + (CamDelta * getRnd(0.5f, 0.8f));
		Vector3D PFinal = PInicial + CamDelta;

		float AimbotFixZ = ViewAngles.z - FollowPedCamera->GetThirdpersonViewAngles().z;

		for (float t = 0.0f; t <= 1.01f; t += 0.01f) {
			float easedT = t * t * (3 - 2 * t);
			Vector3D XA = GetPt(PInicial, PMedio1, easedT);
			Vector3D XB = GetPt(PMedio1, PMedio2, easedT);
			Vector3D XC = GetPt(PMedio2, PFinal, easedT);
			Vector3D XM = GetPt(XA, XB, easedT);
			Vector3D XN = GetPt(XB, XC, easedT);
			Vector3D TargetAngles = GetPt(XM, XN, easedT);

			Vector3D ThirdPersonAngles = TargetAngles;
			ThirdPersonAngles.z -= AimbotFixZ;

			FollowPedCamera->SetThirdpersonViewAngles(ThirdPersonAngles);
			FollowPedCamera->SetViewAngles(TargetAngles);
		}
	}

	void CFiveFramework::TeleportFunc(uintptr_t Object, uintptr_t Navigation, uintptr_t ModelInfo, Vector3D Position, Vector3D VisualPosition, bool Stop)
	{
		float BackupMagic = 0.f;
		if (Stop) {
			BackupMagic = M_base::mem::Read<float>(ModelInfo + 0x2C);
			M_base::mem::WriteMemory(ModelInfo + 0x2C, 0.f);
		}

		int hopDelay = g_Options.Exploit.tpHopDelay;
		if (hopDelay > 0 && Object && Navigation)
		{
			Vector3D cur = M_base::mem::Read<Vector3D>(Object + 0x90);
			float dx = Position.x - cur.x, dy = Position.y - cur.y, dz = Position.z - cur.z;
			float dist = sqrtf(dx * dx + dy * dy + dz * dz);
			const float HOP = 35.f;
			if (dist > HOP && dist < 20000.f)
			{
				int steps = (int)(dist / HOP);
				if (steps > 16) steps = 16;
				for (int i = 1; i <= steps; i++)
				{
					float t = (float)i / (float)(steps + 1);
					Vector3D hop(cur.x + dx * t, cur.y + dy * t, cur.z + dz * t);
					M_base::mem::WriteMemory(Object + 0x90, hop);
					M_base::mem::WriteMemory(Navigation + 0x50, hop);
					std::this_thread::sleep_for(std::chrono::milliseconds(hopDelay > 2000 ? 2000 : hopDelay));
				}
			}
		}

		M_base::mem::WriteMemory(Object + 0x90, VisualPosition);
		M_base::mem::WriteMemory(Navigation + 0x50, Position);

		if (Stop) {
			std::this_thread::sleep_for(std::chrono::milliseconds(40));
			M_base::mem::WriteMemory(ModelInfo + 0x2C, BackupMagic);
		}
	}

	nlohmann::json previousServerInfo = nlohmann::json();

	static const std::pair<const char*, const char*> kACPatterns[] = {
		{ "felox", "FeloxAC" },
		{ "waveshield", "WaveShield" },{ "wave_shield", "WaveShield" },{ "wave-shield", "WaveShield" },
		{ "fiveguard", "FiveGuard" },{ "five_guard", "FiveGuard" },{ "five-guard", "FiveGuard" },
		{ "0t_ac", "0T_AC" },{ "ot_ac", "0T_AC" },{ "0t-ac", "0T_AC" },
		{ "0tick", "0tick" },
		{ "anti-cheat", "AntiCheat" },{ "anticheat", "AntiCheat" },
		{ "guidac", "GuidAC" },{ "guid_ac", "GuidAC" },
		{ "sniffac", "SniffAC" },{ "sniff_ac", "SniffAC" },
		{ "electronac", "ElectronAC" },{ "electron_ac", "ElectronAC" },
		{ "finiac", "FiniAC" },{ "fini_ac", "FiniAC" },
		{ "reaper", "Reaper" },
		{ "ec_ac", "EagleAC" },{ "eagleac", "EagleAC" },{ "eagle-ac", "EagleAC" },
		{ "fyac", "FYAC" },{ "fy_ac", "FYAC" },
		{ "warden", "WardenAC" },
		{ "vanguard", "VanguardAC" },
	};

	static std::vector<std::string> DetectServerACs(const nlohmann::json& info)
	{
		std::vector<std::string> out;
		try {
			if (!info.contains("resources") || !info["resources"].is_array()) return out;
			for (auto& r : info["resources"]) {
				if (!r.is_string()) continue;
				std::string n = r.get<std::string>();
				for (char& c : n) c = (char)std::tolower((unsigned char)c);
				for (auto& pat : kACPatterns) {
					if (n.find(pat.first) != std::string::npos &&
						std::find(out.begin(), out.end(), pat.second) == out.end()) {
						out.push_back(pat.second);
						if (out.size() >= 4) return out;
					}
				}
			}
		}
		catch (...) {}
		return out;
	}

	std::vector<std::string> CFiveFramework::GetServerACs()
	{
		std::lock_guard<std::mutex> lock(AcMutex);
		return ServerACs;
	}

	bool CFiveFramework::ServerACReady()
	{
		std::lock_guard<std::mutex> lock(AcMutex);
		return ServerACFetched;
	}

	nlohmann::json CFiveFramework::GetServerInfo()
	{
		if (!ServerIp.empty())
		{
			std::string RawServerInfo = M_base::Misc::DownloadServerInfo(M_base::Misc::String2WString(ServerIp), std::atoi(ServerPort.c_str()));
			if (RawServerInfo.empty()) return previousServerInfo;
			try {
				nlohmann::json parsedData = nlohmann::json::parse(RawServerInfo);
				previousServerInfo = parsedData;
				return parsedData;
			}
			catch (...) {}
		}
		return previousServerInfo.empty() ? nlohmann::json() : previousServerInfo;
	}

	void CFiveFramework::UpdateNamesThread()
	{
		while (!g_Options.General.ShutDown)
		{
			if (RefreshServerAddress())
			{
				PlayerIdToName.clear();
				PlayerIdToDiscord.clear();
				PlayerIdToSteam.clear();
				PlayerNameToDiscord.clear();
				PlayerNameToSteam.clear();
				std::lock_guard<std::mutex> lock(AcMutex);
				ServerACs.clear();
				ServerACFetched = false;
			}

			try
			{
				PlayersInfo = GetServerInfo();
				for (const auto& Player : PlayersInfo)
				{
					int pid = Player[xorstr_("id")];
					std::string pname = Player[xorstr_("name")];
					PlayerIdToName[pid] = pname;

					if (Player.contains("identifiers"))
						for (const auto& ident : Player["identifiers"])
						{
							std::string s = ident.get<std::string>();
							if (s.rfind("discord:", 0) == 0) { PlayerIdToDiscord[pid] = s.substr(8); PlayerNameToDiscord[pname] = s.substr(8); }
							else if (s.rfind("steam:", 0) == 0) { PlayerIdToSteam[pid] = s.substr(6); PlayerNameToSteam[pname] = s.substr(6); }
						}
				}

				try
				{
					std::string rawInfo = M_base::Misc::DownloadServerFile(
						M_base::Misc::String2WString(ServerIp), std::atoi(ServerPort.c_str()), L"/info.json");
					if (!rawInfo.empty())
					{
						nlohmann::json info = nlohmann::json::parse(rawInfo);
						std::vector<std::string> acs = DetectServerACs(info);
						{
							std::lock_guard<std::mutex> lock(AcMutex);
							ServerACs = std::move(acs);
							ServerACFetched = true;
						}
					}
				}
				catch (...) {}
			}
			catch (...) {}

			std::this_thread::sleep_for(std::chrono::seconds(30));
		}
	}

	bool CFiveFramework::IsOnScreen(ImVec2 Pos)
	{
		if (Pos.x < 0.1f || Pos.y < 0.1 || Pos.x > ImGui::GetIO().DisplaySize.x || Pos.y > ImGui::GetIO().DisplaySize.y)
			return false;
		return true;
	}
}