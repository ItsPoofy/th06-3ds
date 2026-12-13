#pragma once
#include <citro2d.h>
// Side bars beside the half-scale PC frame in the OG screen mode.
namespace CtrOriginalBars
{
// Loads the bar sheet for the active graphic set. Returns false when the asset is missing.
bool Load();
void Shutdown();
// Draws both bars and the stage and difficulty labels on the current top-screen scene.
void Draw(C3D_RenderTarget *top);
}
