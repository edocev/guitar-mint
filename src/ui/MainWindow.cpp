#include "ui/MainWindow.h"

#include "app/AppInfo.h"
#include "ui/MainView.h"

#include <memory>

namespace rig::ui
{
namespace
{
/// Keeps the design's proportions and scales it to the window.
class Stage final : public juce::Component
{
public:
    Stage(bool demo, app::Sound* sound) : view_(demo, sound)
    {
        addAndMakeVisible(view_);
        setSize(MainView::designWidth, MainView::designHeight);
    }
    void resized() override
    {
        const float scale = juce::jmin(static_cast<float>(getWidth()) / static_cast<float>(MainView::designWidth),
                                       static_cast<float>(getHeight()) / static_cast<float>(MainView::designHeight));
        const float x = (static_cast<float>(getWidth()) - scale * static_cast<float>(MainView::designWidth)) / 2.0f;
        const float y = (static_cast<float>(getHeight()) - scale * static_cast<float>(MainView::designHeight)) / 2.0f;
        view_.setTransform(juce::AffineTransform::scale(scale).translated(x, y));
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff191c1b)); }

private:
    MainView view_;
};
} // namespace

MainWindow::MainWindow(bool demo, app::Sound* sound)
    : DocumentWindow(app::productName(), juce::Colour(0xff191c1b), DocumentWindow::allButtons)
{
    setUsingNativeTitleBar(true);
    setContentOwned(std::make_unique<Stage>(demo, sound).release(), true);
    setResizable(true, false);
    double fit = 1.0;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const juce::Rectangle<float> room = display->userBounds.reduced(10.0f, 30.0f); // space for the title bar
        fit = juce::jmin(1.0, static_cast<double>(room.getWidth()) / MainView::designWidth,
                         static_cast<double>(room.getHeight()) / MainView::designHeight);
    }
    if (auto* limits = getConstrainer())
    {
        limits->setFixedAspectRatio(static_cast<double>(MainView::designWidth) / MainView::designHeight);
        limits->setMinimumSize(MainView::designWidth / 2, MainView::designHeight / 2);
    }
    centreWithSize(juce::roundToInt(MainView::designWidth * fit), juce::roundToInt(MainView::designHeight * fit));
    setVisible(true);
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplicationBase::quit();
}
} // namespace rig::ui
