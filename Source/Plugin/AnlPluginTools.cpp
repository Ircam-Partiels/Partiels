#include "AnlPluginTools.h"

ANALYSE_FILE_BEGIN

Plugin::LoadingError::LoadingError(char const* message)
: std::runtime_error(message)
{
}

Plugin::ParametersError::ParametersError(char const* message)
: std::runtime_error(message)
{
}

juce::String Plugin::Tools::rangeToString(float min, float max, bool quantized, float step)
{
    return "[" + juce::String(min, 2) + ":" + juce::String(max, 2) + (quantized ? ("-" + juce::String(step, 2)) : "") + "]";
}

static bool isToggleRange(float minValue, float maxValue, bool isQuantized, float quantizeStep)
{
    return isQuantized && std::abs(quantizeStep - 1.0f) < std::numeric_limits<float>::epsilon() && std::abs(minValue) < std::numeric_limits<float>::epsilon() && std::abs(maxValue - 1.0f) < std::numeric_limits<float>::epsilon();
}

static bool isToggleParameter(Plugin::Parameter const& parameter)
{
    return isToggleRange(parameter.minValue, parameter.maxValue, parameter.isQuantized, parameter.quantizeStep);
}

bool Plugin::Tools::isToggleExtraOutput(OutputExtra const& output)
{
    return output.hasKnownExtents && isToggleRange(output.minValue, output.maxValue, output.isQuantized, output.quantizeStep);
}

static float getExtraValueNameStep(Plugin::OutputExtra const& output)
{
    return std::abs(output.quantizeStep) > std::numeric_limits<float>::epsilon() ? output.quantizeStep : 1.0f;
}

bool Plugin::Tools::hasExtraValueNames(OutputExtra const& output)
{
    return output.isQuantized && !output.valueNames.empty();
}

std::optional<juce::String> Plugin::Tools::getExtraValueName(OutputExtra const& output, float value)
{
    if(!hasExtraValueNames(output) || !std::isfinite(value))
    {
        return {};
    }
    auto const step = getExtraValueNameStep(output);
    auto const position = std::round((value - output.minValue) / step);
    if(position < 0.0f || position >= static_cast<float>(output.valueNames.size()))
    {
        return {};
    }
    // The value must correspond to a quantized value
    static auto constexpr tolerance = 1e-3f;
    if(std::abs(output.minValue + position * step - value) > std::abs(step) * tolerance)
    {
        return {};
    }
    auto const& name = output.valueNames.at(static_cast<size_t>(position));
    if(name.empty())
    {
        return {};
    }
    return juce::String(name);
}

std::optional<float> Plugin::Tools::getExtraValueFromName(OutputExtra const& output, juce::String const& name)
{
    if(!hasExtraValueNames(output) || name.isEmpty())
    {
        return {};
    }
    auto const it = std::find_if(output.valueNames.cbegin(), output.valueNames.cend(), [&](auto const& valueName)
                                 {
                                     return name.equalsIgnoreCase(juce::String(valueName));
                                 });
    if(it == output.valueNames.cend())
    {
        return {};
    }
    auto const position = static_cast<float>(std::distance(output.valueNames.cbegin(), it));
    return output.minValue + position * getExtraValueNameStep(output);
}

juce::String Plugin::Tools::extraValueToString(OutputExtra const& output, float value, int numDecimals)
{
    auto const name = getExtraValueName(output, value);
    if(name.has_value())
    {
        return name.value();
    }
    return Format::valueToString(value, numDecimals) + juce::String(output.unit);
}

float Plugin::Tools::extraValueFromString(OutputExtra const& output, juce::String const& text)
{
    auto const trimmedText = text.trim();
    return getExtraValueFromName(output, trimmedText).value_or(trimmedText.getFloatValue());
}

void Plugin::Tools::setExtraValueConversion(NumberField& numberField, OutputExtra const& output, int numDecimals)
{
    if(!hasExtraValueNames(output))
    {
        numberField.setConversionFunctions(nullptr, nullptr);
        return;
    }
    numberField.setConversionFunctions([=](double value)
                                       {
                                           return extraValueToString(output, static_cast<float>(value), numDecimals);
                                       },
                                       [=](juce::String const& text)
                                       {
                                           return static_cast<double>(extraValueFromString(output, text));
                                       });
}

