//====== Lambda AI Works ======================================================//
//
// Renders batched unit selection circles using a 2x2 texture atlas (1 quad per
// ring) instead of procedural multi-segment ring geometry.
//
//=============================================================================//
#ifndef WARS_SELECTION_CIRCLE_CLIENT_H
#define WARS_SELECTION_CIRCLE_CLIENT_H

class IMatRenderContext;
class C_BaseEntity;

struct SelectionCircleItem_t
{
	C_BaseEntity *pEnt;
	float flScale;
	bool bProjectToGround;
};

void WarsSelectionCircle_RenderAtlas( IMatRenderContext *pRenderContext, const SelectionCircleItem_t *pItems, int nCount );

#endif // WARS_SELECTION_CIRCLE_CLIENT_H
