#pragma once

#include <cstdint>

namespace Cheat
{
	extern uint64_t EntityType;
	extern uint64_t Armor;
	extern uint64_t BoneManager;
	extern uint64_t PlayerInfo;
	extern uint64_t PlayerNetID;
	extern uint64_t WeaponManager;
	extern uint64_t FragInsNmGTA;
	extern uint64_t ConfigFlags;
	extern uint64_t MaxHealth;
	extern uint64_t LastVehicle;
	extern uint64_t Driver;
	extern uint64_t DoorLock;
	extern uint64_t Handling;
	extern uint64_t EngineHealth;
	extern uint64_t VehFix2;
	extern uint64_t VehFix3;
	extern uint64_t VehFix4;
	extern uint64_t VehicleState;
	extern uint64_t Stamina;
	extern uint64_t VisibleFlag;
	extern uint64_t PlayerSpeed;
	extern uint64_t SyncTree;
	extern uint64_t gravity;
	extern uint64_t invisible;
	extern uint64_t Freecam_offset;

	extern uint64_t VehDynComp;
	extern uint64_t DynCompCollider;
	extern uint64_t ColliderVelocity;
	extern uint64_t VehTransformFwd;

	// ---- ARTIK DEGISKEN: sabit yazilmis alanlar ----
	extern uint64_t PedPos;          // CPed::Position
	extern uint64_t PedHealth;       // CPed::Health
	extern uint64_t PedGodFlag;      // godmode bayragi
	extern uint64_t PedInvisFlag;    // invisible bayragi
	extern uint64_t VehPos;          // CVehicle::Position
	extern uint64_t VehHealth;       // CVehicle::BodyHealth
	extern uint64_t ViewMatrix;      // CViewport::ViewMatrix
	extern uint64_t PedListOff;      // CPedInterface::PedList
	extern uint64_t PedMaxOff;       // CPedInterface::PedMaximum
	extern uint64_t PedInterfaceOff; // CReplayInterface::PedInterface
	extern uint64_t VehInterfaceOff; // CReplayInterface::VehicleInterface
	extern uint64_t VehListOff;      // CVehicleInterface::VehicleList
	extern uint64_t VehMaxOff;       // CVehicleInterface::VehicleMaximum
}