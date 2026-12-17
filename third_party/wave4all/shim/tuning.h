/* wave4all: stand-in for Vital's Tuning (file loading needs JUCE). Equal temperament for now. */
#pragma once
#include "common.h"
class Tuning {
  public:
    vital::mono_float convertMidiNote(int note) const { return (vital::mono_float)note; }
};
