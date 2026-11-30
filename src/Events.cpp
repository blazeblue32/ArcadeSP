#include "Events.hpp"
#include "DefaultScores.hpp"
#include "HighScores.hpp"
#include "ScriptData.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>

struct ScriptEvent
{
    int64_t Index = 0;
    int64_t Sender = 0;
    int64_t Bits = 0;
};

struct TSE_457347143 : ScriptEvent
{
    int64_t GameType = 0;
};

struct TSE_1953474326 : ScriptEvent
{
    int64_t GameType = 0;
    int64_t Place = 0;
    int64_t Name = 0;
    int64_t Score = 0;
    int64_t Flags = 0;
};

// Axe of Fury's machine giving a score: a new high score, or the one it is showing.
struct TSE_StrengthScore : ScriptEvent
{
    int64_t Score = 0;
};

// A game asking for a score table. GameType is the table's number.
void HandleTSE_457347143(int index)
{
    TSE_457347143 data;
    if (SCRIPT::GET_EVENT_DATA(1, index, reinterpret_cast<Any*>(&data), sizeof(data) / 8))
    {
        int64_t dataToSend[26]{};

        dataToSend[0] = -2031658982;
        dataToSend[1] = PLAYER::PLAYER_ID();
        dataToSend[3] = data.GameType;
        dataToSend[4] = SCORE_PLACES;
        dataToSend[15] = SCORE_PLACES;

        const auto table = HighScores::Table(static_cast<int>(data.GameType));
        for (int i = 0; i < SCORE_PLACES; i++)
        {
            dataToSend[5 + i] = table[i].Name;
            dataToSend[16 + i] = table[i].Score;
        }

        LOGF("Score table %d was asked for: first place %s.", static_cast<int>(data.GameType), ScoreText(table[0]).c_str());

        // Send the data back to whichever arcade script requested it
        SCRIPT::_SEND_TU_SCRIPT_EVENT_NEW(1, reinterpret_cast<Any*>(&dataToSend), 26, -1, -2031658982);
    }
}

// A game setting a place in a score table.
void HandleTSE_1953474326(int index)
{
    TSE_1953474326 data;
    if (SCRIPT::GET_EVENT_DATA(1, index, reinterpret_cast<Any*>(&data), sizeof(data) / 8))
        HighScores::Set(static_cast<int>(data.GameType), static_cast<int>(data.Place), static_cast<uint32_t>(data.Name), static_cast<int>(data.Score));
}

// Axe of Fury shows one score and no initials, and asks the arcade script for it rather than for a table. The
// mod answers with the score in the config file, which also serves cabinets out in the world, where there is no
// arcade script. In an arcade the script answers too, from its own copy, so that is set to match first.
void SendStrengthScore(bool showNow)
{
    const int score = HighScores::Table(AXE_OF_FURY_TABLE)[0].Score;

    auto thread = rage::scrThread::GetThread("am_mp_arcade"_J);
    auto stack = thread ? thread->Stack() : nullptr;
    if (stack && g_ScriptData.Stc.AmMpArcade.StrengthScore)
        stack[g_ScriptData.Stc.AmMpArcade.StrengthScore].Int = score;

    int64_t dataToSend[5]{};
    dataToSend[0] = 745995059;
    dataToSend[1] = PLAYER::PLAYER_ID();
    dataToSend[3] = score;
    dataToSend[4] = showNow; // otherwise the machine shows it when it next changes its display
    SCRIPT::_SEND_TU_SCRIPT_EVENT_NEW(1, reinterpret_cast<Any*>(&dataToSend), 5, -1, 745995059);
}

void ResendStrengthScore()
{
    LOGF("Sending Axe of Fury its high score again: %d.", HighScores::Table(AXE_OF_FURY_TABLE)[0].Score);
    SendStrengthScore(true);
}

// The machine asking for its score as it starts.
void HandleTSE_1470595759()
{
    LOGF("Axe of Fury asked for its high score: %d.", HighScores::Table(AXE_OF_FURY_TABLE)[0].Score);
    SendStrengthScore(false);
}

// A new high score on the machine.
void HandleTSE_1202908870(int index)
{
    TSE_StrengthScore data;
    if (!SCRIPT::GET_EVENT_DATA(1, index, reinterpret_cast<Any*>(&data), sizeof(data) / 8))
        return;

    const auto held = HighScores::Table(AXE_OF_FURY_TABLE)[0];
    LOGF("Axe of Fury reports a high score of %d, against %d held.", static_cast<int>(data.Score), held.Score);
    if (data.Score > held.Score)
        HighScores::Set(AXE_OF_FURY_TABLE, 0, held.Name, static_cast<int>(data.Score));

    SendStrengthScore(true);
}

// The machine repeating the score it shows. If that has since been changed or reset in the file, correct it.
void HandleTSE_845456029(int index)
{
    TSE_StrengthScore data;
    if (SCRIPT::GET_EVENT_DATA(1, index, reinterpret_cast<Any*>(&data), sizeof(data) / 8) && data.Score != HighScores::Table(AXE_OF_FURY_TABLE)[0].Score)
        SendStrengthScore(true);
}

void ProcessScriptEvents()
{
    int numEvents = SCRIPT::GET_NUMBER_OF_EVENTS(1);

    for (int i = 0; i < numEvents; i++)
    {
        int event = SCRIPT::GET_EVENT_AT_INDEX(1, i);
        if (event != 174)
            continue;

        ScriptEvent data;
        SCRIPT::GET_EVENT_DATA(1, i, reinterpret_cast<Any*>(&data), sizeof(data) / 8);

        switch (data.Index)
        {
        case 457347143:
            HandleTSE_457347143(i);
            break;
        case 1953474326:
            HandleTSE_1953474326(i);
            break;
        case 1470595759:
            HandleTSE_1470595759();
            break;
        case 1202908870:
            HandleTSE_1202908870(i);
            break;
        case 845456029:
            HandleTSE_845456029(i);
            break;
        }
    }

    HighScores::Save(); // once, after a frame's changes
}