#include "CabinetConfig.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <set>
#include <sstream>

namespace
{
    constexpr const char* CONFIG_FILE = "ArcadeSP-cabinets.ini"; // next to ArcadeSP.log, in the game folder

    const CabinetGame GAMES[] = {
        {"Space Monkey 3", 0, "ch_prop_arcade_space_01a"_J, "ggsm_arcade"_J, 5},
        {"Badlands Revenge II", 1, "ch_prop_arcade_gun_01a"_J, "gunslinger_arcade"_J, 17},
        {"The Wizard's Ruin", 2, "ch_prop_arcade_wizard_01a"_J, "wizard_arcade"_J, 27},
        {"Race and Chase Street", 3, "ch_prop_arcade_race_01a"_J, "road_arcade"_J, 1},
        {"Race and Chase Trucks", 4, "ch_prop_arcade_race_01b"_J, "road_arcade"_J, 47},
        {"Race and Chase Bikes", 5, "ch_prop_arcade_race_02a"_J, "road_arcade"_J, 6},
        {"Defender of the Faith", 6, "ch_prop_arcade_degenatron_01a"_J, "degenatron_games"_J, 2},
        {"Monkey's Paradise", 7, "ch_prop_arcade_monkey_01a"_J, "degenatron_games"_J, 25},
        {"Penetrator", 8, "ch_prop_arcade_penetrator_01a"_J, "degenatron_games"_J, 8},
        {"Invade and Persuade II", 9, "ch_prop_arcade_invade_01a"_J, "scroll_arcade_cabinet"_J, 30},
        {"Street Crimes", 10, "ch_prop_arcade_street_01a"_J, "grid_arcade_cabinet"_J, 40},
        {"Fortune Teller", 11, "ch_prop_arcade_fortune_01a"_J, "am_mp_arcade_fortune_teller"_J, 7},
        {"Kitty Claw", 12, "ch_prop_arcade_claw_01a"_J, "am_mp_arcade_claw_crane"_J, 48},
        {"Love Professor", 13, "ch_prop_arcade_love_01a"_J, "am_mp_arcade_love_meter"_J, 41},
        {"Axe of Fury", 14, "sum_prop_arcade_strength_01a"_J, "am_mp_arcade_strength_test"_J, 46},
        {"QUB3D", 15, "sum_prop_arcade_qub3d_01a"_J, "puzzle"_J, 3},
        {"Camhedz", 16, "tr_prop_tr_camhedz_01a"_J, "camhedz_arcade"_J, 0}
    };

