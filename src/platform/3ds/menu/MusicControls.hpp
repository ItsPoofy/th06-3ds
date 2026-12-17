#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
// Music Room playback controls on the lower screen.
namespace CtrMusicControls
{
enum class Action
{
    None,
    Previous,
    PlayPause,
    Next,
    Seek
};
// Captures the times and button state for the native lower-screen pass.
void Draw();
void DrawNative(C3D_RenderTarget *bottom);
// Maps a lower-screen tap to a control and highlights it briefly. For Seek,
// fraction receives the tapped position along the scrubber (0 to 1).
Action Hit(int x, int y, float &fraction);
}
