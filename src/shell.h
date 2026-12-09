// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Интерпретатор команд и скриптов .sh (не зависит от платформы)
#pragma once
#include "system.h"

namespace mof {
void shellExec(System& os, const std::string& script, std::vector<std::string>& log, int depth = 0);
}
