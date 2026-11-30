#include "CabinetConfig.hpp"
#include "DefaultScores.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <format>
#include <set>
#include <sstream>

namespace
{
    constexpr const char* CONFIG_FILE = "ArcadeSP-cabinets.ini"; // next to ArcadeSP.log, in the game folder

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
;
; High scores: each game has one table, shared by all its cabinets, in a section named [High scores N] with
; one place to a line. Delete a section to reset that game: it is added back with the mod's starting scores.
; The number after a Street Crimes name, as in JAX:1, picks the colour the name is shown in (0 to 3).
; Axe of Fury, table 13, shows only one score: the letters beside it are not shown.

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
        for (const auto& game : g_CabinetGames)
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

    // The letters of a score table name, in the order of the games' numbers for them.
    constexpr const char* NAME_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

    // The number in a "[High scores N]" section's name, or -1 if it isn't one.
    int ScoreBoardOf(const std::string& section)
    {
        const auto name = Simplify(section);
        int board = -1;
        if (!name.starts_with("highscores"))
            return -1;

        const auto start = name.data() + 10;
        const auto end = name.data() + name.size();
        const auto result = std::from_chars(start, end, board);
        return start != end && result.ec == std::errc() && result.ptr == end ? board : -1;
    }

    // A whole number and nothing else.
    template <typename T>
    bool ParseWhole(const std::string& text, T& value)
    {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return !text.empty() && result.ec == std::errc() && result.ptr == end;
    }

    // A name is three letters or digits, with :number after them if it carries one, or # and the whole
    // value for any other.
    bool ParseName(const std::string& text, uint32_t& name)
    {
        if (text.starts_with("#"))
            return ParseWhole(text.substr(1), name);

        uint32_t extra = 0;
        if (text.size() < 3 || (text.size() > 3 && (text[3] != ':' || !ParseWhole(text.substr(4), extra) || extra > 63)))
            return false;

        name = extra << 18;
        for (int i = 0; i < 3; i++)
        {
            const char letter = text[i] >= 'a' && text[i] <= 'z' ? static_cast<char>(text[i] - 'a' + 'A') : text[i];
            const char* found = letter ? std::strchr(NAME_LETTERS, letter) : nullptr;
            if (!found)
                return false;

            name |= static_cast<uint32_t>(found - NAME_LETTERS) << (6 * i);
        }

        return true;
    }

    // "place = NAME score"
    bool ReadScore(const std::string& key, const std::string& value, ScoreTable& table)
    {
        int place = 0;
        return ParseWhole(key, place) && place >= 1 && place <= SCORE_PLACES && ParseScoreText(value, table[place - 1]);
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
            else if (ScoreBoardOf(section.Name) < 0) // score tables are read on their own
                ReadCabinet(section, config);
        }

        return config;
    }

    // Writes the default config file if there is none.
    void CreateConfigFile()
    {
        std::error_code error;
        if (std::filesystem::exists(CONFIG_FILE, error) || error)
            return;

        std::ofstream file(CONFIG_FILE);
        file << DEFAULT_CONFIG;
        if (file)
            LOGF("Wrote the default %s.", CONFIG_FILE);
        else
            LOGF("Could not write %s.", CONFIG_FILE);
    }

    // A score table's section as the file has it.
    std::string ScoreSection(int board, const ScoreTable& table, const std::string& ending)
    {
        auto text = std::format("[High scores {}]", board) + ending + std::format("; {}", ScoreGameName(board)) + ending;
        for (int i = 0; i < SCORE_PLACES; i++)
        {
            if (table[i].Score > 0)
                text += std::format("{:<2} = {}", i + 1, ScoreText(table[i], board == STREET_CRIMES_TABLE)) + ending;
        }

        return text;
    }
}

