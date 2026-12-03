#pragma once
// Aquanode Modular - Resonate
#include <cmath>
#include <vector>
#include <algorithm>
#include "ResFitTables.h"

namespace ResModel
{
static constexpr double kRefRate = 48000.0;
static constexpr double kPi = 3.14159265358979323846;

inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline void colorPoles(double color, double note, double& p1, double& p2)
{

    const double u = clampd(color, 0.0, 100.0) / 100.0;
    const double v = (clampd(note, 24.0, 84.0) - 48.0) / 24.0;
    const double b[ResFit::kSurfN] = { 1.0, u, v, u*u, u*v, v*v, u*u*u, u*u*v, u*v*v, v*v*v, u*u*u*u, u*u*u*u*u };
    double qa1 = 0, qa2 = 0, qb1 = 0, qb2 = 0;
    for (int i = 0; i < ResFit::kSurfN; ++i)
    {
        qa1 += ResFit::kPole1[i] * b[i];  qa2 += ResFit::kPole2[i] * b[i];
        qb1 += ResFit::kPole1B[i] * b[i]; qb2 += ResFit::kPole2B[i] * b[i];
    }
    double t = clampd((color - 40.0) / 30.0, 0.0, 1.0);
    t = t * t * (3.0 - 2.0 * t);
    p1 = (1.0 - t) * (1.0 - std::exp(qa1)) + t * (1.0 - std::exp(qb1));
    p2 = (1.0 - t) * std::tanh(qa2) + t * std::tanh(qb2);
}

inline double remapPole(double p, double sampleRate)
{
    const double r = kRefRate / sampleRate;
    if (p >= 0.0) return std::pow(std::max(p, 1e-12), r);
    return p * r;
}

inline double tuningDelta(double note, double color)
{
    const double n = clampd(note, 24.0, 84.0), c = clampd(color, 0.0, 100.0);
    int i = 0; while (i < 4 && n > ResFit::kDeltaNotes[i + 1]) ++i;
    int j = 0; while (j < 10 && c > ResFit::kDeltaCols[j + 1]) ++j;
    const double tn = (n - ResFit::kDeltaNotes[i]) / double(ResFit::kDeltaNotes[i + 1] - ResFit::kDeltaNotes[i]);
    const double tc = (c - ResFit::kDeltaCols[j]) / double(ResFit::kDeltaCols[j + 1] - ResFit::kDeltaCols[j]);
    const double a = ResFit::kDelta[i][j] * (1 - tc) + ResFit::kDelta[i][j + 1] * tc;
    const double b = ResFit::kDelta[i + 1][j] * (1 - tc) + ResFit::kDelta[i + 1][j + 1] * tc;
    return a * (1 - tn) + b * tn;
}

inline double lnMinusLnG(double x)
{
    const double lx = std::log(x);
    double y = 0.0;
    for (int i = 0; i < 6; ++i) y = y * lx + ResFit::kDecayPoly[i];
    return y;
}
inline double universalGain(double x)
{
    if (x <= 0.0) return 0.0;
    const double xLo = 10.0, xHi = 200.0;
    if (x < xLo)
    {
        const double gLo = std::exp(-std::exp(lnMinusLnG(xLo)));
        const double c = xLo * xLo * (1.0 - gLo) / gLo;
        return x * x / (x * x + c);
    }
    if (x > xHi)
    {
        const double C = std::exp(lnMinusLnG(xHi)) * xHi * xHi;
        return std::exp(-C / (x * x));
    }
    return std::exp(-std::exp(lnMinusLnG(x)));
}
inline double loopGain(double decay, double note, bool constMode)
{
    decay = clampd(decay, 0.0, 100.0);
    if (!constMode)
        return universalGain(decay * std::pow(2.0, (note - 24.0) / 48.0));
    const double x = decay * std::pow(2.0, (note - ResFit::kConstN0) / 24.0 * ResFit::kConstB);
    const double g = universalGain(x);
    if (g <= 0.0) return 0.0;
    return std::exp(ResFit::kConstK * std::log(g));
}

struct InputStage
{
    double c = 0.9581, x1 = 0.0, y1 = 0.0;
    void prepare(double sampleRate)
    {
        const double fc = 327.0;
        const double K = std::tan(kPi * fc / sampleRate);
        c = (1.0 - K) / (1.0 + K);
        reset();
    }
    void reset() { x1 = y1 = 0.0; }
    inline float process(float x)
    {
        const double y = 0.5 * (1.0 + c) * (double(x) - x1) + c * y1;
        x1 = x; y1 = y;
        return float(0.25 * y);
    }
};

struct InputBiquad
{
    enum Type { LP = 0, HP = 1, BP = 2, Notch = 3 };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(int type, double freq, double sampleRate)
    {
        freq = clampd(freq, 10.0, 0.45 * sampleRate);
        const double w0 = 2.0 * kPi * freq / sampleRate, cw = std::cos(w0), sw = std::sin(w0);
        const double Q = (type == LP || type == HP) ? 0.70710678 : (2.0 / 3.0);
        const double alpha = sw / (2.0 * Q);
        double B0, B1, B2, A0 = 1 + alpha, A1 = -2 * cw, A2 = 1 - alpha;
        switch (type)
        {
            case LP:    B0 = (1 - cw) / 2; B1 = 1 - cw;  B2 = (1 - cw) / 2; break;
            case HP:    B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2; break;
            case BP:    B0 = alpha;        B1 = 0;       B2 = -alpha;       break;
            default:    B0 = 1;            B1 = -2 * cw; B2 = 1;            break;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void reset() { z1 = z2 = 0; }
    inline float process(float xf)
    {
        const double x = xf, y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return float(y);
    }
};

struct Voice
{
    static constexpr int kBufSize = 1 << 16;
    std::vector<float> buf;
    int w = 0;
    double sampleRate = 48000.0;

