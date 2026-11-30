#include "HighScores.hpp"
#include "DefaultScores.hpp"

namespace
{
    constexpr int MAX_BOARD = 99;

    std::map<int, ScoreTable> g_Changed; // tables changed since the last save
}

namespace HighScores
{
    void AddMissing()
    {
        std::map<int, ScoreTable> held;
        if (!ReadScoreTables(held))
        {
            LOG("Could not read the config file to check its score tables.");
            return;
        }

        auto missing = DefaultScoreTables();
        std::erase_if(missing, [&](const auto& table) { return held.contains(table.first); });
        if (missing.empty())
            return;

        const int count = static_cast<int>(missing.size());
        if (WriteScoreTables(missing))
            LOGF("Added the starting scores of %d game(s) to the config file.", count);
        else
            LOGF("Could not add the starting scores of %d game(s) to the config file.", count);
    }

    ScoreTable Table(int board)
    {
        if (const auto changed = g_Changed.find(board); changed != g_Changed.end())
            return changed->second;

        std::map<int, ScoreTable> held;
        const bool readable = ReadScoreTables(held);
        if (const auto found = held.find(board); found != held.end())
            return found->second;

        const auto defaults = DefaultScoreTables();
        const auto found = defaults.find(board);
        if (found == defaults.end())
            return {}; // blank, which the game fills with its own

        // It has been taken out of the file, which resets it. A file that can't be read is left alone.
        if (readable && WriteScoreTables({*found}))
            LOGF("Score table %d, %s, was not in the config file: added its starting scores.", board, ScoreGameName(board));
        else
            LOGF("Score table %d, %s, could not be read from or added to the config file.", board, ScoreGameName(board));

        return found->second;
    }

    void Set(int board, int place, uint32_t name, int score)
    {
        if (board < 0 || board > MAX_BOARD || place < 0 || place >= SCORE_PLACES || score <= 0)
        {
            LOGF("Ignoring a score for table %d, place %d: %d.", board, place, score);
            return;
        }

        auto table = Table(board);
        auto& entry = table[place];
        if (entry.Name == name && entry.Score == score)
            return;

        entry = {name, score};
        g_Changed[board] = table;
    }

    void Save()
    {
        if (g_Changed.empty())
            return;

        const bool saved = WriteScoreTables(g_Changed);
        for (const auto& [board, table] : g_Changed)
        {
            // A failure isn't tried again: the game sends the whole table after its next new score.
            if (saved)
                LOGF("Saved score table %d, %s: first place %s.", board, ScoreGameName(board), ScoreText(table[0]).c_str());
            else
                LOGF("Could not save score table %d, %s.", board, ScoreGameName(board));
        }

        g_Changed.clear();
    }
}
