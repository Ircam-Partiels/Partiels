#pragma once

#include "../Group/AnlGroupModel.h"
#include "../Misc/AnlMisc.h"
#include "../Track/AnlTrackModel.h"
#include "../Track/AnlTrackPluginUpgrader.h"

ANALYSE_FILE_BEGIN

namespace Document
{
    using GridMode = Track::GridMode;

    // clang-format off
    enum class EditMode
    {
          items
        , frames
    };
    
    //! @brief The interaction modes of the mouse on the analyses
    enum class InteractionMode
    {
          select   //!< The mouse sets the playback position and selects time ranges
        , navigate //!< The mouse navigates in the analyses with the navigation tool
        , edit     //!< The mouse edits the results with the edition tool
    };
    
    //! @brief The tools of the navigation mode
    enum class NavigationTool
    {
          moveView        //!< Click and drag to shift the visible ranges
        , zoomToSelection //!< Click and drag to draw a rectangle and zoom into it
        , zoomToPoint     //!< Click to zoom towards a position
    };
    
    //! @brief The tools of the edition mode
    enum class EditionTool
    {
          draw    //!< Click to add markers or points and drag markers to move them
        , resize  //!< Click and drag on markers to change their duration
        , inspect //!< Click on markers or points to edit their times, durations and labels or values
    };
    
    enum class AttrType : size_t
    {
          reader
        , layout
        , viewport
        , path
        , grid
        , autoresize
        , samplerate
        , channels
        , editMode
        , interactionMode
        , navigationTool
        , editionTool
        , description
        , mutedChannels
        , soloedChannels
    };
    
    enum class AcsrType : size_t
    {
          timeZoom
        , transport
        , groups
        , tracks
    };
    
    enum class SignalType
    {
          viewport
        , showReaderLayoutPanel
        , showDocumentFilePanel
        , isLoading
    };
    
    using AttrContainer = Model::Container
    < Model::Attr<AttrType::reader, std::vector<AudioFileLayout>, Model::Flag::basic>
    , Model::Attr<AttrType::layout, std::vector<juce::String>, Model::Flag::basic>
    , Model::Attr<AttrType::viewport, juce::Point<int>, Model::Flag::saveable>
    , Model::Attr<AttrType::path, juce::File, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::grid, GridMode, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::autoresize, bool, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::samplerate, double, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::channels, size_t, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::editMode, EditMode, Model::Flag::notifying>
    , Model::Attr<AttrType::interactionMode, InteractionMode, Model::Flag::notifying>
    , Model::Attr<AttrType::navigationTool, NavigationTool, Model::Flag::notifying>
    , Model::Attr<AttrType::editionTool, EditionTool, Model::Flag::notifying>
    , Model::Attr<AttrType::description, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::mutedChannels, std::set<size_t>, Model::Flag::saveable | Model::Flag::notifying>
    , Model::Attr<AttrType::soloedChannels, std::set<size_t>, Model::Flag::saveable | Model::Flag::notifying>
    >;
    
    using AcsrContainer = Model::Container
    < Model::Acsr<AcsrType::timeZoom, Zoom::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    , Model::Acsr<AcsrType::transport, Transport::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    , Model::Acsr<AcsrType::groups, Group::Accessor, Model::Flag::basic, Model::resizable>
    , Model::Acsr<AcsrType::tracks, Track::Accessor, Model::Flag::basic, Model::resizable>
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
        : Accessor(AttrContainer(  {}
                                 , {}
                                 , {}
                                 , {}
                                 , {GridMode::partial}
                                 , {false}
                                 , {0.0}
                                 , {0_z}
                                 , {EditMode::items}
                                 , {InteractionMode::select}
                                 , {NavigationTool::moveView}
                                 , {EditionTool::draw}
                                 , {}
                                 , {}
                                 , {}
                                 ))
        {
        }
        // clang-format on

        template <acsr_enum_type type>
        size_t getAcsrPosition(typename std::tuple_element<static_cast<size_t>(type), acsr_container_type>::type::accessor_type const& other) const
        {
            if constexpr(type == AcsrType::groups)
            {
                auto const identifier = other.template getAttr<Group::AttrType::identifier>();
                auto const groupAcsrs = getAcsrs<AcsrType::groups>();
                auto const it = std::find_if(groupAcsrs.cbegin(), groupAcsrs.cend(), [&](auto const& groupAcsr)
                                             {
                                                 return groupAcsr.get().template getAttr<Group::AttrType::identifier>() == identifier;
                                             });
                if(it == groupAcsrs.cend())
                {
                    return npos;
                }
                return static_cast<size_t>(std::distance(groupAcsrs.cbegin(), it));
            }
            else if constexpr(type == AcsrType::tracks)
            {
                auto const identifier = other.template getAttr<Track::AttrType::identifier>();
                auto const trackAcsrs = getAcsrs<AcsrType::tracks>();
                auto const it = std::find_if(trackAcsrs.cbegin(), trackAcsrs.cend(), [&](auto const& trackAcsr)
                                             {
                                                 return trackAcsr.get().template getAttr<Track::AttrType::identifier>() == identifier;
                                             });
                if(it == trackAcsrs.cend())
                {
                    return npos;
                }
                return static_cast<size_t>(std::distance(trackAcsrs.cbegin(), it));
            }
        }

        std::unique_ptr<juce::XmlElement> parseXml(juce::XmlElement const& xml, int version) override
        {
            auto copy = std::make_unique<juce::XmlElement>(xml);
            if(version <= 0x7)
            {
                if(copy->hasAttribute("file"))
                {
                    auto const file = XmlParser::fromXml(*copy.get(), "file", juce::File{});
                    XmlParser::toXml(*copy.get(), "reader", std::vector<AudioFileLayout>{{file}});
                }
            }
            // The tracks are upgraded by the document to link the tracks of the voices of the same analysis
            Track::PluginUpgrader::upgradeTracks(*copy.get());
            return copy;
        }
    };
} // namespace Document

ANALYSE_FILE_END
