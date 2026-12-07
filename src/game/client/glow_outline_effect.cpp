//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Functionality to render a glowing outline around client renderable objects.
//
//===============================================================================

#include "cbase.h"
#include "glow_outline_effect.h"
#include "model_types.h"
#include "shaderapi/ishaderapi.h"
#include "materialsystem/imaterialvar.h"
#include "view_shared.h"

#define FULL_FRAME_TEXTURE "_rt_FullFrameFB"

#ifdef HL2WARS_DLL
#define GLOW_FCVAR_FLAGS FCVAR_ARCHIVE
#else 
#define GLOW_FCVAR_FLAGS FCVAR_CHEAT
#endif // HL2WARS_DLL

ConVar glow_outline_effect_enable( "glow_outline_effect_enable", "1", GLOW_FCVAR_FLAGS, "Enable entity outline glow effects." );
ConVar glow_outline_effect_width( "glow_outline_width", "6.0f", GLOW_FCVAR_FLAGS, "Width of glow outline effect in screen space." );

ConVar glow_outline_effect_dim( "glow_outline_dim", "1.0f", GLOW_FCVAR_FLAGS, "" );
ConVar glow_outline_effect_luminance( "glow_outline_luminance", "0.8f", GLOW_FCVAR_FLAGS, "" );

// Match unitglow's studio budget (40). 0 = unlimited.
// unitglow.py registers at most ~40 studio outlines and swaps the rest to icons;
// this hard-caps the engine draw so a missed Python cull can't 2x-draw a whole army.
#ifdef HL2WARS_DLL
ConVar glow_outline_max_draw( "glow_outline_max_draw", "40", GLOW_FCVAR_FLAGS, "Max glow objects drawn per frame (0 = unlimited)." );
#else
ConVar glow_outline_max_draw( "glow_outline_max_draw", "0", GLOW_FCVAR_FLAGS, "Max glow objects drawn per frame (0 = unlimited)." );
#endif

// 0 = classic bloom outline (looks best, ~2x model draws + blur)
// 1 = colored wireframe silhouette (1x cheaper model draw, no blur)
// 2 = auto: classic below glow_outline_auto_threshold, wireframe above
ConVar glow_outline_style( "glow_outline_style", "2", GLOW_FCVAR_FLAGS,
	"Glow style: 0=classic bloom, 1=wireframe, 2=auto (classic until threshold)." );
ConVar glow_outline_auto_threshold( "glow_outline_auto_threshold", "16", GLOW_FCVAR_FLAGS,
	"When glow_outline_style=2, switch to wireframe if at least this many glow objects are drawn." );
ConVar glow_outline_half_res( "glow_outline_half_res", "1", GLOW_FCVAR_FLAGS,
	"Render classic bloom glow models into the small FB (quarter-res) before blur. "
	"Do not half-viewport _rt_FullFrameFB — that punches a visible hole in the scene." );

CGlowObjectManager g_GlowObjectManager;

static bool s_bGlowDrawWireframe = false;
// When set, RenderGlowModels wrote straight into _rt_SmallFB0; skip downsample.
static bool s_bGlowColorOnSmallFB = false;

void CGlowObjectManager::RenderGlowEffects( const CViewSetup *pSetup, int nSplitScreenSlot )
{
	if ( glow_outline_effect_enable.GetBool() )
	{
		m_bRenderingGlowEffects = true;

		CMatRenderContextPtr pRenderContext( materials );

		int nX, nY, nWidth, nHeight;
		pRenderContext->GetViewport( nX, nY, nWidth, nHeight );

		PIXEvent _pixEvent( pRenderContext, "EntityGlowEffects" );
		ApplyEntityGlowEffects( pSetup, nSplitScreenSlot, pRenderContext, glow_outline_effect_width.GetFloat(), nX, nY, nWidth, nHeight );

		m_bRenderingGlowEffects = false;
	}
}


static void SetRenderTargetAndViewPort( ITexture *rt, int w, int h )
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetRenderTarget(rt);
	pRenderContext->Viewport(0,0,w,h);
}

