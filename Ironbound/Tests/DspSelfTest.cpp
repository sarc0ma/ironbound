// Standalone self-test for Ironbound's DSP (no JUCE needed).
// Build: g++ -std=c++17 -O2 Tests/DspSelfTest.cpp -o dsptest && ./dsptest
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "../Source/FastMath.h"
#include "../Source/Biquad.h"
#include "../Source/Preamp.h"

namespace
{
    int failures = 0;

    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("  [%s] %s  (%.5g)\n", ok ? " OK " : "FAIL", what, value);
        if (! ok) ++failures;
    }

    double magDb (const Biquad& b, double sr, double f)
    {
        const double w = 2.0 * 3.14159265358979323846 * f / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = (double) b.b0 + (double) b.b1 * z1 + (double) b.b2 * z2;
        const auto den = 1.0 + (double) b.a1 * z1 + (double) b.a2 * z2;
        return 20.0 * std::log10 (std::abs (num / den));
    }

    // Reference preamp with std::tanh, same topology as Preamp.h, to measure the audible effect of fastTanh
    struct RefPreamp
    {
        Biquad couple, bright, i1h, i1l, hump, i2l; bool lead = false; float bias = 0;
        void prepare (double sr, bool l)
        {
            lead = l; bias = std::tanh (0.15f);
            couple.highPass (sr, 25.0, 0.707); bright.highShelf (sr, 1800.0, 0.707, lead ? 2.0 : 4.0);
            i1h.highPass (sr, lead ? 90.0 : 140.0, 0.707); i1l.lowPass (sr, lead ? 6500.0 : 7500.0, 0.707);
            hump.peak (sr, 900.0, 0.8, 4.0); i2l.lowPass (sr, lead ? 4800.0 : 5500.0, 0.707);
        }
        float process (float v, float g1, float g2)
        {
            v = couple.process (v); v = bright.process (v);
            v = std::tanh (v * g1 + 0.15f) - bias; v = i1h.process (v); v = i1l.process (v);
            if (lead) v = hump.process (v);
            v = std::tanh (v * g2); v = i2l.process (v);
            v = std::tanh (v * 1.8f) * 0.6f;
            if (lead) v = std::tanh (v * 2.2f) * 0.7f;
            return v;
        }
    };
}

