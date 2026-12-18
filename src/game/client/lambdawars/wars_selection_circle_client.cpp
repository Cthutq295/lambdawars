//====== Lambda AI Works ======================================================//
//
// Renders batched unit selection circles using a 2x2 texture atlas (1 quad per
// ring) instead of procedural multi-segment ring geometry.
//
//=============================================================================//
#include "cbase.h"
#include "wars_selection_circle_client.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialsystem.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void GetAtlasCellUV( float flRadius, float &u0, float &v0, float &u1, float &v1 )
{
	// 4x2 atlas (1024x512) with 5 power-of-two radius tiers: 16, 32, 64, 128, 256
	const float epsU = 0.5f / 1024.0f;
	const float epsV = 0.5f / 512.0f;
	int col, row;
	if ( flRadius <= 22.0f )
	{
		col = 0; row = 0; // 16
	}
	else if ( flRadius <= 45.0f )
	{
		col = 1; row = 0; // 32
	}
	else if ( flRadius <= 90.0f )
	{
		col = 2; row = 0; // 64
	}
	else if ( flRadius <= 180.0f )
	{
		col = 3; row = 0; // 128
	}
	else
	{
		col = 0; row = 1; // 256
	}

	u0 = col * 0.25f + epsU;
	u1 = ( col + 1 ) * 0.25f - epsU;
	v0 = row * 0.5f + epsV;
	v1 = ( row + 1 ) * 0.5f - epsV;
}

static void EmitAtlasCircleQuad( CMeshBuilder &mb, const Vector &origin, float flRadius, unsigned char cr, unsigned char cg, unsigned char cb, unsigned char ca )
{
	float u0, v0, u1, v1;
	GetAtlasCellUV( flRadius, u0, v0, u1, v1 );

	// Outer ring in the atlas sits at 0.94 of the cell half-width
	const float half = flRadius / 0.94f;
	const float x0 = origin.x - half;
	const float x1 = origin.x + half;
	const float y0 = origin.y - half;
	const float y1 = origin.y + half;
	const float z  = origin.z;

	mb.Position3f( x0, y0, z ); mb.TexCoord2f( 0, u0, v0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( x1, y0, z ); mb.TexCoord2f( 0, u1, v0 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( x1, y1, z ); mb.TexCoord2f( 0, u1, v1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
	mb.Position3f( x0, y1, z ); mb.TexCoord2f( 0, u0, v1 ); mb.Color4ub( cr, cg, cb, ca ); mb.AdvanceVertex();
}

void WarsSelectionCircle_RenderAtlas( IMatRenderContext *pRenderContext, const SelectionCircleItem_t *pItems, int nCount )
{
	if ( !pRenderContext || !pItems || nCount <= 0 )
		return;

	IMaterial *pMat = materials->FindMaterial( "decals/selection_circle_atlas", TEXTURE_GROUP_CLIENT_EFFECTS, true );
	if ( !pMat || pMat->IsErrorMaterial() )
		return;

	pRenderContext->Bind( pMat );
	IMesh *pMesh = pRenderContext->GetDynamicMesh( true );
	if ( !pMesh )
		return;

	const float flPulseT = fmodf( gpGlobals->curtime * 0.65f, 1.0f );
	const float flPulseScale = 0.92f * ( 1.0f - flPulseT );
	const float flPulseAlphaCurve = clamp( ( flPulseT * sinf( flPulseT * M_PI ) ) / 0.58f, 0.0f, 1.0f );
	const unsigned char nPulseAlpha = (unsigned char)( 180.0f * flPulseAlphaCurve );
	const bool bDrawPulse = ( flPulseScale > 0.05f && nPulseAlpha > 4 );
	const int nQuadsPerUnit = bDrawPulse ? 2 : 1;
	const int nMaxUnitsPerBatch = 1024;

	int i = 0;
	while ( i < nCount )
	{
		const int nBatchUnits = MIN( nMaxUnitsPerBatch, nCount - i );
		CMeshBuilder meshBuilder;
		meshBuilder.Begin( pMesh, MATERIAL_QUADS, nBatchUnits * nQuadsPerUnit );

		for ( int k = 0; k < nBatchUnits; ++k, ++i )
		{
			const SelectionCircleItem_t &item = pItems[i];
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

			Vector col = pEnt->GetTeamColor( false );
			const unsigned char cr = (unsigned char)clamp( (int)( col.x * 255.0f ), 0, 255 );
			const unsigned char cg = (unsigned char)clamp( (int)( col.y * 255.0f ), 0, 255 );
			const unsigned char cb = (unsigned char)clamp( (int)( col.z * 255.0f ), 0, 255 );

			EmitAtlasCircleQuad( meshBuilder, origin, r, cr, cg, cb, 230 );
			if ( bDrawPulse )
				EmitAtlasCircleQuad( meshBuilder, origin, r * flPulseScale, cr, cg, cb, nPulseAlpha );
		}

		meshBuilder.End();
		pMesh->Draw();
	}
}
