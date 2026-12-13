#pragma once
#include <citro2d.h>
struct AnmLoadedSprite;
// The PC frame's tiled border for the OG screen mode. Its front.anm scripts only set a sprite, so
// the border is drawn once into a half-scale texture instead of as 144 sprites each frame.
namespace CtrOriginalFrame
{
bool Initialize();
void Shutdown();
// Marks the cached border stale; call after front.anm is reloaded.
void Invalidate();
// Records the border sprites for this frame: the 32x32 side tile and the 32x16 top and bottom edges.
void Capture(const AnmLoadedSprite *tile, const AnmLoadedSprite *topEdge, const AnmLoadedSprite *bottomEdge);
// Draws the border behind the playfield and UI layers on the current top-screen frame.
void Draw(C3D_RenderTarget *top);
}
