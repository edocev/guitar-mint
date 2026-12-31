#pragma once

#include "app/RigModel.h"
#include "ui/Controls.h"

#include <map>
#include <memory>

namespace rig::ui
{
/// One pedal: knobs, name, options and footswitch. Its bounds include room for the shadow.
class PedalView final : public juce::Component
{
public:
    static constexpr int margin = 26;
    static constexpr int height = 352;

    PedalView(app::RigModel& model, app::EffectId id);
    void sync(int number, bool animate);
    void setLifted(bool lifted);
    void setLamp(float brightness) { switch_.setLamp(brightness); }

    [[nodiscard]] app::EffectId id() const noexcept { return spec_.id; }
    [[nodiscard]] Footswitch& footswitch() noexcept { return switch_; }
    [[nodiscard]] Key& handle() noexcept { return name_; }
    [[nodiscard]] Key& options() noexcept { return dots_; }
    [[nodiscard]] Dial& dial(std::size_t i) { return *dials_.at(i); }
    [[nodiscard]] juce::Rectangle<int> body() const { return getLocalBounds().reduced(margin); }

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool hitTest(int x, int y) override { return body().contains(x, y); }

private:
    app::RigModel& model_;
    const app::EffectSpec& spec_;
    std::vector<std::unique_ptr<Dial>> dials_;
    Key name_, dots_;
    Footswitch switch_;
    Picture picture_;
    bool lifted_ = false;
};

/// The amp. Each type has its own cabinet, faceplate, knobs and valve window.
class AmpPanel final : public juce::Component
{
public:
    static constexpr int margin = 26;
    static constexpr int height = 202;

    explicit AmpPanel(app::RigModel& model);
    void sync(bool animate);
    void setLevel(float level);
    /// The names of the player's own files, or nothing.
    void showFiles(const juce::String& capture, const juce::String& cabinet);
    std::function<void()> onOpenCapture,
        onOpenCabinet; // choosing the player's own when there is no file yet, or another
    [[nodiscard]] Footswitch& footswitch() noexcept { return switch_; }
    [[nodiscard]] Dial& dial(std::size_t control) { return *dials_.at(control); }
    [[nodiscard]] Key& option(std::size_t control) { return *options_.at(control); } // growl and bite
    [[nodiscard]] DropDown& amps() noexcept { return amp_; }
    [[nodiscard]] DropDown& cabinets() noexcept { return cabinet_; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void fillMenus();
    [[nodiscard]] juce::Rectangle<int> body() const { return getLocalBounds().reduced(margin); }
    [[nodiscard]] juce::Rectangle<int> window() const;

    app::RigModel& model_;
    juce::String captureFile_, cabinetFile_;
    DropDown amp_, cabinet_;
    std::map<std::size_t, std::unique_ptr<Dial>> dials_; // by control
    std::map<std::size_t, std::unique_ptr<Key>> options_;
    Footswitch switch_;
    app::AmpLook look_ = app::AmpLook::capture;
    float level_ = 0.0f;
    Picture cabinetPicture_, cold_, hot_, front_;
};

/// The whole guitar signal path: pedals, amp, pedals.
class PedalBoard final : public juce::Component
{
public:
    explicit PedalBoard(app::RigModel& model);
    void sync(bool animate);
    void show(const Levels& levels, float seconds);

    [[nodiscard]] PedalView* pedal(app::EffectId id);
    [[nodiscard]] AmpPanel& amp() noexcept { return amp_; }
    [[nodiscard]] Key& addKey(app::Side side) noexcept { return side == app::Side::beforeAmp ? addBefore_ : addAfter_; }

    void dragTo(app::EffectId id, juce::Point<int> where); // board coordinates
    void drop();

    void paint(juce::Graphics& g) override;
    void resized() override { layout(false); }

private:
    struct Rows
    {
        std::vector<app::EffectId> before, after;
        friend bool operator==(const Rows&, const Rows&) = default;
    };
    void layout(bool animate);
    void showOptions(app::EffectId id);
    void showAddMenu(app::Side side);
    [[nodiscard]] const Rows& rows() const { return dragging_ ? preview_ : placed_; }

    app::RigModel& model_;
    std::map<app::EffectId, std::unique_ptr<PedalView>> pedals_;
    AmpPanel amp_;
    Key addBefore_, addAfter_;
    Rows placed_, preview_;
    bool dragging_ = false;
    app::EffectId dragged_ = app::EffectId::gate;
    std::map<app::EffectId, juce::Rectangle<int>> targets_;
    int afterX_ = 0;
    std::array<double, app::effectCount> phase_{}; // where each blinking lamp is in its cycle
};
} // namespace rig::ui
