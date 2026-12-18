//====== Lambda AI Works ======================================================//
//
// Rescales client-side unit health and energy when maxhealth/maxenergy changes
// while the unit uses DT_MultiOrNoneSelectionTable (quantized 4-bit fraction),
// where Source delta compression skips sending m_iHealth/m_iEnergy if the
// quantized fraction did not change (e.g. 150/150 -> 190/190).
//
//=============================================================================//
#ifndef WARS_UNIT_HEALTH_SYNC_CLIENT_H
#define WARS_UNIT_HEALTH_SYNC_CLIENT_H

#include "iclientnetworkable.h"

class C_UnitBase;

void WarsUnitHealthSync_OnDataChanged( C_UnitBase *pUnit, DataUpdateType_t updateType );

#endif // WARS_UNIT_HEALTH_SYNC_CLIENT_H
