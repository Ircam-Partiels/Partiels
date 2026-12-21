#include "AnlDocumentTransportDisplay.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Document::TransportDisplay::TransportDisplay(Transport::Accessor& accessor, Zoom::Accessor& zoomAcsr, juce::ApplicationCommandManager& commandManager)
: mTransportAccessor(accessor)
, mZoomAccessor(zoomAcsr)
, mApplicationCommandManager(commandManager)
, mRewindButton(ScalableImage::fromSvg(AnlIconsData::Rewind_svg, AnlIconsData::Rewind_svgSize))
, mStopButton(ScalableImage::fromSvg(AnlIconsData::StopPlayback_svg, AnlIconsData::StopPlayback_svgSize))
, mPlayButton(ScalableImage::fromSvg(AnlIconsData::Play_svg, AnlIconsData::Play_svgSize))
, mPauseButton(ScalableImage::fromSvg(AnlIconsData::Pause_svg, AnlIconsData::Pause_svgSize))
, mLoopButton(ScalableImage::fromSvg(AnlIconsData::Loop_svg, AnlIconsData::Loop_svgSize))
{
    mTransportListener.onAttrChanged = [&](Transport::Accessor const& acsr, Transport::AttrType attribute)
    {
        switch(attribute)
        {
            case Transport::AttrType::playback:
            case Transport::AttrType::paused:
            {
                auto const state = acsr.getAttr<Transport::AttrType::playback>();
                mRewindButton.setEnabled(state || Transport::Tools::canRewindPlayhead(acsr));
                mPosition.setEnabled(!state);
                mPosition.setTime(Transport::Tools::getCurrentPlayhead(acsr), juce::NotificationType::dontSendNotification);
            }
            break;
            case Transport::AttrType::startPlayhead:
            {
                if(!Transport::Tools::isRunningPlayheadCurrent(acsr))
                {
                    mPosition.setTime(acsr.getAttr<Transport::AttrType::startPlayhead>(), juce::NotificationType::dontSendNotification);
                }
                mRewindButton.setEnabled(Transport::Tools::canRewindPlayhead(acsr));
            }
            break;
            case Transport::AttrType::runningPlayhead:
            {
                if(Transport::Tools::isRunningPlayheadCurrent(acsr))
                {
                    mPosition.setTime(acsr.getAttr<Transport::AttrType::runningPlayhead>(), juce::NotificationType::dontSendNotification);
                }
            }
            break;
            case Transport::AttrType::looping:
            {
                auto const state = acsr.getAttr<Transport::AttrType::looping>();
                mLoopButton.setToggleState(state, juce::NotificationType::dontSendNotification);
                mRewindButton.setEnabled(Transport::Tools::canRewindPlayhead(acsr));
            }
            break;
            case Transport::AttrType::loopRange:
            {
                mRewindButton.setEnabled(Transport::Tools::canRewindPlayhead(acsr));
            }
            break;
            case Transport::AttrType::gain:
            {
                auto const decibel = juce::Decibels::gainToDecibels(acsr.getAttr<Transport::AttrType::gain>(), -90.0);
                mVolumeSlider.setValue(decibel, juce::NotificationType::dontSendNotification);
            }
            break;
            case Transport::AttrType::stopAtLoopEnd:
            case Transport::AttrType::autoScroll:
            case Transport::AttrType::markers:
            case Transport::AttrType::magnetize:
            case Transport::AttrType::selection:
                break;
        }
    };

    mZoomListener.onAttrChanged = [this](Zoom::Accessor const& acsr, Zoom::AttrType attribute)
    {
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            {
                mPosition.setRange(acsr.getAttr<Zoom::AttrType::globalRange>(), juce::NotificationType::dontSendNotification);
            }
            break;
            case Zoom::AttrType::minimumLength:
            case Zoom::AttrType::visibleRange:
            case Zoom::AttrType::anchor:
                break;
        }
    };

    mRewindButton.setPadding(3);
    mRewindButton.setCommandToTrigger(std::addressof(mApplicationCommandManager), ApplicationCommandIDs::transportRewindPlayHead, true);

    mStopButton.setPadding(3);
    mStopButton.setCommandToTrigger(std::addressof(mApplicationCommandManager), ApplicationCommandIDs::transportStopPlayback, true);

    mPlayButton.setPadding(3);
    mPlayButton.setCommandToTrigger(std::addressof(mApplicationCommandManager), ApplicationCommandIDs::transportStartPlayback, true);

    mPauseButton.setPadding(3);
    mPauseButton.setCommandToTrigger(std::addressof(mApplicationCommandManager), ApplicationCommandIDs::transportPausePlayback, true);

    mLoopButton.setClickingTogglesState(true);
    mLoopButton.setPadding(3);
    mLoopButton.onClick = [&]()
    {
        mApplicationCommandManager.invokeDirectly(ApplicationCommandIDs::transportToggleLooping, true);
    };

    mVolumeSlider.setTooltip(juce::translate("The volume of the audio playback"));
    mVolumeSlider.setRange(-90.0, 12.0);
    mVolumeSlider.setDoubleClickReturnValue(true, 0.0);
    mVolumeSlider.onValueChange = [&]()
    {
        auto const gain = std::min(juce::Decibels::decibelsToGain(mVolumeSlider.getValue(), -90.0), 12.0);
        mTransportAccessor.setAttr<Transport::AttrType::gain>(gain, NotificationType::synchronous);
    };

    mPosition.setTooltip(juce::translate("The time position of the playhead"));
    mPosition.onTimeChanged = [&](double time)
    {
        mTransportAccessor.setAttr<Transport::AttrType::startPlayhead>(time, NotificationType::synchronous);
    };

    addAndMakeVisible(mRewindButton);
    addAndMakeVisible(mStopButton);
    addAndMakeVisible(mPlayButton);
    addAndMakeVisible(mPauseButton);
    addAndMakeVisible(mLoopButton);
    addAndMakeVisible(mPosition);
    addAndMakeVisible(mVolumeSlider);
    mTransportAccessor.addListener(mTransportListener, NotificationType::synchronous);
    mZoomAccessor.addListener(mZoomListener, NotificationType::synchronous);
    mApplicationCommandManager.addListener(this);
    applicationCommandListChanged();
}

