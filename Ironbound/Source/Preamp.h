#pragma once
#include <initializer_list>
#include "Biquad.h"
#include "FastMath.h"

// One high-gain preamp channel. Runs at the oversampled rate.
// Rhythm: tight, bright, mid-forward. Lead: fatter low-mids, mid hump, extra smooth/compressed stage.
struct Preamp
{
    void prepare (double osRate, bool isLead)
    {
        lead = isLead;
        bias = fastTanh (0.15f);
        couple.highPass   (osRate, 25.0, 0.707);
        bright.highShelf  (osRate, 1800.0, 0.707, lead ? 2.0 : 4.0);
        inter1Hp.highPass (osRate, lead ? 90.0 : 140.0, 0.707);
        inter1Lp.lowPass  (osRate, lead ? 6500.0 : 7500.0, 0.707);
        hump.peak         (osRate, 900.0, 0.8, 4.0);
        inter2Lp.lowPass  (osRate, lead ? 4800.0 : 5500.0, 0.707);
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &couple, &bright, &inter1Hp, &inter1Lp, &hump, &inter2Lp })
            f->reset();
    }

    inline float process (float v, float g1, float g2) noexcept
    {
        v = couple.process (v);
        v = bright.process (v);
        v = fastTanh (v * g1 + 0.15f) - bias;     // asymmetric stage 1
        v = inter1Hp.process (v);
        v = inter1Lp.process (v);
        if (lead) v = hump.process (v);
        v = fastTanh (v * g2);                    // stage 2
        v = inter2Lp.process (v);
        v = fastTanh (v * 1.8f) * 0.6f;           // stage 3
        if (lead) v = fastTanh (v * 2.2f) * 0.7f; // stage 4: extra sustain / compression for leads
        return v;
    }

    Biquad couple, bright, inter1Hp, inter1Lp, hump, inter2Lp;
    bool lead = false;
    float bias = 0.0f;
};
