#pragma once
#include "../../../../assets/record_headings.hpp"
namespace CtrRecordHeadings
{
using Id = CtrRecordHeadingAssets::Id;
bool Prepare();
// Positions and measurements are screen pixels. Cell includes padding; text measurements cover ink.
void Draw(Id id, float x, float y, unsigned color = 0xffffffff, float maxWidth = 320, bool centered = false);
float TextWidth(Id id);
float TextHeight(Id id);
float CellWidth(Id id);
float TextAdvance(Id id);
void DrawCaption(Id id, float x, float y, bool active, float opacity);
void DrawCaptionAtInk(Id id, float x, float y, bool active, float opacity);
void DrawText(Id id, float x, float y, unsigned color = 0xffffffff, bool centered = false);
void Release();
} // namespace CtrRecordHeadings
