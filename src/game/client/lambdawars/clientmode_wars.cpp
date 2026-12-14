//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "clientmode_wars.h"
#include "vgui_int.h"
#include "ienginevgui.h"
#include "cdll_client_int.h"
#include "engine/IEngineSound.h"

#include "vgui/hl2warsviewport.h"
#include "wars_loading_panel.h"
#include "wars_logo_panel.h"
#include "ivmodemanager.h"
#include "panelmetaclassmgr.h"
#include "nb_header_footer.h"
#include "glow_outline_effect.h"
#include "c_hl2wars_player.h"
#include "viewpostprocess.h"
#include "materialsystem/imesh.h"

#ifdef ENABLE_CEF
#include "src_cef.h"
#endif // ENABLE_CEF

#ifdef ENABLE_PYTHON
	#include "srcpy.h"
#endif // ENABLE_PYTHON

#include "vgui/surface_passthru.h"
#include <vgui_controls/Controls.h>
#include <vgui/IInput.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar default_fov( "default_fov", "75", FCVAR_CHEAT );
ConVar fov_desired( "fov_desired", "75", FCVAR_USERINFO, "Sets the base field-of-view.", true, 1.0, true, 75.0 );

vgui::HScheme g_hVGuiCombineScheme = 0;

vgui::DHANDLE<CSDK_Logo_Panel> g_hLogoPanel;

static IClientMode *g_pClientMode[ MAX_SPLITSCREEN_PLAYERS ];
IClientMode *GetClientMode()
{
	ASSERT_LOCAL_PLAYER_RESOLVABLE();
	return g_pClientMode[ GET_ACTIVE_SPLITSCREEN_SLOT() ];
}

// --------------------------------------------------------------------------------- //
// Mouse cursor overriding.
// --------------------------------------------------------------------------------- //
extern vgui::ISurface *g_pVGuiSurface;

class SurfaceCursorOverride : public CSurfacePassThru
{
public:
	SurfaceCursorOverride();

	virtual void InitPassThru( ISurface *pSurfacePassThru );

	void SetCursor(HCursor cursor);

private:
	vgui::HCursor m_hArrow;
};

SurfaceCursorOverride::SurfaceCursorOverride()
{
}

void SurfaceCursorOverride::InitPassThru( ISurface *pSurfacePassThru )
{
	CSurfacePassThru::InitPassThru( pSurfacePassThru );

	m_hArrow = vgui::surface()->CreateCursorFromFile( "resource/arrows/default_cursor.cur" );
}

void SurfaceCursorOverride::SetCursor(HCursor cursor)
{
	if( cursor == dc_arrow )
	{
		cursor = m_hArrow;
	}

	CSurfacePassThru::SetCursor( cursor );
}

static SurfaceCursorOverride s_SurfacePassThru;

// Voice data
void VoxCallback( IConVar *var, const char *oldString, float oldFloat )
{
	if ( engine && engine->IsConnected() )
	{
		ConVarRef voice_vox( var->GetName() );
		if ( voice_vox.GetBool() /*&& voice_modenable.GetBool()*/ )
		{
			engine->ClientCmd( "voicerecord_toggle on\n" );
		}
		else
		{
			engine->ClientCmd( "voicerecord_toggle off\n" );
		}
	}
}
ConVar voice_vox( "voice_vox", "0", FCVAR_ARCHIVE, "Voice chat uses a vox-style always on", false, 0, true, 1, VoxCallback );

//--------------------------------------------------------------------------------------------------------
class CVoxManager : public CAutoGameSystem
{
public:
	CVoxManager() : CAutoGameSystem( "VoxManager" ) { }

	virtual void LevelInitPostEntity( void )
	{
		if ( voice_vox.GetBool() /*&& voice_modenable.GetBool()*/ )
		{
			engine->ClientCmd( "voicerecord_toggle on\n" );
		}
	}


	virtual void LevelShutdownPreEntity( void )
	{
		if ( voice_vox.GetBool() )
		{
			engine->ClientCmd( "voicerecord_toggle off\n" );
		}
	}
};


//--------------------------------------------------------------------------------------------------------
static CVoxManager s_VoxManager;

