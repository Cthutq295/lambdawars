//====== Lambda AI Works ======================================================//
//
// Dispatches Python OnDataUpdateCreated() directly from C_UnitBase::OnDataChanged
// when updateType == DATA_UPDATE_CREATED, so UnitBase does not need to override
// OnDataChanged in Python and pay C++->Python overhead on every network packet.
//
//=============================================================================//
#include "cbase.h"
#include "wars_unit_datachanged_client.h"
#include "c_unit_base.h"
#include "unit_base_shared.h"

#ifdef ENABLE_PYTHON
#include "srcpy.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

void WarsUnitDataChanged_OnCreated( C_UnitBase *pUnit, DataUpdateType_t updateType )
{
	if ( updateType != DATA_UPDATE_CREATED || !pUnit )
		return;

#ifdef ENABLE_PYTHON
	if ( !SrcPySystem()->IsPythonRunning() )
		return;

	boost::python::object pyHandle = pUnit->GetPyHandle();
	if ( pyHandle.is_none() )
		return;

	PyObject *pFunc = PyObject_GetAttrString( pyHandle.ptr(), "OnDataUpdateCreated" );
	if ( !pFunc )
	{
		PyErr_Clear();
		return;
	}

	PyObject *pResult = PyObject_CallObject( pFunc, NULL );
	Py_DECREF( pFunc );
	if ( !pResult )
	{
		PyErr_Print();
		return;
	}
	Py_DECREF( pResult );
#endif
}
