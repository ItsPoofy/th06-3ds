#pragma once
struct ResultScreen;
namespace CtrRecordsFlow
{
void Reset();
void AdvanceUpdate();
void EndPresentationFrame();
void EnterBoard(ResultScreen &screen);
void UpdateBoard(ResultScreen &screen);
void UpdateSpells(ResultScreen &screen);
bool Draw(ResultScreen &screen);
}
