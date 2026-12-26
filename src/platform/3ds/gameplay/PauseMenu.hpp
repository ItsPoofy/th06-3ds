#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
#include "core/inttypes.hpp"
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/ScreenBatch.hpp>
struct StageMenu;
namespace CtrPause
{
void CaptureRun();
void CapturePrePauseInput(u16 previous);
bool RestoreRun();
void RestartRun();
bool PreserveRetryMusic();
bool TakeRetryMusic();
bool RestartPending();
bool FastRetry();
int Update(StageMenu &menu);
void Draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom);
}
