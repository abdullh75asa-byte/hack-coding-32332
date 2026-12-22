#include <imgui.h>
#include "silent.hpp"
#include "cheat/Main/Options.hpp"
#include "framework/settings/variables.h"
#include "Utils/Utilities/Memory.hpp"
#include <fstream>
#include <ctime>
#include <mutex>
#include <cmath>

namespace WaveShieldLog
{
	static void Log(const std::string& message)
	{
		std::ofstream logFile("waveshield_debug.log", std::ios::app);
		if (logFile.is_open())
		{
			time_t now = time(0);
			char timeStr[26];
			ctime_s(timeStr, sizeof(timeStr), &now);
			timeStr[24] = '\0';
			logFile << "[" << timeStr << "] " << message << std::endl;
			logFile.close();
		}
	}
}

namespace Cheat
{
	static std::vector<int> GetSelectedSilentBones()
	{
		std::vector<int> selected;
		for (int i = 0; i < 14; i++)
			if (g_Options.Silent.bones[i]) selected.push_back(i);
		return selected;
	}

	static Vector3D GetSilentBonePosition(const Entity& entity, int boneIndex)
	{
		switch (boneIndex)
		{
		case 0:  return entity.HeadVEC;
		case 1:  return entity.NeckVEC;
		case 2:  return entity.ChestVEC;
		case 3:  return C_Five.GetBonePosVec3(entity, SKEL_L_UpperArm);
		case 4:  return C_Five.GetBonePosVec3(entity, SKEL_L_Forearm);
		case 5:  return C_Five.GetBonePosVec3(entity, SKEL_L_Hand);
		case 6:  return C_Five.GetBonePosVec3(entity, SKEL_R_UpperArm);
		case 7:  return C_Five.GetBonePosVec3(entity, SKEL_R_Forearm);
		case 8:  return C_Five.GetBonePosVec3(entity, SKEL_R_Hand);
		case 9:  return C_Five.GetBonePosVec3(entity, SKEL_Pelvis);
		case 10: { Vector3D v = entity.L_CalfVEC; if (v.x == 0 && v.y == 0 && v.z == 0) v = C_Five.GetBonePosVec3(entity, SKEL_L_Calf); return v; }
		case 11: return entity.LeftFootVEC;
		case 12: { Vector3D v = entity.R_CalfVEC; if (v.x == 0 && v.y == 0 && v.z == 0) v = C_Five.GetBonePosVec3(entity, SKEL_R_Calf); return v; }
		case 13: return entity.RightFootVEC;
		default: return Vector3D(0, 0, 0);
		}
	}

	static Vector3D GetClosestSelectedSilentBone(const Entity& entity, const std::vector<int>& selectedBones)
	{
		if (selectedBones.empty()) return entity.HeadVEC;
		if (selectedBones.size() == 1) return GetSilentBonePosition(entity, selectedBones[0]);

		Vector3D closestPos = { 0, 0, 0 };
		float closestDist = FLT_MAX;
		int screenCenterX = (int)ImGui::GetIO().DisplaySize.x / 2;
		int screenCenterY = (int)ImGui::GetIO().DisplaySize.y / 2;

		for (int boneIndex : selectedBones) {
			Vector3D bonePos = GetSilentBonePosition(entity, boneIndex);
			if (bonePos.x == 0 && bonePos.y == 0 && bonePos.z == 0) continue;
			ImVec2 screenPos = C_Five.WorldToScreen(bonePos);
			if (screenPos.x != 0 || screenPos.y != 0) {
				float dist = sqrtf((screenPos.x - screenCenterX) * (screenPos.x - screenCenterX) + (screenPos.y - screenCenterY) * (screenPos.y - screenCenterY));
				if (dist < closestDist) { closestDist = dist; closestPos = bonePos; }
			}
		}
		if (closestPos.x == 0 && closestPos.y == 0 && closestPos.z == 0) closestPos = GetSilentBonePosition(entity, selectedBones[0]);
		return closestPos;
	}

