//====== Lambda AI Works ======================================================//
//
// Batched minimap entity drawing to avoid per-unit VGUI draw calls and
// redundant coordinate transforms under large armies.
//
//=============================================================================//

#ifndef WARS_MINIMAP_BATCH_CLIENT_H
#define WARS_MINIMAP_BATCH_CLIENT_H
#ifdef _WIN32
#pragma once
#endif

#include "hl2wars_baseminimap.h"

void WarsMinimap_DrawEntityObjects(
	CBaseMinimap *pMinimap,
	CUtlVector<EntityObject> &entityObjects,
	int nOutlineAlpha,
	int nFlashScale,
	bool bDebug );

#endif // WARS_MINIMAP_BATCH_CLIENT_H
