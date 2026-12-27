// The speech table of Speed.exe 1.4 in the text form of audio/speech.h: which event a menu situation asks for. It holds
// numbers only, no audio and no text. Checking it in was decided on the card (NFS-5784). Sources: lines per event
// 0x6f6bc8, briefing 0x6fa5d0, rival 0x4c5200 with 0x6f8728, result 0x6fa738, junkman
// 0x4c6c00, samantha 0x4c76d0, screen 0x6fa7f0 with the flag bits of
// 0x7469c0 and 0x50a898, cover 0x744ab0 with 0x6f88f8 and 0x6f8728.
#include "audio/speech.h"

namespace nfsu::audio {
namespace {

constexpr const char* kTable = R"(
lines 1 7 5 1 8 2 1 5 4 5 2 6 3 2 1 6 6 5 5 7 1 1 6 3 2 3 4 4 2 4 2 3 2 1 2 2 2 2 1 3 3 5 1 4 6 3 3 3 4 3 3 3 3 3 3 3 3 3 1 3 3 4 1 1 1 1 1 2 1 1 1 1 1 1 1 1 1 1 1 1 1 3 1 1 1 3 3 1 1 23 4 5 3 4 2
briefing 78 13
briefing 27 0
briefing 43 1
briefing 57 2
briefing 94 3
briefing 110 4
briefing 3 6
briefing 13 7
briefing 25 8
briefing 57 9
briefing 109 11
briefing 1 14
briefing 16 15
briefing 19 16
briefing 45 17
briefing 59 18
briefing 59 19
briefing 80 20
briefing 95 21
briefing 7 23
briefing 26 25
briefing 68 52
briefing 85 29
briefing 97 31
briefing 4 33
briefing 11 34
briefing 21 35
briefing 46 36
briefing 62 37
briefing 76 38
briefing 32 40
briefing 37 41
briefing 75 42
briefing 96 43
briefing 107 44
briefing 6 46
briefing 15 47
briefing 47 52
briefing 112 61
briefing 77 59
briefing 29 90
briefing 36 91
briefing 79 92
briefing 108 93
rival 19 5
rival 25 0
rival 37 16
rival 40 18
rival 55 7
rival 59 9
rival 86 18
rival 102 21
rival 112 13
result 110 5
result 109 12
result 106 22
result 107 45
result 76 39
result 19 49
result 22 50
result 42 51
result 50 54
result 63 55
result 65 56
result 67 57
result 73 58
result 108 94
result 59 19
junkman 7 24
junkman 26 26
junkman 97 32
samantha 15 48
samantha 47 53
samantha 68 53
samantha 77 60
screen MU_GaragePartsCategoryVisual.fng 63
screen MU_GaragePaintMod.fng 74
screen MU_GarageVinylLayerV2.fng 84
screen MU_GarageDecals_Zone.fng 68
screen MU_Garage.fng 67
screen MU_UG_MagazineScreen.fng 71
screen MU_UG_MapScreen.fng 72
screen MU_GaragePerformanceCategory.fng 75
screen MU_UG_RankScreen.fng 76
screen MU_UG_StatsScreen.fng 78
screen MU_UG_ChooseCareerCar.fng 65
screen MU_UG_ChooseCareerCar.fng:2 66
screen MU_GaragePartsChooseVisual.fng 85
screen MU_UG_TradeCareerCar.fng 81
screen MU_GaragePerformanceTuner.fng:0 88
screen MU_GaragePerformanceTuner.fng:1 79
screen MU_GaragePerformanceTuner.fng:2 70
screen MU_GaragePerformanceTuner.fng:3 83
screen MU_GaragePerformanceTuner.fng:4 73
screen MU_GaragePerformanceTuner.fng:5 69
screen MU_GaragePerformanceTuner.fng:6 82
screen MU_GaragePerformanceTuner.fng:7 80
screen MU_GaragePerformanceTuner.fng:8 64
cover 16e178f7 0
cover 16e178f8 16
cover 16e178f9 9
cover 16e178fa 18
cover 16e178fb 7
cover 16e178fd 9
cover f31097c5 21
cover f31097c6 13
cover 1b94a9cd -1
cover 1b94a9ce 7
cover 1b94a9cf -1
cover 1b94a9d0 -1
cover 1b94a9d1 -1
cover 1b94a9d2 -1
cover 1b94a9d3 21
cover 1b94a9d4 -1
cover 1b94a9d5 16
cover 8e29e39d 18
cover 8e29e39e 9
cover 8e29e3a0 9
cover 8e29e3a1 21
cover 8e29e3a2 -1
cover 8e29e3a3 9
cover 001a076f 5
)";

}  // namespace

const SpeechTable& original_speech_table() {
    static const SpeechTable table = SpeechTable::parse(kTable);
    return table;
}

}  // namespace nfsu::audio
