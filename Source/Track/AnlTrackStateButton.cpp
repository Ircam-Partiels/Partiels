#include "AnlTrackStateButton.h"
#include "AnlTrackTools.h"
#include "AnlTrackTooltip.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Track::StateButton::StateButton(Director& director)
: mDirector(director)
, mStateIcon(ScalableImage::fromSvg(AnlIconsData::Alert_svg, AnlIconsData::Alert_svgSize))
{
    addAndMakeVisible(mProcessingButton);
    addAndMakeVisible(mStateIcon);
    mStateIcon.setWantsKeyboardFocus(false);
    mStateIcon.onClick = [this]()
    {
        mDirector.askToResolveWarnings();
    };

    mListener.onAttrChanged = [&](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::name:
            case AttrType::processing:
            case AttrType::warnings:
            {
                auto const tooltip = acsr.getAttr<AttrType::name>() + ": " + Tools::getStateTootip(acsr);
                auto const checkedImage = ScalableImage::fromSvg(AnlIconsData::Checked_svg, AnlIconsData::Checked_svgSize);
                auto const alertImage = ScalableImage::fromSvg(AnlIconsData::Alert_svg, AnlIconsData::Alert_svgSize);
                mProcessingButton.setInactiveImage(hasWarning() ? alertImage : checkedImage);
                mProcessingButton.setTooltip(tooltip);
                mProcessingButton.setVisible(isProcessingOrRendering());
                mProcessingButton.setActive(isProcessingOrRendering());

                mStateIcon.setImages(hasWarning() ? alertImage : checkedImage);
                mStateIcon.setEnabled(hasWarning());
                mStateIcon.setTooltip(tooltip);
                mStateIcon.setVisible(!isProcessingOrRendering());
            }
            break;
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::description:
            case AttrType::state:
            case AttrType::file:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::graphics:
            case AttrType::identifier:
            case AttrType::height:
            case AttrType::graphicsSettings:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::focused:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
        }
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Track::StateButton::~StateButton()
{
    mAccessor.removeListener(mListener);
}

void Track::StateButton::resized()
{
    mProcessingButton.setBounds(getLocalBounds());
    mStateIcon.setBounds(getLocalBounds());
}

bool Track::StateButton::isProcessingOrRendering() const
{
    auto const state = mAccessor.getAttr<AttrType::processing>();
    return std::get<0>(state) || std::get<2>(state);
}

bool Track::StateButton::hasWarning() const
{
    return mAccessor.getAttr<AttrType::warnings>() != WarningType::none;
}

ANALYSE_FILE_END
