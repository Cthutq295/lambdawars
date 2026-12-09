//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//
#include "cbase.h"
#include "c_unit_base.h"
#include "unit_base_shared.h"
#include "gamestringpool.h"
#include "model_types.h"
#include "cdll_bounded_cvars.h"
#include "glow_outline_effect.h"

#include <vgui_controls/Controls.h>
#include <vgui/ISurface.h>
#include <vgui/IScheme.h>

#include "c_hl2wars_player.h"
#include "hl2wars_util_shared.h"
#include "iinput.h"
#include "networkstringtable_clientdll.h"
#include "view.h"

#include "unit_baseanimstate.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar cl_unit_disable_order_sounds( "cl_unit_disable_order_sounds", "0", FCVAR_ARCHIVE | FCVAR_USERINFO, "Disable playing order sounds." );

static ConVar	cl_wars_smooth		( "cl_wars_smooth", "1", 0, "Smooth unit's render origin after prediction errors" );
static ConVar	cl_wars_smoothtime	( 
	"cl_wars_smoothtime", 
	"0.1", 
	0, 
	"Smooth unit's render origin after prediction error over this many seconds",
	true, 0.01,	// min/max is 0.01/2.0
	true, 2.0
	 );

extern float Unit_ClampYaw( float yawSpeedPerSec, float current, float target, float time );

//-----------------------------------------------------------------------------
// Purpose: Recv proxies
//-----------------------------------------------------------------------------
void RecvProxy_Unit_LocalVelocityX( const CRecvProxyData *pData, void *pStruct, void *pOut )
{
	CUnitBase *pUnit = (CUnitBase *) pStruct;

	Assert( pUnit );

	float flNewVel_x = pData->m_Value.m_Float;
	
	Vector vecVelocity = pUnit->GetLocalVelocity();	

	if( vecVelocity.x != flNewVel_x )	// Should this use an epsilon check?
	{
		//if (vecVelocity.x > 30.0f)
		//{
			
		//}		
		vecVelocity.x = flNewVel_x;
		pUnit->SetLocalVelocity( vecVelocity );
	}
}

void RecvProxy_Unit_LocalVelocityY( const CRecvProxyData *pData, void *pStruct, void *pOut )
{
	CUnitBase *pUnit = (CUnitBase *) pStruct;

	Assert( pUnit );

	float flNewVel_y = pData->m_Value.m_Float;

	Vector vecVelocity = pUnit->GetLocalVelocity();

	if( vecVelocity.y != flNewVel_y )
	{
		vecVelocity.y = flNewVel_y;
		pUnit->SetLocalVelocity( vecVelocity );
	}
}

void RecvProxy_Unit_LocalVelocityZ( const CRecvProxyData *pData, void *pStruct, void *pOut )
{
	CUnitBase *pUnit = (CUnitBase *) pStruct;
	
	Assert( pUnit );

	float flNewVel_z = pData->m_Value.m_Float;

	Vector vecVelocity = pUnit->GetLocalVelocity();

	if( vecVelocity.z != flNewVel_z )
	{
		vecVelocity.z = flNewVel_z;
		pUnit->SetLocalVelocity( vecVelocity );
	}
}

void RecvProxy_Health( const CRecvProxyData *pData, void *pStruct, void *pOut )
{
	CUnitBase *unit = ( CUnitBase * )pStruct;

	unit->SetHealth( (pData->m_Value.m_Int / (float)((1 << SENDPROP_HEALTH_BITS_LOW) - 1)) * unit->GetMaxHealth() );
}

void RecvProxy_Energy( const CRecvProxyData *pData, void *pStruct, void *pOut )
{
	CUnitBase *unit = ( CUnitBase * )pStruct;

	unit->SetEnergy( (pData->m_Value.m_Int / (float)((1 << SENDPROP_HEALTH_BITS_LOW) - 1)) * unit->GetMaxEnergy() );
}

