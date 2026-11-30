#include "Events.hpp"
#include "HighScores.hpp"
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

        LOGF("Score table %d was asked for: %s.", static_cast<int>(data.GameType), table[0].Score > 0 ? "sending the one held" : "none held, the game uses its own");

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
        }
    }

    HighScores::Save(); // once, after a frame's changes
}