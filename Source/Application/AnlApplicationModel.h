#pragma once

#include "../Document/AnlDocumentExporter.h"
#include "../Track/AnlTrackModel.h"
#include "AnlApplicationLookAndFeel.h"
#include "AnlApplicationNeuralyzerModel.h"
#include "AnlApplicationOsc.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    // clang-format off
    enum class ColourMode
    {
          night
        , day
        , grass
        , automatic
    };

    //! @brief The behaviour of the toggle playback command when the playback is running
    enum class PlaybackToggleMode
    {
          stop //!< Stops the playback and returns the playhead to the start position
        , pause //!< Pauses the playback and preserves the current position
    };

    enum class AttrType : size_t
    {
          desktopGlobalScaleFactor
        , windowState
        , recentlyOpenedFilesList
        , currentDocumentFile
        , defaultTemplateFile
        , quickExportDirectory
        , currentTranslationFile
        , colourMode
        , showInfoBubble
        , exportOptions
        , adaptationToSampleRate
        , silentFileManagement
        , routingMatrix
        , autoUpdate
        , lastVersion
        , includePreReleases
        , timeZoomAnchorOnPlayhead
        , globalGraphicPreset
        , ignoreTimeSelectionDuringQuickExport
        , preserveFullDurationWhenEditing
        , showTooltipBubble
        , pitchNotation
        , playbackToggleMode
        , pluginListPanelState
        , pluginListWindowState
        , neuralyzerPanelState
        , neuralyzerWindowState
    };
    
    enum class AcsrType : size_t
    {
          osc
        , neuralyzer
    };

    using AttrContainer = Model::Container
    < Model::Attr<AttrType::desktopGlobalScaleFactor, float, Model::Flag::basic>
    , Model::Attr<AttrType::windowState, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::recentlyOpenedFilesList, std::vector<juce::File>, Model::Flag::basic>
    , Model::Attr<AttrType::currentDocumentFile, juce::File, Model::Flag::basic>
    , Model::Attr<AttrType::defaultTemplateFile, juce::File, Model::Flag::basic>
    , Model::Attr<AttrType::quickExportDirectory, juce::File, Model::Flag::basic>
    , Model::Attr<AttrType::currentTranslationFile, juce::File, Model::Flag::basic>
    , Model::Attr<AttrType::colourMode, ColourMode, Model::Flag::basic>
    , Model::Attr<AttrType::showInfoBubble, bool, Model::Flag::basic>
    , Model::Attr<AttrType::exportOptions, Document::Exporter::Options, Model::Flag::basic>
    , Model::Attr<AttrType::adaptationToSampleRate, bool, Model::Flag::basic>
    , Model::Attr<AttrType::silentFileManagement, bool, Model::Flag::basic>
    , Model::Attr<AttrType::routingMatrix, std::vector<std::vector<bool>>, Model::Flag::basic>
    , Model::Attr<AttrType::autoUpdate, bool, Model::Flag::basic>
    , Model::Attr<AttrType::lastVersion, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::includePreReleases, bool, Model::Flag::basic>
    , Model::Attr<AttrType::timeZoomAnchorOnPlayhead, bool, Model::Flag::basic>
    , Model::Attr<AttrType::globalGraphicPreset, Track::GraphicsSettings, Model::Flag::basic>
    , Model::Attr<AttrType::ignoreTimeSelectionDuringQuickExport, bool, Model::Flag::basic>
    , Model::Attr<AttrType::preserveFullDurationWhenEditing, bool, Model::Flag::basic>
    , Model::Attr<AttrType::showTooltipBubble, bool, Model::Flag::basic>
    , Model::Attr<AttrType::pitchNotation, Format::PitchNotation, Model::Flag::basic>
    , Model::Attr<AttrType::playbackToggleMode, PlaybackToggleMode, Model::Flag::basic>
    , Model::Attr<AttrType::pluginListPanelState, DetachablePanel::State, Model::Flag::basic>
    , Model::Attr<AttrType::pluginListWindowState, juce::String, Model::Flag::basic>
    , Model::Attr<AttrType::neuralyzerPanelState, DetachablePanel::State, Model::Flag::basic>
    , Model::Attr<AttrType::neuralyzerWindowState, juce::String, Model::Flag::basic>
    >;
    
    using AcsrContainer = Model::Container
    < Model::Acsr<AcsrType::osc, Osc::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    , Model::Acsr<AcsrType::neuralyzer, Neuralyzer::Accessor, Model::Flag::saveable | Model::Flag::notifying, 1>
    >;
    // clang-format on

    class Accessor
    : public Model::Accessor<Accessor, AttrContainer, AcsrContainer>
    {
    public:
        using Model::Accessor<Accessor, AttrContainer, AcsrContainer>::Accessor;
        // clang-format off
        Accessor()
        : Accessor(AttrContainer(
        {
              {1.0f}
            , {juce::String{}}
            , {std::vector<juce::File>{}}
            , {juce::File{}}
            , {getFactoryTemplateFile()}
            , {juce::File::getSpecialLocation(juce::File::SpecialLocationType::userDesktopDirectory)}
            , {juce::File{}}
            , {ColourMode::automatic}
            , {true}
            , {}
            , {false}
            , {true}
            , {{}}
            , {true}
            , {ProjectInfo::versionString}
            , {false}
            , {false}
            , {}
            , {false}
            , {false}
            , {true}
            , {Format::PitchNotation::scientific}
            , {PlaybackToggleMode::stop}
            , {DetachablePanel::State::closedAttached}
            , {juce::String{}}
            , {DetachablePanel::State::closedAttached}
            , {juce::String{}}
        }))
        {
        }
        // clang-format on

        template <attr_enum_type type, typename value_v>
        void setAttr(value_v const& value, NotificationType notification)
        {
            if constexpr(type == AttrType::recentlyOpenedFilesList)
            {
                setRecentlyOpenedFilesList(value, notification);
            }
            else if constexpr(type == AttrType::desktopGlobalScaleFactor)
            {
                setDesktopGlobalScaleFactor(value, notification);
            }
            else if constexpr(type == AttrType::quickExportDirectory)
            {
                setQuickExportDirectory(value, notification);
            }
            else
            {
                Model::Accessor<Accessor, AttrContainer, AcsrContainer>::setAttr<type, value_v>(value, notification);
            }
        }

        std::unique_ptr<juce::XmlElement> parseXml(juce::XmlElement const& xml, int version) override;
        void setRecentlyOpenedFilesList(std::vector<juce::File> const& value, NotificationType notification);
        void setDesktopGlobalScaleFactor(float const& value, NotificationType notification);
        void setQuickExportDirectory(juce::File const& value, NotificationType notification);
        static juce::File getFactoryTemplateFile();
    };
} // namespace Application

ANALYSE_FILE_END
