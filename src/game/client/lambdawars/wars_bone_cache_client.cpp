//====== Lambda AI Works ======================================================//
//
// Bone cache helpers for client units and their bonemerged weapons.
//
// C_UnitBase already throttles UpdateClientSideAnimation; this module extends
// bone reuse to two remaining rebuild sources without touching Valve files:
//   1. Moving units whose animation pose was skipped this frame shift their
//      cached world-space bone positions by the origin delta when angles and
//      sequence are unchanged.
//   2. Bonemerged CWarsWeapon models reuse their cached bones on frames where
//      the owning C_UnitBase did not rebuild its skeleton (and shift by the
//      same origin delta when the unit translated).
//
//=============================================================================//

#include "cbase.h"
#include "wars_bone_cache_client.h"
#include "unit_base_shared.h"
#include "c_wars_weapon.h"
#include "c_hl2wars_player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern ConVar cl_unit_anim_fps;

static ConVar cl_unit_bone_cache_shift( "cl_unit_bone_cache_shift", "1", FCVAR_ARCHIVE,
	"Shift cached unit/weapon bones on skipped anim frames when only origin changes." );
static ConVar cl_unit_weapon_bone_cache( "cl_unit_weapon_bone_cache", "1", FCVAR_ARCHIVE,
	"Reuse cached bones on bonemerged unit weapons when the owning unit pose did not change." );

struct UnitBoneCacheInfo_t
{
	C_UnitBase *pUnit;
	const model_t *pModel;
	float flLastChangedTime;
	Vector vLastOrigin;
	QAngle angLastAngles;
	int nLastSeq;
	bool bExempt;
};

struct WeaponBoneCacheInfo_t
{
	C_WarsWeapon *pWeapon;
	C_UnitBase *pParentUnit;
	const model_t *pModel;
	Vector vLastParentOrigin;
	QAngle angLastParentAngles;
	int nLastSeq;
};

static UnitBoneCacheInfo_t s_UnitBoneCache[MAX_EDICTS];
static WeaponBoneCacheInfo_t s_WeaponBoneCache[MAX_EDICTS];

static bool WarsBoneCache_ShiftCachedBones( C_BaseAnimating *pEnt, const Vector &delta )
{
	CStudioHdr *hdr = pEnt->GetModelPtr();
	matrix3x4a_t *pBones = pEnt->GetBoneArrayForWrite();
	if ( !hdr || !pBones )
		return false;

	const int nBones = hdr->numbones();
	if ( nBones <= 0 )
		return false;

	const float dx = delta.x;
	const float dy = delta.y;
	const float dz = delta.z;
	for ( int i = 0; i < nBones; ++i )
	{
		pBones[i][0][3] += dx;
		pBones[i][1][3] += dy;
		pBones[i][2][3] += dz;
	}
	return true;
}

float WarsBoneCache_UnitLastBoneChangedTime(
	C_UnitBase *pUnit,
	float &flLastBoneChangedTime,
	Vector &vLastBoneOrigin,
	QAngle &angLastBoneAngles,
	int &nLastBoneSequence,
	bool bAnimCapExempt,
	bool bHasReadableBones )
{
	const int idx = pUnit->entindex();
	const bool bValidSlot = ( idx >= 0 && idx < MAX_EDICTS );

	if ( cl_unit_anim_fps.GetFloat() <= 0.0f ||
		pUnit->GetCommander() == C_HL2WarsPlayer::GetLocalHL2WarsPlayer() ||
		bAnimCapExempt )
	{
		if ( bValidSlot )
		{
			s_UnitBoneCache[idx].pUnit = pUnit;
			s_UnitBoneCache[idx].bExempt = true;
		}
		return FLT_MAX;
	}

	const Vector &curOrigin = pUnit->GetRenderOrigin();
	const QAngle &curAngles = pUnit->GetRenderAngles();
	const int curSeq = pUnit->GetSequence();
	const model_t *curModel = pUnit->GetModel();
	const float curTime = gpGlobals->curtime;

	const bool bModelChanged = bValidSlot &&
		( s_UnitBoneCache[idx].pUnit != pUnit || s_UnitBoneCache[idx].pModel != curModel );

	bool bNeedRebuild = !bHasReadableBones ||
		bModelChanged ||
		flLastBoneChangedTime >= curTime ||
		curAngles != angLastBoneAngles ||
		curSeq != nLastBoneSequence;

	if ( !bNeedRebuild && curOrigin != vLastBoneOrigin )
	{
		if ( cl_unit_bone_cache_shift.GetBool() &&
			WarsBoneCache_ShiftCachedBones( pUnit, curOrigin - vLastBoneOrigin ) )
		{
			vLastBoneOrigin = curOrigin;
		}
		else
		{
			bNeedRebuild = true;
		}
	}

	if ( bNeedRebuild )
	{
		vLastBoneOrigin = curOrigin;
		angLastBoneAngles = curAngles;
		nLastBoneSequence = curSeq;
		flLastBoneChangedTime = curTime;
	}

	if ( bValidSlot )
	{
		UnitBoneCacheInfo_t &slot = s_UnitBoneCache[idx];
		slot.pUnit = pUnit;
		slot.pModel = curModel;
		slot.flLastChangedTime = flLastBoneChangedTime;
		slot.vLastOrigin = curOrigin;
		slot.angLastAngles = curAngles;
		slot.nLastSeq = curSeq;
		slot.bExempt = false;
	}

	// SetupBones checks (LastBoneChangedTime() >= m_flLastBoneSetupTime).
	// Return curtime on the frame bones changed, and slightly older on skipped frames so cached bones are reused.
	return bNeedRebuild ? curTime : ( flLastBoneChangedTime - 0.001f );
}

