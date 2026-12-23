#include "AnlTrackTools.h"

ANALYSE_FILE_BEGIN

bool Track::Tools::hasPluginKey(Accessor const& acsr)
{
    return !acsr.getAttr<AttrType::key>().identifier.empty();
}

Plugin::Key Track::Tools::getPresetKey(Accessor const& acsr)
{
    auto const& key = acsr.getAttr<AttrType::key>();
    auto const& description = acsr.getAttr<AttrType::description>();
    if(description.hasVoices() && !description.voices.empty())
    {
        return {key.identifier, description.voices.front()};
    }
    return key;
}

bool Track::Tools::hasResultFile(Accessor const& acsr)
{
    return !acsr.getAttr<AttrType::file>().isEmpty();
}

bool Track::Tools::supportsWindowType(Accessor const& acsr)
{
    auto const description = acsr.getAttr<AttrType::description>();
    return hasPluginKey(acsr) && description.inputDomain == Plugin::InputDomain::FrequencyDomain;
}

bool Track::Tools::supportsBlockSize(Accessor const& acsr)
{
    auto const description = acsr.getAttr<AttrType::description>();
    return hasPluginKey(acsr) && (description.inputDomain == Plugin::InputDomain::FrequencyDomain || description.defaultState.blockSize == 0_z);
}

bool Track::Tools::supportsStepSize(Accessor const& acsr)
{
    auto const description = acsr.getAttr<AttrType::description>();
    return hasPluginKey(acsr) && description.inputDomain == Plugin::InputDomain::FrequencyDomain;
}

Plugin::State Track::Tools::getSanitizedState(Plugin::Description const& description, Plugin::State state)
{
    // A state without block size is not defined yet (e.g. the state of a new track when its description is set), so
    // it uses the sizes and the window type of the default state rather than sizes that the plugin can refuse
    if(state.blockSize == 0_z && description != Plugin::Description{})
    {
        auto const defaultState = getPresetState(description, description.defaultState);
        state.blockSize = defaultState.blockSize;
        state.stepSize = defaultState.stepSize;
        state.windowType = defaultState.windowType;
    }
    if(description.inputDomain == Plugin::InputDomain::TimeDomain)
    {
        if(description.defaultState.blockSize != 0_z)
        {
            state.blockSize = description.defaultState.blockSize;
        }
        if(state.blockSize != 0_z)
        {
            state.stepSize = description.defaultState.stepSize != 0_z ? description.defaultState.stepSize : state.blockSize;
        }
    }
    else if(state.blockSize != 0_z && state.stepSize == 0_z)
    {
        state.stepSize = state.blockSize;
    }
    return state;
}

Plugin::State Track::Tools::getPresetState(Plugin::Description const& description, Plugin::State state)
{
    if(state.blockSize == 0_z)
    {
        state.blockSize = description.defaultState.blockSize != 0_z ? description.defaultState.blockSize : 64_z;
    }
    if(state.stepSize == 0_z && description.defaultState.stepSize != 0_z)
    {
        state.stepSize = description.defaultState.stepSize;
    }
    else if(state.stepSize == 0_z)
    {
        state.stepSize = description.inputDomain == Plugin::InputDomain::FrequencyDomain ? std::max(state.blockSize / 2_z, 1_z) : state.blockSize;
    }
    return state;
}

bool Track::Tools::supportsInputTracks(Accessor const& acsr)
{
    return hasPluginKey(acsr) && !acsr.getAttr<AttrType::description>().inputs.empty();
}

bool Track::Tools::supportsInputTrack(Accessor const& acsr, juce::String const& inputIdentifier)
{
    auto const& inputs = acsr.getAttr<AttrType::description>().inputs;
    return hasPluginKey(acsr) && std::any_of(inputs.cbegin(), inputs.cend(), [&](auto const& input)
                                             {
                                                 return juce::String{input.identifier} == inputIdentifier;
                                             });
}

std::optional<Track::FrameType> Track::Tools::getFrameType(Plugin::Output const& output)
{
    if(output.hasFixedBinCount)
    {
        switch(output.binCount)
        {
            case 0_z:
                return FrameType::label;
            case 1_z:
                return FrameType::value;
            default:
                return FrameType::vector;
        }
    }
    return {};
}

std::optional<Track::FrameType> Track::Tools::getFrameType(Results const& results)
{
    auto const access = results.getReadAccess();
    if(static_cast<bool>(access))
    {
        if(results.getMarkers() != nullptr)
        {
            return FrameType::label;
        }
        if(results.getPoints() != nullptr)
        {
            return FrameType::value;
        }
        if(results.getColumns() != nullptr)
        {
            return FrameType::vector;
        }
    }
    return {};
}

std::optional<Track::FrameType> Track::Tools::getFrameType(Accessor const& acsr)
{
    auto frameType = getFrameType(acsr.getAttr<AttrType::description>().output);
    if(frameType.has_value())
    {
        return frameType;
    }
    return getFrameType(acsr.getAttr<AttrType::results>());
}

optional_ref<Zoom::Accessor const> Track::Tools::getVerticalZoomAccessor(Accessor const& accessor, bool useLinkedZoom)
{
    if(useLinkedZoom && accessor.getAttr<AttrType::zoomLink>())
    {
        return accessor.getAttr<AttrType::zoomAcsr>();
    }
    auto const frameType = Tools::getFrameType(accessor);
    if(frameType.has_value())
    {
        switch(frameType.value())
        {
            case FrameType::label:
                return {};
            case FrameType::value:
                return std::ref(accessor.getAcsr<AcsrType::valueZoom>());
            case FrameType::vector:
                return std::ref(accessor.getAcsr<AcsrType::binZoom>());
        }
    }
    return {};
}

optional_ref<Zoom::Accessor> Track::Tools::getVerticalZoomAccessor(Accessor& accessor, bool useLinkedZoom)
{
    if(useLinkedZoom && accessor.getAttr<AttrType::zoomLink>())
    {
        return accessor.getAttr<AttrType::zoomAcsr>();
    }
    auto const frameType = Tools::getFrameType(accessor);
    if(frameType.has_value())
    {
        switch(frameType.value())
        {
            case FrameType::label:
                return {};
            case FrameType::value:
                return std::ref(accessor.getAcsr<AcsrType::valueZoom>());
            case FrameType::vector:
                return std::ref(accessor.getAcsr<AcsrType::binZoom>());
        }
    }
    return {};
}

bool Track::Tools::hasVerticalZoom(Accessor const& accessor)
{
    return Tools::getFrameType(accessor) != FrameType::label;
}

bool Track::Tools::canZoomIn(Accessor const& accessor)
{
    auto const zoomAcsr = getVerticalZoomAccessor(accessor, false);
    return zoomAcsr.has_value() && Zoom::Tools::canZoomIn(zoomAcsr.value());
}

bool Track::Tools::canZoomOut(Accessor const& accessor)
{
    auto const zoomAcsr = getVerticalZoomAccessor(accessor, false);
    return zoomAcsr.has_value() && Zoom::Tools::canZoomOut(zoomAcsr.value());
}

void Track::Tools::zoomIn(Accessor& accessor, double ratio, NotificationType notification)
{
    auto const zoomAcsr = getVerticalZoomAccessor(accessor, false);
    if(zoomAcsr.has_value())
    {
        Zoom::Tools::zoomIn(zoomAcsr.value(), ratio, notification);
    }
}

void Track::Tools::zoomOut(Accessor& accessor, double ratio, NotificationType notification)
{
    auto const zoomAcsr = getVerticalZoomAccessor(accessor, false);
    if(zoomAcsr.has_value())
    {
        Zoom::Tools::zoomOut(zoomAcsr.value(), ratio, notification);
    }
}