    double D = 100.0, g = 0.0, p1 = 0.0, p2 = 0.0, sign = 1.0;

    double a1 = 0, a2 = 0;
    double l1 = 0, l2 = 0;
    double yPrev = 0;
    double apX1 = 0, apY1 = 0;

    void prepare(double sr)
    {
        sampleRate = sr;
        buf.assign(kBufSize, 0.0f);
        reset();
    }
    void reset()
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
        w = 0; a1 = a2 = l1 = l2 = yPrev = 0.0; apX1 = apY1 = 0.0;
    }

    void setParams(double note, double decay, double color, bool constMode, bool modeB)
    {
        const double f0 = 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
        const double P = sampleRate / clampd(f0, 1.0, 0.45 * sampleRate);

        double q1, q2; colorPoles(color, note, q1, q2);
        p1 = remapPole(q1, sampleRate); p2 = remapPole(q2, sampleRate);

        g = loopGain(decay, note, constMode);
        sign = modeB ? -1.0 : 1.0;

        const double wv = 2.0 * kPi / P;
        auto onePolePD = [wv](double p) { return std::atan2(p * std::sin(wv), 1.0 - p * std::cos(wv)) / wv; };
        const double pdF = 1.0 + onePolePD(p1) + onePolePD(p2);

        const double delta = tuningDelta(note, color) * (sampleRate / kRefRate);
        const double T = P + delta;
        D = clampd(T - 1.0 - pdF, 0.5, double(kBufSize - 4));
    }

    inline float process(float u)
    {
        const double win = double(u) + sign * g * yPrev;
        buf[w] = float(win);

        const int m = kBufSize - 1;
        const int di = int(D - 0.5);
        const double d = D - di;
        const double a = (1.0 - d) / (1.0 + d);
        const double xi = buf[(w - di) & m];
        const double r = a * xi + apX1 - a * apY1;
        apX1 = xi; apY1 = r;
        w = (w + 1) & m;

        const double s = 0.25 * (r + 2.0 * a1 + a2);
        a2 = a1; a1 = r;
        l1 = (1.0 - p1) * s + p1 * l1;
        l2 = (1.0 - p2) * l1 + p2 * l2;
        yPrev = l2;
        return float(l2);
    }
};
}
