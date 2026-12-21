#pragma once

#include "AnlTrackModel.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    namespace Tools
    {
        bool hasPluginKey(Accessor const& acsr);
        //! @brief Gets the key used to save and retrieve the default presets of a track
        //! @details The tracks of the voices of an output share the presets of the output, which is represented by
        //! its first voice (that doesn't depend on the number of voices) as in the plugin list.
        //! @param acsr The accessor of the track
        //! @return The key of the plugin with the first voice as feature if the output has voices, the key of the
        //! plugin otherwise
        Plugin::Key getPresetKey(Accessor const& acsr);
        bool hasResultFile(Accessor const& acsr);
        bool supportsWindowType(Accessor const& acsr);
        bool supportsBlockSize(Accessor const& acsr);
        bool supportsStepSize(Accessor const& acsr);
        bool supportsInputTracks(Accessor const& acsr);
        bool supportsInputTrack(Accessor const& acsr, juce::String const& inputIdentifier);
        std::optional<FrameType> getFrameType(Plugin::Output const& output);
        std::optional<FrameType> getFrameType(Results const& results);
        std::optional<FrameType> getFrameType(Accessor const& acsr);

        optional_ref<Zoom::Accessor const> getVerticalZoomAccessor(Accessor const& accessor, bool useLinkedZoom);
        optional_ref<Zoom::Accessor> getVerticalZoomAccessor(Accessor& accessor, bool useLinkedZoom);
        bool hasVerticalZoom(Accessor const& accessor);
        bool canZoomIn(Accessor const& accessor);
        bool canZoomOut(Accessor const& accessor);
        void zoomIn(Accessor& accessor, double ratio, NotificationType notification);
        void zoomOut(Accessor& accessor, double ratio, NotificationType notification);
        bool hasVerticalZoomInHertz(Accessor const& accessor);
        std::optional<size_t> getNumBins(Accessor const& acsr);
        double getBinIndexFromHertz(Accessor const& acsr, double hertz);
        double getHertzFromBinIndex(Accessor const& acsr, double binIndex);
        double getHertzFromBinZoomValue(Accessor const& acsr, double value);
        double getBinZoomValueFromHertz(Accessor const& acsr, double hertz);
        size_t getBinIndexFromBinZoomValue(Accessor const& acsr, double value);
        juce::String binZoomValueToString(Accessor const& acsr, double value);

        //! @brief Gets the frequency corresponding to a value of the value zoom
        //! @details If the log scale is enabled, the values of the zoom are scaled MIDI values
        //! instead of frequencies.
        //! @param acsr The accessor of the track
        //! @param value The value of the value zoom
        //! @return The frequency in hertz (or the value if the vertical zoom is not in hertz)
        double getHertzFromValueZoomValue(Accessor const& acsr, double value);
        //! @brief Gets the value of the value zoom corresponding to a frequency
        //! @param acsr The accessor of the track
        //! @param hertz The frequency in hertz
        //! @return The value of the value zoom (or the frequency if the vertical zoom is not in hertz)
        double getValueZoomValueFromHertz(Accessor const& acsr, double hertz);

        //! @brief Gets the range of the value zoom corresponding to a range of values
        //! @details If the log scale is enabled, the values of the value zoom of the value tracks in hertz are scaled
        //! MIDI values instead of frequencies. The value zoom of the vector tracks (the range of the color map) is not
        //! affected by the log scale.
        //! @param acsr The accessor of the track
        //! @param range The range of values
        //! @return The range of the value zoom
        juce::Range<double> getValueZoomRangeFromValueRange(Accessor const& acsr, juce::Range<double> const& range);
        //! @brief Gets the range of values corresponding to a range of the value zoom
        //! @param acsr The accessor of the track
        //! @param range The range of the value zoom
        //! @return The range of values (see getValueZoomRangeFromValueRange())
        juce::Range<double> getValueRangeFromValueZoomRange(Accessor const& acsr, juce::Range<double> const& range);

        //! @brief Sets the log scale of the vertical zoom of tracks and preserves the frequencies of their visible ranges
        //! @details The visible ranges of the tracks in hertz are converted to the new scale. The tracks with a linked
        //! zoom share their visible range as a proportion of their global ranges: the frequencies of the first track
        //! with a linked zoom are preserved and the other tracks with a linked zoom follow it.
        //! @param accessors The accessors of the tracks
        //! @param state Whether the log scale is enabled
        //! @param notification The type of notification
        void setZoomLogScale(std::vector<std::reference_wrapper<Accessor>> const& accessors, bool state, NotificationType notification);

        float valueToPixel(float value, juce::Range<double> const& valueRange, juce::Rectangle<float> const& bounds);
        float pixelToValue(float position, juce::Range<double> const& valueRange, juce::Rectangle<float> const& bounds);
        float secondsToPixel(double seconds, juce::Range<double> const& timeRange, juce::Rectangle<float> const& bounds);
        double pixelToSeconds(float position, juce::Range<double> const& timeRange, juce::Rectangle<float> const& bounds);

        juce::String getUnit(Accessor const& acsr);
        juce::String getBinName(Accessor const& acsr, size_t index);
        juce::String getEffectiveOscIdentifier(Accessor const& acsr);
        //! @brief Gets the text of a marker label as displayed and edited on a single line
        //! @details The line breaks are replaced by the \\n escape sequence.
        //! @param label The label of the marker
        //! @return The label with the escaped line breaks
        juce::String getSingleLineLabel(std::string const& label);

        std::optional<Zoom::Range> getResultRange(Accessor const& accessor);
        std::optional<Zoom::Range> getValueRange(Plugin::Description const& description);
        std::optional<Zoom::Range> getBinRange(Plugin::Description const& description);
        std::optional<Zoom::Range> getExtraRange(Accessor const& accessor, size_t index);

        bool isSelected(Accessor const& acsr, bool emptyTrackSupport);
        std::set<size_t> getSelectedChannels(Accessor const& acsr);
        std::optional<size_t> getChannel(Accessor const& acsr, juce::Rectangle<int> const& bounds, int y, bool ignoreSeparator);
        std::optional<std::tuple<size_t, juce::Range<int>>> getChannelVerticalRange(Accessor const& acsr, juce::Rectangle<int> const& bounds, int y, bool ignoreSeparator);
        std::map<size_t, juce::Range<int>> getChannelVerticalRanges(juce::Rectangle<int> bounds, std::vector<bool> const& channelsLayout);
        std::map<size_t, juce::Range<int>> getChannelVerticalRanges(Accessor const& acsr, juce::Rectangle<int> bounds);

        Results convert(Plugin::Output const& output, std::vector<std::vector<Plugin::Result>>& pluginResults, std::function<bool(void)> const& callback);
        std::vector<std::vector<Plugin::Result>> convert(Plugin::Input const& input, Results const& results, std::vector<std::optional<float>> const& extraThresholds = {});

        std::unique_ptr<juce::Component> createValueRangeEditor(Accessor& acsr);
        std::unique_ptr<juce::Component> createBinRangeEditor(Accessor& acsr);

        static auto constexpr scaledFrequencyCenter = 440.0;
        static auto constexpr scaledMidiCenter = 69.0;
        static inline float getMidiFromHertz(float const& frequency)
        {
            return frequency > 0.0f ? std::log2(frequency / static_cast<float>(scaledFrequencyCenter)) * 12.0f + static_cast<float>(scaledMidiCenter) : 0.0f;
        }

        static inline float getHertzFromMidi(float const& midi)
        {
            return static_cast<float>(scaledFrequencyCenter) * std::pow(2.0f, (midi - static_cast<float>(scaledMidiCenter)) / 12.0f);
        }

        static inline double getMidiFromHertz(double const& frequency)
        {
            return frequency > 0.0 ? std::log2(frequency / scaledFrequencyCenter) * 12.0 + scaledMidiCenter : 0.0;
        }

        static inline double getHertzFromMidi(double const& midi)
        {
            return scaledFrequencyCenter * std::pow(2.0, (midi - scaledMidiCenter) / 12.0);
        }

        static inline juce::Range<double> getMidiFromHertz(juce::Range<double> const& range)
        {
            return {getMidiFromHertz(range.getStart()), getMidiFromHertz(range.getEnd())};
        }

        static inline juce::Range<double> getHertzFromMidi(juce::Range<double> const& range)
        {
            return {getHertzFromMidi(range.getStart()), getHertzFromMidi(range.getEnd())};
        }
    } // namespace Tools
} // namespace Track

ANALYSE_FILE_END