float WarsBoneCache_WeaponLastBoneChangedTime(
	C_WarsWeapon *pWeapon,
	bool bHasReadableBones )
{
	if ( !cl_unit_weapon_bone_cache.GetBool() || cl_unit_anim_fps.GetFloat() <= 0.0f )
		return FLT_MAX;

	if ( !pWeapon || pWeapon->IsCarriedByLocalPlayer() || !pWeapon->IsEffectActive( EF_BONEMERGE ) )
		return FLT_MAX;

	C_BaseEntity *pParent = pWeapon->GetMoveParent();
	C_UnitBase *pUnit = pParent ? pParent->MyUnitPointer() : NULL;
	if ( !pUnit )
		return FLT_MAX;

	const int unitIdx = pUnit->entindex();
	const int wepIdx = pWeapon->entindex();
	if ( unitIdx < 0 || unitIdx >= MAX_EDICTS || wepIdx < 0 || wepIdx >= MAX_EDICTS )
		return FLT_MAX;

	const UnitBoneCacheInfo_t &u = s_UnitBoneCache[unitIdx];
	if ( u.pUnit != pUnit || u.bExempt )
		return FLT_MAX;

	const float curTime = gpGlobals->curtime;
	const float flUnitChanged = pUnit->GetLastBoneChangedTime();
	const Vector &parentOrigin = pUnit->GetRenderOrigin();
	const QAngle &parentAngles = pUnit->GetRenderAngles();
	const model_t *curModel = pWeapon->GetModel();
	const int curSeq = pWeapon->GetSequence();

	WeaponBoneCacheInfo_t &w = s_WeaponBoneCache[wepIdx];

	bool bNeedRebuild = !bHasReadableBones ||
		flUnitChanged >= curTime ||
		flUnitChanged != u.flLastChangedTime ||
		pUnit->GetSequence() != u.nLastSeq ||
		parentAngles != u.angLastAngles ||
		pUnit->GetModel() != u.pModel ||
		w.pWeapon != pWeapon ||
		w.pParentUnit != pUnit ||
		w.pModel != curModel ||
		w.nLastSeq != curSeq ||
		w.angLastParentAngles != parentAngles;

	if ( !bNeedRebuild && w.vLastParentOrigin != parentOrigin )
	{
		if ( cl_unit_bone_cache_shift.GetBool() &&
			WarsBoneCache_ShiftCachedBones( pWeapon, parentOrigin - w.vLastParentOrigin ) )
		{
			w.vLastParentOrigin = parentOrigin;
		}
		else
		{
			bNeedRebuild = true;
		}
	}

	if ( bNeedRebuild )
	{
		w.pWeapon = pWeapon;
		w.pParentUnit = pUnit;
		w.pModel = curModel;
		w.vLastParentOrigin = parentOrigin;
		w.angLastParentAngles = parentAngles;
		w.nLastSeq = curSeq;
		return curTime;
	}

	return flUnitChanged - 0.001f;
}
