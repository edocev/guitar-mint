#include "app/files/Capture.h"

#include "app/files/CaptureCheck.h"
#include "dsp/effects/Effect.h"

#include <NAM/get_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <fstream>
#include <stdexcept>

namespace rig::app
{
namespace
{
class NamCapture final : public dsp::Capture
{
public:
    NamCapture(std::unique_ptr<nam::DSP> model, double sampleRate) : model_(std::move(model)), rate_(sampleRate)
    {
        // As loud as the built-in amps, if the file says how loud it is.
        gain_ =
            model_->HasLoudness()
                ? std::clamp(static_cast<float>(std::pow(10.0, (-16.0 - model_->GetLoudness()) / 20.0)), 0.05f, 20.0f)
                : 1.0f;
    }
    [[nodiscard]] double rate() const noexcept override { return rate_; }
    void process(std::span<float> samples) noexcept override
    {
        std::ranges::copy(samples, in_.begin());
        std::array<float*, 1> in{in_.data()};
        std::array<float*, 1> out{out_.data()};
        model_->process(in.data(), out.data(), static_cast<int>(samples.size()));
        for (std::size_t i = 0; i < samples.size(); ++i)
        {
            samples[i] = std::isfinite(out_[i]) ? out_[i] * gain_ : 0.0f;
        }
    }

private:
    std::unique_ptr<nam::DSP> model_;
    double rate_;
    float gain_ = 1.0f;
    std::array<float, dsp::tick> in_{}, out_{};
};
constexpr const char* unreadable = "This file could not be read as an amp capture";

/// Reads the file with a limit on its size and on how deep it nests, as copying a very deep one would use up the stack.
nlohmann::json parse(const std::filesystem::path& file)
{
    if (!std::filesystem::is_regular_file(file) || std::filesystem::file_size(file) > 64U << 20U)
    {
        throw std::runtime_error("not a capture");
    }
    std::ifstream in(file);
    return nlohmann::json::parse(in,
                                 [](int depth, nlohmann::json::parse_event_t, const nlohmann::json&)
                                 {
                                     if (depth > 32)
                                     {
                                         throw std::runtime_error("nested too deep");
                                     }
                                     return true;
                                 });
}
} // namespace

LoadedCapture loadCapture(const std::filesystem::path& file, double sampleRate)
{
    try
    {
        const nlohmann::json json = parse(file);
        if (!isSafeCapture(json))
        {
            return {nullptr, "This capture is damaged, or of a kind that is not supported"};
        }
        std::unique_ptr<nam::DSP> model = nam::get_dsp(json);
        if (model == nullptr || model->NumInputChannels() != 1 || model->NumOutputChannels() != 1)
        {
            return {nullptr, "This file is not a guitar amp capture"};
        }
        const double made = model->GetExpectedSampleRate() > 0.0 ? model->GetExpectedSampleRate() : 48000.0;
        if (made != sampleRate)
        {
            return {nullptr, "This capture needs a sample rate of " + std::to_string(std::lround(made / 1000.0)) +
                                 " kHz. Choose it in Settings."};
        }
        model->Reset(sampleRate, static_cast<int>(dsp::tick));
        return {std::make_unique<NamCapture>(std::move(model), sampleRate), {}};
    }
    catch (const std::exception&) // damaged, too new, or not a .nam file at all
    {
        return {nullptr, unreadable};
    }
}
} // namespace rig::app