bool Track::Tools::hasVerticalZoomInHertz(Accessor const& accessor)
{
    auto const isHertz = [](std::string unit)
    {
        std::transform(unit.cbegin(), unit.cend(), unit.begin(), [](unsigned char c)
                       {
                           return std::tolower(c);
                       });
        return unit.find("hz") != std::string::npos || unit.find("hertz") != std::string::npos;
    };
    if(isHertz(getUnit(accessor).toStdString()))
    {
        return true;
    }
    auto const& binNames = accessor.getAttr<AttrType::description>().output.binNames;
    return std::any_of(binNames.cbegin(), binNames.cend(), isHertz);
}

std::optional<size_t> Track::Tools::getNumBins(Accessor const& acsr)
{
    auto const& output = acsr.getAttr<AttrType::description>().output;
    if(output.hasFixedBinCount)
    {
        return output.binCount;
    }
    auto const& results = acsr.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    return static_cast<bool>(access) ? results.getNumBins() : decltype(results.getNumBins()){};
}

double Track::Tools::getBinIndexFromHertz(Accessor const& acsr, double hertz)
{
    auto const numBins = getNumBins(acsr).value_or(0_z);
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    // The bins are spread from 0 to nyquist inclusive, so the bin i is at i / (numBins - 1) * nyquist
    if(numBins <= 1_z || nyquist <= 0.0)
    {
        return 0.0;
    }
    return std::clamp(hertz / nyquist * static_cast<double>(numBins - 1_z), 0.0, static_cast<double>(numBins - 1_z));
}

double Track::Tools::getHertzFromBinIndex(Accessor const& acsr, double binIndex)
{
    auto const numBins = getNumBins(acsr).value_or(0_z);
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    // The bins are spread from 0 to nyquist inclusive, so the bin i is at i / (numBins - 1) * nyquist
    if(numBins <= 1_z || nyquist <= 0.0)
    {
        return 0.0;
    }
    return std::clamp(binIndex / static_cast<double>(numBins - 1_z) * nyquist, 0.0, nyquist);
}

double Track::Tools::getHertzFromBinZoomValue(Accessor const& acsr, double value)
{
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    auto const midiMax = std::max(getMidiFromHertz(nyquist), 1.0);
    auto const isLog = acsr.getAttr<AttrType::zoomLogScale>() && hasVerticalZoomInHertz(acsr);
    if(getFrameType(acsr) == FrameType::vector && hasVerticalZoomInHertz(acsr))
    {
        return isLog ? getHertzFromMidi(value * midiMax / nyquist) : value;
    }
    auto const numBins = getNumBins(acsr);
    if(!numBins.has_value() || numBins.value() == 0_z || nyquist <= 0.0)
    {
        return value;
    }
    if(isLog)
    {
        return getHertzFromMidi(value / static_cast<double>(numBins.value()) * midiMax);
    }
    return value / static_cast<double>(numBins.value()) * nyquist;
}

double Track::Tools::getBinZoomValueFromHertz(Accessor const& acsr, double hertz)
{
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    auto const midiMax = std::max(getMidiFromHertz(nyquist), 1.0);
    auto const isLog = acsr.getAttr<AttrType::zoomLogScale>() && hasVerticalZoomInHertz(acsr);
    if(getFrameType(acsr) == FrameType::vector && hasVerticalZoomInHertz(acsr))
    {
        return isLog ? getMidiFromHertz(hertz) * nyquist / midiMax : hertz;
    }
    auto const numBins = getNumBins(acsr);
    if(!numBins.has_value() || numBins.value() == 0_z || nyquist <= 0.0)
    {
        return hertz;
    }
    if(isLog)
    {
        return getMidiFromHertz(hertz) / midiMax * static_cast<double>(numBins.value());
    }
    return hertz / nyquist * static_cast<double>(numBins.value());
}

size_t Track::Tools::getBinIndexFromBinZoomValue(Accessor const& acsr, double value)
{
    auto const numBins = getNumBins(acsr).value_or(0_z);
    if(numBins == 0_z)
    {
        return 0_z;
    }
    auto const hertz = getHertzFromBinZoomValue(acsr, value);
    return static_cast<size_t>(std::clamp(std::floor(getBinIndexFromHertz(acsr, hertz)), 0.0, static_cast<double>(numBins - 1_z)));
}

juce::String Track::Tools::binZoomValueToString(Accessor const& acsr, double value)
{
    if(!(getFrameType(acsr) == FrameType::vector && hasVerticalZoomInHertz(acsr)))
    {
        auto const index = getBinIndexFromBinZoomValue(acsr, value);
        auto const name = getBinName(acsr, index);
        return juce::String(index) + (name.isNotEmpty() ? juce::String(" - ") + name : "");
    }
    auto const hertz = getHertzFromBinZoomValue(acsr, value);
    auto const index = getBinIndexFromBinZoomValue(acsr, value);
    return Format::valueToString(hertz, 4) + " Hz - " + juce::translate("Bin IDX").replace("IDX", juce::String(index));
}

double Track::Tools::getHertzFromValueZoomValue(Accessor const& acsr, double value)
{
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    if(!acsr.getAttr<AttrType::zoomLogScale>() || !hasVerticalZoomInHertz(acsr) || nyquist <= 0.0)
    {
        return value;
    }
    auto const midiMax = std::max(getMidiFromHertz(nyquist), 1.0);
    return getHertzFromMidi(value / nyquist * midiMax);
}

double Track::Tools::getValueZoomValueFromHertz(Accessor const& acsr, double hertz)
{
    auto const nyquist = acsr.getAttr<AttrType::sampleRate>() / 2.0;
    if(!acsr.getAttr<AttrType::zoomLogScale>() || !hasVerticalZoomInHertz(acsr) || nyquist <= 0.0)
    {
        return hertz;
    }
    auto const midiMax = std::max(getMidiFromHertz(nyquist), 1.0);
    return getMidiFromHertz(hertz) * nyquist / midiMax;
}

juce::Range<double> Track::Tools::getValueZoomRangeFromValueRange(Accessor const& acsr, juce::Range<double> const& range)
{
    if(getFrameType(acsr) != FrameType::value)
    {
        return range;
    }
    return {getValueZoomValueFromHertz(acsr, range.getStart()), getValueZoomValueFromHertz(acsr, range.getEnd())};
}

juce::Range<double> Track::Tools::getValueRangeFromValueZoomRange(Accessor const& acsr, juce::Range<double> const& range)
{
    if(getFrameType(acsr) != FrameType::value)
    {
        return range;
    }
    return {getHertzFromValueZoomValue(acsr, range.getStart()), getHertzFromValueZoomValue(acsr, range.getEnd())};
}

