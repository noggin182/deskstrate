// Keeps backups of the keyboard's VIA settings (keymap, knob, macros) and offers to put
// them back after the keyboard's EEPROM is reset. Runs on its own thread in the service
// or the standalone app. Rules and the backup file format: host/common/via_backup.h.
//
// Backups hold macro text (one types a password): they stay in `dir`, which only SYSTEM
// and Administrators can read when `locked`, and the log only ever gets counts.
#pragma once

#include <string>

namespace via {

void start(const std::wstring &dir, bool locked);
void stop();

}  // namespace via
