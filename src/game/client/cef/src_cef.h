//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: 
//
//=============================================================================

#ifndef SRC_CEF_H
#define SRC_CEF_H
#ifdef _WIN32
#pragma once
#endif

// Indicates to use the multithreaded message loop
#define USE_MULTITHREADED_MESSAGELOOP

#include "igamesystem.h"

#ifdef WIN32
	#include <winlite.h>
	#undef CreateEvent
#endif // WIN32

// Keep CEF SDK headers out of this public header so non-CEF translation units
// can stay on C++14. CEF implementation files include the concrete headers.
class SrcCefBrowser;
class SrcCefVGUIPanel;
class CefBrowser;

extern ConVar g_debug_cef;

// Debug
#define CefDbgMsg( lvl, fmt, ... )				\
	if( g_debug_cef.GetInt() >= lvl )			\
		DevMsg( 1, fmt, ##__VA_ARGS__ );		\

//-----------------------------------------------------------------------------
// Purpose: SrcCEF system
//-----------------------------------------------------------------------------
class CCefSystem : public CAutoGameSystemPerFrame
{
public:
	CCefSystem();

	virtual bool Init();
	virtual void Shutdown();
	virtual void Update( float frametime );

	virtual void LevelInitPreEntity();
	virtual void LevelInitPostEntity();

	virtual int KeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding );

#ifdef WIN32
	void ProcessKeyInput( UINT message, WPARAM wParam, LPARAM lParam );
	void ProcessCompositionResult( wchar_t result );
	void ProcessDeadChar( UINT message, WPARAM wParam, LPARAM lParam );
#endif WIN32

	int GetKeyModifiers();

	void SetFocus( bool focus );

#ifdef WIN32
	HWND GetMainWindow( void );
	void SetMainWindow( HWND hWnd );

	short GetLastMouseWheelDist() { return m_iLastMouseWheelDist; }
	void SetLastMouseWheelDist( short dist ) { m_iLastMouseWheelDist = dist; }
#endif WIN32

	void AddBrowser( SrcCefBrowser *pBrowser );
	void RemoveBrowser( SrcCefBrowser *pBrowser );
	int CountBrowsers( void );
	SrcCefBrowser *GetBrowser( int idx );
	SrcCefBrowser *FindBrowser( CefBrowser *pBrowser );
	SrcCefBrowser *FindBrowserByName( const char *pName );

	void OnScreenSizeChanged( int nOldWidth, int nOldHeight );

	CUtlVector< SrcCefBrowser * > &GetBrowsers();

	bool IsRunning();

private:
	bool m_bIsRunning;
	int m_iKeyModifiers;

	bool m_bHasKeyFocus;

#ifdef WIN32
	HWND m_MainWindow;
	short m_iLastMouseWheelDist;

	bool m_bHasDeadChar;
	UINT m_lastDeadChar_scancode;
	UINT m_lastDeadChar_virtualKey;
	BYTE m_lastDeadChar_kbrdState[256];
#endif WIN32

	CUtlVector< SrcCefBrowser * > m_CefBrowsers;
};

#ifdef WIN32
inline HWND CCefSystem::GetMainWindow( void )
{
	return m_MainWindow;
}

inline void CCefSystem::SetMainWindow( HWND hWnd )
{
	m_MainWindow = hWnd;
}
#endif // WIN32

inline int CCefSystem::GetKeyModifiers()
{
	return m_iKeyModifiers;
}

inline void CCefSystem::SetFocus( bool focus )
{
	m_bHasKeyFocus = focus;
}

inline CUtlVector< SrcCefBrowser * > &CCefSystem::GetBrowsers()
{
	return m_CefBrowsers;
}

inline bool CCefSystem::IsRunning()
{
	return m_bIsRunning;
}

CCefSystem &CEFSystem();

#endif // SRC_CEF_H