    // Written when there is no config file. The positions are those of the machines in the map files.
    constexpr const char* DEFAULT_CONFIG = R"ini(; ArcadeSP street cabinets
;
; Edit this file, save it, then press the reload key in game.
; Every section other than [Settings] and [Icon colours] is one cabinet. Delete a section to remove it.
;
;   Game     = Space Monkey 3, Badlands Revenge II, The Wizard's Ruin, Race and Chase Street,
;              Race and Chase Trucks, Race and Chase Bikes, Defender of the Faith, Monkey's Paradise,
;              Penetrator, Invade and Persuade II, Street Crimes, QUB3D, Camhedz, Fortune Teller,
;              Kitty Claw, Love Professor or Axe of Fury. The last four are untested out here.
;              Leave it empty to keep a spot without putting a cabinet there.
;   Position = x, y, z    the middle of the cabinet's base, on the floor
;   Heading  = degrees    the direction you face when you stand in front of the cabinet
;   Room     = number     indoors only, added by the spot key
;   Hide     = model at x, y, z    optional: an old machine to hide wherever the cabinet is. Several
;              possible models can be separated with |. Indoors, the cabinet only appears once that
;              machine has loaded.
;   Fixed    = true       optional, with Hide: that machine is part of the scenery, so don't wait for it
;
; Old arcade machines that a cabinet overlaps are hidden automatically. Hide is for ones that can't be
; found that way, and for ones the cabinet doesn't overlap.
;
; To add a cabinet, stand where you want it and press the spot key. That adds an empty spot to the end
; of this file. Type a game after its "Game =", save, then press the reload key.
;
; Street Crimes cabinets listed one after another take different colours.
; Racing cabinets need about 3 m of width, gun games about 2 m, the other video games under 1.1 m.

[Settings]
MapIcons  = true
; Adds an empty spot in front of you.
PlaceKey  = F8
; Reads this file again.
ReloadKey = F10

[Icon colours]
; The game's map blip colour numbers.
Space Monkey 3         = 5
Badlands Revenge II    = 17
The Wizard's Ruin      = 27
Race and Chase Street  = 1
Race and Chase Trucks  = 47
Race and Chase Bikes   = 6
Defender of the Faith  = 2
Monkey's Paradise      = 25
Penetrator             = 8
Invade and Persuade II = 30
Street Crimes          = 40
QUB3D                  = 3
Camhedz                = 0
Fortune Teller         = 7
Kitty Claw             = 48
Love Professor         = 41
Axe of Fury            = 46

[Del Perro Pier 1]
Game     = QUB3D
Position = -1669.289, -1054.267, 12.154
Heading  = 230
Hide     = prop_arcade_01 at -1669.289, -1054.267, 13.094

[Del Perro Pier 2]
; The broken large machine is part of the scenery, so it is listed to be hidden.
Game     = Race and Chase Street
Position = -1667.290, -1051.393, 12.158
Heading  = 50
Hide     = prop_arcade_02 at -1667.477, -1051.118, 12.158
Fixed    = true

[Del Perro Pier 3]
Game     = The Wizard's Ruin
Position = -1687.841, -1074.077, 12.154
Heading  = 230
Hide     = prop_arcade_01 at -1687.841, -1074.077, 13.094

[Del Perro Pier 4]
Game     = Invade and Persuade II
Position = -1646.172, -1078.022, 12.154
Heading  = 50
Hide     = prop_arcade_01 at -1646.172, -1078.022, 13.094

[North coast]
Game     = Defender of the Faith
Position = -2194.468, 4288.353, 48.165
Heading  = 240
Hide     = prop_arcade_01 at -2194.468, 4288.353, 49.105

[Lifeinvader 1]
Game     = Penetrator
Position = -1072.582, -242.933, 43.018
Heading  = 332.5
Hide     = prop_arcade_01 at -1072.582, -242.933, 43.958

[Lifeinvader 2]
Game     = QUB3D
Position = -1073.395, -242.510, 43.018
Heading  = 332.5
Hide     = prop_arcade_01 at -1073.395, -242.510, 43.958
)ini";

    std::string Trim(const std::string& text)
    {
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return {};

        return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    // Lower case letters and digits only, so "The Wizard's Ruin" also matches "the wizards ruin".
    std::string Simplify(const std::string& text)
    {
        std::string result;
        for (char c : text)
        {
            if (c >= 'A' && c <= 'Z')
                result += static_cast<char>(c - 'A' + 'a');
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                result += c;
        }

        return result;
    }

    std::vector<std::string> Split(const std::string& text, char separator)
    {
        std::vector<std::string> parts;
        std::stringstream stream(text);
        for (std::string part; std::getline(stream, part, separator);)
            parts.push_back(Trim(part));

        return parts;
    }

    const CabinetGame* FindGame(const std::string& name)
    {
        for (const auto& game : GAMES)
        {
            if (Simplify(game.Name) == Simplify(name))
                return &game;
        }

        return nullptr;
    }

    bool ParseFloat(const std::string& text, float& value)
    {
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        return !text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size();
    }

    bool ParseCoords(const std::string& text, Vector3& coords)
    {
        const auto parts = Split(text, ',');
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (parts.size() != 3 || !ParseFloat(parts[0], x) || !ParseFloat(parts[1], y) || !ParseFloat(parts[2], z))
            return false;

        coords = {x, y, z};
        return true;
    }

    bool ParseBool(const std::string& text, bool& value)
    {
        const auto word = Simplify(text);
        const bool yes = word == "true" || word == "yes" || word == "1";
        if (!yes && word != "false" && word != "no" && word != "0")
            return false;

        value = yes;
        return true;
    }

    // "model | model at x, y, z"
    bool ParseHide(const std::string& text, CabinetEntry& entry)
    {
        const auto at = text.find(" at ");
        if (at == std::string::npos || !ParseCoords(Trim(text.substr(at + 4)), entry.HideAt))
            return false;

        entry.Hide.clear();
        for (const auto& model : Split(text.substr(0, at), '|'))
        {
            if (model.empty())
                return false;

            entry.Hide.push_back(Joaat(model));
        }

        return !entry.Hide.empty();
    }

    bool ParseKey(const std::string& text, KeyCombo& combo)
    {
        KeyCombo result;
        for (const auto& part : Split(text, '+'))
        {
            const auto name = Simplify(part);
            DWORD key = 0;
            int number = 0;

            if (name == "ctrl" || name == "control")
                result.Ctrl = true;
            else if (name == "shift")
                result.Shift = true;
            else if (name == "alt")
                result.Alt = true;
            else if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z')
                key = 'A' + (name[0] - 'a');
            else if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
                key = name[0];
            else if (name.size() > 1 && name[0] == 'f' && std::from_chars(name.data() + 1, name.data() + name.size(), number).ptr == name.data() + name.size() && number >= 1 && number <= 24)
                key = VK_F1 + number - 1;
            else if (name.size() == 7 && name.starts_with("numpad") && name[6] >= '0' && name[6] <= '9')
                key = VK_NUMPAD0 + (name[6] - '0');
            else if (name == "insert")
                key = VK_INSERT;
            else if (name == "delete")
                key = VK_DELETE;
            else if (name == "home")
                key = VK_HOME;
            else if (name == "end")
                key = VK_END;
            else if (name == "pageup")
                key = VK_PRIOR;
            else if (name == "pagedown")
                key = VK_NEXT;
            else
                return false;

            if (key)
            {
                if (result.Key)
                    return false;
                result.Key = key;
            }
        }

        if (!result.Key)
            return false;

        combo = result;
        return true;
    }

    struct Line
    {
        int Number;
        std::string Key;
        std::string Value;
    };

    struct Section
    {
        int Number;
        std::string Name;
        std::vector<Line> Lines;
    };

    std::vector<Section> ReadSections(std::istream& stream)
    {
        std::vector<Section> sections;
        std::string text;
        for (int number = 1; std::getline(stream, text); number++)
        {
            if (number == 1 && text.starts_with("\xEF\xBB\xBF"))
                text.erase(0, 3);

            text = Trim(text.substr(0, text.find(';'))); // the rest of a line after ; is a comment
            if (text.empty() || text[0] == '#')
                continue;

            if (text.front() == '[' && text.back() == ']')
            {
                sections.push_back({number, Trim(text.substr(1, text.size() - 2)), {}});
                continue;
            }

            const auto equals = text.find('=');
            if (equals == std::string::npos || sections.empty())
            {
                LOGF("Line %d is not understood: %s", number, text.c_str());
                continue;
            }

            sections.back().Lines.push_back({number, Trim(text.substr(0, equals)), Trim(text.substr(equals + 1))});
        }

        return sections;
    }

    void ReadSettings(const Section& section, CabinetConfig& config)
    {
        for (const auto& line : section.Lines)
        {
            const auto key = Simplify(line.Key);
            bool ok = false;

            if (key == "mapicons")
            {
                ok = ParseBool(line.Value, config.MapIcons);
            }
            else if (key == "placekey")
            {
                ok = ParseKey(line.Value, config.PlaceKey);
            }
            else if (key == "reloadkey")
            {
                ok = ParseKey(line.Value, config.ReloadKey);
            }

            if (!ok)
                LOGF("Line %d: setting '%s = %s' is not understood, keeping the default.", line.Number, line.Key.c_str(), line.Value.c_str());
        }
    }

    void ReadColours(const Section& section, CabinetConfig& config)
    {
        for (const auto& line : section.Lines)
        {
            const auto game = FindGame(line.Key);
            int colour = 0;
            const auto end = line.Value.data() + line.Value.size();
            const auto result = std::from_chars(line.Value.data(), end, colour);

            if (game && result.ec == std::errc() && result.ptr == end && colour >= 0)
                config.Colours[game] = colour;
            else
                LOGF("Line %d: icon colour '%s = %s' is not understood.", line.Number, line.Key.c_str(), line.Value.c_str());
        }
    }

    // A cabinet with any mistake is left out, so it can't appear in the wrong place.
    void ReadCabinet(const Section& section, CabinetConfig& config)
    {
        CabinetEntry entry;
        entry.Name = section.Name;
        bool hasPosition = false;
        bool hasHeading = false;
        bool isSpot = false; // "Game =" with nothing after it
        bool ok = true;

        for (const auto& line : section.Lines)
        {
            const auto key = Simplify(line.Key);
            bool valid = true;

            if (key == "game")
            {
                isSpot = line.Value.empty();
                entry.Game = FindGame(line.Value);
                valid = isSpot || entry.Game != nullptr;
            }
            else if (key == "position")
            {
                valid = hasPosition = ParseCoords(line.Value, entry.Position);
            }
            else if (key == "heading")
            {
                valid = hasHeading = ParseFloat(line.Value, entry.Heading);
            }
            else if (key == "hide" || key == "replaces") // "Replaces" is the older name
            {
                valid = ParseHide(line.Value, entry);
            }
            else if (key == "fixed")
            {
                valid = ParseBool(line.Value, entry.Fixed);
            }
            else if (key == "room")
            {
                auto digits = line.Value;
                if (digits.starts_with("0x") || digits.starts_with("0X"))
                    digits.erase(0, 2);
                const auto end = digits.data() + digits.size();
                const auto result = std::from_chars(digits.data(), end, entry.Room, 16);
                valid = !digits.empty() && result.ec == std::errc() && result.ptr == end;
            }
            else
            {
                valid = false;
            }

            if (!valid)
            {
                LOGF("Line %d, [%s]: '%s = %s' is not understood.", line.Number, section.Name.c_str(), line.Key.c_str(), line.Value.c_str());
                ok = false;
            }
        }

        if (ok && ((!entry.Game && !isSpot) || !hasPosition || !hasHeading))
        {
            LOGF("Line %d, [%s]: Game, Position and Heading are all needed.", section.Number, section.Name.c_str());
            ok = false;
        }

        if (ok && isSpot)
        {
            LOGF("[%s] has no game yet, so nothing is placed there.", section.Name.c_str());
            config.Spots++;
        }
        else if (ok)
        {
            config.Cabinets.push_back(entry);
        }
        else
        {
            LOGF("[%s] is left out.", section.Name.c_str());
            config.Skipped++;
        }
    }

    CabinetConfig Parse(std::istream& stream)
    {
        CabinetConfig config;
        config.PlaceKey = {VK_F8, false, false, false};
        config.ReloadKey = {VK_F10, false, false, false};

        for (const auto& section : ReadSections(stream))
        {
            const auto name = Simplify(section.Name);
            if (name == "settings")
                ReadSettings(section, config);
            else if (name == "iconcolours" || name == "iconcolors")
                ReadColours(section, config);
            else
                ReadCabinet(section, config);
        }

        return config;
    }
}

