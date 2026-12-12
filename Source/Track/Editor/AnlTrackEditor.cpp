#include "AnlTrackEditor.h"
#include "../AnlTrackTools.h"
#include "../AnlTrackTooltip.h"

ANALYSE_FILE_BEGIN

Track::Editor::Editor(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor, juce::ApplicationCommandManager& commandManager, juce::Component& content, std::function<juce::String(juce::Point<int> const&)> getTooltip, bool paintBackground, std::unique_ptr<Navigator> customNavigator)
: mContent(content)
, mAccessor(director.getAccessor())
, mTimeZoomAccessor(timeZoomAccessor)
, mApplicationCommandManager(commandManager)
, mPaintBackground(paintBackground)
, mSnapshotName(mAccessor.getAttr<AttrType::name>())
, mSnapshotColour(mAccessor.getAttr<AttrType::graphicsSettings>().colours.background)
, mGetTooltip(std::move(getTooltip))
, mWriter(director, mTimeZoomAccessor, transportAccessor)
, mNavigator(customNavigator != nullptr ? std::move(customNavigator) : std::make_unique<Navigator>(mAccessor, mTimeZoomAccessor))
, mScroller(mAccessor, mTimeZoomAccessor, transportAccessor, mApplicationCommandManager)
, mSelector(mAccessor, mTimeZoomAccessor, transportAccessor)
{
    addAndMakeVisible(mContent);
    addAndMakeVisible(mScroller);
    addChildComponent(mWriter);
    addChildComponent(mNavigator.get());
    addAndMakeVisible(mSelector);
    // The scroller and the editor (popup menu and tooltip) receive the events of the component used by the current interaction mode
    for(auto* component : {static_cast<juce::Component*>(&mSelector), static_cast<juce::Component*>(&mWriter), static_cast<juce::Component*>(mNavigator.get())})
    {
        component->addMouseListener(&mScroller, true);
        component->addMouseListener(this, true);
    }

    if(mGetTooltip == nullptr)
    {
        mGetTooltip = [this](juce::Point<int> const& pt) -> juce::String
        {
            if(!getLocalBounds().contains(pt))
            {
                return {};
            }
            juce::StringArray lines;
            auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, pt.x);
            lines.add(juce::translate("Time: TIMESTR").replace("TIMESTR", Format::secondsToString(time)));
            lines.add(juce::translate("Mouse: VALSTR").replace("VALSTR", Tools::getZoomTootip(mAccessor, *this, pt.y)));
            lines.addArray(Tools::getValueTootip(mAccessor, mTimeZoomAccessor, *this, pt.y, time));
            return lines.joinIntoString("\n");
        };
    }

    mWriter.onModeUpdated = [this]()
    {
        editionUpdated();
    };

    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::state:
            case AttrType::height:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::graphics:
            case AttrType::warnings:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::processing:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::focused:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
                break;
            case AttrType::graphicsSettings:
            {
                if(mPaintBackground)
                {
                    repaint();
                }
                juce::SettableTooltipClient::setTooltip(Tools::getInfoTooltip(acsr));
                break;
            }
            case AttrType::file:
            case AttrType::description:
            case AttrType::name:
            {
                juce::SettableTooltipClient::setTooltip(Tools::getInfoTooltip(acsr));
                break;
            }
            case AttrType::channelsLayout:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
            {
                Tooltip::BubbleClient::setTooltip(mGetTooltip(getMouseXYRelative()));
                break;
            }
        }
    };

    mZoomListener.onAttrChanged = [this]([[maybe_unused]] Zoom::Accessor const& acsr, Zoom::AttrType attribute)
    {
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            case Zoom::AttrType::minimumLength:
            case Zoom::AttrType::anchor:
                break;
            case Zoom::AttrType::visibleRange:
            {
                Tooltip::BubbleClient::setTooltip(mGetTooltip(getMouseXYRelative()));
                break;
            }
        }
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
    mTimeZoomAccessor.addListener(mZoomListener, NotificationType::synchronous);
    mApplicationCommandManager.addListener(this);
    applicationCommandListChanged();
}

Track::Editor::~Editor()
{
    mSelector.removeMouseListener(&mWriter);
    for(auto* component : {static_cast<juce::Component*>(&mSelector), static_cast<juce::Component*>(&mWriter), static_cast<juce::Component*>(mNavigator.get())})
    {
        component->removeMouseListener(&mScroller);
        component->removeMouseListener(this);
    }
    mApplicationCommandManager.removeListener(this);
    mTimeZoomAccessor.removeListener(mZoomListener);
    mAccessor.removeListener(mListener);
}

void Track::Editor::setFocusInfo(FocusInfo const& info)
{
    mSelector.setFocusInfo(info);
}

void Track::Editor::resized()
{
    auto const bounds = getLocalBounds();
    mContent.setBounds(bounds);
    mWriter.setBounds(bounds);
    mNavigator->setBounds(bounds);
    mSelector.setBounds(bounds);
    mScroller.setBounds(bounds);
}

void Track::Editor::paint(juce::Graphics& g)
{
    if(mPaintBackground)
    {
        g.fillAll(mAccessor.getAttr<AttrType::graphicsSettings>().colours.background);
    }
}

void Track::Editor::mouseMove(juce::MouseEvent const& event)
{
    Tooltip::BubbleClient::setTooltip(mGetTooltip(getLocalPoint(event.eventComponent, event.getPosition())));
}

