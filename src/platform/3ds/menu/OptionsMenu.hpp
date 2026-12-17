#pragma once
#include <string>
struct MainMenu;
namespace CtrOptions
{
inline constexpr float RowsTop = 38;
inline float RowSpacing(int count)
{
    return count > 7 ? 24.f : 27.f;
}
inline constexpr float CategoriesTop = 48, CategorySpacing = 26;
// Longer pages scroll to keep the cursor among this many rows.
inline constexpr int VisibleRows = 8;
void Open();
int Page();
int RowCount();
// The first shown row of the current page, moved to show the cursor.
int FirstShownRow(int cursor);
int Update(MainMenu &menu);
bool Adjustable(int row);
int PageCount();
int ControlsRow();
const char *Heading(int page);
const char *Label(int row);
std::string Value(int row);
}
