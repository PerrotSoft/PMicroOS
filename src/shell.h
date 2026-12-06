// Интерпретатор команд и скриптов .sh (не зависит от платформы)
#pragma once
#include "system.h"

namespace mof {
void shellExec(System& os, const std::string& script, std::vector<std::string>& log, int depth = 0);
}
