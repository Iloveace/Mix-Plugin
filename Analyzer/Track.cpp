#include <iostream>
#include <JuceHeader.h>
#include <ebur128.h>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>
#include "ProWav.h"


class Track
{
public:
        
private:
    struct DrumStems
    {
        ProWav fullMix;
        ProWav crash;
        ProWav hiHat;
        ProWav kick;
        ProWav ride;
        ProWav snare;
        ProWav toms;
    };

    // These will be initialized with their audio files when we add the constructor.
    ProWav fullMix;
    ProWav vocals;
    ProWav bass;
    ProWav other;
    DrumStems drums;
};
