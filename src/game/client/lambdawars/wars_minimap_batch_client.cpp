//====== Lambda AI Works ======================================================//
//
// Batched minimap entity drawing. Precomputes the panel transform once per
// frame, iterates entity objects in a single pass, and submits outlines and
// color-grouped unit markers via ISurface::DrawFilledRectArray.
//
//=============================================================================//

#include "cbase.h"
#include "wars_minimap_batch_client.h"
#include <vgui/ISurface.h>
#include "unit_base_shared.h"
#include "hud_macros.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

struct MinimapColorBucket_t
{
	unsigned int m_nColorKey;
	Color m_Color;
	CUtlVector<IntRect> m_Rects;
};

struct MinimapIconDraw_t
{
	CHudTexture *m_pIcon;
	int m_nX;
	int m_nY;
	int m_nW;
	int m_nH;
	bool m_bExplicitSize;
	Color m_Color;
};

static inline unsigned int PackColorKey( const Color &c )
{
	return (unsigned int)c.r()
		| ( (unsigned int)c.g() << 8 )
		| ( (unsigned int)c.b() << 16 )
		| ( (unsigned int)c.a() << 24 );
}

static CUtlVector<IntRect> s_OutlineRects;
static CUtlVector<MinimapColorBucket_t> s_ColorBuckets;
static CUtlVector<MinimapIconDraw_t> s_IconDraws;

static void AddRectToColorBucket( const Color &color, const IntRect &rect )
{
	const unsigned int nKey = PackColorKey( color );
	for ( int i = 0; i < s_ColorBuckets.Count(); ++i )
	{
		if ( s_ColorBuckets[i].m_nColorKey == nKey )
		{
			s_ColorBuckets[i].m_Rects.AddToTail( rect );
			return;
		}
	}

	const int nIdx = s_ColorBuckets.AddToTail();
	s_ColorBuckets[nIdx].m_nColorKey = nKey;
	s_ColorBuckets[nIdx].m_Color = color;
	s_ColorBuckets[nIdx].m_Rects.RemoveAll();
	s_ColorBuckets[nIdx].m_Rects.AddToTail( rect );
}

