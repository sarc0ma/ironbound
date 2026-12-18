#pragma once
#include <cmath>
#include <algorithm>

// Allocation-free RBJ biquad (transposed direct form II), safe to retune on the audio thread.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0f; }

    void lowPass (double sr, double f, double q)
    {
        double c, s; prep (sr, f, c, s);
        const double alpha = s / (2.0 * q);
        set ((1.0 - c) * 0.5, 1.0 - c, (1.0 - c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }

    void highPass (double sr, double f, double q)
    {
        double c, s; prep (sr, f, c, s);
        const double alpha = s / (2.0 * q);
        set ((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }

    void peak (double sr, double f, double q, double dB)
    {
        double c, s; prep (sr, f, c, s);
        const double A = std::pow (10.0, dB / 40.0);
        const double alpha = s / (2.0 * q);
        set (1.0 + alpha * A, -2.0 * c, 1.0 - alpha * A, 1.0 + alpha / A, -2.0 * c, 1.0 - alpha / A);
    }

    void lowShelf (double sr, double f, double q, double dB)
    {
        double c, s; prep (sr, f, c, s);
        const double A = std::pow (10.0, dB / 40.0);
        const double sq = 2.0 * std::sqrt (A) * (s / (2.0 * q));
        set (A * ((A + 1) - (A - 1) * c + sq),
             2.0 * A * ((A - 1) - (A + 1) * c),
             A * ((A + 1) - (A - 1) * c - sq),
             (A + 1) + (A - 1) * c + sq,
             -2.0 * ((A - 1) + (A + 1) * c),
             (A + 1) + (A - 1) * c - sq);
    }

    void highShelf (double sr, double f, double q, double dB)
    {
        double c, s; prep (sr, f, c, s);
        const double A = std::pow (10.0, dB / 40.0);
        const double sq = 2.0 * std::sqrt (A) * (s / (2.0 * q));
        set (A * ((A + 1) + (A - 1) * c + sq),
             -2.0 * A * ((A - 1) + (A + 1) * c),
             A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq,
             2.0 * ((A - 1) - (A + 1) * c),
             (A + 1) - (A - 1) * c - sq);
    }

private:
    static void prep (double sr, double f, double& c, double& s)
    {
        constexpr double pi = 3.14159265358979323846;
        f = std::clamp (f, 10.0, sr * 0.45);
        const double w0 = 2.0 * pi * f / sr;
        c = std::cos (w0);
        s = std::sin (w0);
    }

    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
};
