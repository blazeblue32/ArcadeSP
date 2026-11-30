#include "DefaultScores.hpp"

namespace
{
    struct Game
    {
        const char* Name;
        std::array<const char*, SCORE_PLACES> Places; // as the config file writes them
    };

    // The mod's own starting tables, in the order of the games' numbers for them. Each top score is a little
    // under the game's own, with a gentle curve below it. Some initials are those developers put in the
    // starting tables of real arcade games, among ordinary players' and a few jokes. Axe of Fury, last, shows
    // only one score.
    constexpr std::array<Game, 14> GAMES = {{
        {"Street Crimes", // 0, developers from NARC
         {"BLS:1 49", "DJQ:0 45", "TJE:1 42", "WIZ:2 39", "FBI:0 37",
          "GWS:1 35", "NJB:3 32", "YLM:3 31", "GLC:0 29", "KEB:0 28"}},
        {"Invade and Persuade II", // 1, developers from Defender
         {"USA 2218275", "PGD 2062775", "ACD 1912800", "SEX 1788950", "DAN 1657875",
          "RKT 1576500", "DRJ 1493100", "AMR 1392925", "CRB 1316525", "CBN 1276875"}},
        {"Defender of the Faith", // 2, developers from Missile Command
         {"CSW 9780", "JED 9080", "MJP 8380", "DRV 7860", "ACD 7290",
          "ASS 6930", "AAA 6460", "KMA 6190", "BWT 5860", "DFT 5600"}},
        {"Monkey's Paradise", // 3, developers from Millipede
         {"MEC 490", "MTS 455", "JDM 425", "FXL 395", "FMC 370",
          "KAT 345", "ACD 320", "DUG 305", "TOM 290", "EMV 280"}},
        {"Penetrator", // 4, developers from Tempest
         {"ZRB 9810", "TRB 8990", "EJD 8430", "HAN 7910", "SDL 7430",
          "DJQ 6950", "AGN 6550", "NJB 6200", "TIT 5870", "DES 5590"}},
        {"Space Monkey 3", // 5, developers from Gravitar
         {"AJF 55950", "BRD 51750", "SNR 47850", "RDA 44600", "ACD 41950",
          "IAN 39750", "ORR 37550", "BUM 35500", "TWC 33200", "FJR 31850"}},
        {"Badlands Revenge II", // 6, developers from Turkey Shoot
         {"CBN 980", "WPB 910", "ACD 840", "JIL 790", "CLS 730",
          "RPS 700", "POO 650", "TLH 610", "ZOE 580", "SAW 570"}},
        {"The Wizard's Ruin", // 7, developers from Venture
         {"KMA 779400", "OBI 725700", "MCH 671700", "VIC 634300", "MCK 589200",
          "ASS 556200", "LMK 516900", "HAI 492300", "OKB 461900", "MTS 442400"}},
        {"Race and Chase Street", // 8, developers from Spy Hunter
         {"CSW 317600", "DJQ 291835", "BFC 273545", "A55 255515", "MTS 237500",
          "RML 224335", "MVH 209775", "ZAP 199240", "TFL 192575", "GLC 181730"}},
        {"Race and Chase Bikes", // 9, developers from Spy Hunter
         {"JON 343470", "JCK 317785", "SJH 296545", "BFC 274520", "JDM 259910",
          "ACD 243430", "SJU 224780", "RJG 212615", "DAD 206385", "MTS 197885"}},
        {"Race and Chase Trucks", // 10, developers from Battlezone
         {"EMV 244845", "GJR 225435", "EGG 209570", "EDR 196315", "HAD 184230",
          "DJQ 171895", "MAX 164190", "TWC 153050", "MTS 145275", "KDW 141300"}},
        {"QUB3D", // 11, developers from Q*Bert
         {"CBN 10680", "CJT 9860", "WBD 9250", "GAH 8630", "NAB 8040",
          "POO 7570", "ACE 7150", "DDT 6690", "YLM 6470", "NJB 6200"}},
        {"Camhedz", // 12, developers from Robotron 2084
         {"DRV 98450", "CJM 90300", "ZUD 84100", "BKH 78200", "SUX 73700",
          "DJQ 69650", "TLH 64950", "JRS 62050", "MVH 59250", "LED 55600"}},
        {"Axe of Fury", // 13, AXE_OF_FURY_TABLE
         {"AXE 984"}},
    }};
}

std::map<int, ScoreTable> DefaultScoreTables()
{
    std::map<int, ScoreTable> tables;
    for (int board = 0; board < static_cast<int>(GAMES.size()); board++)
    {
        for (int i = 0; i < SCORE_PLACES; i++)
        {
            if (GAMES[board].Places[i]) // places not listed stay blank
                ParseScoreText(GAMES[board].Places[i], tables[board][i]);
        }
    }

    return tables;
}

const char* ScoreGameName(int board)
{
    return board >= 0 && board < static_cast<int>(GAMES.size()) ? GAMES[board].Name : "Another game";
}