void Track::Editor::mouseDown(juce::MouseEvent const& event)
{
    if(onMouseDown != nullptr)
    {
        onMouseDown(event);
    }
    else if(event.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        fillPopupMenu(menu);
        menu.showMenuAsync(juce::PopupMenu::Options().withDeletionCheck(*this));
    }
}

void Track::Editor::mouseEnter(juce::MouseEvent const& event)
{
    Tooltip::BubbleClient::setTooltip(mGetTooltip(getLocalPoint(event.eventComponent, event.getPosition())));
}

void Track::Editor::mouseExit([[maybe_unused]] juce::MouseEvent const& event)
{
    Tooltip::BubbleClient::setTooltip("");
}

void Track::Editor::applicationCommandInvoked([[maybe_unused]] juce::ApplicationCommandTarget::InvocationInfo const& info)
{
    // The command manager notifies the listeners before performing the commands, so the interaction
    // is updated when the command status changes after the invocation (see applicationCommandListChanged())
}

void Track::Editor::applicationCommandListChanged()
{
    using CommandIDs = ApplicationCommandIDs;
    auto const isTicked = [this](int commandId)
    {
        return Utils::isCommandTicked(mApplicationCommandManager, commandId);
    };

    auto const navigationMode = [&]()
    {
        if(isTicked(CommandIDs::frameToolZoomToSelection))
        {
            return Navigator::NavigationMode::select;
        }
        if(isTicked(CommandIDs::frameToolZoomToPoint))
        {
            return Navigator::NavigationMode::zoomToPoint;
        }
        return Navigator::NavigationMode::translate;
    }();
    mNavigator->setNavigationMode(navigationMode);
    auto const editionTool = [&]()
    {
        if(isTicked(CommandIDs::frameToolResize))
        {
            return Writer::Tool::resize;
        }
        if(isTicked(CommandIDs::frameToolInspect))
        {
            return Writer::Tool::inspect;
        }
        return Writer::Tool::draw;
    }();
    mWriter.setTool(editionTool);

    auto const interactionMode = [&]()
    {
        if(isTicked(CommandIDs::frameModeNavigate))
        {
            return InteractionMode::navigate;
        }
        if(isTicked(CommandIDs::frameModeEdit))
        {
            return InteractionMode::edit;
        }
        return InteractionMode::select;
    }();
    auto const modeChanged = std::exchange(mInteractionMode, interactionMode) != interactionMode;
    mNavigator->setVisible(interactionMode == InteractionMode::navigate);
    mWriter.setVisible(interactionMode == InteractionMode::edit);
    // In edition mode, the writer follows the mouse over the selector to know if it must intercept the mouse clicks
    mSelector.removeMouseListener(&mWriter);
    if(interactionMode == InteractionMode::edit)
    {
        mSelector.addMouseListener(&mWriter, true);
    }
    editionUpdated();
    if(modeChanged)
    {
        refreshMouseCursor();
    }
}

void Track::Editor::refreshMouseCursor()
{
    // The cursor is only updated when the mouse moves over another component, so a fake mouse move is triggered
    // to find the component under the mouse again (the navigator, the writer or the selector) and to use its cursor
    if(isMouseOver(true))
    {
        juce::Desktop::getInstance().getMainMouseSource().triggerFakeMove();
    }
}

void Track::Editor::editionUpdated()
{
    auto wasIntercepting = false;
    auto wasInterceptingChildren = false;
    mSelector.getInterceptsMouseClicks(wasIntercepting, wasInterceptingChildren);
    switch(mInteractionMode)
    {
        case InteractionMode::navigate:
        {
            mSelector.setInterceptsMouseClicks(false, false);
            break;
        }
        case InteractionMode::select:
        {
            mSelector.setInterceptsMouseClicks(true, true);
            break;
        }
        case InteractionMode::edit:
        {
            // The selector manages the mouse when the writer has nothing to do (with the resize tool outside the frames for example)
            auto const performingAction = mWriter.isPerformingAction();
            mSelector.setInterceptsMouseClicks(!performingAction, !performingAction);
            break;
        }
    }
    auto isIntercepting = false;
    auto isInterceptingChildren = false;
    mSelector.getInterceptsMouseClicks(isIntercepting, isInterceptingChildren);
    if(isIntercepting != wasIntercepting)
    {
        refreshMouseCursor();
    }
}

void Track::Editor::fillPopupMenu(juce::PopupMenu& menu)
{
    using CommandIDs = ApplicationCommandIDs;
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::editUndo);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::editRedo);
    menu.addSeparator();
    // clang-format off
    static auto constexpr commandIds =
    {
          CommandIDs::frameSelectAll
        , CommandIDs::frameDelete
        , CommandIDs::frameCopy
        , CommandIDs::frameCut
        , CommandIDs::framePaste
        , CommandIDs::frameDuplicate
        , CommandIDs::frameInsert
        , CommandIDs::frameBreak
        , CommandIDs::frameResetDurationToZero
        , CommandIDs::frameResetDurationToFull
    };
    // clang-format on
    for(auto const& commandId : commandIds)
    {
        menu.addCommandItem(&mApplicationCommandManager, commandId);
    }
    menu.addSeparator();
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameExport);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameExportTo);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameOverwriteOriginal);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameSystemCopy);
    menu.addSeparator();
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameModeSelect);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameModeNavigate);
    menu.addCommandItem(&mApplicationCommandManager, CommandIDs::frameModeEdit);
}

ANALYSE_FILE_END