//-----------------------------------------------------------------------------
// Purpose: Recv tables
//-----------------------------------------------------------------------------
extern void RecvProxy_LocalVelocityX( const CRecvProxyData *pData, void *pStruct, void *pOut );
extern void RecvProxy_LocalVelocityY( const CRecvProxyData *pData, void *pStruct, void *pOut );
extern void RecvProxy_LocalVelocityZ( const CRecvProxyData *pData, void *pStruct, void *pOut );
extern void RecvProxy_SimulationTime( const CRecvProxyData *pData, void *pStruct, void *pOut );

BEGIN_RECV_TABLE_NOBASE( CUnitBase, DT_CommanderExclusive )
	// Only received by the commander
	RecvPropVector		( RECVINFO( m_vecBaseVelocity ) ),
	RecvPropFloat		( RECVINFO(m_vecVelocity[0]), 0, RecvProxy_Unit_LocalVelocityX ),
	RecvPropFloat		( RECVINFO(m_vecVelocity[1]), 0, RecvProxy_Unit_LocalVelocityY ),
	RecvPropFloat		( RECVINFO(m_vecVelocity[2]), 0, RecvProxy_Unit_LocalVelocityZ ),
	RecvPropFloat		( RECVINFO(m_vecViewOffset[0]) ),
	RecvPropFloat		( RECVINFO(m_vecViewOffset[1]) ),
	RecvPropFloat		( RECVINFO(m_vecViewOffset[2]) ),
END_RECV_TABLE()

BEGIN_RECV_TABLE_NOBASE( CUnitBase, DT_MinimalTable )
END_RECV_TABLE()

BEGIN_RECV_TABLE_NOBASE( CUnitBase, DT_FullTable )
	RecvPropFloat( RECVINFO_NAME( m_angNetworkAngles[0], m_angRotation[0] ) ),
	RecvPropFloat( RECVINFO_NAME( m_angNetworkAngles[2], m_angRotation[2] ) ),

	RecvPropInt		(RECVINFO( m_iMaxHealth )),
	RecvPropInt		(RECVINFO(m_iMaxEnergy)),

	RecvPropInt		(RECVINFO( m_takedamage )),
	RecvPropInt		(RECVINFO( m_lifeState )),

	RecvPropEHandle		( RECVINFO( m_hSquadUnit ) ),
	RecvPropEHandle		( RECVINFO( m_hCommander ) ),
	RecvPropEHandle		( RECVINFO( m_hEnemy ) ),
	RecvPropEHandle		( RECVINFO( m_hGarrisonedBuilding ) ),

	RecvPropBool( RECVINFO( m_bCrouching ) ),
	RecvPropBool( RECVINFO( m_bClimbing ) ),
END_RECV_TABLE()

BEGIN_RECV_TABLE_NOBASE( CUnitBase, DT_SingleSelectionTable )
	RecvPropInt		(RECVINFO( m_iHealth )),
	RecvPropInt		(RECVINFO( m_iEnergy )),
	RecvPropInt		(RECVINFO( m_iKills )),
END_RECV_TABLE()

BEGIN_RECV_TABLE_NOBASE( CUnitBase, DT_MultiOrNoneSelectionTable )
	RecvPropInt		(RECVINFO( m_iHealth ), 0, RecvProxy_Health ),
	RecvPropInt		(RECVINFO( m_iEnergy ), 0, RecvProxy_Energy ),
END_RECV_TABLE()

IMPLEMENT_NETWORKCLASS_ALIASED( UnitBase, DT_UnitBase )

BEGIN_NETWORK_TABLE( CUnitBase, DT_UnitBase )
	RecvPropVectorXY( RECVINFO_NAME( m_vecNetworkOrigin, m_vecOrigin ), 0, C_BaseEntity::RecvProxy_CellOriginXY ),
	RecvPropFloat( RECVINFO_NAME( m_vecNetworkOrigin[2], m_vecOrigin[2] ), 0, C_BaseEntity::RecvProxy_CellOriginZ ),

	RecvPropFloat( RECVINFO_NAME( m_angNetworkAngles[1], m_angRotation[1] ) ),
	RecvPropFloat( RECVINFO( m_fEyePitch ) ),

	RecvPropInt		(RECVINFO( m_fFlags )),
	RecvPropInt		(RECVINFO( m_NetworkedUnitTypeSymbol )),

	RecvPropDataTable( "minimaldata", 0, 0, &REFERENCE_RECV_TABLE(DT_MinimalTable) ),
	RecvPropDataTable( "fulldata", 0, 0, &REFERENCE_RECV_TABLE(DT_FullTable) ),
	RecvPropDataTable( "commanderdata", 0, 0, &REFERENCE_RECV_TABLE(DT_CommanderExclusive) ),
	RecvPropDataTable( "singleselectiondata", 0, 0, &REFERENCE_RECV_TABLE(DT_SingleSelectionTable) ),
	RecvPropDataTable( "multiornoselectiondata", 0, 0, &REFERENCE_RECV_TABLE(DT_MultiOrNoneSelectionTable) ),