	void RestoreSilent()
	{
		if (!C_Five.GetHandleBullet() || !C_Five.GetModuleBase()) return;

		static const std::vector<uint8_t> ReWriteTable = { 0xF3, 0x41, 0x0F, 0x10, 0x19, 0xF3, 0x41, 0x0F, 0x10, 0x41, 0x04, 0xF3, 0x41, 0x0F, 0x10, 0x51, 0x08 };
		static const std::vector<uint8_t> AngleReWriteTable(33, 0x00);

		M_base::mem::WriteProcessMemoryImpl(C_Five.GetHandleBullet(), (void*)ReWriteTable.data(), ReWriteTable.size());
		M_base::mem::WriteProcessMemoryImpl(C_Five.GetModuleBase() + 0x34E, (void*)AngleReWriteTable.data(), AngleReWriteTable.size());
	}

	void ApplySilent(const Vector3D& EndBulletPos)
	{
		const uint64_t HandleBulletAddress = C_Five.GetHandleBullet();
		const uint64_t AllocPtr = C_Five.GetModuleBase() + 0x34E;
		if (!HandleBulletAddress || !C_Five.GetModuleBase()) return;

		static auto CalculateRelativeOffset = [](uint64_t CurrentAddress, uint64_t TargetAddress, int Offset = 5) {
			return static_cast<uint32_t>(static_cast<intptr_t>(TargetAddress - (CurrentAddress + Offset)));
			};

		union { float f; uint32_t i; } EndPosX{ EndBulletPos.x }, EndPosY{ EndBulletPos.y }, EndPosZ{ EndBulletPos.z };

		std::vector<uint8_t> ReWriteTable = { 0xE9, 0x00, 0x00, 0x00, 0x00 };
		uint32_t JmpOffset = CalculateRelativeOffset(HandleBulletAddress, AllocPtr);
		std::memcpy(&ReWriteTable[1], &JmpOffset, sizeof(JmpOffset));
		M_base::mem::WriteProcessMemoryImpl(HandleBulletAddress, ReWriteTable.data(), ReWriteTable.size());

		uint32_t jmpOffset = CalculateRelativeOffset(AllocPtr, HandleBulletAddress, 28);
		std::vector<uint8_t> SilentTable = {
			0x41, 0xC7, 0x01, static_cast<uint8_t>(EndPosX.i), static_cast<uint8_t>(EndPosX.i >> 8), static_cast<uint8_t>(EndPosX.i >> 16), static_cast<uint8_t>(EndPosX.i >> 24),
			0x41, 0xC7, 0x41, 0x04, static_cast<uint8_t>(EndPosY.i), static_cast<uint8_t>(EndPosY.i >> 8), static_cast<uint8_t>(EndPosY.i >> 16), static_cast<uint8_t>(EndPosY.i >> 24),
			0x41, 0xC7, 0x41, 0x08, static_cast<uint8_t>(EndPosZ.i), static_cast<uint8_t>(EndPosZ.i >> 8), static_cast<uint8_t>(EndPosZ.i >> 16), static_cast<uint8_t>(EndPosZ.i >> 24),
			0xF3, 0x41, 0x0F, 0x10, 0x19, 0xE9, 0x00, 0x00, 0x00, 0x00
		};
		std::memcpy(&SilentTable[29], &jmpOffset, sizeof(jmpOffset));
		M_base::mem::WriteProcessMemoryImpl(AllocPtr, SilentTable.data(), SilentTable.size());
	}

	void ApplyMagicBullet(const Vector3D& targetPos)
	{
		uintptr_t ped = (uintptr_t)C_Five.GetLocalPlayerInfo().Ped;
		if (!ped) return;
		uintptr_t weaponManager = M_base::mem::Read<uintptr_t>(ped + WeaponManager);
		if (!weaponManager) return;
		uintptr_t weaponObg = M_base::mem::Read<uintptr_t>(weaponManager + 0x78);
		if (!weaponObg) return;
		uintptr_t CWeapon = M_base::mem::Read<uintptr_t>(weaponObg + 0x320);
		if (!CWeapon) return;
		M_base::mem::WriteMemory<Vector3D>(CWeapon + 0x20, targetPos);
	}