juce::String Plugin::Tools::getParameterTooltip(Parameter const& parameter)
{
    auto tooltip = juce::String(parameter.description);
    if(parameter.valueNames.empty() && !isToggleParameter(parameter))
    {
        tooltip += " " + rangeToString(parameter.minValue, parameter.maxValue, parameter.isQuantized, parameter.quantizeStep);
    }
    if(parameter.isAlias)
    {
        tooltip += "\n" + juce::translate("This parameter is an alternative way of setting other parameters.");
    }
    return tooltip;
}

std::unique_ptr<juce::Component> Plugin::Tools::createProperty(Parameter const& parameter, std::function<void(Parameter const& parameter, float value)> applyChange)
{
    auto const name = juce::String(Format::withFirstCharUpperCase(parameter.name));
    if(!parameter.valueNames.empty())
    {
        auto const minValue = parameter.minValue;
        auto const quantizeStep = parameter.isQuantized && std::abs(parameter.quantizeStep) > std::numeric_limits<float>::epsilon() ? parameter.quantizeStep : 1.0f;
        juce::StringArray names;
        for(auto const& valueName : parameter.valueNames)
        {
            names.add(juce::String(valueName));
        }
        return std::make_unique<PropertyList>(name, getParameterTooltip(parameter), parameter.unit, names, [=](size_t index)
                                              {
                                                  if(applyChange == nullptr)
                                                  {
                                                      return;
                                                  }
                                                  applyChange(parameter, static_cast<float>(index) * quantizeStep + minValue);
                                              });
    }
    else if(isToggleParameter(parameter))
    {
        return std::make_unique<PropertyToggle>(name, getParameterTooltip(parameter), [=](bool state)
                                                {
                                                    if(applyChange == nullptr)
                                                    {
                                                        return;
                                                    }
                                                    applyChange(parameter, state ? 1.0f : 0.f);
                                                });
    }

    return std::make_unique<PropertyNumber>(name, getParameterTooltip(parameter), parameter.unit, juce::Range<double>{parameter.minValue, parameter.maxValue}, parameter.isQuantized ? static_cast<double>(parameter.quantizeStep) : 0.0, [=](double value)
                                            {
                                                if(applyChange == nullptr)
                                                {
                                                    return;
                                                }
                                                applyChange(parameter, static_cast<float>(value));
                                            });
}

void Plugin::Tools::setPropertyValue(juce::Component& property, Parameter const& parameter, std::set<float> const& values, juce::NotificationType notification)
{

    if(auto* propertyList = dynamic_cast<PropertyList*>(&property))
    {
        if(values.empty())
        {
            propertyList->entry.setText(juce::translate("No Value"), notification);
        }
        else if(values.size() == 1_z)
        {
            auto const minValue = parameter.minValue;
            auto const quantizeStep = parameter.isQuantized && std::abs(parameter.quantizeStep) > std::numeric_limits<float>::epsilon() ? parameter.quantizeStep : 1.0f;
            propertyList->entry.setSelectedItemIndex(static_cast<int>(std::round((*values.cbegin() - minValue) / quantizeStep)), notification);
        }
        else
        {
            propertyList->entry.setText(juce::translate("Multiple Values"), notification);
        }
    }
    else if(auto* propertyNumber = dynamic_cast<PropertyNumber*>(&property))
    {
        if(values.empty())
        {
            propertyNumber->entry.setText(juce::translate("No Value"), notification);
        }
        else if(values.size() == 1_z)
        {
            propertyNumber->entry.setValue(static_cast<double>(*values.cbegin()), notification);
        }
        else
        {
            propertyNumber->entry.setText(juce::translate("Multiple Values"), notification);
        }
    }
    else if(auto* propertyToggle = dynamic_cast<PropertyToggle*>(&property))
    {
        if(values.empty())
        {
            propertyToggle->entry.getProperties().remove("Multiple Values");
        }
        else if(values.size() == 1_z)
        {
            propertyToggle->entry.getProperties().remove("Multiple Values");
            propertyToggle->entry.setToggleState(*values.cbegin() > 0.5f, notification);
        }
        else
        {
            propertyToggle->entry.getProperties().set("Multiple Values", {true});
            propertyToggle->entry.setToggleState(false, notification);
        }
    }
    else
    {
        MiscWeakAssert(false && "property unsupported");
    }
}

