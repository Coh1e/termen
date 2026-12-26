#pragma once
#include <termole/core.h>
#include <string>

// Caller holds the session lock. Legacy pipe selections include blank cells.
std::string legacy_selection(termole_vt *vt, int row, int col, int end_row, int end_col);
