#include "app/Autostart.h"

#include "app/AppInfo.h"

namespace rig::app
{
juce::File Autostart::standardFile()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("autostart/guitar-and-mic.desktop");
}

bool Autostart::set(bool on, const juce::File& program) const
{
    if (!on)
    {
        return file_.deleteFile();
    }
    // The quoting rules of the desktop entry format, first for the argument and then for the string around it.
    juce::String path = program.getFullPathName();
    for (const char* special : {"\\", "\"", "`", "$"})
    {
        path = path.replace(special, juce::String("\\") + special);
    }
    path = path.replace("\\", "\\\\").replace("%", "%%");
    file_.getParentDirectory().createDirectory();
    return file_.replaceWithText("[Desktop Entry]\nType=Application\nName=" + productName() +
                                 "\nIcon=audio-input-microphone\nExec=\"" + path + "\" --hidden\n" +
                                 "X-GNOME-Autostart-enabled=true\nX-GNOME-Autostart-Delay=5\n");
}
} // namespace rig::app
