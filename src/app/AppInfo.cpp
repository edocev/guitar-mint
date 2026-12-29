#include "app/AppInfo.h"

namespace rig::app
{
juce::String productName()
{
    return RIG_PRODUCT_NAME;
}

juce::String version()
{
    return RIG_VERSION;
}
} // namespace rig::app
