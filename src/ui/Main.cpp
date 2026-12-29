#include "app/AppInfo.h"
#include "app/Sound.h"
#include "ui/Controls.h"
#include "ui/MainWindow.h"

#include <memory>

namespace
{
class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return rig::app::productName(); }
    const juce::String getApplicationVersion() override { return rig::app::version(); }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& commandLine) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel(&look_);
        rig::ui::setCalm(commandLine.contains("--calm"));
        const bool demo = commandLine.contains("--demo");
        if (!demo && !commandLine.contains("--smoke-test"))
        {
            sound_ = std::make_unique<rig::app::Sound>(rig::app::configFolder());
        }
        window_ = std::make_unique<rig::ui::MainWindow>(demo, sound_.get());
        if (commandLine.contains("--smoke-test")) // CI: prove the window opens and closes cleanly
        {
            juce::Timer::callAfterDelay(500, [] { quit(); });
        }
    }

    void shutdown() override
    {
        window_.reset();
        sound_.reset();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

private:
    rig::ui::Look look_;
    std::unique_ptr<rig::app::Sound> sound_;
    std::unique_ptr<rig::ui::MainWindow> window_;
};
} // namespace

START_JUCE_APPLICATION(Application)
