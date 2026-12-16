//====== Lambda AI Works ======================================================//
//
// Rescales client-side unit health and energy when maxhealth/maxenergy changes
// while the unit uses DT_MultiOrNoneSelectionTable (quantized 4-bit fraction),
// where Source delta compression skips sending m_iHealth/m_iEnergy if the
// quantized fraction did not change (e.g. 150/150 -> 190/190).
//
//=============================================================================//
#include "cbase.h"
#include "wars_unit_health_sync_client.h"
#include "c_unit_base.h"
#include "unit_base_shared.h"
#include "c_hl2wars_player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

struct UnitHealthSyncState_t
{
	int serial;
	int lastHealth;
	int lastMaxHealth;
	int lastEnergy;
	int lastMaxEnergy;
};

static UnitHealthSyncState_t s_UnitHealthSync[MAX_EDICTS];

void WarsUnitHealthSync_OnDataChanged( C_UnitBase *pUnit, DataUpdateType_t updateType )
{
	if ( !pUnit )
		return;

	const int idx = pUnit->entindex();
	if ( idx < 0 || idx >= MAX_EDICTS )
		return;

	const int serial = pUnit->GetRefEHandle().GetSerialNumber();
	UnitHealthSyncState_t &state = s_UnitHealthSync[idx];

	int curHealth = pUnit->GetHealth();
	const int curMaxHealth = pUnit->GetMaxHealth();
	int curEnergy = pUnit->GetEnergy();
	const int curMaxEnergy = pUnit->GetMaxEnergy();

	if ( updateType == DATA_UPDATE_CREATED || state.serial != serial )
	{
		state.serial = serial;
		state.lastHealth = curHealth;
		state.lastMaxHealth = curMaxHealth;
		state.lastEnergy = curEnergy;
		state.lastMaxEnergy = curMaxEnergy;
		return;
	}

	// Single-selected units receive exact m_iHealth / m_iEnergy via DT_SingleSelectionTable.
	C_HL2WarsPlayer *pPlayer = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
	const bool bSingleSelected = ( pPlayer && pPlayer->CountUnits() == 1 && pPlayer->GetUnit( 0 ) == pUnit );

	if ( !bSingleSelected )
	{
		if ( curMaxHealth != state.lastMaxHealth && state.lastMaxHealth > 0 && curMaxHealth > 0 &&
			curHealth == state.lastHealth && curHealth > 0 )
		{
			int scaled = (int)( ( (float)curHealth / (float)state.lastMaxHealth ) * (float)curMaxHealth + 0.5f );
			if ( scaled < 1 )
				scaled = 1;
			else if ( scaled > curMaxHealth )
				scaled = curMaxHealth;
			pUnit->SetHealth( scaled );
			curHealth = scaled;
		}

		if ( curMaxEnergy != state.lastMaxEnergy && state.lastMaxEnergy > 0 && curMaxEnergy > 0 &&
			curEnergy == state.lastEnergy && curEnergy > 0 )
		{
			int scaled = (int)( ( (float)curEnergy / (float)state.lastMaxEnergy ) * (float)curMaxEnergy + 0.5f );
			if ( scaled > curMaxEnergy )
				scaled = curMaxEnergy;
			pUnit->SetEnergy( scaled );
			curEnergy = scaled;
		}
	}

	state.lastHealth = curHealth;
	state.lastMaxHealth = curMaxHealth;
	state.lastEnergy = curEnergy;
	state.lastMaxEnergy = curMaxEnergy;
}
