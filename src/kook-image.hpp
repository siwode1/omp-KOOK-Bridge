/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include <Server/Components/Pawn/pawn.hpp>

// Image upload natives (kook-image.cpp).  Registered in natives.cpp like
// every other native; split out because the upload chain (file I/O,
// multipart, upload+send chaining) is a self-contained feature.

cell AMX_NATIVE_CALL n_UploadAsset(AMX* amx, cell* params);
cell AMX_NATIVE_CALL n_SendChannelImage(AMX* amx, cell* params);
cell AMX_NATIVE_CALL n_SendDirectImage(AMX* amx, cell* params);
