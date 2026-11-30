#include "DefaultScores.hpp"

namespace
{
    struct Game
    {
        const char* Name;
        std::array<const char*, SCORE_PLACES> Places; // as the config file writes them
    };

    // As in each cabinet game's script, in the order of the games' numbers for their tables. (The arcades'
    // score screens carry other scores for Badlands Revenge II and other names for Camhedz.)
    constexpr std::array<Game, 13> GAMES = {{
        {"Street Crimes", // 0
         {"MAR 50", "JAX:1 48", "BUC:2 46", "DUS:3 44", "GSF 42",
          "JMS:1 40", "POP:2 38", "LMC:3 36", "HSJ 34", "DST:1 32"}},
        {"Invade and Persuade II", // 1
         {"RON 2273775", "USA 2000000", "OIL 1900000", "RSR 1800000", "PRB 1700000",
          "CLD 1600000", "FIB 1500000", "GAS 1400000", "ABC 1200000", "WMD 1000000"}},
        {"Defender of the Faith", // 2
         {"SPL 10000", "DGN 5000", "EPS 4000", "TEP 3000", "DRI 2000",
          "STT 1000", "FES 500", "MDS 250", "RAE 250", "KIF 157"}},
        {"Monkey's Paradise", // 3
         {"SPL 500", "HEA 450", "DGN 400", "MON 350", "KEY 300",
          "APE 250", "PAR 200", "CRO 150", "MDS 120", "HEL 100"}},
        {"Penetrator", // 4
         {"SPL 10000", "PEN 9000", "DGN 8000", "TOR 7000", "SCO 6000",
          "EYE 5000", "RIM 4000", "JOB 3000", "MDS 2000", "STD 1000"}},
        {"Space Monkey 3", // 5
         {"SPL 57300", "PEN 50000", "DGN 45000", "TOR 35000", "SCO 30000",
          "EYE 25000", "RIM 20000", "JOB 15000", "MDS 10000", "STD 5000"}},
        {"Badlands Revenge II", // 6
         {"SPL 50", "PEN 48", "DGN 46", "TOR 44", "SCO 42",
          "EYE 40", "RIM 38", "JOB 36", "MDS 34", "STD 32"}},
        {"The Wizard's Ruin", // 7
         {"IAM 800000", "MIG 750000", "HTY 700000", "DEF 650000", "EAT 600000",
          "THE 550000", "WIZ 500000", "ARD 400000", "DIA 300000", "RSN 200000"}},
        {"Race and Chase Street", // 8
         {"BAZ 325000", "SAB 300000", "DGN 275000", "EMD 250000", "SCO 225000",
          "ALC 200000", "SMC 175000", "ATA 150000", "MDS 125000", "RSN 100000"}},
        {"Race and Chase Bikes", // 9
         {"BAZ 350000", "SAB 325000", "DGN 300000", "EMD 275000", "SCO 250000",
          "ALC 225000", "SMC 200000", "ATA 175000", "MDS 150000", "RSN 125000"}},
        {"Race and Chase Trucks", // 10
         {"BAZ 250000", "SAB 225000", "DGN 200000", "EMD 175000", "SCO 150000",
          "ALC 125000", "SMC 100000", "ATA 80000", "MDS 65000", "RSN 50000"}},
        {"QUB3D", // 11
         {"BAZ 10950", "GRG 10500", "ATA 9800", "STU 7240", "MDS 7070",
          "HOW 5650", "NPT 5090", "BED 3420", "RUF 3150", "RSN 3100"}},
        {"Camhedz", // 12
         {"JEC 100000", "LSW 90000", "MAN 80000", "HNT 70000", "PIG 60000",
          "BAZ 50000", "AGD 40000", "MKS 30000", "GFW 20000", "BRN 10000"}},
    }};
}

std::map<int, ScoreTable> DefaultScoreTables()
{
    std::map<int, ScoreTable> tables;
    for (int board = 0; board < static_cast<int>(GAMES.size()); board++)
    {
        for (int i = 0; i < SCORE_PLACES; i++)
            ParseScoreText(GAMES[board].Places[i], tables[board][i]);
    }

    return tables;
}

const char* ScoreGameName(int board)
{
    return board >= 0 && board < static_cast<int>(GAMES.size()) ? GAMES[board].Name : "Another game";
}
