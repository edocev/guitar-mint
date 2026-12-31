#include "app/AppInfo.h"
#include "app/SingleInstance.h"
#include "app/Sound.h"
#include "ui/Controls.h"
#include "ui/MainWindow.h"

#include <csignal>
#include <memory>

namespace
{
volatile std::sig_atomic_t asked = 0; // to end, by logging out or by kill

/// Ends properly when the desktop session does, so that the card and the default mic are given back.
void listenForTheEnd()
{
    for (const int signal : {SIGTERM, SIGHUP, SIGINT})
    {
        std::signal(signal, [](int) { asked = 1; });
    }
}

class Application final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return rig::app::productName(); }
    const juce::String getApplicationVersion() override { return rig::app::version(); }
    bool moreThanOneInstanceAllowed() override { return true; } // see SingleInstance

    void initialise(const juce::String& commandLine) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel(&look_);
        rig::ui::setCalm(commandLine.contains("--calm"));
        const bool demo = commandLine.contains("--demo");
        if (!demo && !commandLine.contains("--smoke-test"))
        {
            const juce::File folder = rig::app::configFolder();
            folder.createDirectory();
            instance_ = std::make_unique<rig::app::SingleInstance>(
                folder.getFullPathName().toStdString(), folder.getChildFile("running").getFullPathName().toStdString());
            if (!instance_->first())
            {
                if (!commandLine.contains("--hidden"))
                {
                    instance_->askToShow();
                }
                quit();
                return;
            }
            sound_ = std::make_unique<rig::app::Sound>(folder);
        }
        window_ = std::make_unique<rig::ui::MainWindow>(demo, sound_.get(), commandLine.contains("--hidden"));
        listenForTheEnd();
        startTimer(100);
        if (commandLine.contains("--smoke-test")) // CI: prove the window opens and closes cleanly
        {
            juce::Timer::callAfterDelay(500, [] { quit(); });
        }
    }

    void shutdown() override
    {
        stopTimer();
        window_.reset();
        sound_.reset();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

private:
    void timerCallback() override
    {
        if (asked != 0)
        {
            quit();
        }
        else if (instance_ != nullptr && instance_->asked())
        {
            window_->bringBack();
        }
    }

    std::unique_ptr<rig::app::SingleInstance> instance_;
    rig::ui::Look look_;
    std::unique_ptr<rig::app::Sound> sound_;
    std::unique_ptr<rig::ui::MainWindow> window_;
};
} // namespace

START_JUCE_APPLICATION(Application)