void Track::Tools::setZoomLogScale(std::vector<std::reference_wrapper<Accessor>> const& accessors, bool state, NotificationType notification)
{
    auto const getZoomAccessor = [](Accessor& acsr) -> optional_ref<Zoom::Accessor>
    {
        if(!hasVerticalZoomInHertz(acsr) || acsr.getAttr<AttrType::sampleRate>() <= 0.0)
        {
            return std::nullopt;
        }
        return getVerticalZoomAccessor(acsr, false);
    };
    auto const isVector = [](Accessor const& acsr)
    {
        return getFrameType(acsr) == FrameType::vector;
    };

    // The visible ranges are converted to hertz before modifying the log scales because the tracks with a linked zoom
    // modify the visible ranges of the other tracks with a linked zoom
    std::vector<std::tuple<std::reference_wrapper<Accessor>, juce::Range<double>>> hertzRanges;
    for(auto const& acsr : accessors)
    {
        auto const zoomAcsr = getZoomAccessor(acsr.get());
        if(zoomAcsr.has_value())
        {
            auto const toHertz = [&](double value)
            {
                // The scaled MIDI value 0 is converted to 0 Hz (like 0 Hz is converted to the scaled MIDI value 0) so
                // that the full range is preserved (the negative values correspond to the frequencies below the MIDI
                // note 0)
                if(acsr.get().getAttr<AttrType::zoomLogScale>() && juce::exactlyEqual(value, 0.0))
                {
                    return 0.0;
                }
                return isVector(acsr.get()) ? getHertzFromBinZoomValue(acsr.get(), value) : getHertzFromValueZoomValue(acsr.get(), value);
            };
            auto const visibleRange = zoomAcsr.value().get().getAttr<Zoom::AttrType::visibleRange>();
            hertzRanges.emplace_back(acsr, juce::Range<double>{toHertz(visibleRange.getStart()), toHertz(visibleRange.getEnd())});
        }
    }

    for(auto const& acsr : accessors)
    {
        acsr.get().setAttr<AttrType::zoomLogScale>(state, notification);
    }

    // The visible ranges are applied from the last track to the first one so that the first track with a linked zoom
    // is applied last and the other tracks with a linked zoom follow it
    for(auto it = hertzRanges.crbegin(); it != hertzRanges.crend(); ++it)
    {
        auto& acsr = std::get<0_z>(*it).get();
        auto const& hertzRange = std::get<1_z>(*it);
        auto const zoomAcsr = getZoomAccessor(acsr);
        if(zoomAcsr.has_value())
        {
            auto const fromHertz = [&](double hertz)
            {
                return isVector(acsr) ? getBinZoomValueFromHertz(acsr, hertz) : getValueZoomValueFromHertz(acsr, hertz);
            };
            zoomAcsr.value().get().setAttr<Zoom::AttrType::visibleRange>(Zoom::Range{fromHertz(hertzRange.getStart()), fromHertz(hertzRange.getEnd())}, notification);
        }
    }
}

float Track::Tools::valueToPixel(float value, juce::Range<double> const& valueRange, juce::Rectangle<float> const& bounds)
{
    return (1.0f - static_cast<float>((static_cast<double>(value) - valueRange.getStart()) / valueRange.getLength())) * bounds.getHeight() + bounds.getY();
}

float Track::Tools::pixelToValue(float position, juce::Range<double> const& valueRange, juce::Rectangle<float> const& bounds)
{
    return (1.0f - ((position - bounds.getY()) / bounds.getHeight())) * static_cast<float>(valueRange.getLength()) + static_cast<float>(valueRange.getStart());
}

float Track::Tools::secondsToPixel(double seconds, juce::Range<double> const& timeRange, juce::Rectangle<float> const& bounds)
{
    return static_cast<float>((seconds - timeRange.getStart()) / timeRange.getLength()) * bounds.getWidth() + bounds.getX();
}

double Track::Tools::pixelToSeconds(float position, juce::Range<double> const& timeRange, juce::Rectangle<float> const& bounds)
{
    return static_cast<double>(position - bounds.getX()) / static_cast<double>(bounds.getWidth()) * timeRange.getLength() + timeRange.getStart();
}

juce::String Track::Tools::getUnit(Accessor const& acsr)
{
    return acsr.getAttr<AttrType::graphicsSettings>().unit.value_or(juce::String(acsr.getAttr<AttrType::description>().output.unit));
}

juce::String Track::Tools::getBinName(Accessor const& acsr, size_t index)
{
    auto const& output = acsr.getAttr<AttrType::description>().output;
    return juce::String(index < output.binNames.size() ? output.binNames.at(index) : "");
}

juce::String Track::Tools::getEffectiveOscIdentifier(Accessor const& acsr)
{
    auto const& customIdentifier = acsr.getAttr<AttrType::oscIdentifier>();
    return customIdentifier.isEmpty() ? acsr.getAttr<AttrType::identifier>() : customIdentifier;
}

juce::String Track::Tools::getSingleLineLabel(std::string const& label)
{
    return juce::String(label).replace("\r\n", "\\n").replace("\n", "\\n");
}

std::optional<Zoom::Range> Track::Tools::getResultRange(Accessor const& accessor)
{
    auto const& results = accessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    return static_cast<bool>(access) ? results.getValueRange() : decltype(results.getValueRange()){};
}

std::optional<Zoom::Range> Track::Tools::getValueRange(Plugin::Description const& description)
{
    auto const& output = description.output;
    if(!output.hasKnownExtents)
    {
        return std::optional<Zoom::Range>();
    }
    MiscWeakAssert(std::isfinite(output.minValue) && std::isfinite(output.maxValue));
    if(!std::isfinite(output.minValue) || !std::isfinite(output.maxValue))
    {
        return std::optional<Zoom::Range>();
    }
    return Zoom::Range(static_cast<double>(output.minValue), static_cast<double>(output.maxValue));
}

std::optional<Zoom::Range> Track::Tools::getBinRange(Plugin::Description const& description)
{
    auto const& output = description.output;
    if(!output.hasFixedBinCount)
    {
        return std::optional<Zoom::Range>();
    }
    return Zoom::Range(0.0, static_cast<double>(output.binCount));
}

std::optional<Zoom::Range> Track::Tools::getExtraRange(Accessor const& accessor, size_t index)
{
    auto const& extraOutputs = accessor.getAttr<AttrType::description>().extraOutputs;
    if(index >= extraOutputs.size())
    {
        return {};
    }
    auto const& extraOutput = extraOutputs.at(index);
    if(extraOutput.hasKnownExtents)
    {
        return Zoom::Range{static_cast<double>(extraOutput.minValue), static_cast<double>(extraOutput.maxValue)};
    }
    auto const& results = accessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    return static_cast<bool>(access) ? results.getExtraRange(index) : std::optional<Zoom::Range>();
}

bool Track::Tools::isSelected(Accessor const& acsr, bool emptyTrackSupport)
{
    if(emptyTrackSupport && acsr.getAttr<AttrType::channelsLayout>().empty())
    {
        return acsr.getAttr<AttrType::focused>().size() >= 1_z && acsr.getAttr<AttrType::focused>()[0];
    }
    return !getSelectedChannels(acsr).empty();
}

std::set<size_t> Track::Tools::getSelectedChannels(Accessor const& acsr)
{
    auto const& states = acsr.getAttr<AttrType::focused>();
    auto const maxChannels = std::min(acsr.getAttr<AttrType::channelsLayout>().size(), states.size());
    std::set<size_t> channels;
    for(auto index = 0_z; index < maxChannels; ++index)
    {
        if(states[index])
        {
            channels.insert(index);
        }
    }
    return channels;
}

std::optional<size_t> Track::Tools::getChannel(Accessor const& acsr, juce::Rectangle<int> const& bounds, int y, bool ignoreSeparator)
{
    auto const verticalRanges = getChannelVerticalRanges(acsr, std::move(bounds));
    auto const it = std::find_if(verticalRanges.cbegin(), verticalRanges.cend(), [&](auto const& pair)
                                 {
                                     return ignoreSeparator ? y < pair.second.getEnd() : pair.second.contains(y);
                                 });
    return it != verticalRanges.cend() ? it->first : std::optional<size_t>{};
}

std::optional<std::tuple<size_t, juce::Range<int>>> Track::Tools::getChannelVerticalRange(Accessor const& acsr, juce::Rectangle<int> const& bounds, int y, bool ignoreSeparator)
{
    auto const verticalRanges = getChannelVerticalRanges(acsr, bounds);
    for(auto const& verticalRange : verticalRanges)
    {
        if((ignoreSeparator && y < verticalRange.second.getEnd()) || (!ignoreSeparator && verticalRange.second.contains(y)))
        {
            return std::make_tuple(verticalRange.first, verticalRange.second);
        }
    }
    return {};
}