// --------------------------------------------------------------------------------- //
// CSDKModeManager.
// --------------------------------------------------------------------------------- //

class CSDKModeManager : public IVModeManager
{
public:
	virtual void	Init();
	virtual void	SwitchMode( bool commander, bool force ) {}
	virtual void	LevelInit( const char *newmap );
	virtual void	LevelShutdown( void );
	virtual void	ActivateMouse( bool isactive ) {}
};

static CSDKModeManager g_ModeManager;
IVModeManager *modemanager = ( IVModeManager * )&g_ModeManager;



// --------------------------------------------------------------------------------- //
// CASWModeManager implementation.
// --------------------------------------------------------------------------------- //

#define SCREEN_FILE		"scripts/vgui_screens.txt"

void CSDKModeManager::Init()
{
	for( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; ++i )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		g_pClientMode[ i ] = GetClientModeNormal();
	}

	PanelMetaClassMgr()->LoadMetaClassDefinitionFile( SCREEN_FILE );

	//GetClientVoiceMgr()->SetHeadLabelOffset( 40 );
}

void CSDKModeManager::LevelInit( const char *newmap )
{
	for( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; ++i )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		GetClientMode()->LevelInit( newmap );
	}
}

void CSDKModeManager::LevelShutdown( void )
{
	for( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; ++i )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		GetClientMode()->LevelShutdown();
	}
}

ClientModeSDK g_ClientModeNormal[ MAX_SPLITSCREEN_PLAYERS ];
IClientMode *GetClientModeNormal()
{
	ASSERT_LOCAL_PLAYER_RESOLVABLE();
	return &g_ClientModeNormal[ GET_ACTIVE_SPLITSCREEN_SLOT() ];
}

ClientModeSDK* GetClientModeSDK()
{
	ASSERT_LOCAL_PLAYER_RESOLVABLE();
	return &g_ClientModeNormal[ GET_ACTIVE_SPLITSCREEN_SLOT() ];
}

// these vgui panels will be closed at various times (e.g. when the level ends/starts)
static char const *s_CloseWindowNames[]={
	"InfoMessageWindow",
	"SkipIntro",
};

//--------------------------------------------------------------------------------------------------------

// See interface.h/.cpp for specifics:  basically this ensures that we actually Sys_UnloadModule the dll and that we don't call Sys_LoadModule 
//  over and over again.
static CDllDemandLoader g_GameUI( "gameui" );

class FullscreenSDKViewport : public HL2WarsViewport
{
private:
	DECLARE_CLASS_SIMPLE( FullscreenSDKViewport, HL2WarsViewport );

private:
	virtual void InitViewportSingletons( void )
	{
		SetAsFullscreenViewportInterface();
	}
};

class ClientModeSDKFullscreen : public	ClientModeSDK
{
	DECLARE_CLASS_SIMPLE( ClientModeSDKFullscreen, ClientModeSDK );
public:
	virtual void InitViewport()
	{
		// Skip over BaseClass!!!
		BaseClass::BaseClass::InitViewport();
		m_pViewport = new FullscreenSDKViewport();
		m_pViewport->Start( gameuifuncs, gameeventmanager );
	}
	virtual void Init()
	{
		CreateInterfaceFn gameUIFactory = g_GameUI.GetFactory();
		if ( gameUIFactory )
		{
			IGameUI *pGameUI = (IGameUI *) gameUIFactory(GAMEUI_INTERFACE_VERSION, NULL );
			if ( NULL != pGameUI )
			{
				// insert stats summary panel as the loading background dialog
				CSDK_Loading_Panel *pPanel = GSDKLoadingPanel();
				pPanel->InvalidateLayout( false, true );
				pPanel->SetVisible( false );
				pPanel->MakePopup( false );
				pGameUI->SetLoadingBackgroundDialog( pPanel->GetVPanel() );
			}		
		}

		// 
		//CASW_VGUI_Debug_Panel *pDebugPanel = new CASW_VGUI_Debug_Panel( GetViewport(), "ASW Debug Panel" );
		//g_hDebugPanel = pDebugPanel;

		// Skip over BaseClass!!!
		BaseClass::BaseClass::Init();

		// Load up the combine control panel scheme
		if ( !g_hVGuiCombineScheme )
		{
			g_hVGuiCombineScheme = vgui::scheme()->LoadSchemeFromFileEx( enginevgui->GetPanel( PANEL_CLIENTDLL ), IsXbox() ? "resource/ClientScheme.res" : "resource/CombinePanelScheme.res", "CombineScheme" );
			if (!g_hVGuiCombineScheme)
			{
				Warning( "Couldn't load combine panel scheme!\n" );
			}
		}
	}
	void Shutdown()
	{
		DestroySDKLoadingPanel();
		if (g_hLogoPanel.Get())
		{
			delete g_hLogoPanel.Get();
		}
	}
};