Document::TransportDisplay::~TransportDisplay()
{
    mApplicationCommandManager.removeListener(this);
    mZoomAccessor.removeListener(mZoomListener);
    mTransportAccessor.removeListener(mTransportListener);
}

void Document::TransportDisplay::resized()
{
    auto bounds = getLocalBounds();
    auto const buttonSize = bounds.getHeight();
    // The play button is the main button so it is larger than the other buttons
    auto const secondaryButtonSize = buttonSize - 10;
    // A margin is kept on the left of the buttons
    bounds.removeFromLeft((buttonSize - secondaryButtonSize) * 2);
    mRewindButton.setBounds(bounds.removeFromLeft(secondaryButtonSize).withSizeKeepingCentre(secondaryButtonSize, secondaryButtonSize));
    mStopButton.setBounds(bounds.removeFromLeft(secondaryButtonSize).withSizeKeepingCentre(secondaryButtonSize, secondaryButtonSize));
    mPlayButton.setBounds(bounds.removeFromLeft(buttonSize).reduced(1));
    mPauseButton.setBounds(bounds.removeFromLeft(secondaryButtonSize).withSizeKeepingCentre(secondaryButtonSize, secondaryButtonSize));
    mLoopButton.setBounds(bounds.removeFromLeft(secondaryButtonSize).withSizeKeepingCentre(secondaryButtonSize, secondaryButtonSize));
    mVolumeSlider.setBounds(bounds.removeFromBottom(buttonSize / 3));
    mPosition.setBounds(bounds);
    mPosition.setFont(juce::Font(juce::FontOptions(static_cast<float>(bounds.getHeight()) * 0.8f)));
}

void Document::TransportDisplay::applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info)
{
    switch(info.commandID)
    {
        case ApplicationCommandIDs::transportToggleLooping:
        {
            mLoopButton.setToggleState(info.commandFlags & juce::ApplicationCommandInfo::CommandFlags::isTicked, juce::NotificationType::dontSendNotification);
        }
        break;
        default:
            break;
    }
}

void Document::TransportDisplay::applicationCommandListChanged()
{
    mLoopButton.setTooltip(Utils::getCommandDescriptionWithKey(mApplicationCommandManager, ApplicationCommandIDs::transportToggleLooping));
    Utils::notifyListener(mApplicationCommandManager, *this, {ApplicationCommandIDs::transportToggleLooping});
}