std::map<size_t, juce::Range<int>> Track::Tools::getChannelVerticalRanges(juce::Rectangle<int> bounds, std::vector<bool> const& channelsLayout)
{
    auto const numVisibleChannels = static_cast<int>(std::count(channelsLayout.cbegin(), channelsLayout.cend(), true));
    if(numVisibleChannels == 0)
    {
        return {};
    }

    std::map<size_t, juce::Range<int>> verticalRanges;

    auto fullHeight = static_cast<float>(bounds.getHeight() - (numVisibleChannels - 1));
    auto const channelHeight = fullHeight / static_cast<float>(numVisibleChannels);
    auto remainder = 0.0f;

    auto channelCounter = 0;
    for(auto channel = 0_z; channel < channelsLayout.size(); ++channel)
    {
        if(channelsLayout[channel])
        {
            ++channelCounter;
            auto const currentHeight = std::min(channelHeight, fullHeight) + remainder;
            remainder = channelHeight - std::round(currentHeight);
            fullHeight -= std::round(currentHeight);
            auto region = bounds.removeFromTop(static_cast<int>(std::round(currentHeight)));
            if(!region.isEmpty())
            {
                if(channelCounter != numVisibleChannels)
                {
                    region.removeFromBottom(1);
                }
                verticalRanges[channel] = region.getVerticalRange();
            }
            else
            {
                verticalRanges[channel] = {};
            }
        }
    }
    return verticalRanges;
}

std::map<size_t, juce::Range<int>> Track::Tools::getChannelVerticalRanges(Accessor const& acsr, juce::Rectangle<int> bounds)
{
    return getChannelVerticalRanges(std::move(bounds), acsr.getAttr<AttrType::channelsLayout>());
}

Track::Results Track::Tools::convert(Plugin::Output const& output, std::vector<std::vector<Plugin::Result>>& pluginResults, std::function<bool(void)> const& callback)
{
    auto const rtToS = [](Vamp::RealTime const& rt)
    {
        static auto constexpr billion = 1000000000.0;
        return static_cast<double>(rt.sec) + static_cast<double>(rt.nsec) / billion;
    };

    if(callback != nullptr && !callback())
    {
        return {};
    }

    if(output.hasFixedBinCount && output.binCount == 0_z)
    {
        std::vector<Results::Markers> results;
        results.reserve(pluginResults.size());
        for(auto& channelResults : pluginResults)
        {
            if(callback != nullptr && !callback())
            {
                return {};
            }
            std::vector<Results::Marker> markers;
            markers.reserve(pluginResults.size());
            for(auto& result : channelResults)
            {
                MiscWeakAssert(result.hasTimestamp);
                if(result.hasTimestamp)
                {
                    auto const time = rtToS(result.timestamp);
                    auto const duration = result.hasDuration ? rtToS(result.duration) : 0.0;
                    markers.push_back(std::make_tuple(time, duration, result.label, std::move(result.values)));
                }
            }
            results.push_back(std::move(markers));
        }
        return Results(std::move(results));
    }
    else if(output.hasFixedBinCount && output.binCount == 1_z)
    {
        std::vector<Results::Points> results;
        results.reserve(pluginResults.size());
        for(auto& channelResults : pluginResults)
        {
            if(callback != nullptr && !callback())
            {
                return {};
            }
            std::vector<Results::Point> points;
            points.reserve(pluginResults.size());
            for(auto& result : channelResults)
            {
                MiscWeakAssert(result.hasTimestamp);
                if(result.hasTimestamp)
                {
                    auto const time = rtToS(result.timestamp);
                    auto const duration = result.hasDuration ? rtToS(result.duration) : 0.0;
                    auto const valid = !result.values.empty() && std::isfinite(result.values.at(0)) && !std::isnan(result.values.at(0));
                    auto const value = valid ? std::make_optional(result.values.at(0)) : std::optional<float>();
                    if(!result.values.empty())
                    {
                        result.values.erase(result.values.begin());
                    }
                    points.push_back(std::make_tuple(time, duration, value, std::move(result.values)));
                }
            }
            results.push_back(std::move(points));
        }
        return Results(std::move(results));
    }
    else if(output.hasFixedBinCount)
    {
        std::vector<Results::Columns> results;
        results.reserve(pluginResults.size());
        for(auto& channelResults : pluginResults)
        {
            if(callback != nullptr && !callback())
            {
                return {};
            }
            std::vector<Results::Column> columns;
            columns.reserve(pluginResults.size());
            for(auto& result : channelResults)
            {
                MiscWeakAssert(result.hasTimestamp);
                if(result.hasTimestamp)
                {
                    auto const time = rtToS(result.timestamp);
                    auto const duration = result.hasDuration ? rtToS(result.duration) : 0.0;
                    auto const size = output.binCount - std::min(output.binCount, result.values.size());
                    std::vector<float> extra(size);
                    if(size > 0_z)
                    {
                        auto const end = std::next(result.values.cbegin(), static_cast<long>(size));
                        std::copy(end, result.values.cend(), extra.begin());
                        result.values.erase(end, result.values.cend());
                    }
                    columns.push_back(std::make_tuple(time, duration, std::move(result.values), std::move(extra)));
                }
            }
            results.push_back(std::move(columns));
        }
        return Results(std::move(results));
    }

    std::vector<Results::Columns> results;
    results.reserve(pluginResults.size());
    for(auto const& channelResults : pluginResults)
    {
        if(callback != nullptr && !callback())
        {
            return {};
        }
        std::vector<Results::Column> columns;
        columns.reserve(pluginResults.size());
        for(auto& result : channelResults)
        {
            MiscWeakAssert(result.hasTimestamp);
            if(result.hasTimestamp)
            {
                auto const time = rtToS(result.timestamp);
                auto const duration = result.hasDuration ? rtToS(result.duration) : 0.0;
                columns.push_back(std::make_tuple(time, duration, std::move(result.values), std::vector<float>{}));
            }
        }
        results.push_back(std::move(columns));
    }
    return Results(std::move(results));
}

