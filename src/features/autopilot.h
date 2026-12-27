#pragma once
// For the tests of autopilot.cpp only.
#include <string>

namespace sc::autopilot {

// Where scripts are read and results are written: <game>\sotf-complete, or the
// folder given here.
std::wstring Folder();
void SetFolderForTest(const std::wstring& folder);
// The game's saving is held back: a script has run in this session.
bool SavingBlocked();
void ForgetForTest();

}  // namespace sc::autopilot
