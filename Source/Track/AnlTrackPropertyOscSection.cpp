#include "AnlTrackPropertyOscSection.h"
#include "AnlTrackTools.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Track::PropertyOscSection::PropertyOscSection(Director& director)
: mDirector(director)
, mPropertyIdentifier(juce::translate("OSC Identifier"), juce::translate("The OSC identifier of the track"), [this](juce::String text)
                      {
                          mDirector.startAction();
                          mAccessor.setAttr<AttrType::oscIdentifier>(text, NotificationType::synchronous);
                          mDirector.endAction(ActionState::newTransaction, juce::translate("Set track OSC identifier"));
                      })
, mCopyButton(ScalableImage::fromSvg(AnlIconsData::Clipboard_svg, AnlIconsData::Clipboard_svgSize))
, mPropertySendViaOsc(juce::translate("Send the results via OSC"), juce::translate("Toggle track results to be sent via OSC"), [&](bool state)
                      {
                          mDirector.startAction();
                          mAccessor.setAttr<AttrType::sendViaOsc>(state, NotificationType::synchronous);
                          mDirector.endAction(ActionState::newTransaction, juce::translate("Toggle track results to be sent via OSC"));
                      })
{
    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::oscIdentifier:
            {
                mPropertyIdentifier.entry.setText(Tools::getEffectiveOscIdentifier(acsr), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::sendViaOsc:
            {
                mPropertySendViaOsc.entry.setToggleState(acsr.getAttr<AttrType::sendViaOsc>(), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::description:
            case AttrType::name:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::file:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::state:
            case AttrType::graphics:
            case AttrType::processing:
            case AttrType::warnings:
            case AttrType::graphicsSettings:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::height:
            case AttrType::focused:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::zoomValueMode:
            case AttrType::zoomAcsr:
            case AttrType::zoomLink:
            case AttrType::extraThresholds:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
        }
    };

    mCopyButton.onClick = [this]()
    {
        juce::SystemClipboard::copyTextToClipboard(Tools::getEffectiveOscIdentifier(mAccessor));
        Tooltip::showMessageBox(juce::translate("OSC identifier copied to clipboard"), mCopyButton, mCopyButton.getScreenBounds(), 2000);
    };
    mCopyButton.setTooltip(juce::translate("Copy to clipboard"));
    mCopyButton.setPadding(3);

    addAndMakeVisible(mPropertyIdentifier);
    addAndMakeVisible(mCopyButton);
    addAndMakeVisible(mPropertySendViaOsc);
    setSize(300, 200);
    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Track::PropertyOscSection::~PropertyOscSection()
{
    mAccessor.removeListener(mListener);
}

void Track::PropertyOscSection::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    auto const setBounds = [&](juce::Component& component)
    {
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromTop(component.getHeight()));
        }
    };

    auto identifierBounds = bounds.removeFromTop(mPropertyIdentifier.getHeight());
    // The button is aligned with the toggle button of the property below and its image has the same height
    mCopyButton.setBounds(identifierBounds.removeFromRight(identifierBounds.getHeight()).reduced(2));
    mPropertyIdentifier.setBounds(identifierBounds);
    setBounds(mPropertySendViaOsc);
    setSize(getWidth(), bounds.getY());
}

ANALYSE_FILE_END