class TransportDisplayTest
: public juce::UnitTest
{
public:
    TransportDisplayTest()
    : juce::UnitTest("TransportDisplay", "Document")
    {
    }

    ~TransportDisplayTest() override = default;

    void runTest() override
    {
        LookAndFeel lookAndFeel;
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        {
            Transport::Accessor transportAcsr;
            Zoom::Accessor zoomAcsr({0.0, 10.0}, 0.01);
            CommandTarget target(transportAcsr);
            juce::ApplicationCommandManager commandManager;
            commandManager.registerAllCommandsForTarget(std::addressof(target));
            commandManager.setFirstCommandTarget(std::addressof(target));
            transportAcsr.setAttr<Transport::AttrType::startPlayhead>(1.0, NotificationType::synchronous);
            transportAcsr.setAttr<Transport::AttrType::runningPlayhead>(1.0, NotificationType::synchronous);

            // The buttons update their states asynchronously when the command status changes,
            // so the display is created after setting the state of the transport
            auto const checkState = [&](juce::String const& stateName, bool isPlaying, bool isPaused)
            {
                beginTest(stateName);
                transportAcsr.setAttr<Transport::AttrType::playback>(isPlaying, NotificationType::synchronous);
                transportAcsr.setAttr<Transport::AttrType::paused>(isPaused, NotificationType::synchronous);
                transportAcsr.setAttr<Transport::AttrType::runningPlayhead>(isPlaying || isPaused ? 2.5 : 1.0, NotificationType::synchronous);
                Document::TransportDisplay display(transportAcsr, zoomAcsr, commandManager);
                display.setSize(344, 40);
                auto const buttons = getButtons(display);
                expectEquals(static_cast<int>(buttons.size()), 5);
                if(buttons.size() == 5_z)
                {
                    auto const& stopButton = *buttons[1_z];
                    auto const& playButton = *buttons[2_z];
                    auto const& pauseButton = *buttons[3_z];
                    expect(playButton.isEnabled());
                    expect(playButton.getToggleState() == isPlaying);
                    expect(pauseButton.isEnabled() == (isPlaying || isPaused));
                    expect(pauseButton.getToggleState() == isPaused);
                    expect(stopButton.isEnabled() == (isPlaying || isPaused));
                    expect(stopButton.getX() < playButton.getX() && playButton.getX() < pauseButton.getX());
                    expect(playButton.getWidth() > pauseButton.getWidth());
                }
                expect(TestSnapshot::save(display, "TransportDisplay " + stateName).wasOk());
            };
            checkState("Stopped", false, false);
            checkState("Playing", true, false);
            checkState("Paused", false, true);
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

private:
    class CommandTarget
    : public juce::ApplicationCommandTarget
    {
    public:
        CommandTarget(Transport::Accessor& accessor)
        : mAccessor(accessor)
        {
        }

        ~CommandTarget() override = default;

        // juce::ApplicationCommandTarget
        juce::ApplicationCommandTarget* getNextCommandTarget() override
        {
            return nullptr;
        }

        void getAllCommands(juce::Array<juce::CommandID>& commands) override
        {
            commands.addArray({ApplicationCommandIDs::transportStartPlayback, ApplicationCommandIDs::transportPausePlayback, ApplicationCommandIDs::transportStopPlayback, ApplicationCommandIDs::transportRewindPlayHead, ApplicationCommandIDs::transportToggleLooping});
        }

        void getCommandInfo(juce::CommandID const commandID, juce::ApplicationCommandInfo& result) override
        {
            auto const isRunning = Transport::Tools::isRunningPlayheadCurrent(mAccessor);
            result.setInfo(juce::String(commandID), "", "Transport", 0);
            switch(commandID)
            {
                case ApplicationCommandIDs::transportStartPlayback:
                    result.setTicked(mAccessor.getAttr<Transport::AttrType::playback>());
                    break;
                case ApplicationCommandIDs::transportPausePlayback:
                    result.setActive(isRunning);
                    result.setTicked(mAccessor.getAttr<Transport::AttrType::paused>());
                    break;
                case ApplicationCommandIDs::transportStopPlayback:
                    result.setActive(isRunning);
                    break;
                default:
                    break;
            }
        }

        bool perform([[maybe_unused]] juce::ApplicationCommandTarget::InvocationInfo const& info) override
        {
            return false;
        }

    private:
        Transport::Accessor& mAccessor;
    };

    static std::vector<juce::Button const*> getButtons(juce::Component const& component)
    {
        std::vector<juce::Button const*> buttons;
        for(auto const* child : component.getChildren())
        {
            if(auto const* button = dynamic_cast<juce::Button const*>(child))
            {
                buttons.push_back(button);
            }
        }
        return buttons;
    }
};

static TransportDisplayTest transportDisplayTest;

ANALYSE_FILE_END
