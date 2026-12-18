//====== Lambda AI Works ======================================================//
//
// Dispatches Python OnDataUpdateCreated() directly from C_UnitBase::OnDataChanged
// when updateType == DATA_UPDATE_CREATED, so UnitBase does not need to override
// OnDataChanged in Python and pay C++->Python overhead on every network packet.
//
//=============================================================================//
#ifndef WARS_UNIT_DATACHANGED_CLIENT_H
#define WARS_UNIT_DATACHANGED_CLIENT_H

#include "iclientnetworkable.h"

class C_UnitBase;

void WarsUnitDataChanged_OnCreated( C_UnitBase *pUnit, DataUpdateType_t updateType );

#endif // WARS_UNIT_DATACHANGED_CLIENT_H