//--------------------------------------------------------------------------------------------------------
IClientMode *GetFullscreenClientMode( void )
{
	static ClientModeSDKFullscreen g_FullscreenClientMode;
	return &g_FullscreenClientMode;
}

ClientModeSDK::ClientModeSDK()
{
	m_pCurrentPostProcessController = NULL;
	m_PostProcessLerpTimer.Invalidate();
	m_pCurrentColorCorrection = NULL;
}

void ClientModeSDK::Init()
{
	BaseClass::Init();

	// Overrides dc_arrow (and possible other cursors)
	s_SurfacePassThru.InitPassThru( g_pVGuiSurface );
	g_pVGuiSurface = &s_SurfacePassThru;

	gameeventmanager->AddListener( this, "game_newmap", false );
}
void ClientModeSDK::Shutdown()
{
	// Clear cursor overrider
	g_pVGuiSurface = s_SurfacePassThru.GetRealSurface();

	if ( SDKBackgroundMovie() )
	{
		SDKBackgroundMovie()->ClearCurrentMovie();
	}
	DestroySDKLoadingPanel();
	if (g_hLogoPanel.Get())
	{
		delete g_hLogoPanel.Get();
	}
}

void ClientModeSDK::InitViewport()
{
	m_pViewport = new HL2WarsViewport();
	m_pViewport->Start( gameuifuncs, gameeventmanager );
}

void ClientModeSDK::LevelInit( const char *newmap )
{
	// reset ambient light
	static ConVarRef mat_ambient_light_r( "mat_ambient_light_r" );
	static ConVarRef mat_ambient_light_g( "mat_ambient_light_g" );
	static ConVarRef mat_ambient_light_b( "mat_ambient_light_b" );

	if ( mat_ambient_light_r.IsValid() )
	{
		mat_ambient_light_r.SetValue( "0" );
	}

	if ( mat_ambient_light_g.IsValid() )
	{
		mat_ambient_light_g.SetValue( "0" );
	}

	if ( mat_ambient_light_b.IsValid() )
	{
		mat_ambient_light_b.SetValue( "0" );
	}

	BaseClass::LevelInit(newmap);

	// sdk: make sure no windows are left open from before
	SDK_CloseAllWindows();

	// clear any DSP effects
	CLocalPlayerFilter filter;
	enginesound->SetRoomType( filter, 0 );
	enginesound->SetPlayerDSP( filter, 0, true );
}

void ClientModeSDK::LevelShutdown( void )
{
	BaseClass::LevelShutdown();

	// sdk:shutdown all vgui windows
	SDK_CloseAllWindows();
}
void ClientModeSDK::FireGameEvent( IGameEvent *event )
{
	const char *eventname = event->GetName();

	if ( Q_strcmp( "asw_mission_restart", eventname ) == 0 )
	{
		SDK_CloseAllWindows();
	}
	else if ( Q_strcmp( "game_newmap", eventname ) == 0 )
	{
		engine->ClientCmd("exec newmapsettings\n");
	}
	else
	{
		BaseClass::FireGameEvent(event);
	}
}
// Close all ASW specific VGUI windows that the player might have open
void ClientModeSDK::SDK_CloseAllWindows()
{
	SDK_CloseAllWindowsFrom(GetViewport());
}

