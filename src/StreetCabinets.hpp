#pragma once

// Cabinets out in the world, as listed in ArcadeSP-cabinets.ini: runs the ones near the player.

// Call every frame. Pass false while the player is entering, inside or leaving an arcade.
void UpdateStreetCabinets(bool arcadeIdle);
