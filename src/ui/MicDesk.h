#pragma once

#include "app/RigModel.h"
#include "ui/Controls.h"

#include <memory>

namespace rig::ui
{
/// The mic channel: a big live/muted sign and a fader desk. Sections that are off fold their faders away.
class MicDesk final : public juce::Component
{
public:
    explicit MicDesk(app::RigModel& model);
    void sync(bool animate);
    void setMuted(bool muted);
    void show(const Levels& levels);

    [[nodiscard]] Key& muteKey() noexcept { return mute_; }
    [[nodiscard]] Key& hearKey() noexcept { return hear_; }
    [[nodiscard]] Key& heading(app::MicId id) { return *sections_.at(static_cast<std::size_t>(id)).heading; }
    [[nodiscard]] Dial& dial(app::MicId id, std::size_t i)
    {
        return *sections_.at(static_cast<std::size_t>(id)).faders.at(i);
    }
    [[nodiscard]] juce::String sign() const { return muted_ ? "You are muted" : "Calls can hear you"; }

    std::function<void()> onMute;
    std::function<void(bool)> onHear;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct Section
    {
        const app::MicSpec* spec = nullptr;
        std::unique_ptr<Key> heading;
        std::vector<std::unique_ptr<Dial>> faders;
        int x = 0;
    };
    app::RigModel& model_;
    std::vector<Section> sections_;
    LadderMeter ladder_;
    Key mute_, hear_;
    bool muted_ = false;
    float glow_ = 0.0f;
    Picture desk_, sign_, signGlass_;
};
} // namespace rig::ui