int main()
{
    const double pi = 3.14159265358979323846;

    std::puts ("1) fastTanh accuracy");
    {
        double maxErr = 0, maxErrSmall = 0; bool bounded = true;
        for (double x = -12.0; x <= 12.0; x += 0.0005)
        {
            const double e = std::abs ((double) fastTanh ((float) x) - std::tanh (x));
            maxErr = std::max (maxErr, e);
            if (std::abs (x) < 3.0) maxErrSmall = std::max (maxErrSmall, e);
            if (std::abs (fastTanh ((float) x)) > 1.0001f) bounded = false;
        }
        check (maxErrSmall < 2e-4, "max error |x|<3", maxErrSmall);
        check (maxErr < 2e-3, "max error over [-12,12]", maxErr);
        check (bounded, "never exceeds +-1.0001");
        check (fastTanh (0.0f) == 0.0f, "tanh(0) == 0");
        check (std::abs (fastTanh (0.37f) + fastTanh (-0.37f)) < 1e-7f, "odd symmetry");
    }

    std::puts ("2) Biquad responses vs RBJ theory (sr = 192 kHz)");
    {
        const double sr = 192000.0; Biquad b;
        b.lowPass (sr, 1000.0, 0.7071068);  check (std::abs (magDb (b, sr, 1000.0) + 3.0103) < 0.05, "LPF -3 dB at fc", magDb (b, sr, 1000.0));
        check (std::abs (magDb (b, sr, 20.0)) < 0.01, "LPF flat at 20 Hz");
        b.highPass (sr, 1000.0, 0.7071068); check (std::abs (magDb (b, sr, 1000.0) + 3.0103) < 0.05, "HPF -3 dB at fc", magDb (b, sr, 1000.0));
        check (std::abs (magDb (b, sr, 20000.0)) < 0.05, "HPF flat at 20 kHz");
        b.peak (sr, 1000.0, 1.0, 6.0);      check (std::abs (magDb (b, sr, 1000.0) - 6.0) < 0.05, "Peak +6 dB at f0", magDb (b, sr, 1000.0));
        check (std::abs (magDb (b, sr, 30.0)) < 0.1, "Peak ~0 dB far away");
        b.peak (sr, 1000.0, 1.0, -6.0);     check (std::abs (magDb (b, sr, 1000.0) + 6.0) < 0.05, "Peak -6 dB at f0", magDb (b, sr, 1000.0));
        b.lowShelf (sr, 200.0, 0.7071068, 6.0);  check (std::abs (magDb (b, sr, 20.0) - 6.0) < 0.1, "Low shelf +6 dB at 20 Hz", magDb (b, sr, 20.0));
        check (std::abs (magDb (b, sr, 15000.0)) < 0.1, "Low shelf ~0 dB at 15 kHz");
        b.highShelf (sr, 4000.0, 0.7071068, 6.0); check (std::abs (magDb (b, sr, 20000.0) - 6.0) < 0.2, "High shelf +6 dB at 20 kHz", magDb (b, sr, 20000.0));
        check (std::abs (magDb (b, sr, 100.0)) < 0.1, "High shelf ~0 dB at 100 Hz");
    }

    std::puts ("3) float biquad precision at very low cutoff (25 Hz HPF @ 192 kHz, input -60 dBFS noise)");
    {
        Biquad f; f.highPass (192000.0, 25.0, 0.707);
        double dz1 = 0, dz2 = 0;
        const double b0 = f.b0, b1 = f.b1, b2 = f.b2, a1 = f.a1, a2 = f.a2;
        std::mt19937 rng (1); std::uniform_real_distribution<float> d (-0.001f, 0.001f);
        double err = 0, sig = 0;
        for (int i = 0; i < 192000 * 5; ++i)
        {
            const float x = d (rng);
            const float yf = f.process (x);
            const double yd = b0 * x + dz1; dz1 = b1 * x - a1 * yd + dz2; dz2 = b2 * x - a2 * yd;
            err += (yf - yd) * (yf - yd); sig += yd * yd;
        }
        const double n = 192000.0 * 5.0;
        const double errFloorDbfs = 10.0 * std::log10 (std::max (err / n, 1e-300));
        std::printf ("  signal %.1f dBFS rms, SNR vs double %.1f dB\n", 10.0 * std::log10 (sig / n), 10.0 * std::log10 (sig / std::max (err, 1e-300)));
        check (errFloorDbfs < -110.0, "float rounding error floor below -110 dBFS (below 16/20-bit noise)", errFloorDbfs);
    }

    std::puts ("4) Preamp stability and bounds (worst-case gains, both channels)");
    for (int lead = 0; lead < 2; ++lead)
    {
        Preamp p; p.prepare (192000.0, lead == 1);
        const float g1 = lead ? 100.0f : 63.0f, g2 = lead ? 15.8f : 10.0f;
        double peak = 0; bool finite = true; double sumAbs = 0;
        std::mt19937 rng (7); std::uniform_real_distribution<float> n (-1.0f, 1.0f);
        const float amps[] = { 0.0001f, 0.01f, 0.2f, 1.0f, 4.0f };
        for (float a : amps)
            for (int i = 0; i < 192000; ++i)
            {
                const float x = a * (0.7f * std::sin (2.0f * (float) pi * 110.0f * (float) i / 192000.0f) + 0.3f * n (rng));
                const float y = p.process (x, g1, g2);
                if (! std::isfinite (y)) finite = false;
                peak = std::max (peak, (double) std::abs (y)); sumAbs += std::abs (y);
            }
        check (finite, lead ? "lead: all samples finite" : "rhythm: all samples finite");
        check (peak < (lead ? 0.71 : 0.61), lead ? "lead: output bounded (<0.7)" : "rhythm: output bounded (<0.6)", peak);
    }

    std::puts ("5) fastTanh vs std::tanh through the whole preamp (audible difference)");
    {
        for (int lead = 0; lead < 2; ++lead)
        {
            Preamp a; RefPreamp r; a.prepare (192000.0, lead == 1); r.prepare (192000.0, lead == 1);
            const float g1 = lead ? 60.0f : 30.0f, g2 = lead ? 8.0f : 5.0f;
            double err = 0, sig = 0;
            for (int i = 0; i < 192000 * 2; ++i)
            {
                const float x = 0.3f * std::sin (2.0f * (float) pi * 196.0f * (float) i / 192000.0f);
                const float ya = a.process (x, g1, g2), yr = r.process (x, g1, g2);
                err += (double) (ya - yr) * (ya - yr); sig += (double) yr * yr;
            }
            const double diffDb = 10.0 * std::log10 (std::max (err, 1e-30) / sig);
            check (diffDb < -45.0, lead ? "lead: difference below -45 dB" : "rhythm: difference below -45 dB", diffDb);
        }
    }

    std::puts ("6) Speed (192 kHz = 48 kHz x4 oversampling, one channel)");
    {
        const int N = 192000 * 10;
        std::vector<float> in ((size_t) N), out ((size_t) N);
        std::mt19937 rng (3); std::uniform_real_distribution<float> n (-0.3f, 0.3f);
        for (auto& s : in) s = n (rng);

        Preamp p; p.prepare (192000.0, true);
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < N; ++i) out[(size_t) i] = p.process (in[(size_t) i], 40.0f, 6.0f);
        const double tNew = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

        RefPreamp r; r.prepare (192000.0, true);
        t0 = std::chrono::steady_clock::now();
        float sink = 0;
        for (int i = 0; i < N; ++i) sink += r.process (in[(size_t) i], 40.0f, 6.0f);
        const double tOld = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

        std::printf ("  std::tanh preamp : %.3f s for 10 s of audio  (%.2f%% of one core)  [%g]\n", tOld, tOld * 10.0, (double) sink);
        std::printf ("  fastTanh preamp  : %.3f s for 10 s of audio  (%.2f%% of one core)  [%g]\n", tNew, tNew * 10.0, (double) out[(size_t) N - 1]);
        // Informational only: timings vary between CPUs/compilers, so this never fails the test run
        std::printf ("  speed-up with fastTanh: x%.2f %s\n", tOld / tNew, tNew < tOld ? "" : "(no gain on this machine/compiler)");
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL DSP CHECKS PASSED" : "DSP CHECKS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
