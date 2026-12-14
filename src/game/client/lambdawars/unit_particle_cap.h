//====== Lambda AI Works ======================================================//
//
// Caps particle systems owned by units.
//
// Selection circles stay. Vortigaunt attack beams are limited so a mass
// attack cannot overflow the rope renderer.
//
//=============================================================================//

#ifndef UNIT_PARTICLE_CAP_H
#define UNIT_PARTICLE_CAP_H
#ifdef _WIN32
#pragma once
#endif

class CNewParticleEffect;

void UnitParticle_Register( CNewParticleEffect *pEffect );
void UnitParticle_Unregister( CNewParticleEffect *pEffect );

#endif
