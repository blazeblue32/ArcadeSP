#pragma once

// What running cabinets need from the mod each frame, wherever they are: in an arcade or out in the world.

// Call every frame while a cabinet manager is running.
void UpdateCabinetUpkeep();

// Call when it stops, so the player isn't left hidden.
void EndCabinetUpkeep();

// Whether a game has the player hidden.
bool IsPlayerHiddenByCabinet();
