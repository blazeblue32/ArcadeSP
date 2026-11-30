#include "CabinetGames.hpp"

// Two-player machines take two slots: the arcades leave the slot after each of theirs empty. (Race and
// Chase Street isn't in the arcades' layout, but is the same kind of machine as the other two racing ones.)
const std::array<CabinetGame, 17> g_CabinetGames = {{
    {"Space Monkey 3", 0, "ch_prop_arcade_space_01a"_J, "ggsm_arcade"_J, 1, 5, eArcadeSaveSlot::GG_SPACE_MONKEY},
    {"Badlands Revenge II", 1, "ch_prop_arcade_gun_01a"_J, "gunslinger_arcade"_J, 2, 17, eArcadeSaveSlot::BADLANDS_REVENGE},
    {"The Wizard's Ruin", 2, "ch_prop_arcade_wizard_01a"_J, "wizard_arcade"_J, 1, 27, eArcadeSaveSlot::WIZARDS_RUIN},
    {"Race and Chase Street", 3, "ch_prop_arcade_race_01a"_J, "road_arcade"_J, 2, 1, eArcadeSaveSlot::RACE_N_CHASE_STREET},
    {"Race and Chase Trucks", 4, "ch_prop_arcade_race_01b"_J, "road_arcade"_J, 2, 47, eArcadeSaveSlot::RACE_N_CHASE_TRUCKIN},
    {"Race and Chase Bikes", 5, "ch_prop_arcade_race_02a"_J, "road_arcade"_J, 2, 6, eArcadeSaveSlot::RACE_N_CHASE_ROCKET},
    {"Defender of the Faith", 6, "ch_prop_arcade_degenatron_01a"_J, "degenatron_games"_J, 1, 2, eArcadeSaveSlot::DEFENDER_OF_THE_FAITH},
    {"Monkey's Paradise", 7, "ch_prop_arcade_monkey_01a"_J, "degenatron_games"_J, 1, 25, eArcadeSaveSlot::MONKEYS_PARADISE},
    {"Penetrator", 8, "ch_prop_arcade_penetrator_01a"_J, "degenatron_games"_J, 1, 8, eArcadeSaveSlot::PENETRATOR},
    {"Invade and Persuade II", 9, "ch_prop_arcade_invade_01a"_J, "scroll_arcade_cabinet"_J, 1, 30, eArcadeSaveSlot::INVADE_AND_PERSUADE},
    {"Street Crimes", 10, "ch_prop_arcade_street_01a"_J, "grid_arcade_cabinet"_J, 1, 40, eArcadeSaveSlot::STREET_CRIMES_0},
    {"Fortune Teller", 11, "ch_prop_arcade_fortune_01a"_J, "am_mp_arcade_fortune_teller"_J, 1, 7, eArcadeSaveSlot::NAZAR_SPEAKS},
    {"Kitty Claw", 12, "ch_prop_arcade_claw_01a"_J, "am_mp_arcade_claw_crane"_J, 1, 48, eArcadeSaveSlot::SWK_CLAW},
    {"Love Professor", 13, "ch_prop_arcade_love_01a"_J, "am_mp_arcade_love_meter"_J, 1, 41, eArcadeSaveSlot::LOVE_PROFESSOR},
    {"Axe of Fury", 14, "sum_prop_arcade_strength_01a"_J, "am_mp_arcade_strength_test"_J, 1, 46, eArcadeSaveSlot::AXE_OF_FURY},
    {"QUB3D", 15, "sum_prop_arcade_qub3d_01a"_J, "puzzle"_J, 1, 3, eArcadeSaveSlot::QUB3D},
    {"Camhedz", 16, "tr_prop_tr_camhedz_01a"_J, "camhedz_arcade"_J, 2, 0, eArcadeSaveSlot::CAMHEDZ},
}};