// *** Keep in sync with matsys_interface.cpp, where the texture is declared ***
// Resolution for glow target chosen to be the largest that we can fit in EDRAM after 720p color/depth textures.		
#define GLOW_360_RT_WIDTH ( MIN( 1120, pSetup->width ) )
#define GLOW_360_RT_HEIGHT ( MIN( 624, pSetup->height ) )

void CGlowObjectManager::RenderGlowModels( const CViewSetup *pSetup, int nSplitScreenSlot, CMatRenderContextPtr &pRenderContext )
{
	//==========================================================================================//
	// This renders solid pixels with the correct coloring for each object that needs the glow.	//
	// After this function returns, this image will then be blurred and added into the frame	//
	// buffer with the objects stenciled out.													//
	//==========================================================================================//
	pRenderContext->PushRenderTargetAndViewport();

	// Save modulation color and blend
	Vector vOrigColor;
	render->GetColorModulation( vOrigColor.Base() );
	float flOrigBlend = render->GetBlend();

	ITexture *pRtFullFrame = materials->FindTexture( FULL_FRAME_TEXTURE, TEXTURE_GROUP_RENDER_TARGET );

	s_bGlowColorOnSmallFB = false;
	int nGlowRtWidth = pSetup->width;
	int nGlowRtHeight = pSetup->height;
	if ( IsX360() )
	{
		ITexture *pRtGlowTexture360 = materials->FindTexture( "_rt_Glows360", TEXTURE_GROUP_RENDER_TARGET );
		nGlowRtWidth = GLOW_360_RT_WIDTH;
		nGlowRtHeight = GLOW_360_RT_HEIGHT;
		SetRenderTargetAndViewPort( pRtGlowTexture360, nGlowRtWidth, nGlowRtHeight );
	}
	else if ( glow_outline_half_res.GetBool() )
	{
		// Draw glow colors into the dedicated small FB (not a half-viewport on
		// _rt_FullFrameFB). Half-viewporting FullFrameFB clears/draws over the
		// live scene and shows up as a solid-color "window" in the top-left
		// quarter of the screen (very visible at 1440p).
		ITexture *pRtSmall = materials->FindTexture( "_rt_SmallFB0", TEXTURE_GROUP_RENDER_TARGET );
		nGlowRtWidth = MAX( 1, pSetup->width / 4 );
		nGlowRtHeight = MAX( 1, pSetup->height / 4 );
		SetRenderTargetAndViewPort( pRtSmall, nGlowRtWidth, nGlowRtHeight );
		s_bGlowColorOnSmallFB = true;
	}
	else
	{
		SetRenderTargetAndViewPort( pRtFullFrame, nGlowRtWidth, nGlowRtHeight );
	}
	
	pRenderContext->ClearColor3ub( 0, 0, 0 );
	pRenderContext->ClearBuffers( true, false, false );

	// Set override material for glow color
	IMaterial *pMatGlowColor = NULL;

	pMatGlowColor = materials->FindMaterial( "dev/glow_color", TEXTURE_GROUP_OTHER, true );
	g_pStudioRender->ForcedMaterialOverride( pMatGlowColor );
	
	ShaderStencilState_t stencilState;
	stencilState.m_bEnable = false;
	stencilState.m_nReferenceValue = 0;
	stencilState.m_nTestMask = 0xFF;
	stencilState.m_CompareFunc = SHADER_STENCILFUNC_ALWAYS;
	stencilState.m_PassOp = SHADER_STENCILOP_KEEP;
	stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
	stencilState.m_ZFailOp = SHADER_STENCILOP_KEEP;

	pRenderContext->SetStencilState( stencilState );
	//==================//
	// Draw the objects //
	//==================//
	const int nMaxDraw = glow_outline_max_draw.GetInt();
	int nDrawn = 0;
	for ( int i = 0; i < m_GlowObjectDefinitions.Count(); ++ i )
	{
		if ( m_GlowObjectDefinitions[i].IsUnused() || !m_GlowObjectDefinitions[i].ShouldDraw( nSplitScreenSlot ) )
			continue;

		if ( nMaxDraw > 0 && nDrawn >= nMaxDraw )
			break;
		++nDrawn;

		render->SetBlend( m_GlowObjectDefinitions[i].m_flGlowAlpha );
		Vector vGlowColor = m_GlowObjectDefinitions[i].m_vGlowColor * m_GlowObjectDefinitions[i].m_flGlowAlpha;
		render->SetColorModulation( &vGlowColor[0] ); // This only sets rgb, not alpha

		m_GlowObjectDefinitions[i].DrawModel();
	}	

	g_pStudioRender->ForcedMaterialOverride( NULL );
	render->SetColorModulation( vOrigColor.Base() );
	render->SetBlend( flOrigBlend );
	
	ShaderStencilState_t stencilStateDisable;
	stencilStateDisable.m_bEnable = false;
	pRenderContext->SetStencilState( stencilStateDisable );

	if ( IsX360() )
	{
		Rect_t rect;
		rect.x = rect.y = 0;
		rect.width = GLOW_360_RT_WIDTH;
		rect.height = GLOW_360_RT_HEIGHT;

		pRenderContext->CopyRenderTargetToTextureEx( pRtFullFrame, 0, &rect, &rect );
	}

	pRenderContext->PopRenderTargetAndViewport();
}

