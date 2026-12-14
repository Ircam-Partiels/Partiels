#include "AnlTrackSelector.h"
#include "../AnlTrackTools.h"

ANALYSE_FILE_BEGIN

Track::Selector::Selector(Accessor& accessor, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor, juce::ApplicationCommandManager& commandManager)
: mAccessor(accessor)
, mTimeZoomAccessor(timeZoomAccessor)
, mTransportAccessor(transportAccessor)
, mCommandManager(commandManager)
{
    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::name:
            case AttrType::file:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::state:
            case AttrType::height:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::warnings:
            case AttrType::processing:
            case AttrType::graphics:
            case AttrType::graphicsSettings:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::grid:
            case AttrType::description:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::focused:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
            case AttrType::channelsLayout:
            {
                auto const channelsLayout = acsr.getAttr<AttrType::channelsLayout>();
                if(channelsLayout.size() < mSelectionBars.size())
                {
                    mSelectionBars.resize(channelsLayout.size());
                }
                while(channelsLayout.size() > mSelectionBars.size())
                {
                    auto bar = std::make_unique<Transport::SelectionBar>(mTransportAccessor, mTimeZoomAccessor);
                    addAndMakeVisible(bar.get());
                    mSelectionBars.push_back(std::move(bar));
                }
                for(auto& bar : mSelectionBars)
                {
                    bar->setVisible(false);
                }
                colourChanged();
                applicationCommandListChanged();
                resized();
            }
            break;
        }
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
    mCommandManager.addListener(this);
}

Track::Selector::~Selector()
{
    mCommandManager.removeListener(this);
    mAccessor.removeListener(mListener);
}

void Track::Selector::resized()
{
    auto const bounds = getLocalBounds();
    auto const verticalRanges = Tools::getChannelVerticalRanges(mAccessor, getLocalBounds());
    for(auto const& verticalRange : verticalRanges)
    {
        MiscWeakAssert(verticalRange.first < mSelectionBars.size());
        if(verticalRange.first < mSelectionBars.size())
        {
            auto& bar = mSelectionBars[verticalRange.first];
            bar->setVisible(true);
            bar->setBounds(bounds.withTop(verticalRange.second.getStart()).withBottom(verticalRange.second.getEnd()));
        }
    }
}

void Track::Selector::colourChanged()
{
    // The selection is filled with a translucent colour that preserves the visibility of the results,
    // and delimited by opaque borders that remain visible on all the plots
    auto const colour = getLookAndFeel().findColour(Transport::SelectionBar::thumbCoulourId);
    for(auto channel = 0_z; channel < mSelectionBars.size() && channel < mFocusInfo.size(); ++channel)
    {
        auto& bar = mSelectionBars[channel];
        auto const hasFocus = mFocusInfo.test(channel);
        bar->setColour(Transport::SelectionBar::thumbCoulourId, colour.withAlpha(hasFocus ? 0.5f : 0.3f));
        bar->setColour(Transport::SelectionBar::borderColourId, colour.withAlpha(hasFocus ? 1.0f : 0.6f));
    }
}

void Track::Selector::applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info)
{
    switch(info.commandID)
    {
        case ApplicationCommandIDs::frameToggleDrawing:
        {
            auto const isDrawingMode = info.commandFlags & juce::ApplicationCommandInfo::CommandFlags::isTicked;
            for(auto& bar : mSelectionBars)
            {
                bar->setDefaultMouseCursor(isDrawingMode ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor);
            }
            break;
        }
        default:
            break;
    }
}

void Track::Selector::applicationCommandListChanged()
{
    Utils::notifyListener(mCommandManager, *this, {ApplicationCommandIDs::frameToggleDrawing});
}

void Track::Selector::setFocusInfo(FocusInfo const& info)
{
    mFocusInfo = info;
    colourChanged();
}

ANALYSE_FILE_END
