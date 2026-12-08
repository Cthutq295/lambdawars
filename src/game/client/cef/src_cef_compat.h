//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: Compatibility shim for compiling CEF 158 headers alongside Source.
// Include after cbase.h / Source headers and before any CEF include.
//
//=============================================================================

#ifndef SRC_CEF_COMPAT_H
#define SRC_CEF_COMPAT_H
#ifdef _WIN32
#pragma once
#endif

// Source VGUI defines `null` as 0L which breaks CEF headers that name
// parameters `null` (e.g. scoped_refptr nullptr_t overloads).
#ifdef NULL
#undef NULL
#endif
#ifdef null
#undef null
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#ifndef NULL
#ifdef __cplusplus
#define NULL 0
#else
#define NULL ((void *)0)
#endif
#endif

#ifndef OVERRIDE
#define OVERRIDE override
#endif

#endif // SRC_CEF_COMPAT_H
