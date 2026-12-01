/*
BEGIN_JUCE_MODULE_DECLARATION

 ID:                 triad_dsp
 vendor:             Triad
 version:            1.0.0
 name:               Triad shared DSP
 description:        Overdrive, EQ, compressor and delay cores shared by the Sonic Lab plugins
 license:            Proprietary
 dependencies:       juce_dsp
 minimumCppStandard: 17

END_JUCE_MODULE_DECLARATION
*/

#pragma once
#define TRIAD_DSP_H_INCLUDED

#include <juce_dsp/juce_dsp.h>

#include "OverdriveDesign.h"
#include "OverdriveCore.h"
#include "EqDesign.h"
#include "EqCore.h"
#include "CompDesign.h"
#include "CompCore.h"
#include "DelayDesign.h"
#include "DelayCore.h"
