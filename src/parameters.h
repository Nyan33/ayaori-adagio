// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "ayplug.h"
namespace adagio {
enum Control : uint32_t { Tone, Touch, Length, Action, Space, Width, Level, Sustain, Count };
inline constexpr AyParam knobs[Count]={
    {5101,0,AY_AUTOMATE,0,1,.48f,"Tone","Voicing",nullptr},
    {5102,0,AY_AUTOMATE,0,1,.50f,"Touch","Voicing",nullptr},
    {5103,0,AY_AUTOMATE,0,1,.46f,"Release","Voicing",nullptr},
    {5104,0,AY_AUTOMATE,0,1,.29f,"Action","Mechanics",nullptr},
    {5105,0,AY_AUTOMATE,0,1,.32f,"Space","Ambience",nullptr},
    {5106,0,AY_AUTOMATE,0,1,.74f,"Width","Ambience",nullptr},
    {5107,0,AY_AUTOMATE,0,1,.72f,"Level","Output",nullptr},
    {5108,0,AY_AUTOMATE,0,1,0.f,"Pedal","Mechanics",nullptr}
};
}