END_RECV_TABLE()

BEGIN_PREDICTION_DATA( CUnitBase )
	//DEFINE_PRED_FIELD( m_flSimulationTime, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),

	//DEFINE_PRED_FIELD( m_vecVelocity, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_flCycle, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),
	//DEFINE_PRED_FIELD( m_flAnimTime, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),	
	DEFINE_PRED_FIELD( m_nSequence, FIELD_INTEGER, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),	
	DEFINE_PRED_FIELD( m_nNewSequenceParity, FIELD_INTEGER, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_nResetEventsParity, FIELD_INTEGER, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_hGroundEntity, FIELD_EHANDLE, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_vecBaseVelocity, FIELD_VECTOR, FTYPEDESC_INSENDTABLE, 0.05 ),

	DEFINE_PRED_FIELD( m_iHealth, FIELD_INTEGER, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_iMaxHealth, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_iEnergy, FIELD_INTEGER, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_iMaxEnergy, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_iKills, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
END_PREDICTION_DATA()

//-----------------------------------------------------------------------------
// Purpose: Default on hover paints the health bar
//-----------------------------------------------------------------------------
void CUnitBase::OnHoverPaint()
{
	//DrawHealthBar( this );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : updateType - 
//-----------------------------------------------------------------------------
void CUnitBase::Spawn( )
{
	BaseClass::Spawn();

	SetGlobalFadeScale( 0.0f );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : updateType - 
//-----------------------------------------------------------------------------
void CUnitBase::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );

	// Created?
	if( updateType == DATA_UPDATE_CREATED )
	{
		// If owernumber wasn't changed yet, trigger on change once
		if( GetOwnerNumber() == 0 )
			OnChangeOwnerNumber(0);
	}

	// Check if the unit type changed
	if( m_NetworkedUnitTypeSymbol != m_OldNetworkedUnitTypeSymbol )
	{
		if ( m_NetworkedUnitTypeSymbol >= 0 && m_NetworkedUnitTypeSymbol < g_pStringTableGameDBNames->GetMaxStrings() )
		{
			char old_unittype[MAX_PATH];
			old_unittype[0] = '\0';;
			if( m_UnitType != NULL_STRING )
				V_strncpy( old_unittype, m_UnitType, MAX_PATH );

			const char *unittype = g_pStringTableGameDBNames->GetString( m_NetworkedUnitTypeSymbol );
			if( unittype )
			{
				m_UnitType = AllocPooledString( unittype );
			
				OnUnitTypeChanged(old_unittype);
			}
			else
			{
				Warning("CUnitBase::OnDataChanged: invalid string in table\n");
			}
		}
		else
		{
			Warning("CUnitBase::OnDataChanged: Unit received an invalid unit type\n");
		}

		m_OldNetworkedUnitTypeSymbol = m_NetworkedUnitTypeSymbol;
	}

	// Check change commander
	if( m_hOldCommander != m_hCommander )
	{
		UpdateVisibility();
		AddFlag( FL_ONGROUND ); // Should usually be on the ground after leaving control
		m_hOldCommander = m_hCommander;
	}

	// Check change active weapon
	if( m_hOldActiveWeapon != GetActiveWeapon() )
	{
		OnActiveWeaponChanged();
		m_hOldActiveWeapon = GetActiveWeapon();
	}

	// Check for enemy, make sure we are hating on the client (for correct effects)
	if( m_hOldEnemy != m_hEnemy )
	{
		if( m_bForcedEnemyHate )
		{
			if( m_hOldEnemy )
				RemoveEntityRelationship( m_hOldEnemy );
			m_bForcedEnemyHate = false;
		}

		m_hOldEnemy = m_hEnemy;

		if( m_hEnemy && IRelationType( m_hEnemy ) != D_HT )
		{
			AddEntityRelationship( m_hEnemy, D_HT, 0 );
			m_bForcedEnemyHate = true;
		}
	}

	// Health changed?
	if( m_iHealth != m_iOldHealth )
	{
		if( m_iOldHealth > m_iHealth )
			m_fLastTakeDamageTime = gpGlobals->curtime;
		m_iOldHealth = m_iHealth;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CUnitBase::DrawModel( int flags, const RenderableInstance_t &instance )
{
	if( m_bIsBlinking )
	{
		flags |= STUDIO_ITEM_BLINK;
		if( m_fBlinkTimeOut != -1 && m_fBlinkTimeOut < gpGlobals->curtime )
			m_bIsBlinking = false;
	}

	return BaseClass::DrawModel( flags, instance );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
const Vector& CUnitBase::GetRenderOrigin( void )
{
	//if( m_pAnimState )
	//	return m_pAnimState->GetRenderOrigin();
	return BaseClass::GetRenderOrigin(); 
	//if( m_bCustomLightingOrigin )
	//	return BaseClass::GetRenderOrigin() + m_vCustomLightingOrigin;
	//return BaseClass::GetRenderOrigin(); 
}

//-----------------------------------------------------------------------------
// Purpose: Makes the unit play the blink effect (highlights the unit)
//-----------------------------------------------------------------------------
void CUnitBase::Blink( float blink_time )
{
	m_bIsBlinking = true;
	m_fBlinkTimeOut = blink_time != -1 ? gpGlobals->curtime + blink_time : -1;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CUnitBase::ShouldDraw( void )
{
	if( GetCommander() && GetCommander() == C_HL2WarsPlayer::GetLocalHL2WarsPlayer() )
	{
		if( !input->CAM_IsThirdPerson() )
			return false;
	}
	return BaseClass::ShouldDraw();
}

ConVar cl_unit_interp_rate( "cl_unit_interp_rate", "0.1", FCVAR_NONE, "Interpolation for units client side." );

// Crowd animation: keep full Hz up close; step distant units at a lower anim rate
// instead of skipping updates (skipping caused T-poses / stuttering).
ConVar cl_unit_anim_hz( "cl_unit_anim_hz", "12", FCVAR_ARCHIVE,
	"Base reduced client anim rate (Hz) for non-priority units. 0 = always full rate." );
ConVar cl_unit_anim_hz_min( "cl_unit_anim_hz_min", "4", FCVAR_ARCHIVE,
	"Floor anim Hz when many units are animating this frame. 0 = disable adaptive scale." );
ConVar cl_unit_anim_hz_count_full( "cl_unit_anim_hz_count_full", "40", FCVAR_ARCHIVE,
	"At or below this many animating units, use cl_unit_anim_hz." );
ConVar cl_unit_anim_hz_count_min( "cl_unit_anim_hz_count_min", "200", FCVAR_ARCHIVE,
	"At or above this many animating units, use cl_unit_anim_hz_min." );
ConVar cl_unit_anim_full_dist( "cl_unit_anim_full_dist", "512", FCVAR_ARCHIVE,
	"While the animating crowd is at or below cl_unit_anim_hz_count_full, units closer than this (or selected) animate at full frame rate." );
ConVar cl_unit_crowd_priority( "cl_unit_crowd_priority", "24", FCVAR_ARCHIVE,
	"Above cl_unit_anim_hz_count_full animating units, only this many keep full anim and bone rate. Closest units win; selected units are preferred. 0 = nobody stays at full rate." );

// Per-frame crowd size used by anim + bone-setup adaptive rates.
static int s_nUnitCrowdFrame = -1;
static int s_nUnitsAnimatingThisFrame = 0;
static int s_nUnitsAnimatingLastFrame = 0;

// Full-rate slots for a large crowd. Offers accumulate during this frame and
// are published at the start of the next one, so bone setup (which can run
// before or after the anim update) sees a stable set.
static const int kUnitCrowdPriorityCap = 32;
static int s_nPriorityFrame = -1;
static int s_nPriorityCount = 0;
static int s_PriorityEnts[kUnitCrowdPriorityCap];
static float s_PriorityRank[kUnitCrowdPriorityCap];
static int s_nPriorityLastCount = 0;
static int s_PriorityLastEnts[kUnitCrowdPriorityCap];

static void UnitCrowd_PublishPriority()
{
	if ( s_nPriorityFrame == gpGlobals->framecount )
		return;

	s_nPriorityLastCount = s_nPriorityCount;
	for ( int i = 0; i < s_nPriorityCount; i++ )
		s_PriorityLastEnts[i] = s_PriorityEnts[i];

	s_nPriorityCount = 0;
	s_nPriorityFrame = gpGlobals->framecount;
}

void UnitCrowd_OfferPriority( int entindex, float rank )
{
	UnitCrowd_PublishPriority();

	int nCap = cl_unit_crowd_priority.GetInt();
	if ( nCap <= 0 )
		return;
	if ( nCap > kUnitCrowdPriorityCap )
		nCap = kUnitCrowdPriorityCap;

	for ( int i = 0; i < s_nPriorityCount; i++ )
	{
		if ( s_PriorityEnts[i] == entindex )
		{
			if ( rank < s_PriorityRank[i] )
				s_PriorityRank[i] = rank;
			return;
		}
	}

	if ( s_nPriorityCount < nCap )
	{
		s_PriorityEnts[s_nPriorityCount] = entindex;
		s_PriorityRank[s_nPriorityCount] = rank;
		s_nPriorityCount++;
		return;
	}

	int iWorst = 0;
	for ( int i = 1; i < s_nPriorityCount; i++ )
	{
		if ( s_PriorityRank[i] > s_PriorityRank[iWorst] )
			iWorst = i;
	}
	if ( rank < s_PriorityRank[iWorst] )
	{
		s_PriorityEnts[iWorst] = entindex;
		s_PriorityRank[iWorst] = rank;
	}
}

bool UnitCrowd_IsPriorityUnit( int entindex )
{
	if ( cl_unit_crowd_priority.GetInt() <= 0 )
		return false;

	for ( int i = 0; i < s_nPriorityLastCount; i++ )
	{
		if ( s_PriorityLastEnts[i] == entindex )
			return true;
	}
	return false;
}

static void UnitCrowd_NoteAnimatingUnit()
{
	if ( s_nUnitCrowdFrame != gpGlobals->framecount )
	{
		s_nUnitsAnimatingLastFrame = s_nUnitsAnimatingThisFrame;
		s_nUnitsAnimatingThisFrame = 0;
		s_nUnitCrowdFrame = gpGlobals->framecount;
	}
	++s_nUnitsAnimatingThisFrame;
}

int UnitCrowd_GetAnimatingCount()
{
	return s_nUnitsAnimatingLastFrame;
}

float UnitCrowd_GetAdaptiveHz( float flBaseHz, float flMinHz, float flCountFull, float flCountMin )
{
	if ( flBaseHz <= 0.0f || flMinHz <= 0.0f || flMinHz >= flBaseHz )
		return flBaseHz;

	const float flCount = (float)s_nUnitsAnimatingLastFrame;
	if ( flCount <= flCountFull )
		return flBaseHz;

	float flDenom = flCountMin - flCountFull;
	if ( flDenom < 1.0f )
		flDenom = 1.0f;

	float t = ( flCount - flCountFull ) / flDenom;
	if ( t < 0.0f ) t = 0.0f;
	if ( t > 1.0f ) t = 1.0f;
	return flBaseHz + t * ( flMinHz - flBaseHz );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::UpdateClientSideAnimation()
{
	if( m_bUpdateClientAnimations )
	{
		UnitCrowd_NoteAnimatingUnit();

		// Eye yaw is not networked. The possessing player writes it from their
		// command on this client only. Everyone else uses the replicated body
		// yaw, which the server already updates while the unit is controlled.
		if( GetCommander() != C_HL2WarsPlayer::GetLocalHL2WarsPlayer() )
		{
			m_fEyeYaw = EyeAngles()[YAW];
		}

		const bool bSelected = ( m_SelectedByPlayers.Count() > 0 );
		const float flDistSqr = ( GetAbsOrigin() - MainViewOrigin() ).LengthSqr();
		const float flFullDist = cl_unit_anim_full_dist.GetFloat();
		// Selected units outrank everyone else. Among one group, closer wins.
		// A packed army used to give every unit inside flFullDist a full-rate
		// skeleton. That is the standing-still cliff: running away left the
		// sphere and the rate dropped. Above the crowd threshold only the
		// priority slots stay at full rate, same as units that have run off.
		float flRank = flDistSqr;
		if ( bSelected )
			flRank -= 1.0e12f;
		UnitCrowd_OfferPriority( entindex(), flRank );

		const bool bCrowdFull = ( s_nUnitsAnimatingLastFrame <= cl_unit_anim_hz_count_full.GetInt() );
		const bool bFullRate = bCrowdFull
			? ( bSelected || ( flDistSqr < flFullDist * flFullDist ) )
			: UnitCrowd_IsPriorityUnit( entindex() );

		float flStep = gpGlobals->frametime;
		bool bAdvance = true;
		// Spawn pose: the first update always runs so the idle sequence is
		// applied immediately. A delayed first step is the T-pose on spawn.
		const bool bNeedInitialPose = ( m_flClientAnimAccum < 0.0f );

		const float flReducedHz = UnitCrowd_GetAdaptiveHz(
			cl_unit_anim_hz.GetFloat(),
			cl_unit_anim_hz_min.GetFloat(),
			cl_unit_anim_hz_count_full.GetFloat(),
			cl_unit_anim_hz_count_min.GetFloat() );
		if ( !bNeedInitialPose && !bFullRate && flReducedHz > 0.0f )
		{
			// Accumulate real time and step the pose at a lower rate. Pose still
			// advances by the full accumulated dt, so motion stays correct — just
			// less smooth, which is what we want under huge armies.
			m_flClientAnimAccum += gpGlobals->frametime;
			const float flInterval = 1.0f / flReducedHz;
			// Stagger units so they don't all step on the same frame.
			const float flPhase = ( entindex() & 15 ) * ( flInterval / 16.0f );
			if ( m_flClientAnimAccum + flPhase < flInterval )
			{
				bAdvance = false;
			}
			else
			{
				flStep = m_flClientAnimAccum;
				m_flClientAnimAccum = 0.0f;
			}
		}
		else if ( !bNeedInitialPose )
		{
			m_flClientAnimAccum = 0.0f;
		}

		if ( bAdvance )
		{
			if( GetSequence() != -1 )
				FrameAdvance( flStep );

			if( m_pAnimState )
			{
				m_fSmoothedEyePitch = Unit_ClampYaw( 25.0f, m_fSmoothedEyePitch, m_fEyePitch, flStep );

				m_pAnimState->Update( m_fEyeYaw, m_fSmoothedEyePitch );
			}

			// Only the real anim-state step counts. Until that exists, keep
			// forcing a full update so a late-created state cannot stay T-posed.
			if ( bNeedInitialPose && m_pAnimState )
			{
				m_flClientAnimAccum = 0.0f;
				// A render may already have cached the reference pose. Drop it
				// so the next bone setup uses the sequence we just selected.
				InvalidateBoneCache();
			}
		}
	}

	if( GetSequence() != -1 )
		OnLatchInterpolatedVariables( LATCH_ANIMATION_VAR );
}

//-----------------------------------------------------------------------------
// 
//-----------------------------------------------------------------------------
bool CUnitBase::OnInternalDrawModel( ClientModelRenderInfo_t *pInfo )
{
	if( m_pTeamColorGlowEffect )
	{
		m_pTeamColorGlowEffect->SetColor( GetTeamColor( false ) );
	}
	return BaseClass::OnInternalDrawModel( pInfo );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::EnableTeamColorGlow( )
{
	if( m_pTeamColorGlowEffect )
		return;

	m_pTeamColorGlowEffect = new CGlowObject( this, GetTeamColor(), 1.0, true );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::DisableTeamColorGlow( )
{
	if( !m_pTeamColorGlowEffect )
		return;
	
	delete m_pTeamColorGlowEffect;
	m_pTeamColorGlowEffect = NULL;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::InitPredictable( C_BasePlayer *pOwner )
{
	SetLocalVelocity(vec3_origin);
	BaseClass::InitPredictable( pOwner );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::PostDataUpdate( DataUpdateType_t updateType )
{
	// Base simulation time on when the origin changed
	bool originChanged = ( m_vecOldUnitOrigin != GetLocalOrigin() ) ? true : false;
	if( originChanged )
	{
		m_flOldSimulationTime = m_flSimulationTime;
		m_flSimulationTime = gpGlobals->curtime;
		m_fNextSimulationUpdate = gpGlobals->curtime + cl_unit_interp_rate.GetFloat();

		m_vecOldUnitOrigin = GetLocalOrigin();
	}

	bool bPredict = ShouldPredict();
	if ( bPredict )
	{
		SetSimulatedEveryTick( true );
	}
	else
	{
		SetSimulatedEveryTick( false );

		// estimate velocity for non local players
		float flTimeDelta = m_flSimulationTime - m_flOldSimulationTime;
		if ( flTimeDelta > 0  && !IsEffectActive(EF_NOINTERP) )
		{
			Vector newVelo = (GetNetworkOrigin() - GetOldOrigin()  ) / flTimeDelta;
			SetAbsVelocity( newVelo);
		}
	}

	// if player has switched into this marine, set it to be prediction eligible
	if (bPredict)
	{
		// C_BaseEntity assumes we're networking the entity's angles, so pretend that it
		// networked the same value we already have.
		//SetNetworkAngles( GetLocalAngles() );
		SetPredictionEligible( true );
	}
	else
	{
		SetPredictionEligible( false );
	}

	BaseClass::PostDataUpdate( updateType );

	if ( GetPredictable() && !bPredict )
	{
		MDLCACHE_CRITICAL_SECTION();
		ShutdownPredictable();
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
const QAngle& CUnitBase::GetRenderAngles()
{
	if ( IsRagdoll() )
	{
		return vec3_angle;
	}
	else
	{
		if( !GetAnimState() )
			return BaseClass::GetRenderAngles();

		return GetAnimState()->GetRenderAngles();
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::NotePredictionError( const Vector &vDelta )
{
	Vector vOldDelta;

	GetPredictionErrorSmoothingVector( vOldDelta );

	// sum all errors within smoothing time
	m_vecPredictionError = vDelta + vOldDelta;

	// remember when last error happened
	m_flPredictionErrorTime = gpGlobals->curtime;
 
	ResetLatched(); 
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::GetPredictionErrorSmoothingVector( Vector &vOffset )
{
	if ( engine->IsPlayingDemo() || !cl_wars_smooth.GetInt() || !cl_predict->GetBool() )
	{
		vOffset.Init();
		return;
	}

	float errorAmount = ( gpGlobals->curtime - m_flPredictionErrorTime ) / cl_wars_smoothtime.GetFloat();

	if ( errorAmount >= 1.0f )
	{
		vOffset.Init();
		return;
	}
	
	errorAmount = 1.0f - errorAmount;

	vOffset = m_vecPredictionError * errorAmount;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
C_BasePlayer *CUnitBase::GetPredictionOwner()
{
	return GetCommander();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CUnitBase::ShouldPredict( void )
{
	if (C_BasePlayer::IsLocalPlayer(GetCommander()))
	{
		FOR_EACH_VALID_SPLITSCREEN_PLAYER( hh )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( hh );

			C_HL2WarsPlayer* player = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
			if (player && player->GetControlledUnit() == this)
			{
				return true;
			}
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CUnitBase::EstimateAbsVelocity( Vector& vel )
{
#if 1
	// FIXME: Unit velocity doesn't seems correct
	if( ShouldPredict() )
	{
		vel = GetAbsVelocity();
		return;
	}
	return BaseClass::EstimateAbsVelocity(vel);
#else
	vel = GetAbsVelocity();
#endif // 0
}
