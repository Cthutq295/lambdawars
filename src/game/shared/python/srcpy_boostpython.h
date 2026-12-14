//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: Safely wrap boost/python.hpp for usage in source engine code
//
// $NoKeywords: $
//=============================================================================//

#ifndef SRCPY_BOOSTPYTHON_H
#define SRCPY_BOOSTPYTHON_H
#ifdef _WIN32
#pragma once
#endif

// MSVC 2015+ requires complete types for typeid(); VS2013 allowed incomplete.
// Boost.Python type_id() hits opaque engine forwards — complete them here only
// for Python binding TUs (do not force-include project-wide; breaks .c / memoverride).
#if defined(_MSC_VER) && (_MSC_VER >= 1900)
#ifndef SRCPY_COMPLETE_MODEL_T
#define SRCPY_COMPLETE_MODEL_T
struct model_t { char _srcpy_opaque; };
#endif
namespace vgui
{
#ifndef SRCPY_COMPLETE_SURFACEPLAT
#define SRCPY_COMPLETE_SURFACEPLAT
struct SurfacePlat { char _srcpy_opaque; };
#endif
}
#endif

#include <boost/python.hpp>

// Common defines
#if PY_VERSION_HEX >= 0x03000000
#define PY_NEXT_METHODNAME "__next__"
#else
#define PY_NEXT_METHODNAME "next"
#endif

#ifdef _DEBUG
	// boost redefines _DEBUG to an empty define
	// This will result in a compile error when doing "#if _DEBUG"
	#undef _DEBUG
	#define _DEBUG 1
#endif // _DEBUG

#endif // SRCPY_BOOSTPYTHON_H