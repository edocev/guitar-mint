#pragma once

#include "dsp/core/Realtime.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rig::dsp
{
struct Coefficients
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
};

/// Second-order filters after Robert Bristow-Johnson's cookbook. Frequencies are kept below half the sample rate.
class Design
{
public:
    explicit Design(double rate) noexcept : rate_(static_cast<float>(rate)) {}

    [[nodiscard]] Coefficients lowPass(float hz, float q) const noexcept
    {
        const Angle w = angle(hz, q);
        return scaled((1 - w.cos) / 2, 1 - w.cos, (1 - w.cos) / 2, 1 + w.alpha, -2 * w.cos, 1 - w.alpha);
    }
    [[nodiscard]] Coefficients highPass(float hz, float q) const noexcept
    {
        const Angle w = angle(hz, q);
        return scaled((1 + w.cos) / 2, -1 - w.cos, (1 + w.cos) / 2, 1 + w.alpha, -2 * w.cos, 1 - w.alpha);
    }
    [[nodiscard]] Coefficients peak(float hz, float q, float db) const noexcept
    {
        const Angle w = angle(hz, q);
        const float a = std::pow(10.0f, db / 40.0f);
        return scaled(1 + w.alpha * a, -2 * w.cos, 1 - w.alpha * a, 1 + w.alpha / a, -2 * w.cos, 1 - w.alpha / a);
    }
    [[nodiscard]] Coefficients lowShelf(float hz, float db) const noexcept { return shelf(hz, db, 1.0f); }
    [[nodiscard]] Coefficients highShelf(float hz, float db) const noexcept { return shelf(hz, db, -1.0f); }

private:
    struct Angle
    {
        float cos, alpha;
    };
    [[nodiscard]] Angle angle(float hz, float q) const noexcept
    {
        const float w = 2.0f * std::numbers::pi_v<float> * std::clamp(hz, 1.0f, rate_ * 0.45f) / rate_;
        return {std::cos(w), std::sin(w) / (2.0f * q)};
    }
    [[nodiscard]] Coefficients shelf(float hz, float db, float side) const noexcept
    {
        const Angle w = angle(hz, 0.70710678f);
        const float a = std::pow(10.0f, db / 40.0f);
        const float r = 2.0f * std::sqrt(a) * w.alpha;
        const float c = side * w.cos;
        return scaled(a * (a + 1 - (a - 1) * c + r), side * 2 * a * (a - 1 - (a + 1) * c),
                      a * (a + 1 - (a - 1) * c - r), a + 1 + (a - 1) * c + r, side * -2 * (a - 1 + (a + 1) * c),
                      a + 1 + (a - 1) * c - r);
    }
    static Coefficients scaled(float b0, float b1, float b2, float a0, float a1, float a2) noexcept
    {
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }
    float rate_;
};

class Biquad
{
public:
    void set(const Coefficients& c) noexcept { c_ = c; }
    void reset() noexcept { z1_ = z2_ = 0.0f; }
    float process(float x) noexcept RIG_NONBLOCKING
    {
        const float y = c_.b0 * x + z1_;
        z1_ = c_.b1 * x - c_.a1 * y + z2_;
        z2_ = c_.b2 * x - c_.a2 * y;
        return y;
    }

private:
    Coefficients c_;
    float z1_ = 0.0f, z2_ = 0.0f;
};

/// Gentle 6 dB per octave filter. Also smooths control values.
class OnePole
{
public:
    void setHz(double rate, float hz) noexcept
    {
        k_ = static_cast<float>(1.0 - std::exp(-2.0 * std::numbers::pi * static_cast<double>(hz) / rate));
    }
    void setSeconds(double rate, float seconds) noexcept
    {
        k_ = static_cast<float>(1.0 - std::exp(-1.0 / (rate * static_cast<double>(seconds))));
    }
    void reset(float value = 0.0f) noexcept { y_ = value; }
    float low(float x) noexcept RIG_NONBLOCKING { return y_ += (x - y_) * k_; }
    float high(float x) noexcept RIG_NONBLOCKING { return x - low(x); }
    [[nodiscard]] float value() const noexcept { return y_; }

private:
    float k_ = 1.0f, y_ = 0.0f;
};
} // namespace rig::dsp