std::unique_ptr<Ive::PluginWrapper> Plugin::Tools::createPluginWrapper(Key const& key, double sampleRate)
{
    using namespace Vamp::HostExt;
    auto* pluginLoader = PluginLoader::getInstance();
    MiscStrongAssert(pluginLoader != nullptr);
    if(pluginLoader == nullptr)
    {
        throw std::runtime_error("plugin loader is not available");
    }

    MiscStrongAssert(!key.identifier.empty());
    if(key.identifier.empty())
    {
        throw LoadingError("plugin key is not defined.");
    }
    MiscStrongAssert(!key.feature.empty());
    if(key.feature.empty())
    {
        throw LoadingError("plugin feature is not defined.");
    }

    auto instance = std::unique_ptr<Vamp::Plugin>(pluginLoader->loadPlugin(key.identifier, static_cast<float>(sampleRate), PluginLoader::ADAPT_INPUT_DOMAIN));
    if(instance == nullptr)
    {
        throw LoadingError("plugin library couldn't be loaded");
    }
    return std::make_unique<Ive::PluginWrapper>(instance.release(), key.identifier);
}

std::vector<std::unique_ptr<Ive::PluginWrapper>> Plugin::Tools::createPluginWrappers(Key const& key, State const& state, size_t numReaderChannels, double readerSampleRate)
{
    MiscStrongAssert(state.blockSize > 0);
    if(state.blockSize == 0)
    {
        throw ParametersError("plugin block size is invalid");
    }
    MiscStrongAssert(state.stepSize > 0);
    if(state.stepSize == 0)
    {
        throw ParametersError("plugin step size is invalid");
    }

    std::vector<std::unique_ptr<Ive::PluginWrapper>> plugins;
    auto wrapper = createPluginWrapper(key, readerSampleRate);
    auto const maxChannels = wrapper->getMaxChannelCount();
    while(wrapper != nullptr)
    {
        auto const numChannels = std::min(maxChannels, numReaderChannels);
        numReaderChannels -= numChannels;
        plugins.push_back(std::move(wrapper));
        if(numReaderChannels > 0_z)
        {
            wrapper = createPluginWrapper(key, readerSampleRate);
        }
    }
    return plugins;
}

std::optional<size_t> Plugin::Tools::getFeatureIndex(Vamp::Plugin const& plugin, std::string const& feature)
{
    auto const outputs = plugin.getOutputDescriptors();
    auto const it = std::find_if(outputs.cbegin(), outputs.cend(), [&](auto const& output)
                                 {
                                     return output.identifier == feature;
                                 });
    if(it == outputs.cend())
    {
        return {};
    }
    return static_cast<size_t>(std::distance(outputs.cbegin(), it));
}

void Plugin::Tools::setParameters(Vamp::Plugin& plugin, State const& state)
{
    // The parameters are set in the order defined by the plugin
    auto const descriptors = plugin.getParameterDescriptors();
    for(auto const& descriptor : descriptors)
    {
        auto const it = state.parameters.find(descriptor.identifier);
        if(it != state.parameters.cend())
        {
            plugin.setParameter(it->first, it->second);
        }
    }
}

Plugin::State Plugin::Tools::applyAliasParameterValue(Ive::PluginWrapper& plugin, State const& state, std::string const& identifier, float value)
{
    setParameters(plugin, state);
    plugin.setParameter(identifier, value);
    auto newState = state;
    for(auto const& descriptor : plugin.getParameterDescriptors())
    {
        if(!plugin.isAliasParameter(descriptor.identifier))
        {
            newState.parameters[descriptor.identifier] = plugin.getParameter(descriptor.identifier);
        }
    }
    return newState;
}

std::map<std::string, float> Plugin::Tools::getAliasParameterValues(Ive::PluginWrapper& plugin, State const& state)
{
    setParameters(plugin, state);
    std::map<std::string, float> values;
    for(auto const& descriptor : plugin.getParameterDescriptors())
    {
        if(plugin.isAliasParameter(descriptor.identifier))
        {
            values[descriptor.identifier] = plugin.getParameter(descriptor.identifier);
        }
    }
    return values;
}

void Plugin::Tools::setVoiceCounts(Ive::PluginWrapper& plugin, VoiceCounts const& voiceCounts)
{
    for(auto const& voiceCount : voiceCounts)
    {
        plugin.setOutputVoiceCount(voiceCount.first, voiceCount.second);
    }
}

