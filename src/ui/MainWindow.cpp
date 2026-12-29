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

    [[nodiscard]] MainView& view() noexcept { return view_; }

private:
    MainView view_;
};
} // namespace

/// The icon in the desktop's panel. A click shows or hides the window.
class MainWindow::PanelIcon final : public juce::SystemTrayIconComponent
{
public:
    explicit PanelIcon(MainWindow& window) : window_(window) { refresh(); }

    void refresh()
    {
        const bool guitar = window_.view().channel() == engine::Channel::guitar;
        const juce::Image image(juce::Image::ARGB, 64, 64, true);
        juce::Graphics g(image);
        juce::Path shape;
        if (guitar) // a plectrum
        {
            shape.startNewSubPath(32, 60);
            shape.cubicTo(20, 50, 4, 26, 8, 14);
            shape.cubicTo(12, 4, 52, 4, 56, 14);
            shape.cubicTo(60, 26, 44, 50, 32, 60);
            shape.closeSubPath();
        }
        else
        {
            shape.addRoundedRectangle(22.0f, 4.0f, 20.0f, 34.0f, 10.0f);
            juce::Path stand;
            stand.addCentredArc(32, 27, 18, 18, 0, juce::MathConstants<float>::halfPi,
                                juce::MathConstants<float>::halfPi * 3.0f, true);
            stand.startNewSubPath(32, 45);
            stand.lineTo(32, 59);
            stand.startNewSubPath(20, 59);
            stand.lineTo(44, 59);
            juce::PathStrokeType(5.0f).createStrokedPath(stand, stand);
            shape.addPath(stand);
        }
        g.setColour(juce::Colour(0xffe8ebe6));
        g.fillPath(shape);
        setIconImage(image, image);
        setIconTooltip(app::productName() + (guitar ? ": Guitar" : ": Mic"));
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!event.mods.isPopupMenu())
        {
            window_.isVisible() ? window_.closeButtonPressed() : window_.bringBack();
            return;
        }
        const engine::Channel now = window_.view().channel();
        juce::PopupMenu menu;
        menu.addItem("Open",
                     [safe = SafePointer<MainWindow>(&window_)]
                     {
                         if (safe != nullptr)
                         {
                             safe->bringBack();
                         }
                     });
        menu.addSeparator();
        for (const engine::Channel channel : {engine::Channel::guitar, engine::Channel::mic})
        {
            menu.addItem(channel == engine::Channel::guitar ? "Guitar" : "Mic", true, channel == now,
                         [safe = SafePointer<MainWindow>(&window_), channel]
                         {
                             if (safe != nullptr)
                             {
                                 safe->view().showChannel(channel);
                             }
                         });
        }
        menu.addSeparator();
        menu.addItem("Quit",
                     [safe = SafePointer<MainWindow>(&window_)]
                     {
                         if (safe != nullptr)
                         {
                             safe->askToQuit();
                         }
                     });
        menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
    }

private:
    MainWindow& window_;
};

MainWindow::MainWindow(bool demo, app::Sound* sound, bool hidden)
    : DocumentWindow(app::productName(), juce::Colour(0xff191c1b), DocumentWindow::allButtons, false)
{
    setUsingNativeTitleBar(true);
    auto stage = std::make_unique<Stage>(demo, sound);
    view_ = &stage->view();
    setContentOwned(stage.release(), true);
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
    if (sound != nullptr)
    {
        if (hidden) // started with the computer: only the mic, and no surprise from the speakers
        {
            view_->showChannel(engine::Channel::mic);
        }
        icon_ = std::make_unique<PanelIcon>(*this);
        view_->onChannel = [this] { icon_->refresh(); };
    }
    if (!hidden || sound == nullptr)
    {
        bringBack();
    }
}

MainWindow::~MainWindow()
{
    view_->onChannel = nullptr;
}

void MainWindow::bringBack()
{
    if (!isOnDesktop()) // merely invisible is not enough: the framework would still show an empty frame
    {
        addToDesktop();
    }
    setVisible(true);
    setMinimised(false);
    toFront(true);
}

void MainWindow::askToQuit()
{
    const bool silent = view_->channel() == engine::Channel::guitar || view_->micMuted();
    if (icon_ == nullptr || !silent || !app::audio::VirtualMic::inUse())
    {
        juce::JUCEApplicationBase::quit();
        return;
    }
    bringBack();
    question_ = juce::AlertWindow::showScopedAsync(
        juce::MessageBoxOptions()
            .withTitle("A call is using this mic")
            .withMessage("It hears nothing now. If you quit, it will hear your plain mic.")
            .withButton("Quit", 1)
            .withButton("Stay", 0)
            .withAssociatedComponent(this),
        [](int answer)
        {
            if (answer == 1)
            {
                juce::JUCEApplicationBase::quit();
            }
        });
}

bool MainWindow::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress('q', juce::ModifierKeys::ctrlModifier, 0))
    {
        askToQuit();
        return true;
    }
    return DocumentWindow::keyPressed(key);
}

void MainWindow::closeButtonPressed()
{
    if (icon_ == nullptr)
    {
        juce::JUCEApplicationBase::quit();
        return;
    }
    view_->showChannel(engine::Channel::mic); // the guitar gives the card back while nobody is looking
    setVisible(false);
    removeFromDesktop();
}
} // namespace rig::ui
