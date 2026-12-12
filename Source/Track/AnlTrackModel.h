#pragma once

#include "../Plugin/AnlPluginModel.h"
#include "Result/AnlTrackResultFile.h"
#include "Result/AnlTrackResultModel.h"
#include <bitset>
#include <tinycolormap/tinycolormap.hpp>

ANALYSE_FILE_BEGIN

namespace Track
{
    // clang-format off
    enum class FrameType
    {
          label
        , value
        , vector
    };
    // clang-format on

    // clang-format off
    enum class ZoomValueMode
    {
          undefined
        , plugin
        , results
        , custom
    };
    // clang-format on

    using Results = Result::Data;
    using FileInfo = Result::FileInfo;
    using FileDescription = Result::FileDescription;
    using ColourMap = tinycolormap::ColormapType;
    using FocusInfo = std::bitset<static_cast<size_t>(512)>;

    struct Graph
    {
        struct Channel
        {
            std::vector<juce::Image> images;
            juce::Range<double> timeRange;

            auto const tie() const
            {
                return std::tie(images, timeRange);
            }

            bool operator==(Channel const& rhs) const
            {
                return tie() == rhs.tie();
            }
        };

        std::vector<Channel> channels;

        bool empty() const
        {
            return channels.empty();
        }

        bool empty(size_t channel) const
        {
            return channels.empty() || channel >= channels.size() || channels.at(channel).images.empty();
        }

        bool operator==(Graph const& rhs) const
        {
            return channels == rhs.channels;
        }
    };

    struct Edition
    {
        size_t channel;
        Result::ChannelData data;
        juce::Range<double> range;

        inline bool operator==(Edition const& rhs) const noexcept
        {
            return channel == rhs.channel &&
                   data == rhs.data &&
                   range == rhs.range;
        }

        inline bool operator!=(Edition const& rhs) const noexcept
        {
            return !(*this == rhs);
        }
    };

    struct ColourSet
    {
        ColourMap map = ColourMap::Inferno;
        juce::Colour background = juce::Colours::transparentBlack;
        juce::Colour foreground = juce::Colours::black;
        juce::Colour duration = juce::Colours::black.withAlpha(0.4f);
        juce::Colour text = juce::Colours::black;
        juce::Colour shadow = juce::Colours::transparentBlack;

        inline bool operator==(ColourSet const& rhs) const noexcept
        {
            return map == rhs.map &&
                   background == rhs.background &&
                   foreground == rhs.foreground &&
                   duration == rhs.duration &&
                   text == rhs.text &&
                   shadow == rhs.shadow;
        }

        inline bool operator!=(ColourSet const& rhs) const noexcept
        {
            return !(*this == rhs);
        }
    };

    void to_json(nlohmann::json& j, ColourSet const& colourSet);
    void from_json(nlohmann::json const& j, ColourSet& colourSet);

    struct LabelLayout
    {
        // clang-format off
        enum class Justification
        {
              top
            , centred
            , bottom
        };
        // clang-format on

        float position = 12.0f;
        Justification justification = Justification::top;

        const auto tie() const
        {
            return std::tie(position, justification);
        }

        bool operator==(LabelLayout const& rhs) const
        {
            return tie() == rhs.tie();
        }

        bool operator!=(LabelLayout const& rhs) const
        {
            return tie() != rhs.tie();
        }

        bool operator>(LabelLayout const& rhs) const
        {
            return tie() > rhs.tie();
        }

        bool operator<(LabelLayout const& rhs) const
        {
            return tie() < rhs.tie();
        }
    };

    void to_json(nlohmann::json& j, LabelLayout const& labelLayout);
    void from_json(nlohmann::json const& j, LabelLayout& labelLayout);

    // clang-format off
    enum class MarkerStyle
    {
          bar
        , underline
    };
    // clang-format on

    struct GraphicsSettings
    {
        ColourSet colours{};
        juce::FontOptions font{juce::FontOptions("Nunito Sans", 14.0f, juce::Font::plain)};
        float lineWidth = 1.0f;
        std::optional<juce::String> unit{};
        LabelLayout labelLayout{};
        MarkerStyle markerStyle{MarkerStyle::bar};

        const auto tie() const
        {
            return std::tie(colours, font, lineWidth, unit, labelLayout, markerStyle);
        }

        bool operator==(GraphicsSettings const& rhs) const
        {
            return tie() == rhs.tie();
        }

        bool operator!=(GraphicsSettings const& rhs) const
        {
            return tie() != rhs.tie();
        }
    };

