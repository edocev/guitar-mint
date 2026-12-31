#include "app/files/CaptureCheck.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace rig::app
{
namespace
{
using Json = nlohmann::json;
using Size = std::int64_t;

bool absent(const Json& object, const char* key)
{
    return !object.contains(key) || object.at(key).is_null();
}

/// Loading plays silence for as long as the capture remembers, so both together decide how long that takes. Counted
/// over the whole file. The largest captures people make need a small part of this.
struct Budget
{
    Size numbers = 300'000;
    Size memory = 100'000; // samples
};

/// A whole number in the given range, or 0.
Size sizeOf(const Json& number, Size most)
{
    if (!number.is_number_integer())
    {
        return 0;
    }
    // Compared unsigned as well, or a huge number would turn negative and back.
    if (number.is_number_unsigned() && number.get<std::uint64_t>() > static_cast<std::uint64_t>(most))
    {
        return 0;
    }
    const auto size = number.get<Size>();
    return size >= 1 && size <= most ? size : 0;
}

Size sizeAt(const Json& object, const char* key, Size most)
{
    return sizeOf(object.at(key), most);
}

bool isOne(const Json& object, const char* key)
{
    return !object.contains(key) || sizeOf(object.at(key), 1) == 1;
}

bool isOff(const Json& object, const char* key)
{
    if (absent(object, key))
    {
        return !object.contains(key); // the library expects no null here
    }
    const Json& part = object.at(key);
    return part.is_boolean() ? !part.get<bool>() : part.is_object() && !part.at("active").get<bool>();
}

/// The kinds without sizes of their own.
bool isActivation(const Json& activation)
{
    constexpr std::array<std::string_view, 11> known{"Tanh",          "Hardtanh",      "Fasttanh", "ReLU",
                                                     "LeakyReLU",     "Sigmoid",       "SiLU",     "Hardswish",
                                                     "LeakyHardtanh", "LeakyHardTanh", "Softsign"};
    const auto name = (activation.is_object() ? activation.at("type") : activation).get<std::string>();
    return std::ranges::find(known, name) != known.end();
}

/// Item i of a list with one entry per layer, or the single value for all of them. Nothing if the list is too short.
Json forLayer(const Json& value, std::size_t i)
{
    return !value.is_array() ? value : i < value.size() ? value[i] : Json();
}

bool isLstm(const Json& file)
{
    const Json& config = file.at("config");
    const Size layers = sizeAt(config, "num_layers", 16);
    const Size hidden = sizeAt(config, "hidden_size", 512);
    if (layers == 0 || hidden == 0 || sizeAt(config, "input_size", 1) != 1 || !isOne(config, "in_channels") ||
        !isOne(config, "out_channels"))
    {
        return false;
    }
    const auto cell = [hidden](Size from) { return 4 * hidden * (from + hidden) + 4 * hidden + 2 * hidden; };
    return file.at("weights").size() == static_cast<std::size_t>(cell(1) + (layers - 1) * cell(hidden) + hidden + 1);
}

/// One stack of layers, joined to the one before it.
struct Joint
{
    Size channels = 1, head = 0;
};

/// The numbers one stack needs, or 0 if something about it is wrong.
Size numbersOf(const Json& stack, Joint& joint, Budget& budget)
{
    constexpr Size mostChannels = 256;
    constexpr Size mostKernel = 128;
    for (const char* key :
         {"head1x1", "conv_pre_film", "conv_post_film", "input_mixin_pre_film", "input_mixin_post_film",
          "activation_pre_film", "activation_post_film", "layer1x1_post_film", "head1x1_post_film"})
    {
        if (!isOff(stack, key))
        {
            return 0;
        }
    }
    if (!absent(stack, "slimmable")) // brings a second description of the model, which is not checked here
    {
        return 0;
    }
    if (stack.contains("layer1x1") &&
        (!stack.at("layer1x1").at("active").get<bool>() || sizeAt(stack.at("layer1x1"), "groups", 1) != 1))
    {
        return 0;
    }
    const Size channels = sizeAt(stack, "channels", mostChannels);
    const Size inner = stack.contains("bottleneck") ? sizeAt(stack, "bottleneck", mostChannels) : channels;
    const Size input = sizeAt(stack, "input_size", mostChannels);
    if (channels == 0 || inner == 0 || input != joint.channels || (joint.head != 0 && joint.head != inner) ||
        sizeAt(stack, "condition_size", 1) != 1 || !isOne(stack, "groups_input") || !isOne(stack, "groups_input_mixin"))
    {
        return 0;
    }

    const bool named = !absent(stack, "head");
    const Json& end = named ? stack.at("head") : stack;
    const Size head = sizeAt(end, named ? "out_channels" : "head_size", mostChannels);
    const Size headKernel = named ? sizeAt(end, "kernel_size", mostKernel) : 1;
    const bool headBias = end.at(named ? "bias" : "head_bias").get<bool>();
    if (head == 0 || headKernel == 0 || !isOne(end, "head_dilation"))
    {
        return 0;
    }

    const Json& dilations = stack.at("dilations");
    const bool each = stack.contains("kernel_sizes");
    const Json& kernels = stack.at(each ? "kernel_sizes" : "kernel_size");
    if (!dilations.is_array() || dilations.empty() || dilations.size() > 128 || kernels.is_array() != each)
    {
        return 0;
    }
    Size numbers = input * channels + headKernel * inner * head + (headBias ? head : 0);
    for (std::size_t i = 0; i < dilations.size(); ++i)
    {
        const Size kernel = sizeOf(forLayer(kernels, i), mostKernel);
        const Size dilation = sizeOf(dilations[i], 65536);
        if (kernel == 0 || dilation == 0 || !isActivation(forLayer(stack.at("activation"), i)))
        {
            return 0;
        }
        bool gated = false;
        if (stack.contains("gating_mode"))
        {
            const auto mode = forLayer(stack.at("gating_mode"), i).get<std::string>();
            gated = mode == "gated";
            if (!gated && mode != "none")
            {
                return 0;
            }
        }
        else if (stack.contains("gated"))
        {
            gated = stack.at("gated").get<bool>();
        }
        if (gated && stack.contains("secondary_activation") &&
            !isActivation(forLayer(stack.at("secondary_activation"), i)))
        {
            return 0;
        }
        const Size out = gated ? 2 * inner : inner;
        numbers += kernel * channels * out + out + out + inner * channels + channels;
        budget.memory -= (kernel - 1) * dilation;
    }
    budget.memory -= headKernel;
    joint = {channels, head};
    return budget.memory >= 0 ? numbers : 0;
}

bool isWaveNet(const Json& file, Budget& budget)
{
    const Json& config = file.at("config");
    const Json& stacks = config.at("layers");
    if (!stacks.is_array() || stacks.empty() || stacks.size() > 16 || !absent(config, "condition_dsp") ||
        !absent(config, "head") || !isOne(config, "in_channels") || !config.at("head_scale").is_number())
    {
        return false;
    }
    Size numbers = 1; // the scale at the end
    Joint joint;
    for (const Json& stack : stacks)
    {
        const Size more = numbersOf(stack, joint, budget);
        if (more == 0)
        {
            return false;
        }
        numbers += more;
    }
    return joint.head == 1 && file.at("weights").size() == static_cast<std::size_t>(numbers);
}

bool isSafe(const Json& file, bool inside, Budget& budget)
{
    const auto kind = file.at("architecture").get<std::string>();
    if (file.at("version").get<std::string>().size() > 32 || !file.at("weights").is_array())
    {
        return false;
    }
    if (file.contains("sample_rate"))
    {
        const auto rate = file.at("sample_rate").get<double>();
        if (!(rate >= 8000.0 && rate <= 192000.0))
        {
            return false;
        }
    }
    budget.numbers -= static_cast<Size>(file.at("weights").size());
    if (budget.numbers < 0)
    {
        return false;
    }
    if (kind == "SlimmableContainer" && !inside)
    {
        const Json& models = file.at("config").at("submodels");
        return models.is_array() && !models.empty() && models.size() <= 16 &&
               std::ranges::all_of(models,
                                   [&budget](const Json& entry) { return isSafe(entry.at("model"), true, budget); });
    }
    return kind == "LSTM" ? isLstm(file) : kind == "WaveNet" && isWaveNet(file, budget);
}
} // namespace

bool isSafeCapture(const Json& file)
{
    Budget budget;
    return isSafe(file, false, budget);
}
} // namespace rig::app
