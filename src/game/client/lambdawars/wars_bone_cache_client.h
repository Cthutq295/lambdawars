//====== Lambda AI Works ======================================================//
//
// Bone cache helpers for client units and their bonemerged weapons.
//
// Shifts cached world-space bones on skipped animation frames when a unit
// translates without rotating, and lets bonemerged CWarsWeapon models reuse
// their cached bones on frames where the owning unit did not rebuild its pose.
//
//=============================================================================//

#ifndef WARS_BONE_CACHE_CLIENT_H
#define WARS_BONE_CACHE_CLIENT_H
#ifdef _WIN32
#pragma once
#endif

class C_UnitBase;
class C_WarsWeapon;

float WarsBoneCache_UnitLastBoneChangedTime(
	C_UnitBase *pUnit,
	float &flLastBoneChangedTime,
	Vector &vLastBoneOrigin,
	QAngle &angLastBoneAngles,
	int &nLastBoneSequence,
	bool bAnimCapExempt,
	bool bHasReadableBones );

float WarsBoneCache_WeaponLastBoneChangedTime(
	C_WarsWeapon *pWeapon,
	bool bHasReadableBones );

#endif // WARS_BONE_CACHE_CLIENT_H
