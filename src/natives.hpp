/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include <Server/Components/Pawn/pawn.hpp>

// Registers every KBR_* native on the script.  Returns the AMX error code;
// AMX_ERR_NOTFOUND only means other plugins' natives are missing too.
int RegisterKOOKNatives(IPawnScript& script);
// Drops per-script state (builders owned by the script) when it unloads.
void ForgetKOOKNativeScript(IPawnScript& script);