std::vector<std::vector<Plugin::Result>> Track::Tools::convert(Plugin::Input const& input, Results const& results, std::vector<std::optional<float>> const& extraThresholds)
{
    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return {};
    }
    auto const inputType = getFrameType(input);
    auto const frameType = inputType.has_value() ? inputType : getFrameType(results);
    if(!frameType.has_value())
    {
        return {};
    }
    switch(frameType.value())
    {
        case FrameType::label:
        {
            auto const sourceResults = results.getMarkers();
            if(sourceResults == nullptr)
            {
                return {};
            }
            std::vector<std::vector<Plugin::Result>> pluginResults;
            pluginResults.resize(sourceResults->size());
            for(auto channelIndex = 0_z; channelIndex < sourceResults->size(); ++channelIndex)
            {
                auto& pluginChannel = pluginResults[channelIndex];
                auto const& sourceChannel = sourceResults->at(channelIndex);
                pluginChannel.reserve(sourceChannel.size());
                for(auto const& sourceMarker : sourceChannel)
                {
                    if(!Result::passThresholds(sourceMarker, extraThresholds))
                    {
                        continue;
                    }
                    auto& pluginMaker = pluginChannel.emplace_back();
                    pluginMaker.hasTimestamp = true;
                    pluginMaker.timestamp = Vamp::RealTime::fromSeconds(std::get<0_z>(sourceMarker));
                    pluginMaker.hasDuration = input.hasDuration;
                    if(input.hasDuration)
                    {
                        pluginMaker.duration = Vamp::RealTime::fromSeconds(std::get<1_z>(sourceMarker));
                    }
                    pluginMaker.label = std::get<2_z>(sourceMarker);
                }
            }
            return pluginResults;
        }
        case FrameType::value:
        {
            auto const sourceResults = results.getPoints();
            if(sourceResults == nullptr)
            {
                return {};
            }
            std::vector<std::vector<Plugin::Result>> pluginResults;
            pluginResults.resize(sourceResults->size());
            for(auto channelIndex = 0_z; channelIndex < sourceResults->size(); ++channelIndex)
            {
                auto& pluginChannel = pluginResults[channelIndex];
                auto const& sourceChannel = sourceResults->at(channelIndex);
                pluginChannel.reserve(sourceChannel.size());
                for(auto const& sourcePoint : sourceChannel)
                {
                    if(!Result::passThresholds(sourcePoint, extraThresholds))
                    {
                        if(!pluginChannel.empty())
                        {
                            auto& pluginPoint = pluginChannel.emplace_back();
                            pluginPoint.hasTimestamp = true;
                            pluginPoint.timestamp = Vamp::RealTime::fromSeconds(std::get<0_z>(sourcePoint));
                            pluginPoint.hasDuration = input.hasDuration;
                            if(input.hasDuration)
                            {
                                pluginPoint.duration = Vamp::RealTime::fromSeconds(std::get<1_z>(sourcePoint));
                            }
                            pluginPoint.values.clear();
                        }
                        continue;
                    }
                    auto& pluginPoint = pluginChannel.emplace_back();
                    pluginPoint.hasTimestamp = true;
                    pluginPoint.timestamp = Vamp::RealTime::fromSeconds(std::get<0_z>(sourcePoint));
                    pluginPoint.hasDuration = input.hasDuration;
                    if(input.hasDuration)
                    {
                        pluginPoint.duration = Vamp::RealTime::fromSeconds(std::get<1_z>(sourcePoint));
                    }
                    if(std::get<2_z>(sourcePoint).has_value())
                    {
                        pluginPoint.values = {std::get<2_z>(sourcePoint).value()};
                    }
                }
            }
            return pluginResults;
        }
        case FrameType::vector:
        {
            auto const sourceResults = results.getColumns();
            if(sourceResults == nullptr)
            {
                return {};
            }
            std::vector<std::vector<Plugin::Result>> pluginResults;
            pluginResults.resize(sourceResults->size());
            for(auto channelIndex = 0_z; channelIndex < sourceResults->size(); ++channelIndex)
            {
                auto& pluginChannel = pluginResults[channelIndex];
                auto const& sourceChannel = sourceResults->at(channelIndex);
                pluginChannel.reserve(sourceChannel.size());
                for(auto const& sourceColumn : sourceChannel)
                {
                    if(!Result::passThresholds(sourceColumn, extraThresholds))
                    {
                        continue;
                    }
                    auto& pluginColumn = pluginChannel.emplace_back();
                    pluginColumn.hasTimestamp = true;
                    pluginColumn.timestamp = Vamp::RealTime::fromSeconds(std::get<0_z>(sourceColumn));
                    pluginColumn.hasDuration = input.hasDuration;
                    if(input.hasDuration)
                    {
                        pluginColumn.duration = Vamp::RealTime::fromSeconds(std::get<1_z>(sourceColumn));
                    }
                    pluginColumn.values = std::get<2_z>(sourceColumn);
                }
            }
            return pluginResults;
        }
    }
    return {};
}

namespace Track
{
    namespace Tools
    {
        static juce::String getPitchPropertyName(Format::PitchNotation const notation, bool const isLow)
        {
            switch(notation)
            {
                case Format::PitchNotation::scientific:
                    return isLow ? juce::translate("Low Pitch") : juce::translate("High Pitch");
                case Format::PitchNotation::midi:
                    return isLow ? juce::translate("Low MIDI Note") : juce::translate("High MIDI Note");
            }
            return {};
        }

        static juce::String getPitchPropertyTooltip(Format::PitchNotation const notation, bool const isLow)
        {
            switch(notation)
            {
                case Format::PitchNotation::scientific:
                    return isLow ? juce::translate("The low pitch of the visible range") : juce::translate("The high pitch of the visible range");
                case Format::PitchNotation::midi:
                    return isLow ? juce::translate("The low MIDI note of the visible range") : juce::translate("The high MIDI note of the visible range");
            }
            return {};
        }

        static void setPitchConversionFunctions(NumberField& field, Format::PitchNotation const notation)
        {
            field.setConversionFunctions([notation](double value)
                                         {
                                             return Format::midiToString(value, notation);
                                         },
                                         [&field, notation](juce::String const& text)
                                         {
                                             // An invalid text restores the current value
                                             return Format::midiFromString(text, notation).value_or(field.getValue());
                                         });
        }
    } // namespace Tools
} // namespace Track