    void to_json(nlohmann::json& j, GraphicsSettings const& settings);
    void from_json(nlohmann::json const& j, GraphicsSettings& settings);

    // clang-format off
    enum class GridMode
    {
          hidden
        , partial
        , full
    };

    enum class WarningType
    {
          none
        , library
        , plugin
        , state
        , file
    };

    enum class AttrType : size_t
    {
          identifier
        , name
        , file
        , fileDescription
        , voiceLink
        , voiceCounts
        , results
        , edit
        , description
        , key
        , inputs
        , useInputResultsExtraThresholds
        , state
        , sampleRate
        
        , height
        , graphicsSettings
        , channelsLayout
        , showInGroup
        , oscIdentifier
        , sendViaOsc
        , zoomValueMode
        , zoomLogScale
        , zoomLink
        , zoomAcsr
        , extraThresholds
        
        , graphics
        , warnings
        , processing
        , focused
        , grid
        , pitchNotation
    };

    enum class AcsrType : size_t
    {
          valueZoom
        , binZoom
    };

    enum class SignalType
    {
          showProperties
        , showTable
    };

    using AttrContainer = Model::Container
    < Model::Attr<AttrType::identifier, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::name, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::file, FileInfo, Model::Flag::basic>
    , Model::Attr<AttrType::fileDescription, FileDescription, Model::Flag::basic>
    // The identifier shared by the tracks of the voices of the same analysis (empty if the track is not linked), it
    // must be declared before the key so that the track is linked before the analysis is requested when restored
    , Model::Attr<AttrType::voiceLink, juce::String, Model::Flag::basic>
    // The numbers of voices of the analysis of the linked tracks (shared by the linked tracks), it is independent of the
    // state so that the presets and the programs don't change the number of voices (and the number of tracks)
    , Model::Attr<AttrType::voiceCounts, Plugin::VoiceCounts, Model::Flag::basic>
    , Model::Attr<AttrType::results, Results, Model::Flag::notifying>
    , Model::Attr<AttrType::edit, Edition, Model::Flag::notifying>
    , Model::Attr<AttrType::description, Plugin::Description, Model::Flag::basic>
    , Model::Attr<AttrType::key, Plugin::Key, Model::Flag::basic>
    , Model::Attr<AttrType::inputs, std::map<juce::String, juce::String>, Model::Flag::basic>
    , Model::Attr<AttrType::useInputResultsExtraThresholds, bool, Model::Flag::basic>
    , Model::Attr<AttrType::state, Plugin::State, Model::Flag::basic>
    , Model::Attr<AttrType::sampleRate, double, Model::Flag::notifying | Model::Flag::saveable>
    
    , Model::Attr<AttrType::height, int, Model::Flag::notifying | Model::Flag::saveable>
    , Model::Attr<AttrType::graphicsSettings, GraphicsSettings, Model::Flag::basic>
    , Model::Attr<AttrType::channelsLayout, std::vector<bool>, Model::Flag::basic>
    , Model::Attr<AttrType::showInGroup, bool, Model::Flag::basic>
    , Model::Attr<AttrType::oscIdentifier, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::sendViaOsc, bool, Model::Flag::basic>
    , Model::Attr<AttrType::zoomValueMode, ZoomValueMode, Model::Flag::notifying | Model::Flag::saveable>
    , Model::Attr<AttrType::zoomLogScale, bool, Model::Flag::notifying | Model::Flag::saveable>
    , Model::Attr<AttrType::zoomLink, bool, Model::Flag::basic>
    , Model::Attr<AttrType::zoomAcsr, std::optional<std::reference_wrapper<Zoom::Accessor>>, Model::Flag::notifying>
    , Model::Attr<AttrType::extraThresholds, std::vector<std::optional<float>>, Model::Flag::basic>
    
    , Model::Attr<AttrType::graphics, Graph, Model::Flag::notifying>
    , Model::Attr<AttrType::warnings, WarningType, Model::Flag::notifying>
    , Model::Attr<AttrType::processing, std::tuple<bool, float, bool, float>, Model::Flag::notifying>
    , Model::Attr<AttrType::focused, FocusInfo, Model::Flag::notifying>
    , Model::Attr<AttrType::grid, GridMode, Model::Flag::notifying>
    , Model::Attr<AttrType::pitchNotation, Format::PitchNotation, Model::Flag::notifying>
    >;
    
    using AcsrContainer = Model::Container
    < Model::Acsr<AcsrType::valueZoom, Zoom::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    , Model::Acsr<AcsrType::binZoom, Zoom::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    >;
    // clang-format on

