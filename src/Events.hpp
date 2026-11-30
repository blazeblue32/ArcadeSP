#pragma once

// Answers the games' script events. Call every frame: an event lasts only one.
void ProcessScriptEvents();

// Gives Axe of Fury's machine the score in the config file again, for when that has been changed or reset.
void ResendStrengthScore();