const std::vector<OldMachineModel> g_OldMachineModels = {
    {"prop_arcade_01", "prop_arcade_01"_J},
    {"prop_arcade_02", "prop_arcade_02"_J},
    {"vw_prop_vw_arcade_01a", "vw_prop_vw_arcade_01a"_J},
    {"vw_prop_vw_arcade_02a", "vw_prop_vw_arcade_02a"_J},
    {"vw_prop_vw_arcade_02b", "vw_prop_vw_arcade_02b"_J},
    {"vw_prop_vw_arcade_02c", "vw_prop_vw_arcade_02c"_J},
    {"vw_prop_vw_arcade_02d", "vw_prop_vw_arcade_02d"_J},
    {"vw_prop_vw_arcade_03a", "vw_prop_vw_arcade_03a"_J},
    {"vw_prop_vw_arcade_03b", "vw_prop_vw_arcade_03b"_J},
    {"vw_prop_vw_arcade_03c", "vw_prop_vw_arcade_03c"_J},
    {"vw_prop_vw_arcade_03d", "vw_prop_vw_arcade_03d"_J}
};

bool IsModelOfGame(const CabinetGame& game, uint32_t model)
{
    // Street Crimes cabinets come in four colours, each its own model.
    if (game.Type == 10)
        return model == "ch_prop_arcade_street_01a"_J || model == "ch_prop_arcade_street_01b"_J || model == "ch_prop_arcade_street_01c"_J || model == "ch_prop_arcade_street_01d"_J;

    return model == game.Model;
}