void WarsMinimap_DrawEntityObjects(
	CBaseMinimap *pMinimap,
	CUtlVector<EntityObject> &entityObjects,
	int nOutlineAlpha,
	int nFlashScale,
	bool bDebug )
{
	if ( !pMinimap )
		return;

	int nCount = entityObjects.Count();
	if ( nCount <= 0 )
		return;

	int nWidth = 0, nHeight = 0;
	pMinimap->GetSize( nWidth, nHeight );

	const float flViewAngle = pMinimap->GetViewAngle();
	Vector basisX, basisY;
	VectorYawRotate( Vector( 1.0f, 0.0f, 0.0f ), flViewAngle, basisX );
	VectorYawRotate( Vector( 0.0f, 1.0f, 0.0f ), flViewAngle, basisY );

	const float flScale = ( pMinimap->zoom * pMinimap->fullzoom ) / (float)CBaseMinimap::OVERVIEW_MAP_SIZE;
	const float flPanelScale = (float)nHeight * flScale;
	const float m00 = basisX.x * flPanelScale;
	const float m01 = basisY.x * flPanelScale;
	const float m10 = basisX.y * flPanelScale;
	const float m11 = basisY.y * flPanelScale;

	const float flHalfW = nWidth * 0.5f;
	const float flHalfH = nHeight * 0.5f;
	const float flMapOrigX = pMinimap->maporigin.x;
	const float flMapOrigY = pMinimap->maporigin.y;
	const float flInvMapScale = ( pMinimap->mapscale != 0.0f ) ? ( 1.0f / pMinimap->mapscale ) : 0.0f;
	const float flCenterX = pMinimap->mapcenter.x;
	const float flCenterY = pMinimap->mapcenter.y;

	const float flCurTime = gpGlobals->curtime;
	const bool bFlashCycle = sin( flCurTime * nFlashScale ) > 0.0;

	s_OutlineRects.RemoveAll();
	s_IconDraws.RemoveAll();
	for ( int b = 0; b < s_ColorBuckets.Count(); ++b )
	{
		s_ColorBuckets[b].m_Rects.RemoveAll();
	}

	for ( int i = nCount - 1; i >= 0; --i )
	{
		EntityObject &eo = entityObjects.Element( i );
		CBaseEntity *pEnt = eo.m_hEntity.Get();
		if ( !pEnt )
		{
			entityObjects.Remove( i );
			continue;
		}

		if ( eo.m_bTestShowInFOW && !pEnt->FOWShouldShow() )
			continue;

		const Vector &vOrigin = pEnt->GetAbsOrigin();
		const float flOffsetX = ( vOrigin.x - flMapOrigX ) * flInvMapScale - flCenterX;
		const float flOffsetY = ( vOrigin.y - flMapOrigY ) * -flInvMapScale - flCenterY;
		const float flPanelX = flHalfW + ( flOffsetX * m00 + flOffsetY * m01 );
		const float flPanelY = flHalfH + ( flOffsetX * m10 + flOffsetY * m11 );

		bool bFlash = false;
		if ( eo.m_bFlashOnAttacked && pEnt->MyUnitPointer() )
		{
			const float flLastTakeDamageTime = pEnt->MyUnitPointer()->GetLastTakeDamageTime();
			bFlash = bFlashCycle && flLastTakeDamageTime > 0.0f && ( flCurTime - flLastTakeDamageTime < 3.0f );
		}
		else if ( eo.m_fFlashTimeOut > 0.0f )
		{
			bFlash = bFlashCycle && eo.m_fFlashTimeOut > flCurTime;
		}

		Color color;
		if ( bFlash )
		{
			color.SetColor( 255, 255, 255, nOutlineAlpha );
		}
		else
		{
			const Vector &vTeamColor = pEnt->GetTeamColor();
			color.SetColor( (int)( vTeamColor.x * 255.0f ), (int)( vTeamColor.y * 255.0f ), (int)( vTeamColor.z * 255.0f ), 255 );
		}

		if ( eo.m_pIcon )
		{
			MinimapIconDraw_t &iconDraw = s_IconDraws[ s_IconDraws.AddToTail() ];
			iconDraw.m_pIcon = eo.m_pIcon;
			iconDraw.m_Color = color;
			if ( eo.m_iHalfWide == 0 )
			{
				iconDraw.m_nX = (int)( flPanelX - (int)( eo.m_pIcon->Width() * 0.5f ) );
				iconDraw.m_nY = (int)( flPanelY - (int)( eo.m_pIcon->Height() * 0.5f ) );
				iconDraw.m_nW = 0;
				iconDraw.m_nH = 0;
				iconDraw.m_bExplicitSize = false;
			}
			else
			{
				iconDraw.m_nX = (int)( flPanelX - eo.m_iHalfWide );
				iconDraw.m_nY = (int)( flPanelY - eo.m_iHalfTall );
				iconDraw.m_nW = eo.m_iHalfWide * 2;
				iconDraw.m_nH = eo.m_iHalfTall * 2;
				iconDraw.m_bExplicitSize = true;
			}
		}
		else
		{
			IntRect outlineRect;
			outlineRect.x0 = (int)( flPanelX - eo.m_iHalfWide - 1 );
			outlineRect.y0 = (int)( flPanelY - eo.m_iHalfTall - 1 );
			outlineRect.x1 = (int)( flPanelX + eo.m_iHalfWide + 1 );
			outlineRect.y1 = (int)( flPanelY + eo.m_iHalfTall + 1 );
			s_OutlineRects.AddToTail( outlineRect );

			IntRect fillRect;
			fillRect.x0 = (int)( flPanelX - eo.m_iHalfWide );
			fillRect.y0 = (int)( flPanelY - eo.m_iHalfTall );
			fillRect.x1 = (int)( flPanelX + eo.m_iHalfWide );
			fillRect.y1 = (int)( flPanelY + eo.m_iHalfTall );
			AddRectToColorBucket( color, fillRect );
		}
	}

	if ( s_OutlineRects.Count() > 0 )
	{
		surface()->DrawSetColor( 50, 50, 50, nOutlineAlpha );
		surface()->DrawFilledRectArray( s_OutlineRects.Base(), s_OutlineRects.Count() );
	}

	for ( int b = 0; b < s_ColorBuckets.Count(); ++b )
	{
		MinimapColorBucket_t &bucket = s_ColorBuckets[b];
		if ( bucket.m_Rects.Count() <= 0 )
			continue;

		surface()->DrawSetColor( bucket.m_Color );
		surface()->DrawFilledRectArray( bucket.m_Rects.Base(), bucket.m_Rects.Count() );
	}

	for ( int k = 0; k < s_IconDraws.Count(); ++k )
	{
		const MinimapIconDraw_t &iconDraw = s_IconDraws[k];
		if ( iconDraw.m_bExplicitSize )
			iconDraw.m_pIcon->DrawSelf( iconDraw.m_nX, iconDraw.m_nY, iconDraw.m_nW, iconDraw.m_nH, iconDraw.m_Color );
		else
			iconDraw.m_pIcon->DrawSelf( iconDraw.m_nX, iconDraw.m_nY, iconDraw.m_Color );
	}

	if ( bDebug )
	{
		int nIcons = 0;
		int nPixelUnits = 0;
		int nDoubles = 0;
		const int nCurCount = entityObjects.Count();
		for ( int i = nCurCount - 1; i >= 0; --i )
		{
			const EntityObject &eo = entityObjects.Element( i );
			if ( eo.m_pIcon )
				nIcons += 1;
			else
				nPixelUnits += 1;

			for ( int j = nCurCount - 1; j >= 0; --j )
			{
				if ( j == i )
					continue;
				if ( eo.m_hEntity == entityObjects.Element( j ).m_hEntity )
					nDoubles += 1;
			}
		}

		engine->Con_NPrintf( 1, "Icons: %d", nIcons );
		engine->Con_NPrintf( 2, "Pixel Units: %d", nPixelUnits );
		engine->Con_NPrintf( 3, "Doubles: %d", nDoubles );
	}
}