void CGlowObjectManager::ApplyEntityGlowEffects( const CViewSetup *pSetup, int nSplitScreenSlot, CMatRenderContextPtr &pRenderContext, float flBloomScale, int x, int y, int w, int h )
{
	static bool s_bFirstPass = true;

	const int nMaxDraw = glow_outline_max_draw.GetInt();
	int iNumGlowObjects = 0;
	for ( int i = 0; i < m_GlowObjectDefinitions.Count(); ++i )
	{
		if ( m_GlowObjectDefinitions[i].IsUnused() || !m_GlowObjectDefinitions[i].ShouldDraw( nSplitScreenSlot ) )
			continue;
		++iNumGlowObjects;
		if ( nMaxDraw > 0 && iNumGlowObjects >= nMaxDraw )
			break;
	}
	if ( iNumGlowObjects <= 0 )
		return;

	// Choose style. Wireframe skips the solid color RT + gaussian blur (~half the work).
	int nStyle = glow_outline_style.GetInt();
	if ( nStyle == 2 )
	{
		nStyle = ( iNumGlowObjects >= glow_outline_auto_threshold.GetInt() ) ? 1 : 0;
	}
	s_bGlowDrawWireframe = ( nStyle == 1 );

	IMaterial *pMatGlowColor = materials->FindMaterial( "dev/glow_color", TEXTURE_GROUP_OTHER, true );

	if ( s_bGlowDrawWireframe )
	{
		//===========================================================================//
		// Cheap path: one colored wireframe draw per glow object. Depth-tested so    //
		// outlines don't punch through buildings (through-wall markers stay in       //
		// unitglow.py sprite/icons). No duplicate solid pass, no blur.               //
		//===========================================================================//
		Vector vOrigColor;
		render->GetColorModulation( vOrigColor.Base() );
		float flOrigBlend = render->GetBlend();

		g_pStudioRender->ForcedMaterialOverride( pMatGlowColor );
		pRenderContext->OverrideDepthEnable( true, false );

		ShaderStencilState_t stencilOff;
		stencilOff.m_bEnable = false;
		pRenderContext->SetStencilState( stencilOff );

		int nDrawn = 0;
		for ( int i = 0; i < m_GlowObjectDefinitions.Count(); ++i )
		{
			if ( m_GlowObjectDefinitions[i].IsUnused() || !m_GlowObjectDefinitions[i].ShouldDraw( nSplitScreenSlot ) )
				continue;
			if ( nMaxDraw > 0 && nDrawn >= nMaxDraw )
				break;
			++nDrawn;

			render->SetBlend( m_GlowObjectDefinitions[i].m_flGlowAlpha );
			Vector vGlowColor = m_GlowObjectDefinitions[i].m_vGlowColor * m_GlowObjectDefinitions[i].m_flGlowAlpha;
			render->SetColorModulation( &vGlowColor[0] );
			m_GlowObjectDefinitions[i].DrawModel();
		}

		g_pStudioRender->ForcedMaterialOverride( NULL );
		pRenderContext->OverrideDepthEnable( false, false );
		render->SetColorModulation( vOrigColor.Base() );
		render->SetBlend( flOrigBlend );
		s_bGlowDrawWireframe = false;
		return;
	}

	//=======================================================//
	// Classic bloom path: stencil silhouette + solid color + //
	// downsample/blur composite.                             //
	//=======================================================//

	// Set override shader to the same simple shader we use to render the glow models
	g_pStudioRender->ForcedMaterialOverride( pMatGlowColor );

	ShaderStencilState_t stencilStateDisable;
	stencilStateDisable.m_bEnable = false;
	float flSavedBlend = render->GetBlend();

	// Set alpha to 0 so we don't touch any color pixels
	render->SetBlend( 0.0f );
	pRenderContext->OverrideDepthEnable( true, false );

	RenderableInstance_t instance;
	instance.m_nAlpha = 255;

	iNumGlowObjects = 0;

	for ( int i = 0; i < m_GlowObjectDefinitions.Count(); ++ i )
	{
		if ( m_GlowObjectDefinitions[i].IsUnused() || !m_GlowObjectDefinitions[i].ShouldDraw( nSplitScreenSlot ) )
			continue;

		if ( nMaxDraw > 0 && iNumGlowObjects >= nMaxDraw )
			break;

		// Full bloom rendered objects should not be stenciled out here
		if ( m_GlowObjectDefinitions[i].m_bFullBloomRender )
		{
			++ iNumGlowObjects;
			continue;
		}

		if ( m_GlowObjectDefinitions[i].m_bRenderWhenOccluded || m_GlowObjectDefinitions[i].m_bRenderWhenUnoccluded )
		{
			if ( m_GlowObjectDefinitions[i].m_bRenderWhenOccluded && m_GlowObjectDefinitions[i].m_bRenderWhenUnoccluded )
			{
				ShaderStencilState_t stencilState;
				stencilState.m_bEnable = true;
				stencilState.m_nReferenceValue = 1;
				stencilState.m_CompareFunc = SHADER_STENCILFUNC_ALWAYS;
				stencilState.m_PassOp = SHADER_STENCILOP_SET_TO_REFERENCE;
				stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
				stencilState.m_ZFailOp = SHADER_STENCILOP_SET_TO_REFERENCE;

				pRenderContext->SetStencilState( stencilState );

				m_GlowObjectDefinitions[i].DrawModel();
			}
			else if ( m_GlowObjectDefinitions[i].m_bRenderWhenOccluded )
			{
				ShaderStencilState_t stencilState;
				stencilState.m_bEnable = true;
				stencilState.m_nReferenceValue = 1;
				stencilState.m_CompareFunc = SHADER_STENCILFUNC_ALWAYS;
				stencilState.m_PassOp = SHADER_STENCILOP_KEEP;
				stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
				stencilState.m_ZFailOp = SHADER_STENCILOP_SET_TO_REFERENCE;

				pRenderContext->SetStencilState( stencilState );

				m_GlowObjectDefinitions[i].DrawModel();
			}
			else if ( m_GlowObjectDefinitions[i].m_bRenderWhenUnoccluded )
			{
				ShaderStencilState_t stencilState;
				stencilState.m_bEnable = true;
				stencilState.m_nReferenceValue = 2;
				stencilState.m_nTestMask = 0x1;
				stencilState.m_nWriteMask = 0x3;
				stencilState.m_CompareFunc = SHADER_STENCILFUNC_EQUAL;
				stencilState.m_PassOp = SHADER_STENCILOP_INCREMENT_CLAMP;
				stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
				stencilState.m_ZFailOp = SHADER_STENCILOP_SET_TO_REFERENCE;

				pRenderContext->SetStencilState( stencilState );

				m_GlowObjectDefinitions[i].DrawModel();
			}
		}

		iNumGlowObjects++;
	}

	// Need to do a 2nd pass to warm stencil for objects which are rendered only when occluded
	for ( int i = 0; i < m_GlowObjectDefinitions.Count(); ++ i )
	{
		if ( m_GlowObjectDefinitions[i].IsUnused() || !m_GlowObjectDefinitions[i].ShouldDraw( nSplitScreenSlot ) )
			continue;

		// Full bloom rendered objects should not be stenciled out here
		if ( m_GlowObjectDefinitions[i].m_bFullBloomRender )
			continue;

		if ( m_GlowObjectDefinitions[i].m_bRenderWhenOccluded && !m_GlowObjectDefinitions[i].m_bRenderWhenUnoccluded )
		{
			ShaderStencilState_t stencilState;
			stencilState.m_bEnable = true;
			stencilState.m_nReferenceValue = 2;
			stencilState.m_CompareFunc = SHADER_STENCILFUNC_ALWAYS;
			stencilState.m_PassOp = SHADER_STENCILOP_SET_TO_REFERENCE;
			stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
			stencilState.m_ZFailOp = SHADER_STENCILOP_KEEP;
			pRenderContext->SetStencilState( stencilState );

			m_GlowObjectDefinitions[i].DrawModel();
		}
	}

	pRenderContext->OverrideDepthEnable( false, false );
	render->SetBlend( flSavedBlend );
	pRenderContext->SetStencilState( stencilStateDisable );
	g_pStudioRender->ForcedMaterialOverride( NULL );

	// If there aren't any objects to glow, don't do all this other stuff
	// this fixes a bug where if there are glow objects in the list, but none of them are glowing,
	// the whole screen blooms.
	if ( iNumGlowObjects <= 0 )
		return;

	//=============================================
	// Render the glow colors to _rt_FullFrameFB 
	//=============================================
	{
		PIXEvent pixEvent( pRenderContext, "RenderGlowModels" );
		RenderGlowModels( pSetup, nSplitScreenSlot, pRenderContext );
	}
	
	//===================================
	// Setup state for downsample/bloom
	//===================================

#if defined( _X360 )
	pRenderContext->PushVertexShaderGPRAllocation( 16 ); // Max out pixel shader threads
#endif

	pRenderContext->PushRenderTargetAndViewport();

	// Get viewport
	int nSrcWidth = pSetup->width;
	int nSrcHeight = pSetup->height;
	int nViewportX, nViewportY, nViewportWidth, nViewportHeight;
	pRenderContext->GetViewport( nViewportX, nViewportY, nViewportWidth, nViewportHeight );

	// Get material and texture pointers
	IMaterial *pMatDownsample = materials->FindMaterial( "dev/glow_downsample", TEXTURE_GROUP_OTHER, true);
	IMaterial *pMatBlurX = materials->FindMaterial( "dev/glow_blur_x", TEXTURE_GROUP_OTHER, true );
	IMaterial *pMatBlurY = materials->FindMaterial( "dev/glow_blur_y", TEXTURE_GROUP_OTHER, true );

	ITexture *pRtFullFrame = materials->FindTexture( FULL_FRAME_TEXTURE, TEXTURE_GROUP_RENDER_TARGET );
	ITexture *pRtQuarterSize0 = materials->FindTexture( "_rt_SmallFB0", TEXTURE_GROUP_RENDER_TARGET );
	ITexture *pRtQuarterSize1 = materials->FindTexture( "_rt_SmallFB1", TEXTURE_GROUP_RENDER_TARGET );

	//============================================
	// Downsample _rt_FullFrameFB to _rt_SmallFB0
	// (skipped when glow colors were already drawn into SmallFB0)
	//============================================

	if ( !s_bGlowColorOnSmallFB )
	{
		// First clear the full target to black if we're not going to touch every pixel
		if ( ( pRtQuarterSize0->GetActualWidth() != ( pSetup->width / 4 ) ) || ( pRtQuarterSize0->GetActualHeight() != ( pSetup->height / 4 ) ) )
		{
			SetRenderTargetAndViewPort( pRtQuarterSize0, pRtQuarterSize0->GetActualWidth(), pRtQuarterSize0->GetActualHeight() );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false, false );
		}

		// Set the viewport
		SetRenderTargetAndViewPort( pRtQuarterSize0, pSetup->width / 4, pSetup->height / 4 );

		IMaterialVar *pbloomexpvar = pMatDownsample->FindVar( "$bloomexp", null );
		if ( pbloomexpvar != NULL )
		{
			pbloomexpvar->SetFloatValue( 2.5f );
		}

		IMaterialVar *pbloomsaturationvar = pMatDownsample->FindVar( "$bloomsaturation", null );
		if ( pbloomsaturationvar != NULL )
		{
			pbloomsaturationvar->SetFloatValue( 1.0f );
		}

		// note the -2's below. Thats because we are downsampling on each axis and the shader
		// accesses pixels on both sides of the source coord
		int nFullFbWidth = nSrcWidth;
		int nFullFbHeight = nSrcHeight;
		if ( IsX360() )
		{
			nFullFbWidth = GLOW_360_RT_WIDTH;
			nFullFbHeight = GLOW_360_RT_HEIGHT;
		}
		pRenderContext->DrawScreenSpaceRectangle( pMatDownsample, 0, 0, nSrcWidth/4, nSrcHeight/4,
			0, 0, nFullFbWidth - 4, nFullFbHeight - 4,
			pRtFullFrame->GetActualWidth(), pRtFullFrame->GetActualHeight() );

		if ( IsX360() )
		{
			// Need to reset viewport to full size so we can also copy the cleared black pixels around the border
			SetRenderTargetAndViewPort( pRtQuarterSize0, pRtQuarterSize0->GetActualWidth(), pRtQuarterSize0->GetActualHeight() );
			pRenderContext->CopyRenderTargetToTextureEx( pRtQuarterSize0, 0, NULL, NULL );
		}
	}
	s_bGlowColorOnSmallFB = false;

	//============================//
	// Guassian blur x rt0 to rt1 //
	//============================//

	// First clear the full target to black if we're not going to touch every pixel
	if ( s_bFirstPass || ( pRtQuarterSize1->GetActualWidth() != ( pSetup->width / 4 ) ) || ( pRtQuarterSize1->GetActualHeight() != ( pSetup->height / 4 ) ) )
	{
		// On the first render, this viewport may require clearing
		s_bFirstPass = false;
		SetRenderTargetAndViewPort( pRtQuarterSize1, pRtQuarterSize1->GetActualWidth(), pRtQuarterSize1->GetActualHeight() );
		pRenderContext->ClearColor3ub( 0, 0, 0 );
		pRenderContext->ClearBuffers( true, false, false );
	}

	// Set the viewport
	SetRenderTargetAndViewPort( pRtQuarterSize1, pSetup->width / 4, pSetup->height / 4  );

	pRenderContext->DrawScreenSpaceRectangle( pMatBlurX, 0, 0, nSrcWidth/4, nSrcHeight/4,
		0, 0, nSrcWidth/4-1, nSrcHeight/4-1,
		pRtQuarterSize0->GetActualWidth(), pRtQuarterSize0->GetActualHeight() );

	if ( IsX360() )
	{
		pRenderContext->CopyRenderTargetToTextureEx( pRtQuarterSize1, 0, NULL, NULL );
	}

	//============================//
	// Gaussian blur y rt1 to rt0 //
	//============================//
	SetRenderTargetAndViewPort( pRtQuarterSize0, pSetup->width / 4, pSetup->height / 4 );
	IMaterialVar *pBloomAmountVar = pMatBlurY->FindVar( "$bloomamount", NULL );
	pBloomAmountVar->SetFloatValue( flBloomScale );
	pRenderContext->DrawScreenSpaceRectangle( pMatBlurY, 0, 0, nSrcWidth / 4, nSrcHeight / 4,
		0, 0, nSrcWidth / 4 - 1, nSrcHeight / 4 - 1,
		pRtQuarterSize1->GetActualWidth(), pRtQuarterSize1->GetActualHeight() );

	if ( IsX360() )
	{
		pRenderContext->CopyRenderTargetToTextureEx( pRtQuarterSize1, 0, NULL, NULL ); // copy to rt1 instead of rt0 because rt1 has linear reads enabled and works more easily with screenspace_general to fix 360 bloom issues
	}

	// Pop RT
	pRenderContext->PopRenderTargetAndViewport();

	{
		//=======================================================================================================//
		// At this point, pRtQuarterSize0 is filled with the fully colored glow around everything as solid glowy //
		// blobs. Now we need to stencil out the original objects by only writing pixels that have no            //
		// stencil bits set in the range we care about.                                                          //
		//=======================================================================================================//
		IMaterial *pMatHaloAddToScreen = materials->FindMaterial( "dev/halo_add_to_screen", TEXTURE_GROUP_OTHER, true );

		// Do not fade the glows out at all (weight = 1.0)
		IMaterialVar *pDimVar = pMatHaloAddToScreen->FindVar( "$C0_X", NULL );
		pDimVar->SetFloatValue( glow_outline_effect_dim.GetFloat() );
		IMaterialVar *pLumVar = pMatHaloAddToScreen->FindVar( "$C1_X", NULL );
		pLumVar->SetFloatValue( glow_outline_effect_luminance.GetFloat() );

		// Set stencil state
		ShaderStencilState_t stencilState;
		stencilState.m_bEnable = true;
		stencilState.m_nWriteMask = 0x0; // We're not changing stencil
		stencilState.m_nTestMask = 0xFF;
		stencilState.m_nReferenceValue = 0x0;
		stencilState.m_CompareFunc = SHADER_STENCILFUNC_EQUAL;
		stencilState.m_PassOp = SHADER_STENCILOP_KEEP;
		stencilState.m_FailOp = SHADER_STENCILOP_KEEP;
		stencilState.m_ZFailOp = SHADER_STENCILOP_KEEP;
		pRenderContext->SetStencilState( stencilState );

		// Draw quad
		pRenderContext->DrawScreenSpaceRectangle( pMatHaloAddToScreen, 0, 0, nViewportWidth, nViewportHeight,
			0.0f, -0.5f, nSrcWidth / 4 - 1, nSrcHeight / 4 - 1,
			pRtQuarterSize1->GetActualWidth(),
			pRtQuarterSize1->GetActualHeight() );

		// Disable stencil
		pRenderContext->SetStencilState( stencilStateDisable );
	}

#if defined( _X360 )
	pRenderContext->PopVertexShaderGPRAllocation();
#endif
}

void CGlowObjectManager::GlowObjectDefinition_t::DrawModel()
{
	if ( m_hEntity.Get() )
	{
		RenderableInstance_t instance;
		instance.m_nAlpha = (uint8)( m_flGlowAlpha * 255.0f );

		int nFlags = STUDIO_RENDER | STUDIO_SKIP_FLEXES | STUDIO_DONOTMODIFYSTENCILSTATE | STUDIO_NOLIGHTING_OR_CUBEMAP | STUDIO_SKIP_DECALS;
		if ( s_bGlowDrawWireframe )
		{
			nFlags |= STUDIO_WIREFRAME;
		}

		m_hEntity->DrawModel( nFlags, instance );

		C_BaseEntity *pAttachment = m_hEntity->FirstMoveChild();

		while ( pAttachment != NULL )
		{
			if ( !g_GlowObjectManager.HasGlowEffect( pAttachment ) && pAttachment->ShouldDraw() )
			{
				pAttachment->DrawModel( nFlags, instance );
			}
			pAttachment = pAttachment->NextMovePeer();
		}
	}
}