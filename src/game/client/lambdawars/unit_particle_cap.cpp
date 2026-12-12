//====== Lambda AI Works ======================================================//
//
// Caps particle systems owned by units.
//
// Map effects are left alone. Selection circles are never stopped: they are
// the oldest systems on a selected group, so an oldest-first cap would erase
// them the moment a volley of attack beams is created.
//
// vortigaunt_beam and vortigaunt_beam_charge are rope systems. A few dozen
// of them locking the dynamic mesh in one frame crash C_OP_RenderRope
// (null vertex buffer, write at color offset 0xC). Older beams are stopped
// before a new one is created.
//
//=============================================================================//

#include "cbase.h"
#include "particles_new.h"
#include "unit_particle_cap.h"

#include "tier0/memdbgon.h"

static ConVar cl_unit_particle_max( "cl_unit_particle_max", "768", FCVAR_ARCHIVE,
	"Max particle systems owned by units. At the cap, the oldest unit systems are stopped before a new one is created. Selection circles are kept. 0 disables the cap." );
static ConVar cl_unit_vort_attack_particle_max( "cl_unit_vort_attack_particle_max", "16", FCVAR_ARCHIVE,
	"Max vortigaunt_beam and vortigaunt_beam_charge systems. Older beams are stopped before a new one is created, so a mass attack cannot overflow the rope renderer. 0 disables this cap." );

static CUtlVector<CNewParticleEffect*> g_UnitParticleEffects;
static bool g_bCullingUnitParticles = false;

static bool UnitParticle_IsSelectionEffect( const char *pName )
{
	if ( !pName || !pName[0] )
		return false;
	// unit_circle, unit_circle_ground, unit_circle_simple_ground
	if ( !Q_strnicmp( pName, "unit_circle", 11 ) )
		return true;
	return !Q_stricmp( pName, "unit_square" );
}

static bool UnitParticle_IsVortAttackEffect( const char *pName )
{
	if ( !pName )
		return false;
	return !Q_stricmp( pName, "vortigaunt_beam" )
		|| !Q_stricmp( pName, "vortigaunt_beam_charge" );
}

static void UnitParticle_Stop( CNewParticleEffect *pEffect )
{
	if ( !pEffect )
		return;
	pEffect->StopEmission( false, true, false, false );
	pEffect->SetRemoveFlag();
}

static void UnitParticle_MakeRoom( CNewParticleEffect *pIncoming )
{
	if ( g_bCullingUnitParticles )
		return;

	g_bCullingUnitParticles = true;

	const char *pIncomingName = pIncoming ? pIncoming->GetEffectName() : NULL;
	int nBeamMax = cl_unit_vort_attack_particle_max.GetInt();
	if ( nBeamMax > 0 && UnitParticle_IsVortAttackEffect( pIncomingName ) )
	{
		int nAttack = 0;
		for ( int i = 0; i < g_UnitParticleEffects.Count(); ++i )
		{
			CNewParticleEffect *pEffect = g_UnitParticleEffects[i];
			if ( pEffect && UnitParticle_IsVortAttackEffect( pEffect->GetEffectName() ) )
				++nAttack;
		}
		for ( int i = 0; i < g_UnitParticleEffects.Count() && nAttack >= nBeamMax; )
		{
			CNewParticleEffect *pEffect = g_UnitParticleEffects[i];
			if ( !pEffect || !UnitParticle_IsVortAttackEffect( pEffect->GetEffectName() ) )
			{
				++i;
				continue;
			}
			g_UnitParticleEffects.Remove( i );
			UnitParticle_Stop( pEffect );
			--nAttack;
		}
	}

	int nMax = cl_unit_particle_max.GetInt();
	while ( nMax > 0 && g_UnitParticleEffects.Count() >= nMax )
	{
		int iVictim = -1;
		for ( int i = 0; i < g_UnitParticleEffects.Count(); ++i )
		{
			CNewParticleEffect *pEffect = g_UnitParticleEffects[i];
			if ( !pEffect || !UnitParticle_IsSelectionEffect( pEffect->GetEffectName() ) )
			{
				iVictim = i;
				break;
			}
		}
		// Nothing left except selection circles. Keep those.
		if ( iVictim < 0 )
			break;
		CNewParticleEffect *pOld = g_UnitParticleEffects[iVictim];
		g_UnitParticleEffects.Remove( iVictim );
		UnitParticle_Stop( pOld );
	}

	g_bCullingUnitParticles = false;
}

void UnitParticle_Register( CNewParticleEffect *pEffect )
{
	if ( !pEffect || !pEffect->GetOwner() || !pEffect->GetOwner()->IsUnit() )
		return;
	UnitParticle_MakeRoom( pEffect );
	g_UnitParticleEffects.AddToTail( pEffect );
}

void UnitParticle_Unregister( CNewParticleEffect *pEffect )
{
	if ( !pEffect )
		return;
	g_UnitParticleEffects.FindAndRemove( pEffect );
}