size_t Plugin::Tools::clampVoiceCount(Parameter const& voiceDescriptor, size_t count)
{
    auto const minCount = static_cast<size_t>(std::max(std::round(voiceDescriptor.minValue), 1.0f));
    auto const maxCount = std::max(static_cast<size_t>(std::max(std::round(voiceDescriptor.maxValue), 1.0f)), minCount);
    return std::clamp(count, minCount, maxCount);
}

juce::String Plugin::Tools::getVoicesName(Description const& description)
{
    auto const outputName = juce::String(description.output.name);
    if(!description.hasVoices() || !outputName.containsAnyOf("0123456789"))
    {
        return outputName;
    }
    auto const name = outputName.trimCharactersAtEnd("0123456789").trimCharactersAtEnd(" -_#.:");
    return name.isEmpty() ? outputName : name;
}

juce::String Plugin::InputProperty::getInputTooltip(Plugin::Input const& input)
{
    auto const usage = juce::translate("The track used for the INPUTNAME input to prepare the preprocessing.").replace("INPUTNAME", input.name);
    auto const description = juce::String(input.description).trim();
    return description.isEmpty() ? usage : usage + " " + description;
}

Plugin::InputProperty::InputProperty(Plugin::Input const& input, std::function<void(Plugin::Input const&, juce::String const&)> fn)
: PropertyList(juce::translate("INPUTNAME input track").replace("INPUTNAME", input.name), getInputTooltip(input), "", {}, [=, this](size_t index)
               {
                   if(fn != nullptr)
                   {
                       auto const numIds = static_cast<size_t>(mInputIds.size());
                       if(index == 0_z || index - 1_z >= numIds)
                       {
                           fn(mInput, {});
                       }
                       else
                       {
                           fn(mInput, mInputIds.getReference(static_cast<int>(index - 1_z)));
                       }
                   }
               })
, mInput(input)
{
}

void Plugin::InputProperty::setInputs(juce::StringPairArray const& availableInputs, juce::StringArray const& selectedInputs)
{
    mInputIds = availableInputs.getAllKeys();
    entry.clear(juce::NotificationType::dontSendNotification);
    entry.setEnabled(availableInputs.size() > 0);
    entry.setTextWhenNothingSelected(juce::translate("Not found"));
    entry.addItem(juce::translate("Undefined"), 1);
    entry.addItemList(availableInputs.getAllValues(), 2);
    auto inputCopy = selectedInputs;
    inputCopy.removeEmptyStrings();
    inputCopy.removeDuplicates(false);
    if(inputCopy.isEmpty())
    {
        entry.setSelectedId(1, juce::NotificationType::dontSendNotification);
    }
    else if(inputCopy.size() > 1)
    {
        entry.setTextWhenNothingSelected(juce::translate("Multiple Values"));
        entry.setText(juce::translate("Multiple Values"), juce::NotificationType::dontSendNotification);
    }
    else
    {
        entry.setSelectedId(mInputIds.indexOf(inputCopy.getReference(0)) + 2, juce::NotificationType::dontSendNotification);
    }
}