const CabinetGame* GameOfModel(uint32_t model)
{
    for (const auto& game : GAMES)
    {
        if (IsModelOfGame(game, model))
            return &game;
    }

    return nullptr;
}

CabinetConfig LoadCabinetConfig()
{
    std::error_code error;
    if (!std::filesystem::exists(CONFIG_FILE, error))
    {
        std::ofstream file(CONFIG_FILE);
        file << DEFAULT_CONFIG;
        if (file)
            LOGF("Wrote the default %s.", CONFIG_FILE);
        else
            LOGF("Could not write %s.", CONFIG_FILE);
    }

    CabinetConfig config;
    std::ifstream file(CONFIG_FILE);
    if (file)
    {
        config = Parse(file);
    }
    else
    {
        LOGF("Could not read %s, using the built-in cabinets.", CONFIG_FILE);
        std::istringstream defaults(DEFAULT_CONFIG);
        config = Parse(defaults);
    }

    LOGF("Loaded %d cabinet(s), %d empty spot(s), %d left out.", static_cast<int>(config.Cabinets.size()), config.Spots, config.Skipped);
    return config;
}

bool AppendSpot(const CabinetEntry& entry, std::string& name)
{
    // Names already in the file, including entries that were left out.
    std::set<std::string> names;
    {
        std::ifstream file(CONFIG_FILE);
        for (std::string text; std::getline(file, text);)
        {
            text = Trim(text.substr(0, text.find(';')));
            if (!text.empty() && text.front() == '[' && text.back() == ']')
                names.insert(Simplify(text));
        }
    }

    int number = 1;
    while (names.contains(Simplify(std::format("Spot {}", number))))
        number++;
    name = std::format("Spot {}", number);

    auto text = std::format("\n[{}]\n; Type a game after \"Game =\", save, then press the reload key.\nGame     =\nPosition = {:.3f}, {:.3f}, {:.3f}\nHeading  = {:.1f}\n",
        name, entry.Position.x, entry.Position.y, entry.Position.z, entry.Heading);
    if (entry.Room)
        text += std::format("Room     = 0x{:08X}\n", entry.Room);

    std::ofstream file(CONFIG_FILE, std::ios::app);
    file << text;
    file.flush();
    if (!file)
    {
        LOGF("Could not add [%s] to %s.", name.c_str(), CONFIG_FILE);
        return false;
    }

    LOGF("Added [%s] to %s at %.3f, %.3f, %.3f, heading %.1f, room 0x%08X.", name.c_str(), CONFIG_FILE, entry.Position.x, entry.Position.y, entry.Position.z, entry.Heading, entry.Room);
    return true;
}