// recursive search for matching window names
void ClientModeSDK::SDK_CloseAllWindowsFrom(vgui::Panel* pPanel)
{
	if (!pPanel)
		return;

	int num_names = NELEMS(s_CloseWindowNames);

	for (int k=0;k<pPanel->GetChildCount();k++)
	{
		Panel *pChild = pPanel->GetChild(k);
		if (pChild)
		{
			SDK_CloseAllWindowsFrom(pChild);
		}
	}

	// When VGUI is shutting down (i.e. if the player closes the window), GetName() can return NULL
	const char *pPanelName = pPanel->GetName();
	if ( pPanelName != NULL )
	{
		for (int i=0;i<num_names;i++)
		{
			if ( !strcmp( pPanelName, s_CloseWindowNames[i] ) )
			{
				pPanel->SetVisible(false);
				pPanel->MarkForDeletion();
			}
		}
	}
}

int	ClientModeSDK::KeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
{
	if ( engine->Con_IsVisible() )
		return 1;

	// Use escape to leave control
	if (keynum == KEY_ESCAPE)
	{
		C_HL2WarsPlayer *pPlayer = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
		if( pPlayer && pPlayer->GetControlledUnit() )
		{
			engine->ClientCmd( "player_release_control_unit" );
			return 0;
		}
	}

#ifdef ENABLE_CEF
	// Pass input to cef browser if they want it
	int ret = CEFSystem().KeyInput( down, keynum, pszCurrentBinding );
	if( ret == 0 )
		return 0;
#endif // ENABLE_CEF

	// Should we start typing a message?
	if ( pszCurrentBinding &&
		( Q_strcmp( pszCurrentBinding, "messagemode" ) == 0 ||
		Q_strcmp( pszCurrentBinding, "say" ) == 0 ) )
	{
		if ( down )
		{
#ifdef ENABLE_PYTHON
			bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );

			if( SrcPySystem()->IsPythonRunning() )
			{
				try 
				{
					// Tell python
					boost::python::dict kwargs;
					kwargs["sender"] = boost::python::object();
					kwargs["mode"] = (int)(bShift ? MM_SAY_TEAM : MM_SAY);
					boost::python::object signal = SrcPySystem()->Get( "startclientchat", "core.signals", true );
					SrcPySystem()->CallSignal( signal, kwargs );
				} 
				catch( boost::python::error_already_set & ) 
				{
					Warning( "Failed to dispatch chat start signal" );
					PyErr_Print();
				}
			}
#endif // ENABLE_PYTHON
		}
		return 0;
	}
	else if ( pszCurrentBinding &&
		( Q_strcmp( pszCurrentBinding, "messagemode2" ) == 0 ||
		Q_strcmp( pszCurrentBinding, "say_team" ) == 0 ) )
	{
		if ( down )
		{
#ifdef ENABLE_PYTHON
			if( SrcPySystem()->IsPythonRunning() )
			{
				try 
				{
					// Tell python
					boost::python::dict kwargs;
					kwargs["sender"] = boost::python::object();
					kwargs["mode"] = (int)MM_SAY_TEAM;
					boost::python::object signal = SrcPySystem()->Get( "startclientchat", "core.signals", true );
					SrcPySystem()->CallSignal( signal, kwargs );
				} 
				catch( boost::python::error_already_set & ) 
				{
					Warning( "Failed to dispatch chat start signal" );
					PyErr_Print();
				}
			}
#endif // ENABLE_PYTHON
		}
		return 0;
	}

	return BaseClass::KeyInput(down, keynum, pszCurrentBinding);
}