class ExtraValueNamesUnitTest
: public juce::UnitTest
{
public:
    ExtraValueNamesUnitTest()
    : juce::UnitTest("ExtraValueNames", "Plugin")
    {
    }

    ~ExtraValueNamesUnitTest() override = default;

    void runTest() override
    {
        Plugin::OutputExtra program;
        program.identifier = "program";
        program.name = "Program";
        program.description = "The General MIDI program";
        program.hasKnownExtents = true;
        program.minValue = -1.0f;
        program.maxValue = 128.0f;
        program.isQuantized = true;
        program.quantizeStep = 1.0f;
        program.valueNames = {"Unknown", "Acoustic Grand Piano", "", "Electric Grand Piano"};

        Plugin::OutputExtra confidence;
        confidence.identifier = "confidence";
        confidence.name = "Confidence";
        confidence.unit = "dB";
        confidence.hasKnownExtents = true;
        confidence.minValue = 0.0f;
        confidence.maxValue = 1.0f;

        beginTest("names");
        {
            expect(Plugin::Tools::hasExtraValueNames(program));
            expect(!Plugin::Tools::hasExtraValueNames(confidence));
            expect(Plugin::Tools::getExtraValueName(program, -1.0f) == juce::String("Unknown"));
            expect(Plugin::Tools::getExtraValueName(program, 0.0f) == juce::String("Acoustic Grand Piano"));
            expect(Plugin::Tools::getExtraValueName(program, 2.0f) == juce::String("Electric Grand Piano"));
            // Empty names, values out of the list and values that are not quantized have no name
            expect(!Plugin::Tools::getExtraValueName(program, 1.0f).has_value());
            expect(!Plugin::Tools::getExtraValueName(program, -2.0f).has_value());
            expect(!Plugin::Tools::getExtraValueName(program, 3.0f).has_value());
            expect(!Plugin::Tools::getExtraValueName(program, 0.5f).has_value());
            expect(!Plugin::Tools::getExtraValueName(confidence, 0.0f).has_value());
            auto notQuantized = program;
            notQuantized.isQuantized = false;
            expect(!Plugin::Tools::getExtraValueName(notQuantized, 0.0f).has_value());
        }

        beginTest("values");
        {
            expectWithinAbsoluteError(Plugin::Tools::getExtraValueFromName(program, "acoustic grand piano").value_or(-10.0f), 0.0f, 1e-6f);
            expectWithinAbsoluteError(Plugin::Tools::getExtraValueFromName(program, "Electric Grand Piano").value_or(-10.0f), 2.0f, 1e-6f);
            expect(!Plugin::Tools::getExtraValueFromName(program, "Violin").has_value());
            expect(!Plugin::Tools::getExtraValueFromName(confidence, "Unknown").has_value());
        }

        beginTest("strings");
        {
            expectEquals(Plugin::Tools::extraValueToString(program, 0.0f, 4), juce::String("Acoustic Grand Piano"));
            expectEquals(Plugin::Tools::extraValueToString(program, 40.0f, 4), juce::String("40"));
            expectEquals(Plugin::Tools::extraValueToString(confidence, 0.25f, 4), juce::String("0.25dB"));
            expectWithinAbsoluteError(Plugin::Tools::extraValueFromString(program, " Unknown "), -1.0f, 1e-6f);
            expectWithinAbsoluteError(Plugin::Tools::extraValueFromString(program, "40"), 40.0f, 1e-6f);
            expectWithinAbsoluteError(Plugin::Tools::extraValueFromString(confidence, "0.5dB"), 0.5f, 1e-6f);
        }

        Plugin::Description description;
        description.name = "Transcription";
        description.extraOutputs = {program, confidence};

        beginTest("xml");
        {
            juce::XmlElement xml("root");
            XmlParser::toXml(xml, "description", description);
            auto const restored = XmlParser::fromXml(xml, "description", Plugin::Description{});
            expect(restored == description);
            expect(restored.extraOutputs.size() == 2_z && restored.extraOutputs.front().valueNames == program.valueNames);

            // The documents created before the support of the value names don't define them
            std::function<void(juce::XmlElement&)> removeValueNames = [&](juce::XmlElement& element)
            {
                element.deleteAllChildElementsWithTagName("valueNames");
                for(auto* child : element.getChildIterator())
                {
                    removeValueNames(*child);
                }
            };
            removeValueNames(xml);
            auto const legacy = XmlParser::fromXml(xml, "description", Plugin::Description{});
            expect(legacy.extraOutputs.size() == 2_z && legacy.extraOutputs.front().valueNames.empty());
            expect(legacy.extraOutputs.front().identifier == program.identifier);
            expect(legacy.extraOutputs.back() == confidence);
        }

        beginTest("json");
        {
            nlohmann::json json = description;
            expect(json.at("extraOutputs").at(0_z).contains("valueNames"));
            // The value names are not saved if not defined
            expect(!json.at("extraOutputs").at(1_z).contains("valueNames"));
            auto const restored = json.get<Plugin::Description>();
            expect(restored == description);

            json.at("extraOutputs").at(0_z).erase("valueNames");
            auto const legacy = json.get<Plugin::Description>();
            expect(legacy.extraOutputs.size() == 2_z && legacy.extraOutputs.front().valueNames.empty());
        }
    }
};

static ExtraValueNamesUnitTest extraValueNamesUnitTest;

ANALYSE_FILE_END