std::unique_ptr<juce::Component> Track::Tools::createValueRangeEditor(Accessor& acsr)
{
    class RangeEditor
    : public juce::Component
    {
    public:
        RangeEditor(Accessor& accessor, bool const hertzMode)
        : mAccessor(accessor)
        , mHertzMode(hertzMode)
        , mPitchNotation(accessor.getAttr<AttrType::pitchNotation>())
        , mName("Name", accessor.getAttr<AttrType::name>())
        , mPropertyStart(juce::translate("Low Value"), juce::translate("The low value of the visible range"), getUnit(accessor), {0.0, 1.0}, 0.0, [this](double value)
                         {
                             setVisibleRangeStart(getValueZoomValueFromHertz(mAccessor, value));
                         })
        , mPropertyEnd(juce::translate("High Value"), juce::translate("The high value of the visible range"), getUnit(accessor), {0.0, 1.0}, 0.0, [this](double value)
                       {
                           setVisibleRangeEnd(getValueZoomValueFromHertz(mAccessor, value));
                       })
        , mPropertyLowPitch(getPitchPropertyName(mPitchNotation, true), getPitchPropertyTooltip(mPitchNotation, true), "", {0.0, 1.0}, 0.0, [this](double value)
                            {
                                setVisibleRangeStart(getValueZoomValueFromHertz(mAccessor, getHertzFromMidi(value)));
                            })
        , mPropertyHighPitch(getPitchPropertyName(mPitchNotation, false), getPitchPropertyTooltip(mPitchNotation, false), "", {0.0, 1.0}, 0.0, [this](double value)
                             {
                                 setVisibleRangeEnd(getValueZoomValueFromHertz(mAccessor, getHertzFromMidi(value)));
                             })
        {
            setWantsKeyboardFocus(true);
            addAndMakeVisible(mName);
            addAndMakeVisible(mPropertyStart);
            addAndMakeVisible(mPropertyEnd);
            if(mHertzMode)
            {
                setPitchConversionFunctions(mPropertyLowPitch.entry, mPitchNotation);
                setPitchConversionFunctions(mPropertyHighPitch.entry, mPitchNotation);
                addAndMakeVisible(mPropertyLowPitch);
                addAndMakeVisible(mPropertyHighPitch);
            }
            mListener.onAttrChanged = [this](Zoom::Accessor const& acsr, Zoom::AttrType attribute)
            {
                switch(attribute)
                {
                    case Zoom::AttrType::globalRange:
                    {
                        // If the log scale is enabled, the range of the zoom must be converted to hertz
                        auto const range = acsr.getAttr<Zoom::AttrType::globalRange>();
                        juce::Range<double> const valueRange{getHertzFromValueZoomValue(mAccessor, range.getStart()), getHertzFromValueZoomValue(mAccessor, range.getEnd())};
                        mPropertyStart.entry.setRange(valueRange, 0.0, juce::NotificationType::dontSendNotification);
                        mPropertyEnd.entry.setRange(valueRange, 0.0, juce::NotificationType::dontSendNotification);
                        if(mHertzMode)
                        {
                            mPropertyLowPitch.entry.setRange(getMidiFromHertz(valueRange), 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyHighPitch.entry.setRange(getMidiFromHertz(valueRange), 0.0, juce::NotificationType::dontSendNotification);
                        }
                    }
                    break;
                    case Zoom::AttrType::visibleRange:
                    {
                        auto const range = acsr.getAttr<Zoom::AttrType::visibleRange>();
                        auto const start = getHertzFromValueZoomValue(mAccessor, range.getStart());
                        auto const end = getHertzFromValueZoomValue(mAccessor, range.getEnd());
                        mPropertyStart.entry.setValue(start, juce::NotificationType::dontSendNotification);
                        mPropertyEnd.entry.setValue(end, juce::NotificationType::dontSendNotification);
                        if(mHertzMode)
                        {
                            mPropertyLowPitch.entry.setValue(getMidiFromHertz(start), juce::NotificationType::dontSendNotification);
                            mPropertyHighPitch.entry.setValue(getMidiFromHertz(end), juce::NotificationType::dontSendNotification);
                        }
                    }
                    break;
                    case Zoom::AttrType::minimumLength:
                    case Zoom::AttrType::anchor:
                        break;
                }
            };

            mAccessor.getAcsr<AcsrType::valueZoom>().addListener(mListener, NotificationType::synchronous);
            // Make sure the editor is sized to fit all its fields before it is displayed
            // in a callout box that takes the current size of the content into account
            auto const numProperties = mHertzMode ? 4 : 2;
            setSize(180, 24 + numProperties * mPropertyStart.getHeight() + 2);
            resized();
        }

        ~RangeEditor() override
        {
            mAccessor.getAcsr<AcsrType::valueZoom>().removeListener(mListener);
        }

        // juce::Component
        void resized() override
        {
            auto bounds = getLocalBounds();
            mName.setBounds(bounds.removeFromTop(24));
            mPropertyEnd.setBounds(bounds.removeFromTop(mPropertyEnd.getHeight()));
            mPropertyStart.setBounds(bounds.removeFromTop(mPropertyStart.getHeight()));
            if(mHertzMode)
            {
                mPropertyHighPitch.setBounds(bounds.removeFromTop(mPropertyHighPitch.getHeight()));
                mPropertyLowPitch.setBounds(bounds.removeFromTop(mPropertyLowPitch.getHeight()));
            }
            setSize(getWidth(), bounds.getY() + 2);
        }

    private:
        void setVisibleRangeStart(double value)
        {
            auto& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
            auto const range = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().withStart(value);
            zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(range, NotificationType::synchronous);
        }

        void setVisibleRangeEnd(double value)
        {
            auto& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
            auto const range = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().withEnd(value);
            zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(range, NotificationType::synchronous);
        }

        Accessor& mAccessor;
        bool const mHertzMode;
        Format::PitchNotation const mPitchNotation;
        Zoom::Accessor::Listener mListener{typeid(*this).name()};
        juce::Label mName;
        PropertyNumber mPropertyStart;
        PropertyNumber mPropertyEnd;
        PropertyNumber mPropertyLowPitch;
        PropertyNumber mPropertyHighPitch;
    };

    return std::make_unique<RangeEditor>(acsr, hasVerticalZoomInHertz(acsr));
}

std::unique_ptr<juce::Component> Track::Tools::createBinRangeEditor(Accessor& acsr)
{
    class RangeEditor
    : public juce::Component
    {
    public:
        RangeEditor(Accessor& accessor, bool const hertzMode)
        : mAccessor(accessor)
        , mHertzMode(hertzMode)
        , mPitchNotation(accessor.getAttr<AttrType::pitchNotation>())
        , mName("Name", accessor.getAttr<AttrType::name>())
        , mNames(accessor.getAttr<AttrType::description>().output.binNames)
        , mPropertyLowFrequency(juce::translate("Low Frequency"), juce::translate("The low frequency of the visible range"), "Hz", {0.0, 1.0}, 0.01, [this](double value)
                                {
                                    setVisibleRangeStart(getBinZoomValueFromHertz(mAccessor, value));
                                })
        , mPropertyHighFrequency(juce::translate("High Frequency"), juce::translate("The high frequency of the visible range"), "Hz", {0.0, 1.0}, 0.01, [this](double value)
                                 {
                                     setVisibleRangeEnd(getBinZoomValueFromHertz(mAccessor, value));
                                 })
        , mPropertyLowPitch(getPitchPropertyName(mPitchNotation, true), getPitchPropertyTooltip(mPitchNotation, true), "", {0.0, 1.0}, 0.0, [this](double value)
                            {
                                setVisibleRangeStart(getBinZoomValueFromHertz(mAccessor, getHertzFromMidi(value)));
                            })
        , mPropertyHighPitch(getPitchPropertyName(mPitchNotation, false), getPitchPropertyTooltip(mPitchNotation, false), "", {0.0, 1.0}, 0.0, [this](double value)
                             {
                                 setVisibleRangeEnd(getBinZoomValueFromHertz(mAccessor, getHertzFromMidi(value)));
                             })
        , mPropertyStart(juce::translate("Low Bin"), juce::translate("The low bin of the visible range"), "", {0.0, 1.0}, 0.01, [this](double value)
                         {
                             setVisibleRangeStart(mHertzMode ? getBinZoomValueFromHertz(mAccessor, getHertzFromBinIndex(mAccessor, value)) : value);
                         })
        , mPropertyEnd(juce::translate("High Bin"), juce::translate("The high bin of the visible range"), "", {0.0, 1.0}, 0.01, [this](double value)
                       {
                           setVisibleRangeEnd(mHertzMode ? getBinZoomValueFromHertz(mAccessor, getHertzFromBinIndex(mAccessor, value)) : value);
                       })
        {
            setWantsKeyboardFocus(true);
            addAndMakeVisible(mName);
            addAndMakeVisible(mPropertyStart);
            addAndMakeVisible(mPropertyEnd);
            if(mHertzMode)
            {
                setPitchConversionFunctions(mPropertyLowPitch.entry, mPitchNotation);
                setPitchConversionFunctions(mPropertyHighPitch.entry, mPitchNotation);
                addAndMakeVisible(mPropertyLowFrequency);
                addAndMakeVisible(mPropertyHighFrequency);
                addAndMakeVisible(mPropertyLowPitch);
                addAndMakeVisible(mPropertyHighPitch);
            }
            mListener.onAttrChanged = [this](Zoom::Accessor const& acsr, Zoom::AttrType attribute)
            {
                switch(attribute)
                {
                    case Zoom::AttrType::globalRange:
                    {
                        auto const range = acsr.getAttr<Zoom::AttrType::globalRange>();
                        if(mHertzMode)
                        {
                            juce::Range<double> const hertzRange{getHertzFromBinZoomValue(mAccessor, range.getStart()), getHertzFromBinZoomValue(mAccessor, range.getEnd())};
                            mPropertyLowFrequency.entry.setRange(hertzRange, 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyHighFrequency.entry.setRange(hertzRange, 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyLowPitch.entry.setRange(getMidiFromHertz(hertzRange), 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyHighPitch.entry.setRange(getMidiFromHertz(hertzRange), 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyStart.entry.setRange(juce::Range<double>{0.0, static_cast<double>(mNumBins)}, 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyEnd.entry.setRange(juce::Range<double>{0.0, static_cast<double>(mNumBins)}, 0.0, juce::NotificationType::dontSendNotification);
                        }
                        else
                        {
                            mPropertyStart.entry.setRange(range, 0.0, juce::NotificationType::dontSendNotification);
                            mPropertyEnd.entry.setRange(range, 0.0, juce::NotificationType::dontSendNotification);
                        }
                    }
                    break;
                    case Zoom::AttrType::visibleRange:
                    {
                        auto const range = acsr.getAttr<Zoom::AttrType::visibleRange>();
                        if(mHertzMode)
                        {
                            auto const start = getHertzFromBinZoomValue(mAccessor, range.getStart());
                            auto const end = getHertzFromBinZoomValue(mAccessor, range.getEnd());
                            mPropertyLowFrequency.entry.setValue(start, juce::NotificationType::dontSendNotification);
                            mPropertyHighFrequency.entry.setValue(end, juce::NotificationType::dontSendNotification);
                            mPropertyLowPitch.entry.setValue(getMidiFromHertz(start), juce::NotificationType::dontSendNotification);
                            mPropertyHighPitch.entry.setValue(getMidiFromHertz(end), juce::NotificationType::dontSendNotification);
                            auto const setBinValue = [this](NumberField& field, double value)
                            {
                                field.setValue(value, juce::NotificationType::dontSendNotification);
                                auto const index = static_cast<size_t>(std::max(std::floor(value), 0.0));
                                field.setTextValueSuffix(index < mNames.size() ? " (" + mNames[index] + ")" : std::string());
                            };
                            setBinValue(mPropertyStart.entry, getBinIndexFromHertz(mAccessor, start));
                            setBinValue(mPropertyEnd.entry, getBinIndexFromHertz(mAccessor, end));
                        }
                        else
                        {
                            auto const setValue = [this](NumberField& field, double value)
                            {
                                field.setValue(value, juce::NotificationType::dontSendNotification);
                                auto const index = static_cast<size_t>(std::floor(value));
                                field.setTextValueSuffix(index < mNames.size() ? " (" + mNames[index] + ")" : std::string());
                            };
                            setValue(mPropertyStart.entry, range.getStart());
                            setValue(mPropertyEnd.entry, range.getEnd());
                        }
                    }
                    break;
                    case Zoom::AttrType::minimumLength:
                    case Zoom::AttrType::anchor:
                        break;
                }
            };

            mAccessor.getAcsr<AcsrType::binZoom>().addListener(mListener, NotificationType::synchronous);
            // Make sure the editor is sized to fit all its fields before it is displayed
            // in a callout box that takes the current size of the content into account
            auto const numProperties = mHertzMode ? 6 : 2;
            setSize(180, 24 + numProperties * mPropertyStart.getHeight() + 2);
            resized();
        }

        ~RangeEditor() override
        {
            mAccessor.getAcsr<AcsrType::binZoom>().removeListener(mListener);
        }

        // juce::Component
        void resized() override
        {
            auto bounds = getLocalBounds();
            mName.setBounds(bounds.removeFromTop(24));
            if(mHertzMode)
            {
                mPropertyHighFrequency.setBounds(bounds.removeFromTop(mPropertyHighFrequency.getHeight()));
                mPropertyLowFrequency.setBounds(bounds.removeFromTop(mPropertyLowFrequency.getHeight()));
                mPropertyHighPitch.setBounds(bounds.removeFromTop(mPropertyHighPitch.getHeight()));
                mPropertyLowPitch.setBounds(bounds.removeFromTop(mPropertyLowPitch.getHeight()));
            }
            mPropertyEnd.setBounds(bounds.removeFromTop(mPropertyEnd.getHeight()));
            mPropertyStart.setBounds(bounds.removeFromTop(mPropertyStart.getHeight()));
            setSize(getWidth(), bounds.getY() + 2);
        }

    private:
        void setVisibleRangeStart(double value)
        {
            auto& zoomAcsr = mAccessor.getAcsr<AcsrType::binZoom>();
            auto const range = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().withStart(value);
            zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(range, NotificationType::synchronous);
        }

        void setVisibleRangeEnd(double value)
        {
            auto& zoomAcsr = mAccessor.getAcsr<AcsrType::binZoom>();
            auto const range = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().withEnd(value);
            zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(range, NotificationType::synchronous);
        }

        Accessor& mAccessor;
        bool const mHertzMode;
        Format::PitchNotation const mPitchNotation;
        size_t const mNumBins{getNumBins(mAccessor).value_or(0_z)};
        Zoom::Accessor::Listener mListener{typeid(*this).name()};
        juce::Label mName;
        std::vector<std::string> const mNames;
        PropertyNumber mPropertyLowFrequency;
        PropertyNumber mPropertyHighFrequency;
        PropertyNumber mPropertyLowPitch;
        PropertyNumber mPropertyHighPitch;
        PropertyNumber mPropertyStart;
        PropertyNumber mPropertyEnd;
    };

    return std::make_unique<RangeEditor>(acsr, getFrameType(acsr) == FrameType::vector && hasVerticalZoomInHertz(acsr));
}

class TrackToolsUnitTest
: public juce::UnitTest
{
public:
    TrackToolsUnitTest()
    : juce::UnitTest("Track", "Tools")
    {
    }

    ~TrackToolsUnitTest() override = default;

    void runTest() override
    {
        using namespace Track;
        using namespace Track::Tools;

        beginTest("single line label");
        {
            expectEquals(getSingleLineLabel(""), juce::String());
            expectEquals(getSingleLineLabel("A"), juce::String("A"));
            expectEquals(getSingleLineLabel("A\nB"), juce::String("A\\nB"));
            expectEquals(getSingleLineLabel("A\r\nB\n"), juce::String("A\\nB\\n"));
        }

        beginTest("block size and step size");
        {
            auto const expectSizes = [this](Plugin::State const& state, size_t blockSize, size_t stepSize)
            {
                expectEquals(state.blockSize, blockSize);
                expectEquals(state.stepSize, stepSize);
            };
            auto const createState = [](size_t blockSize, size_t stepSize)
            {
                Plugin::State state;
                state.blockSize = blockSize;
                state.stepSize = stepSize;
                return state;
            };

            Plugin::Description description;
            description.inputDomain = Plugin::InputDomain::TimeDomain;
            description.defaultState = createState(1114_z, 557_z);
            expectSizes(getPresetState(description, description.defaultState), 1114_z, 557_z);
            expectSizes(getSanitizedState(description, createState(1024_z, 256_z)), 1114_z, 557_z);
            expectSizes(getSanitizedState(description, createState(1114_z, 0_z)), 1114_z, 557_z);
            expectSizes(getSanitizedState(description, createState(0_z, 0_z)), 1114_z, 557_z);

            description.defaultState = createState(1024_z, 0_z);
            expectSizes(getPresetState(description, description.defaultState), 1024_z, 1024_z);
            expectSizes(getSanitizedState(description, createState(512_z, 256_z)), 1024_z, 1024_z);

            description.defaultState = createState(0_z, 0_z);
            expectSizes(getPresetState(description, description.defaultState), 64_z, 64_z);
            expectSizes(getSanitizedState(description, createState(512_z, 256_z)), 512_z, 512_z);

            description.inputDomain = Plugin::InputDomain::FrequencyDomain;
            expectSizes(getPresetState(description, description.defaultState), 64_z, 32_z);
            expectSizes(getSanitizedState(description, createState(0_z, 0_z)), 64_z, 32_z);
            expectSizes(getSanitizedState(description, createState(2048_z, 512_z)), 2048_z, 512_z);
            expectSizes(getSanitizedState(description, createState(2048_z, 0_z)), 2048_z, 2048_z);

            description.defaultState = createState(1024_z, 0_z);
            expectSizes(getPresetState(description, description.defaultState), 1024_z, 512_z);

            description.defaultState = createState(2048_z, 256_z);
            description.defaultState.windowType = Plugin::WindowType::BlackmanWindow;
            expectSizes(getPresetState(description, description.defaultState), 2048_z, 256_z);
            expectSizes(getSanitizedState(description, createState(0_z, 0_z)), 2048_z, 256_z);
            expect(getSanitizedState(description, createState(0_z, 0_z)).windowType == Plugin::WindowType::BlackmanWindow);
            expectSizes(getSanitizedState(Plugin::Description{}, createState(0_z, 0_z)), 0_z, 0_z);
            expectSizes(getSanitizedState(description, createState(4096_z, 1024_z)), 4096_z, 1024_z);
        }

        beginTest("value range editor");
        {
            Accessor accessor;
            Plugin::Description description;
            description.output.hasFixedBinCount = true;
            description.output.binCount = 1_z;
            description.output.unit = "Hz";
            accessor.setAttr<AttrType::description>(description, NotificationType::synchronous);
            accessor.setAttr<AttrType::sampleRate>(44100.0, NotificationType::synchronous);
            auto& zoomAcsr = accessor.getAcsr<AcsrType::valueZoom>();
            zoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{0.0, 22050.0}, NotificationType::synchronous);
            zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(Zoom::Range{220.0, 880.0}, NotificationType::synchronous);

            for(auto const logScale : {false, true})
            {
                accessor.setAttr<AttrType::zoomLogScale>(logScale, NotificationType::synchronous);
                Zoom::Range const visibleRange{getValueZoomValueFromHertz(accessor, 220.0), getValueZoomValueFromHertz(accessor, 880.0)};
                zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(visibleRange, NotificationType::synchronous);

                auto editor = createValueRangeEditor(accessor);
                expect(editor != nullptr);
                auto* lowValue = editor != nullptr ? findNumberField(*editor, juce::translate("The low value of the visible range")) : nullptr;
                auto* lowPitch = editor != nullptr ? findNumberField(*editor, juce::translate("The low pitch of the visible range")) : nullptr;
                auto* highPitch = editor != nullptr ? findNumberField(*editor, juce::translate("The high pitch of the visible range")) : nullptr;
                expect(lowValue != nullptr && lowPitch != nullptr && highPitch != nullptr);
                if(editor == nullptr || lowValue == nullptr || lowPitch == nullptr || highPitch == nullptr)
                {
                    continue;
                }
                expectWithinAbsoluteError(lowValue->getValue(), 220.0, 1e-6);
                expectWithinAbsoluteError(lowPitch->getValue(), 57.0, 1e-6);
                expectWithinAbsoluteError(highPitch->getValue(), 81.0, 1e-6);
                expect(saveSnapshot(*editor, juce::String("Track Value Range Editor") + (logScale ? " Log" : "")).wasOk());

                highPitch->setText("C6", juce::NotificationType::sendNotification);
                expectWithinAbsoluteError(getHertzFromValueZoomValue(accessor, zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().getEnd()), getHertzFromMidi(84.0), 1e-6);
                lowPitch->setText("invalid", juce::NotificationType::sendNotification);
                expectWithinAbsoluteError(getHertzFromValueZoomValue(accessor, zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().getStart()), 220.0, 1e-6);
            }

            accessor.setAttr<AttrType::zoomLogScale>(false, NotificationType::synchronous);
            description.output.unit = "dB";
            accessor.setAttr<AttrType::description>(description, NotificationType::synchronous);
            auto editor = createValueRangeEditor(accessor);
            expect(editor != nullptr && findNumberField(*editor, juce::translate("The low pitch of the visible range")) == nullptr);
        }

        beginTest("bin range editor");
        {
            Accessor accessor;
            Plugin::Description description;
            description.output.hasFixedBinCount = true;
            description.output.binCount = 1025_z;
            description.output.unit = "Hz";
            accessor.setAttr<AttrType::description>(description, NotificationType::synchronous);
            accessor.setAttr<AttrType::sampleRate>(44100.0, NotificationType::synchronous);
            auto& zoomAcsr = accessor.getAcsr<AcsrType::binZoom>();
            zoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{0.0, 22050.0}, NotificationType::synchronous);

            for(auto const logScale : {false, true})
            {
                accessor.setAttr<AttrType::zoomLogScale>(logScale, NotificationType::synchronous);
                Zoom::Range const visibleRange{getBinZoomValueFromHertz(accessor, 110.0), getBinZoomValueFromHertz(accessor, 1760.0)};
                zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(visibleRange, NotificationType::synchronous);

                auto editor = createBinRangeEditor(accessor);
                expect(editor != nullptr);
                auto* lowFrequency = editor != nullptr ? findNumberField(*editor, juce::translate("The low frequency of the visible range")) : nullptr;
                auto* lowPitch = editor != nullptr ? findNumberField(*editor, juce::translate("The low pitch of the visible range")) : nullptr;
                auto* highPitch = editor != nullptr ? findNumberField(*editor, juce::translate("The high pitch of the visible range")) : nullptr;
                expect(lowFrequency != nullptr && lowPitch != nullptr && highPitch != nullptr);
                if(editor == nullptr || lowFrequency == nullptr || lowPitch == nullptr || highPitch == nullptr)
                {
                    continue;
                }
                expectWithinAbsoluteError(lowFrequency->getValue(), 110.0, 1e-2);
                expectWithinAbsoluteError(lowPitch->getValue(), 45.0, 1e-6);
                expectWithinAbsoluteError(highPitch->getValue(), 93.0, 1e-6);
                // The range of the frequencies starts at the frequency of the MIDI note 0 with the log scale
                expectWithinAbsoluteError(lowFrequency->getRange().getStart(), logScale ? getHertzFromMidi(0.0) : 0.0, 1e-6);
                expectWithinAbsoluteError(lowFrequency->getRange().getEnd(), 22050.0, 1e-6);
                expect(saveSnapshot(*editor, juce::String("Track Bin Range Editor") + (logScale ? " Log" : "")).wasOk());

                accessor.setAttr<AttrType::pitchNotation>(Format::PitchNotation::midi, NotificationType::synchronous);
                auto midiEditor = createBinRangeEditor(accessor);
                expect(midiEditor != nullptr);
                auto* lowMidiNote = midiEditor != nullptr ? findNumberField(*midiEditor, juce::translate("The low MIDI note of the visible range")) : nullptr;
                expect(lowMidiNote != nullptr && findNumberField(*midiEditor, juce::translate("The low pitch of the visible range")) == nullptr);
                expectWithinAbsoluteError(lowMidiNote != nullptr ? lowMidiNote->getValue() : 0.0, 45.0, 1e-6);
                expect(midiEditor == nullptr || saveSnapshot(*midiEditor, juce::String("Track Bin Range Editor MIDI") + (logScale ? " Log" : "")).wasOk());
                accessor.setAttr<AttrType::pitchNotation>(Format::PitchNotation::scientific, NotificationType::synchronous);

                lowPitch->setText("A1", juce::NotificationType::sendNotification);
                expectWithinAbsoluteError(getHertzFromBinZoomValue(accessor, zoomAcsr.getAttr<Zoom::AttrType::visibleRange>().getStart()), 55.0, 1e-6);
                expectWithinAbsoluteError(lowFrequency->getValue(), 55.0, 1e-2);
            }
        }
    }

private:
    static juce::Result saveSnapshot(juce::Component& component, juce::String const& name)
    {
        // The editors are displayed in callout boxes, so they don't paint their background
        class Background
        : public juce::Component
        {
        public:
            void paint(juce::Graphics& g) override
            {
                g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
            }
        };

        Background background;
        background.setSize(component.getWidth(), component.getHeight());
        background.addAndMakeVisible(component);
        auto const result = TestSnapshot::save(background, name);
        background.removeChildComponent(&component);
        return result;
    }

    static NumberField* findNumberField(juce::Component& component, juce::String const& tooltip)
    {
        for(auto* child : component.getChildren())
        {
            if(auto* field = dynamic_cast<NumberField*>(child))
            {
                if(field->getTooltip() == tooltip)
                {
                    return field;
                }
            }
            if(auto* field = findNumberField(*child, tooltip))
            {
                return field;
            }
        }
        return nullptr;
    }
};

static TrackToolsUnitTest trackToolsUnitTest;

ANALYSE_FILE_END