static void EmitBoxEdgeQuad( CMeshBuilder &mb, const Vector &p0, const Vector &p1, const Vector &inward, float thickness, unsigned char cr, unsigned char cg, unsigned char cb, unsigned char ca )
{
	Vector q0 = p0 + inward * thickness;
	Vector q1 = p1 + inward * thickness;

	mb.Position3f( p0.x, p0.y, p0.z ); mb.TexCoord2f( 0, 0, 0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( p1.x, p1.y, p1.z ); mb.TexCoord2f( 0, 1, 0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( q1.x, q1.y, q1.z ); mb.TexCoord2f( 0, 1, 1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( q0.x, q0.y, q0.z ); mb.TexCoord2f( 0, 0, 1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
}

static void EmitRingQuads( CMeshBuilder &mb, const Vector &origin, float rOuter, float thickness, bool bHighDetail, unsigned char cr, unsigned char cg, unsigned char cb, unsigned char ca )
{
	static float s_cos48[49], s_sin48[49];
	static bool s_bInit = false;
	if ( !s_bInit )
	{
		for ( int i = 0; i < 48; ++i )
			SinCos( ( 2.0f * M_PI_F * (float)i ) / 48.0f, &s_sin48[i], &s_cos48[i] );
		s_cos48[48] = 1.0f;
		s_sin48[48] = 0.0f;
		s_bInit = true;
	}

	const float rInner = MAX( 0.0f, rOuter - thickness );
	const int stride = bHighDetail ? 1 : 2; // 48 segments for large units, 24 for regular units

	for ( int i = 0; i < 48; i += stride )
	{
		const int next = i + stride;
		const float c0 = s_cos48[i],    s0 = s_sin48[i];
		const float c1 = s_cos48[next], s1 = s_sin48[next];

		mb.Position3f( origin.x + c0 * rOuter, origin.y + s0 * rOuter, origin.z ); mb.TexCoord2f( 0, 0, 0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
		mb.Position3f( origin.x + c1 * rOuter, origin.y + s1 * rOuter, origin.z ); mb.TexCoord2f( 0, 1, 0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
		mb.Position3f( origin.x + c1 * rInner, origin.y + s1 * rInner, origin.z ); mb.TexCoord2f( 0, 1, 1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
		mb.Position3f( origin.x + c0 * rInner, origin.y + s0 * rInner, origin.z ); mb.TexCoord2f( 0, 0, 1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	}
}

static Vector ProjectCornerToGround( const Vector &pt, C_BaseEntity *pIgnore )
{
	trace_t tr;
	UTIL_TraceLine( Vector( pt.x, pt.y, pt.z + 64.0f ), Vector( pt.x, pt.y, pt.z - 128.0f ), MASK_SOLID_BRUSHONLY, pIgnore, COLLISION_GROUP_NONE, &tr );
	Vector out = pt;
	if ( tr.fraction < 1.0f && !tr.startsolid )
		out.z = tr.endpos.z + 8.0f;
	else
		out.z += 10.0f;
	return out;
}

struct SelectionCircleItem_t
{
	C_BaseEntity *pEnt;
	float flScale;
	bool bProjectToGround;
};

static bool GetSelectionVisualInfo( C_BaseEntity *pEnt, float &flScale, bool &bIsBox, bool &bProjectToGround )
{
	flScale = 1.15f;
	bIsBox = ( pEnt->CollisionProp()->BoundingRadius2D() > 56.0f );
	bProjectToGround = false;

#ifdef ENABLE_PYTHON
	if ( SrcPySystem()->IsPythonRunning() )
	{
		if ( PyObject *pPySelf = pEnt->GetPySelf() )
		{
			if ( PyObject *pName = PyObject_GetAttrString( pPySelf, "selectionparticlename" ) )
			{
				if ( pName == Py_None )
				{
					Py_DECREF( pName );
					return false;
				}
				if ( PyUnicode_Check( pName ) )
				{
					const char *pszName = PyUnicode_AsUTF8( pName );
					if ( !pszName || !pszName[0] )
					{
						Py_DECREF( pName );
						return false;
					}
					bIsBox = ( Q_stricmp( pszName, "unit_square" ) == 0 );
					bProjectToGround = ( Q_stristr( pszName, "ground" ) != NULL );
				}
				Py_DECREF( pName );
			}
			else
			{
				PyErr_Clear();
			}

			if ( PyObject *pScale = PyObject_GetAttrString( pPySelf, "scaleprojectedtexture" ) )
			{
				double dScale = PyFloat_AsDouble( pScale );
				if ( !PyErr_Occurred() && dScale > 0.0 )
					flScale = (float)dScale;
				else
					PyErr_Clear();
				Py_DECREF( pScale );
			}
			else
			{
				PyErr_Clear();
			}
		}
	}
#endif // ENABLE_PYTHON

	return true;
}

static void GetSelectionColor( C_BaseEntity *pEnt, unsigned char alpha, unsigned char &cr, unsigned char &cg, unsigned char &cb, unsigned char &ca )
{
	Vector col = pEnt->GetTeamColor( false );
	cr = (unsigned char)clamp( (int)( col.x * 255.0f ), 0, 255 );
	cg = (unsigned char)clamp( (int)( col.y * 255.0f ), 0, 255 );
	cb = (unsigned char)clamp( (int)( col.z * 255.0f ), 0, 255 );
	ca = alpha;
}

static void CollectSelectionEntity( C_BaseEntity *pEnt, CUtlVector<SelectionCircleItem_t> &circles, CUtlVector<C_BaseEntity *> &boxes, bool bBoxesOnly )
{
	if ( !pEnt || pEnt->IsDormant() || !pEnt->IsAlive() || pEnt->IsEffectActive( EF_NODRAW ) )
		return;

	float flScale;
	bool bIsBox, bProjectToGround;
	if ( !GetSelectionVisualInfo( pEnt, flScale, bIsBox, bProjectToGround ) )
		return;

	if ( bIsBox )
	{
		if ( !bBoxesOnly || boxes.Find( pEnt ) == boxes.InvalidIndex() )
			boxes.AddToTail( pEnt );
	}
	else if ( !bBoxesOnly )
	{
		SelectionCircleItem_t item = { pEnt, flScale, bProjectToGround };
		circles.AddToTail( item );
	}
}

static void RenderBatchedSelectionCircles( CMatRenderContextPtr &pRenderContext, HL2WarsViewport *pViewport )
{
	C_HL2WarsPlayer *pPlayer = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
	if ( !pPlayer )
		return;

	static CUtlVector<SelectionCircleItem_t> s_vecCircles;
	static CUtlVector<C_BaseEntity *> s_vecBoxes;
	s_vecCircles.RemoveAll();
	s_vecBoxes.RemoveAll();

	const int nCount = pPlayer->CountUnits();
	for ( int i = 0; i < nCount; ++i )
		CollectSelectionEntity( pPlayer->GetUnit( i ), s_vecCircles, s_vecBoxes, false );

	if ( pViewport && pViewport->IsSelecting() )
	{
		const CUtlVector< EHANDLE > &inBox = pViewport->GetInSelectionBox();
		for ( int i = 0; i < inBox.Count(); ++i )
		{
			C_BaseEntity *pEnt = inBox[i];
			if ( pEnt && pPlayer->FindUnit( pEnt ) == -1 )
				CollectSelectionEntity( pEnt, s_vecCircles, s_vecBoxes, false );
		}
	}

	C_BaseEntity *pHover = pPlayer->GetMouseData().m_hEnt.Get();
	if ( pHover && pHover->GetIUnit() )
		CollectSelectionEntity( pHover, s_vecCircles, s_vecBoxes, true );

	if ( s_vecCircles.Count() <= 0 && s_vecBoxes.Count() <= 0 )
		return;

	IMaterial *pMat = materials->FindMaterial( "decals/selection_box_batched", TEXTURE_GROUP_CLIENT_EFFECTS, true );
	if ( !pMat || pMat->IsErrorMaterial() )
		return;

	pRenderContext->Bind( pMat );
	IMesh *pMesh = pRenderContext->GetDynamicMesh( true );
	if ( !pMesh )
		return;

	// 1. Batched procedural rings for units (constant thin width + smooth pulse animation)
	if ( s_vecCircles.Count() > 0 )
	{
		const float flPulseT = fmodf( gpGlobals->curtime * 0.65f, 1.0f );
		const float flPulseScale = 0.92f * ( 1.0f - flPulseT );
		const unsigned char nPulseAlpha = (unsigned char)( 150.0f * ( 1.0f - flPulseT ) );
		const bool bDrawPulse = ( flPulseScale > 0.05f && nPulseAlpha > 4 );
		const int nMaxQuads = 1024;

		int i = 0;
		while ( i < s_vecCircles.Count() )
		{
			int nEnd = i;
			int nBatchQuads = 0;
			while ( nEnd < s_vecCircles.Count() )
			{
				const SelectionCircleItem_t &it = s_vecCircles[nEnd];
				float rEst = it.pEnt->CollisionProp()->BoundingRadius2D() * it.flScale;
				int segs = ( rEst > 60.0f ) ? 48 : 24;
				int q = bDrawPulse ? ( segs * 2 ) : segs;
				if ( nBatchQuads > 0 && nBatchQuads + q > nMaxQuads )
					break;
				nBatchQuads += q;
				++nEnd;
			}

			CMeshBuilder meshBuilder;
			meshBuilder.Begin( pMesh, MATERIAL_QUADS, nBatchQuads );

			for ( ; i < nEnd; ++i )
			{
				const SelectionCircleItem_t &item = s_vecCircles[i];
				C_BaseEntity *pEnt = item.pEnt;
				Vector origin = pEnt->GetRenderOrigin();
				origin.z += pEnt->CollisionProp()->OBBMins().z;
				if ( item.bProjectToGround || ( !( pEnt->GetFlags() & FL_ONGROUND ) && !pEnt->GetGroundEntity() ) )
				{
					trace_t tr;
					UTIL_TraceLine( Vector( origin.x, origin.y, origin.z + 16.0f ), Vector( origin.x, origin.y, origin.z - 1024.0f ), MASK_SOLID_BRUSHONLY, pEnt, COLLISION_GROUP_NONE, &tr );
					if ( tr.fraction < 1.0f && !tr.startsolid )
						origin.z = tr.endpos.z;
				}
				origin.z += 4.0f;

				float r = pEnt->CollisionProp()->BoundingRadius2D() * item.flScale;
				if ( r < 8.0f )
					r = 16.0f;

				const bool bHighDetail = ( r > 60.0f );
				const float thickness = clamp( r * 0.12f, 2.5f, 5.0f );

				unsigned char cr, cg, cb, ca;
				GetSelectionColor( pEnt, 230, cr, cg, cb, ca );

				EmitRingQuads( meshBuilder, origin, r, thickness, bHighDetail, cr, cg, cb, ca );
				if ( bDrawPulse )
					EmitRingQuads( meshBuilder, origin, r * flPulseScale, thickness * 0.7f, bHighDetail, cr, cg, cb, nPulseAlpha );
			}

			meshBuilder.End();
			pMesh->Draw();
		}
	}

	// 2. Batched thin OBB perimeter boxes for buildings (unit_square), projected to ground per corner
	if ( s_vecBoxes.Count() > 0 )
	{
		const int nMaxBoxes = 128; // 4 quads per box = 512 quads
		int i = 0;
		while ( i < s_vecBoxes.Count() )
		{
			int nBatch = MIN( nMaxBoxes, s_vecBoxes.Count() - i );
			CMeshBuilder meshBuilder;
			meshBuilder.Begin( pMesh, MATERIAL_QUADS, nBatch * 4 );

			for ( int k = 0; k < nBatch; ++k, ++i )
			{
				C_BaseEntity *pEnt = s_vecBoxes[i];
				const Vector &mins = pEnt->CollisionProp()->OBBMins();
				const Vector &maxs = pEnt->CollisionProp()->OBBMaxs();
				Vector origin = pEnt->GetRenderOrigin();

				const float pad = 8.0f;
				const float minX = mins.x - pad, maxX = maxs.x + pad;
				const float minY = mins.y - pad, maxY = maxs.y + pad;

				float flSin, flCos;
				SinCos( DEG2RAD( pEnt->GetRenderAngles().y ), &flSin, &flCos );
				Vector fwd( flCos, flSin, 0.0f );
				Vector axisY( -flSin, flCos, 0.0f );

				Vector c0 = ProjectCornerToGround( origin + fwd * minX + axisY * minY, pEnt );
				Vector c1 = ProjectCornerToGround( origin + fwd * maxX + axisY * minY, pEnt );
				Vector c2 = ProjectCornerToGround( origin + fwd * maxX + axisY * maxY, pEnt );
				Vector c3 = ProjectCornerToGround( origin + fwd * minX + axisY * maxY, pEnt );

				unsigned char cr, cg, cb, ca;
				GetSelectionColor( pEnt, 220, cr, cg, cb, ca );
				const float thickness = 5.0f;

				EmitBoxEdgeQuad( meshBuilder, c0, c1,  axisY, thickness, cr, cg, cb, ca );
				EmitBoxEdgeQuad( meshBuilder, c1, c2, -fwd,   thickness, cr, cg, cb, ca );
				EmitBoxEdgeQuad( meshBuilder, c2, c3, -axisY, thickness, cr, cg, cb, ca );
				EmitBoxEdgeQuad( meshBuilder, c3, c0,  fwd,   thickness, cr, cg, cb, ca );
			}

			meshBuilder.End();
			pMesh->Draw();
		}
	}
}

void ClientModeSDK::DoPostScreenSpaceEffects( const CViewSetup *pSetup )
{
	CMatRenderContextPtr pRenderContext( materials );

	RenderBatchedSelectionCircles( pRenderContext, static_cast<HL2WarsViewport *>( m_pViewport ) );

	g_GlowObjectManager.RenderGlowEffects( pSetup, 0 /*GetSplitScreenPlayerSlot()*/ );
}

void ClientModeSDK::OnColorCorrectionWeightsReset( void )
{
	C_ColorCorrection *pNewColorCorrection = NULL;
	C_ColorCorrection *pOldColorCorrection = m_pCurrentColorCorrection;

	C_HL2WarsPlayer *pPlayer = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
	if ( pPlayer )
	{
		pNewColorCorrection = pPlayer->GetActiveColorCorrection();
	}

	// Only blend between environmental color corrections if there is no failure/infested-induced color correction
	if ( pNewColorCorrection != pOldColorCorrection /*&& m_fFailedCCWeight == 0.0f && m_fInfestedCCWeight == 0.0f*/ )
	{
		if ( pOldColorCorrection )
		{
			pOldColorCorrection->EnableOnClient( false );
		}
		if ( pNewColorCorrection )
		{
			pNewColorCorrection->EnableOnClient( true, pOldColorCorrection == NULL );
		}
		m_pCurrentColorCorrection = pNewColorCorrection;
	}
}

void ClientModeSDK::Update( void )
{
	BaseClass::Update();

	UpdatePostProcessingEffects();
}

void ClientModeSDK::UpdatePostProcessingEffects()
{
	C_PostProcessController *pNewPostProcessController = NULL;
	C_HL2WarsPlayer *pPlayer = C_HL2WarsPlayer::GetLocalHL2WarsPlayer();
	if ( pPlayer )
	{
		pNewPostProcessController = pPlayer->GetActivePostProcessController();
	}

	// Figure out new endpoints for parameter lerping
	if ( pNewPostProcessController != m_pCurrentPostProcessController )
	{
		m_LerpStartPostProcessParameters = m_CurrentPostProcessParameters;
		m_LerpEndPostProcessParameters = pNewPostProcessController ? pNewPostProcessController->m_PostProcessParameters : PostProcessParameters_t();
		m_pCurrentPostProcessController = pNewPostProcessController;

		float flFadeTime = pNewPostProcessController ? pNewPostProcessController->m_PostProcessParameters.m_flParameters[ PPPN_FADE_TIME ] : 0.0f;
		if ( flFadeTime <= 0.0f )
		{
			flFadeTime = 0.001f;
		}
		m_PostProcessLerpTimer.Start( flFadeTime );
	}

	// Lerp between start and end
	float flLerpFactor = 1.0f - m_PostProcessLerpTimer.GetRemainingRatio();
	for ( int nParameter = 0; nParameter < POST_PROCESS_PARAMETER_COUNT; ++ nParameter )
	{
		m_CurrentPostProcessParameters.m_flParameters[ nParameter ] = 
			Lerp( 
				flLerpFactor, 
				m_LerpStartPostProcessParameters.m_flParameters[ nParameter ], 
				m_LerpEndPostProcessParameters.m_flParameters[ nParameter ] );
	}
	SetPostProcessParams( &m_CurrentPostProcessParameters );
}