CabinetConfig LoadCabinetConfig()
{
    CreateConfigFile();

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

std::string ScoreText(const ScoreEntry& entry, bool writeZero)
{
    std::string name;
    for (int i = 0; i < 3; i++)
    {
        const uint32_t letter = (entry.Name >> (6 * i)) & 0x3F;
        if (letter < 36)
            name += NAME_LETTERS[letter];
    }

    const uint32_t extra = entry.Name >> 18;
    if (name.size() != 3 || extra > 63)
        name = std::format("#{}", entry.Name);
    else if (extra || writeZero)
        name += std::format(":{}", extra);

    return std::format("{} {}", name, entry.Score);
}

bool ParseScoreText(const std::string& text, ScoreEntry& entry)
{
    std::istringstream words(text);
    std::string name, score, more;
    words >> name >> score;

    ScoreEntry read;
    if (!ParseName(name, read.Name) || !ParseWhole(score, read.Score) || read.Score < 0 || (words >> more))
        return false;

    entry = read;
    return true;
}

bool ReadScoreTables(std::map<int, ScoreTable>& tables)
{
    std::ifstream file(CONFIG_FILE);
    if (!file)
    {
        std::error_code error;
        return !std::filesystem::exists(CONFIG_FILE, error) && !error;
    }

    for (const auto& section : ReadSections(file))
    {
        const int board = ScoreBoardOf(section.Name);
        if (board < 0)
            continue;

        for (const auto& line : section.Lines)
        {
            if (!ReadScore(line.Key, line.Value, tables[board]))
                LOGF("Line %d, [%s]: '%s = %s' is not understood.", line.Number, section.Name.c_str(), line.Key.c_str(), line.Value.c_str());
        }

        tables.try_emplace(board); // a section with no places still counts
    }

    return true;
}

bool WriteScoreTables(const std::map<int, ScoreTable>& tables)
{
    CreateConfigFile();

    std::string content;
    {
        std::ifstream file(CONFIG_FILE, std::ios::binary);
        if (!file)
            return false;

        content.assign(std::istreambuf_iterator<char>(file), {});
    }

    const std::string ending = content.find("\r\n") != std::string::npos ? "\r\n" : "\n";

    // A table already in the file is rewritten where it is, keeping anything else written in its section.
    std::string result;
    std::set<int> written;
    int replacing = -1; // the table whose old lines are being left out
    for (size_t start = 0; start < content.size();)
    {
        const auto newline = content.find('\n', start);
        const auto next = newline == std::string::npos ? content.size() : newline + 1;
        const auto line = content.substr(start, next - start);
        start = next;

        const auto text = Trim(line.starts_with("\xEF\xBB\xBF") ? line.substr(3) : line);
        const auto beforeComment = Trim(text.substr(0, text.find(';')));
        if (!beforeComment.empty() && beforeComment.front() == '[' && beforeComment.back() == ']')
        {
            const int board = ScoreBoardOf(beforeComment);
            const auto table = tables.find(board);
            replacing = table != tables.end() ? board : -1;
            if (replacing >= 0)
            {
                if (line.starts_with("\xEF\xBB\xBF"))
                    result += "\xEF\xBB\xBF";

                if (written.insert(board).second)
                    result += ScoreSection(board, table->second, ending);

                continue;
            }
        }
        else if (replacing >= 0)
        {
            // Only its places and the game's name are left out.
            const bool place = !text.empty() && text[0] >= '0' && text[0] <= '9' && beforeComment.find('=') != std::string::npos;
            if (place || text == std::format("; {}", ScoreGameName(replacing)))
                continue;
        }

        result += line;
    }

    // The others go at the end, each after a blank line.
    for (const auto& [board, table] : tables)
    {
        if (written.contains(board))
            continue;

        while (!result.empty() && (result.back() == '\n' || result.back() == '\r' || result.back() == ' '))
            result.pop_back();

        result += ending + ending + ScoreSection(board, table, ending);
    }

    // Written beside the file first, so that a failure can't leave it half written.
    const std::string temporary = std::string(CONFIG_FILE) + ".new";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file << result;
        file.flush();
        if (!file)
            return false;
    }

    std::error_code error;
    std::filesystem::rename(temporary, CONFIG_FILE, error);
    return !error;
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
