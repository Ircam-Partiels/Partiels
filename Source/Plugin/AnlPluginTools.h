#pragma once

#include "AnlPluginModel.h"

ANALYSE_FILE_BEGIN

namespace Plugin
{
    class LoadingError
    : public std::runtime_error
    {
    public:
        LoadingError(char const* message);
    };

    class ParametersError
    : public std::runtime_error
    {
    public:
        ParametersError(char const* message);
    };

    namespace Tools
    {
        juce::String rangeToString(float min, float max, bool quantized, float step);
        //! @brief Gets the tooltip of the property of a parameter
        //! @param parameter The description of the parameter
        //! @return The tooltip used by the property created with createProperty()
        juce::String getParameterTooltip(Parameter const& parameter);
        std::unique_ptr<juce::Component> createProperty(Parameter const& parameter, std::function<void(Parameter const& parameter, float value)> applyChange);
        void setPropertyValue(juce::Component& property, Parameter const& parameter, std::set<float> const& values, juce::NotificationType notification);

        //! @brief Gets if an extra output can only be 0 or 1
        //! @param output The description of the extra output
        //! @return true if the extra output has known extents [0, 1] and is quantized with a step of 1
        bool isToggleExtraOutput(OutputExtra const& output);

        //! @brief Gets if the values of an extra output have names
        //! @param output The description of the extra output
        //! @return true if the extra output is quantized and defines value names
        bool hasExtraValueNames(OutputExtra const& output);

        //! @brief Gets the name of a value of an extra output
        //! @details The name at index i of the value names of a quantized extra output is the name of the value
        //! minValue + i * quantizeStep. The values out of the list (or with an empty name) have no name.
        //! @param output The description of the extra output
        //! @param value The value
        //! @return The name of the value if it has one
        std::optional<juce::String> getExtraValueName(OutputExtra const& output, float value);

        //! @brief Gets the value of an extra output that corresponds to a name
        //! @param output The description of the extra output
        //! @param name The name of the value (case insensitive)
        //! @return The value that corresponds to the name if it exists
        std::optional<float> getExtraValueFromName(OutputExtra const& output, juce::String const& name);

        //! @brief Converts a value of an extra output to a text
        //! @param output The description of the extra output
        //! @param value The value
        //! @param numDecimals The number of decimals used if the value has no name
        //! @return The name of the value if it has one, otherwise the value with the unit of the extra output
        juce::String extraValueToString(OutputExtra const& output, float value, int numDecimals);

        //! @brief Converts a text to a value of an extra output
        //! @param output The description of the extra output
        //! @param text The text (a name of a value or a number)
        //! @return The value whose name matches the text if it exists, otherwise the number of the text
        float extraValueFromString(OutputExtra const& output, juce::String const& text);

        //! @brief Sets the conversion functions of a number field that represents the values of an extra output
        //! @details If the values of the extra output have names, the number field displays and accepts the names
        //! of the values, otherwise the default conversion functions of the number field are restored.
        //! @param numberField The number field
        //! @param output The description of the extra output
        //! @param numDecimals The number of decimals used for the values without name
        void setExtraValueConversion(NumberField& numberField, OutputExtra const& output, int numDecimals);

        //! @brief Creates an instance of a plugin
        //! @details The instance is not initialised. An exception is thrown if the plugin cannot be loaded.
        //! @param key The key of the plugin
        //! @param sampleRate The sample rate of the instance
        //! @return The instance of the plugin
        std::unique_ptr<Ive::PluginWrapper> createPluginWrapper(Key const& key, double sampleRate);
        std::vector<std::unique_ptr<Ive::PluginWrapper>> createPluginWrappers(Key const& key, State const& state, size_t numReaderChannels, double readerSampleRate);
        std::optional<size_t> getFeatureIndex(Vamp::Plugin const& plugin, std::string const& feature);

        //! @brief Sets the parameters of a plugin with the values of a state
        //! @details The parameters of the state that are not supported by the plugin are ignored.
        //! @param plugin The plugin
        //! @param state The state that contains the values of the parameters
        void setParameters(Vamp::Plugin& plugin, State const& state);

        //! @brief Applies the value of an alias parameter to a state
        //! @details An alias parameter defines and represents other parameters (the real parameters), so its value
        //! isn't part of the state: the parameters of the state are set to the plugin, then the alias parameter is set
        //! and the values of the real parameters are retrieved from the plugin.
        //! @param plugin The plugin (not initialised)
        //! @param state The state that contains the values of the real parameters
        //! @param identifier The identifier of the alias parameter
        //! @param value The value of the alias parameter
        //! @return The state with the new values of the real parameters
        State applyAliasParameterValue(Ive::PluginWrapper& plugin, State const& state, std::string const& identifier, float value);

        //! @brief Gets the values of the alias parameters that correspond to a state
        //! @param plugin The plugin (not initialised)
        //! @param state The state that contains the values of the real parameters
        //! @return The values of the alias parameters
        std::map<std::string, float> getAliasParameterValues(Ive::PluginWrapper& plugin, State const& state);

        //! @brief Sets the numbers of voices of the outputs of a plugin
        //! @details The outputs that have no voices are ignored. The numbers of voices must be set before retrieving
        //! the outputs of the plugin (because the Vamp plugin adapter caches them) and before its initialisation.
        //! @param plugin The plugin
        //! @param voiceCounts The numbers of voices of the outputs
        void setVoiceCounts(Ive::PluginWrapper& plugin, VoiceCounts const& voiceCounts);

        //! @brief Clamps a number of voices to the range of the descriptor of the number of voices
        //! @param voiceDescriptor The descriptor of the number of voices
        //! @param count The number of voices
        //! @return The number of voices in the range of the descriptor (at least 1)
        size_t clampVoiceCount(Parameter const& voiceDescriptor, size_t count);

        //! @brief Gets the name of an output with voices
        //! @details The name is the name of the first voice without the trailing number of the voice (e.g. "Pitch"
        //! for "Pitch 1") or the name of the output if it has no voices.
        //! @param description The description of the output
        //! @return The name of the output
        juce::String getVoicesName(Description const& description);
    } // namespace Tools

    class InputProperty
    : public PropertyList
    {
    public:
        InputProperty(Plugin::Input const& input, std::function<void(Plugin::Input const&, juce::String const&)> fn);
        ~InputProperty() = default;

        //! @brief Gets the tooltip of the property of an input
        //! @param input The description of the input
        //! @return The tooltip used by the property
        static juce::String getInputTooltip(Plugin::Input const& input);

        void setInputs(juce::StringPairArray const& availableInputs, juce::StringArray const& selectedInputs);

    private:
        Plugin::Input const mInput;
        juce::StringArray mInputIds;
    };
} // namespace Plugin

ANALYSE_FILE_END