	namespace Silent
	{
		static Vector3D CurrentTargetPos = { 0, 0, 0 };
		static bool HasTarget = false;
		static int LockedNetId = -1;
		Vector3D GetCurrentTargetPos() { return CurrentTargetPos; }
		bool HasCurrentTarget() { return HasTarget; }
		int GetLockedNetId() { return LockedNetId; }

		struct VehBasis { Vector3D pos, right, fwd, up; bool valid; };

		static VehBasis GetVehicleBasis(uint64_t vptr)
		{
			VehBasis b; b.pos = b.right = b.fwd = b.up = Vector3D(0, 0, 0); b.valid = false;
			if (!vptr) return b;
			b.pos = M_base::mem::Read<Vector3D>(vptr + VehPos);
			struct Mtx { float m[16]; };
			Mtx mtx = M_base::mem::Read<Mtx>(vptr + 0x60);
			b.right = Vector3D(mtx.m[0], mtx.m[1], mtx.m[2]);
			b.fwd = Vector3D(mtx.m[4], mtx.m[5], mtx.m[6]);
			b.up = Vector3D(mtx.m[8], mtx.m[9], mtx.m[10]);
			b.valid = true;
			return b;
		}

		void run()
		{
			bool vischeck = g_Options.Silent.cVisible;
			bool SilentApplied = false;
			HWND hwnd = M_base::Overlay::GetOverlayWindow();

			while (!g_Options.General.ShutDown) {
				std::this_thread::sleep_for(std::chrono::milliseconds(3));

				const int scx = (int)ImGui::GetIO().DisplaySize.x / 2;
				const int scy = (int)ImGui::GetIO().DisplaySize.y / 2;

				bool silentHeld = g_Options.Silent.enable && g_Options.Silent.key != 0 &&
					(GetAsyncKeyState(g_Options.Silent.key) & 0x8000) && GetForegroundWindow() != hwnd;
				bool magicHeld = g_Options.Silent.Magic && g_Options.Silent.Magic_key != 0 &&
					(GetAsyncKeyState(g_Options.Silent.Magic_key) & 0x8000) && GetForegroundWindow() != hwnd;
				bool wheelHeld = g_Options.Silent.WheelSilent && g_Options.Silent.WheelSilentKey != 0 &&
					(GetAsyncKeyState(g_Options.Silent.WheelSilentKey) & 0x8000) && GetForegroundWindow() != hwnd;

				bool firing = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 && GetForegroundWindow() != hwnd;
				bool fireGate = !g_Options.Silent.fireOnly || firing;

				bool hadTargetThisTick = false;
				float gatedDistThisTick = -1.f;

				if (fireGate && (silentHeld || magicHeld || wheelHeld)) {
					Vector3D bestTarget = { 0, 0, 0 };
					float bestDist = FLT_MAX;
					int lockedCandidate = -1;
					bool bestIsPlayer = false;
					bool silentContributed = false;

					if (silentHeld || magicHeld) {
						Entity ClosestEntity;
						bool magicVis = magicHeld ? false : vischeck;
						bool magicIgnoreInvis = magicHeld ? false : g_Options.Silent.IgnoreInvisible;
						if (C_Five.FindClosestEntity(g_Options.Silent.fov, g_Options.Silent.distance, magicVis, &ClosestEntity,
							g_Options.Silent.IgnoreDead, magicIgnoreInvis, g_Options.Silent.IgnoreFriends, false)) {

							bool miss = silentHeld && !magicHeld &&
								((g_Options.Silent.psltEnabled && (rand() % 100 < 66)) || (g_Options.Silent.misschance > rand() % 100));
							if (!miss) {
								std::vector<int> selectedBones = GetSelectedSilentBones();
								Vector3D BonePos = GetClosestSelectedSilentBone(ClosestEntity, selectedBones);
								if (BonePos.x == 0 && BonePos.y == 0 && BonePos.z == 0) BonePos = C_Five.GetClosestHitBox(ClosestEntity);

								if (g_Options.Silent.prediction && ClosestEntity.HasPrevBones) {
									float k = g_Options.Silent.predictionAmount * 20.f;
									BonePos.x += (ClosestEntity.HeadVEC.x - ClosestEntity.PrevHeadVEC.x) * k;
									BonePos.y += (ClosestEntity.HeadVEC.y - ClosestEntity.PrevHeadVEC.y) * k;
									BonePos.z += (ClosestEntity.HeadVEC.z - ClosestEntity.PrevHeadVEC.z) * k;
								}

								bool targetVisible = ClosestEntity.Visible;
								ImVec2 bs = C_Five.WorldToScreen(BonePos);
								float magicDist = sqrtf((bs.x - scx) * (bs.x - scx) + (bs.y - scy) * (bs.y - scy));
								bool magicLegit = g_Options.Silent.legitRadius <= 0 || magicDist <= (float)g_Options.Silent.legitRadius;

								if (magicHeld && !targetVisible && magicLegit) {
									ApplyMagicBullet(BonePos);
									HasTarget = false; LockedNetId = -1;
								}
								else if ((silentHeld || magicHeld) && (bs.x != 0 || bs.y != 0)) {
									float d = sqrtf((bs.x - scx) * (bs.x - scx) + (bs.y - scy) * (bs.y - scy));
									if (d < bestDist) { bestDist = d; bestTarget = BonePos; lockedCandidate = ClosestEntity.StaticInfo.NetId; bestIsPlayer = true; silentContributed = silentHeld; }
								}
							}
						}
					}

					if (wheelHeld) {
						const int wheelFov = g_Options.Silent.fov;
						const int wheelDist = g_Options.Silent.WheelSilentDistance;
						std::lock_guard<std::mutex> lock(C_Five.GetLockLists());
						auto& vlist = C_Five.GetVehicleList();
						for (auto& vi : vlist) {
							if (!vi.Vehicle) continue;
							if (vi.Distance > wheelDist) continue;
							VehBasis b = GetVehicleBasis((uint64_t)vi.Vehicle);
							if (!b.valid) continue;

							float wheelX = 0.85f, front = 1.30f, rear = -1.30f, hubZ = -0.30f, tyreR = 0.33f;
							uint64_t modelInfo = M_base::mem::Read<uint64_t>((uint64_t)vi.Vehicle + 0x20);
							if (modelInfo) {
								Vector3D bbMin = M_base::mem::Read<Vector3D>(modelInfo + 0x40);
								Vector3D bbMax = M_base::mem::Read<Vector3D>(modelInfo + 0x50);
								float lenX = bbMax.x - bbMin.x, lenY = bbMax.y - bbMin.y, lenZ = bbMax.z - bbMin.z;
								bool ok = lenX > 1.0f && lenX < 6.0f && lenY > 1.5f && lenY < 14.0f &&
									lenZ > 0.6f && lenZ < 5.0f && bbMin.x < 0.f && bbMax.x > 0.f && bbMin.y < 0.f && bbMax.y > 0.f;
								if (ok) {
									float halfX = (bbMax.x - bbMin.x) * 0.5f;
									wheelX = halfX * 0.86f;
									front = bbMax.y * 0.68f;
									rear = bbMin.y * 0.68f;
									tyreR = lenZ * 0.20f;
									if (tyreR < 0.24f) tyreR = 0.24f; else if (tyreR > 0.45f) tyreR = 0.45f;
									hubZ = bbMin.z + tyreR;
								}
							}

							const Vector3D wheelOffsets[4] = {
								Vector3D(-wheelX, front, hubZ), Vector3D(wheelX, front, hubZ),
								Vector3D(-wheelX, rear,  hubZ), Vector3D(wheelX, rear,  hubZ)
							};
							for (int wIdx = 0; wIdx < 4; wIdx++) {
								const Vector3D& o = wheelOffsets[wIdx];
								Vector3D c;
								c.x = b.pos.x + o.x * b.right.x + o.y * b.fwd.x + o.z * b.up.x;
								c.y = b.pos.y + o.x * b.right.y + o.y * b.fwd.y + o.z * b.up.y;
								c.z = b.pos.z + o.x * b.right.z + o.y * b.fwd.z + o.z * b.up.z;

								Vector3D pts[4] = {
									Vector3D(c.x + b.fwd.x * tyreR, c.y + b.fwd.y * tyreR, c.z + b.fwd.z * tyreR),
									Vector3D(c.x - b.fwd.x * tyreR, c.y - b.fwd.y * tyreR, c.z - b.fwd.z * tyreR),
									Vector3D(c.x + b.up.x * tyreR, c.y + b.up.y * tyreR, c.z + b.up.z * tyreR),
									Vector3D(c.x - b.up.x * tyreR, c.y - b.up.y * tyreR, c.z - b.up.z * tyreR)
								};
								for (int p = 0; p < 4; p++) {
									ImVec2 ws = C_Five.WorldToScreen(pts[p]);
									if (ws.x == 0 && ws.y == 0) continue;
									float d = sqrtf((ws.x - scx) * (ws.x - scx) + (ws.y - scy) * (ws.y - scy));
									if (d < wheelFov && d < bestDist) { bestDist = d; bestTarget = pts[p]; bestIsPlayer = false; silentContributed = true; }
								}
							}
						}
					}

					if (!(bestTarget.x == 0 && bestTarget.y == 0 && bestTarget.z == 0)) {
						hadTargetThisTick = true;
						bool legitOk = g_Options.Silent.legitRadius <= 0 || bestDist <= (float)g_Options.Silent.legitRadius;
						if (!legitOk) {
							gatedDistThisTick = bestDist;
							if (SilentApplied) { RestoreSilent(); SilentApplied = false; HasTarget = false; LockedNetId = -1; }
						}
						else {
							ApplySilent(bestTarget);
							SilentApplied = true;
							CurrentTargetPos = bestTarget;
							if (silentContributed) { HasTarget = true; LockedNetId = bestIsPlayer ? lockedCandidate : -1; }
							else { HasTarget = false; LockedNetId = -1; }
						}
					}
					else if (SilentApplied) { RestoreSilent(); SilentApplied = false; HasTarget = false; LockedNetId = -1; }
				}
				else if (SilentApplied) { RestoreSilent(); SilentApplied = false; HasTarget = false; LockedNetId = -1; }

				{
					static int diagState = -2;
					int st;
					if (SilentApplied) st = 3;
					else if (!(silentHeld || magicHeld || wheelHeld)) st = 0;
					else if (!fireGate) st = 4;
					else if (hadTargetThisTick) st = 2;
					else st = 1;
					if (st != diagState) {
						diagState = st;
						char buf[200];
						if (st == 0) snprintf(buf, sizeof(buf), "silent: idle (no key held)");
						else if (st == 1) snprintf(buf, sizeof(buf), "silent: key held, NO TARGET in fov=%d dist=%d", g_Options.Silent.fov, g_Options.Silent.distance);
						else if (st == 2) snprintf(buf, sizeof(buf), "silent: GATED, target %.0fpx away (legit radius %d)", gatedDistThisTick, g_Options.Silent.legitRadius);
						else if (st == 3) snprintf(buf, sizeof(buf), "silent: REDIRECTING");
						else snprintf(buf, sizeof(buf), "silent: key held but NOT FIRING (fireOnly on, hold LMB too)");
						WaveShieldLog::Log(buf);
					}
				}
			}
		}
	}
}