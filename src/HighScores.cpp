#include "HighScores.hpp"

namespace
{
    constexpr int MAX_BOARD = 99;

    struct Held
    {
        ScoreTable Table{};
        bool Kept = false;    // the player's: it is in the config file, or is to be
        bool Unsaved = false;
    };

    std::map<int, Held> g_Tables;
    bool g_Read = false;

    std::map<int, Held>& Tables()
    {
        if (!g_Read)
        {
            g_Read = true;
            for (const auto& [board, table] : ReadScoreTables())
                g_Tables[board] = {table, true, false};
        }

        return g_Tables;
    }
}

namespace HighScores
{
    ScoreTable Table(int board)
    {
        const auto& tables = Tables();
        const auto held = tables.find(board);
        return held != tables.end() ? held->second.Table : ScoreTable{};
    }

    void Set(int board, int place, uint32_t name, int score)
    {
        if (board < 0 || board > MAX_BOARD || place < 0 || place >= SCORE_PLACES || score <= 0)
        {
            LOGF("Ignoring a score for table %d, place %d: %d.", board, place, score);
            return;
        }

        auto& held = Tables()[board];
        auto& entry = held.Table[place];
        if (entry.Name == name && entry.Score == score)
            return;

        // A game filling a blank table with its own scores isn't worth keeping. Changing a score that was
        // already there is the player's doing.
        if (entry.Score > 0 && !held.Kept)
        {
            held.Kept = true;
            LOGF("Score table %d has been changed, so it will be kept.", board);
        }

        entry = {name, score};
        if (held.Kept)
            held.Unsaved = true;
    }

    void Save()
    {
        for (auto& [board, held] : g_Tables)
        {
            if (!held.Unsaved)
                continue;

            held.Unsaved = false; // a failure is logged, and tried again at the next change
            if (WriteScoreTable(board, held.Table))
                LOGF("Saved score table %d: first place %s.", board, ScoreText(held.Table[0]).c_str());
            else
                LOGF("Could not save score table %d.", board);
        }
    }

    void Reload()
    {
        g_Tables.clear();
        g_Read = false;
    }
}