    class Accessor
    : public Model::Accessor<Accessor, AttrContainer, AcsrContainer>
    , public Broadcaster<Accessor, SignalType>
    {
    public:
        using Model::Accessor<Accessor, AttrContainer, AcsrContainer>::Accessor;

        // clang-format off
        Accessor()
        : Accessor(AttrContainer(  {""}
                                 , {""}
                                 , {}
                                 , {}
                                 , {""}
                                 , {}
                                 , {}
                                 , {}
                                 , {}
                                 , {}
                                 , {}
                                 , {true}
                                 , {}
                                 , {48000.0}
                                 
                                 , {120}
                                 , {}
                                 , {std::vector<bool>{}}
                                 , {true}
                                 , {""}
                                 , {false}
                                 , {ZoomValueMode::undefined}
                                 , {false}
                                 , {true}
                                 , {}
                                 , {}
                                 
                                 , {}
                                 , {WarningType::none}
                                 , {{false, 0.0, false, 0.0}}
                                 , {}
                                 , {GridMode::partial}
                                 , {Format::PitchNotation::scientific}
                                 ))
        {
        }
        // clang-format on

        template <attr_enum_type type, typename value_v>
        void setAttr(value_v const& value, NotificationType notification)
        {
            if constexpr(type == AttrType::description)
            {
                setDescription(value, notification);
            }
            else if constexpr(type == AttrType::inputs)
            {
                setInputs(value, notification);
            }
            else if constexpr(type == AttrType::graphicsSettings)
            {
                setGraphicsSettings(value, notification);
            }
            else if constexpr(type == AttrType::channelsLayout)
            {
                setChannelsLayout(value, notification);
            }
            else
            {
                Model::Accessor<Accessor, AttrContainer, AcsrContainer>::setAttr<type, value_v>(value, notification);
            }
        }

        std::unique_ptr<juce::XmlElement> parseXml(juce::XmlElement const& xml, int version) override;

    private:
        void setDescription(Plugin::Description const& value, NotificationType notification);
        void setInputs(std::map<juce::String, juce::String> const& value, NotificationType notification);
        void setGraphicsSettings(GraphicsSettings const& value, NotificationType notification);
        void setChannelsLayout(std::vector<bool> const& value, NotificationType notification);
    };

    namespace PresetList
    {
        // clang-format off
        enum class AttrType : size_t
        {
              processor
            , graphic
        };
        
        using AttrContainer = Model::Container
        < Model::Attr<AttrType::processor, std::map<Plugin::Key, Plugin::State>, Model::Flag::basic>
        , Model::Attr<AttrType::graphic, std::map<Plugin::Key, GraphicsSettings>, Model::Flag::basic>
        >;
        // clang-format on

        class Accessor
        : public Model::Accessor<Accessor, AttrContainer>
        {
        public:
            using Model::Accessor<Accessor, AttrContainer>::Accessor;

            // clang-format off
            Accessor()
            : Accessor(AttrContainer(  {std::map<Plugin::Key, Plugin::State>{}}
                                     , {std::map<Plugin::Key, GraphicsSettings>{}}
                                     ))
            {
            }
            // clang-format on
        };
    } // namespace PresetList
} // namespace Track

namespace XmlParser
{
    template <>
    void toXml<Track::ColourSet>(juce::XmlElement& xml, juce::Identifier const& attributeName, Track::ColourSet const& value);

    template <>
    auto fromXml<Track::ColourSet>(juce::XmlElement const& xml, juce::Identifier const& attributeName, Track::ColourSet const& defaultValue)
        -> Track::ColourSet;

    template <>
    void toXml<Track::LabelLayout>(juce::XmlElement& xml, juce::Identifier const& attributeName, Track::LabelLayout const& value);

    template <>
    auto fromXml<Track::LabelLayout>(juce::XmlElement const& xml, juce::Identifier const& attributeName, Track::LabelLayout const& defaultValue)
        -> Track::LabelLayout;

    template <>
    void toXml<Track::GraphicsSettings>(juce::XmlElement& xml, juce::Identifier const& attributeName, Track::GraphicsSettings const& value);

    template <>
    auto fromXml<Track::GraphicsSettings>(juce::XmlElement const& xml, juce::Identifier const& attributeName, Track::GraphicsSettings const& defaultValue)
        -> Track::GraphicsSettings;
} // namespace XmlParser

ANALYSE_FILE_END
