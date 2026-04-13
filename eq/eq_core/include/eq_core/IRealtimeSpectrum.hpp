#pragma once

namespace eq_core
{

class IRealtimeSpectrum
{
public:
    virtual ~IRealtimeSpectrum() = default;

    // Fills `output` with up to `maxBins` linear magnitude values (0.0–1.0).
    // Returns true if fresh data was available.
    virtual bool getSpectrum(float* output, int maxBins) const = 0;

    virtual int getNumBins() const = 0;
    virtual float getSampleRate() const = 0;
};

} // namespace eq_core
