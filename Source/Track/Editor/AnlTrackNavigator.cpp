#include "AnlTrackNavigator.h"
#include "../AnlTrackTools.h"
#include <AnlCursorsData.h>

ANALYSE_FILE_BEGIN

Track::Navigator::Navigator(Accessor& accessor, Zoom::Accessor& timeZoomAccessor)
: mAccessor(accessor)
, mTimeRuler(timeZoomAccessor, Zoom::Ruler::Orientation::horizontal)
{
    addAndMakeVisible(mTimeRuler);
    mTimeRuler.setInterceptsMouseClicks(false, false);
    mTimeRuler.setColour(Zoom::Ruler::ColourIds::backgroundColourId, juce::Colours::transparentBlack);
    mTimeRuler.setColour(Zoom::Ruler::ColourIds::gridColourId, juce::Colours::transparentBlack);
    mTimeRuler.setNavigationMode(mNavigationMode);
    mTimeRuler.onMouseDown = [](juce::MouseEvent const& event)
    {
        return !event.mods.isPopupMenu();
    };
    mTimeRuler.onDoubleClick = [&]([[maybe_unused]] juce::MouseEvent const& event)
    {
        // The double click resets the zoom except with the zoom to point tool that zooms at each click
        if(mNavigationMode != NavigationMode::zoomToPoint)
        {
            auto const timeGlobalRange = timeZoomAccessor.getAttr<Zoom::AttrType::globalRange>();
            timeZoomAccessor.setAttr<Zoom::AttrType::visibleRange>(timeGlobalRange, NotificationType::synchronous);
        }
    };
    addMouseListener(std::addressof(mTimeRuler), true);
    updateNavigationCursor();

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
            case AttrType::edit:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::state:
            case AttrType::height:
            case AttrType::zoomValueMode:
            case AttrType::extraThresholds:
            case AttrType::warnings:
            case AttrType::processing:
            case AttrType::focused:
            case AttrType::graphics:
            case AttrType::graphicsSettings:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::description:
            case AttrType::results:
            case AttrType::channelsLayout:
            {
                // The rulers must not listen to the navigator anymore before being deleted
                for(auto& ruler : mVerticalRulers)
                {
                    removeMouseListener(ruler.get());
                }
                auto zoomAcsr = Tools::getVerticalZoomAccessor(mAccessor, false);
                if(!mVerticalZoomAcsr.has_value() || !zoomAcsr.has_value() || std::addressof(mVerticalZoomAcsr.value().get()) != std::addressof(zoomAcsr.value().get()))
                {
                    mVerticalRulers.clear();
                    mVerticalZoomAcsr = zoomAcsr;
                }
                if(!zoomAcsr.has_value())
                {
                    return;
                }
                auto const channelsLayout = acsr.getAttr<AttrType::channelsLayout>();
                while(channelsLayout.size() < mVerticalRulers.size())
                {
                    mVerticalRulers.pop_back();
                }
                while(channelsLayout.size() > mVerticalRulers.size())
                {
                    auto ruler = createVerticalRuler(zoomAcsr.value().get());
                    addChildComponent(ruler.get());
                    mVerticalRulers.push_back(std::move(ruler));
                }
                resized();
                break;
            }
        }
    };
    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Track::Navigator::~Navigator()
{
    mAccessor.removeListener(mListener);
    for(auto& ruler : mVerticalRulers)
    {
        removeMouseListener(ruler.get());
    }
    removeMouseListener(std::addressof(mTimeRuler));
}

std::unique_ptr<Zoom::Ruler> Track::Navigator::createVerticalRuler(Zoom::Accessor& zoomAccessor)
{
    auto ruler = std::make_unique<Zoom::Ruler>(zoomAccessor, Zoom::Ruler::Orientation::vertical);
    ruler->setInterceptsMouseClicks(false, false);
    ruler->setColour(Zoom::Ruler::ColourIds::backgroundColourId, juce::Colours::transparentBlack);
    ruler->setColour(Zoom::Ruler::ColourIds::gridColourId, juce::Colours::transparentBlack);
    ruler->setNavigationMode(mNavigationMode);
    ruler->onMouseDown = [](juce::MouseEvent const& event)
    {
        return !event.mods.isPopupMenu();
    };
    ruler->onDoubleClick = [this]([[maybe_unused]] juce::MouseEvent const& event)
    {
        if(mNavigationMode != NavigationMode::zoomToPoint && mVerticalZoomAcsr.has_value())
        {
            auto const& valueGlobalRange = mVerticalZoomAcsr.value().get().getAttr<Zoom::AttrType::globalRange>();
            mVerticalZoomAcsr.value().get().setAttr<Zoom::AttrType::visibleRange>(valueGlobalRange, NotificationType::synchronous);
        }
    };
    return ruler;
}

void Track::Navigator::setNavigationMode(NavigationMode mode)
{
    if(std::exchange(mNavigationMode, mode) == mode)
    {
        return;
    }
    mTimeRuler.setNavigationMode(mode);
    for(auto& ruler : mVerticalRulers)
    {
        ruler->setNavigationMode(mode);
    }
    updateNavigationCursor();
}

void Track::Navigator::resized()
{
    auto const bounds = getLocalBounds();
    mTimeRuler.setBounds(bounds);
    for(auto& ruler : mVerticalRulers)
    {
        ruler->setVisible(false);
    }
    if(mVerticalZoomAcsr.has_value())
    {
        auto const verticalRanges = Tools::getChannelVerticalRanges(mAccessor, bounds);
        for(auto const& verticalRange : verticalRanges)
        {
            MiscWeakAssert(verticalRange.first < mVerticalRulers.size());
            if(verticalRange.first < mVerticalRulers.size())
            {
                auto& ruler = mVerticalRulers[verticalRange.first];
                ruler->setVisible(true);
                ruler->setBounds(bounds.withTop(verticalRange.second.getStart()).withBottom(verticalRange.second.getEnd()));
            }
        }
    }
    updateRulers();
}

void Track::Navigator::updateRulers()
{
    // Only the visible rulers listen to the navigator (each ruler ignores the events outside its bounds)
    for(auto& ruler : mVerticalRulers)
    {
        // Removes the ruler first to ensure that it is never registered twice
        removeMouseListener(ruler.get());
        if(ruler->isVisible())
        {
            addMouseListener(ruler.get(), true);
        }
    }
}

void Track::Navigator::updateNavigationCursor()
{
    switch(mNavigationMode)
    {
        case NavigationMode::zoom:
        case NavigationMode::zoomToPoint:
        {
            static auto const zoomImage = juce::ImageCache::getFromMemory(AnlCursorsData::selectionzoom_png, AnlCursorsData::selectionzoom_pngSize);
            static auto const zoomCursor = juce::MouseCursor(zoomImage, 8, 8, 2.0f);
            setMouseCursor(zoomCursor);
            break;
        }
        case NavigationMode::translate:
        case NavigationMode::navigate:
        {
            setMouseCursor({juce::MouseCursor::StandardCursorType::UpDownLeftRightResizeCursor});
            break;
        }
        case NavigationMode::select:
        {
            static auto const selectImage = juce::ImageCache::getFromMemory(AnlCursorsData::selectionrectangle_png, AnlCursorsData::selectionrectangle_pngSize);
            static auto const selectCursor = juce::MouseCursor(selectImage, 8, 8, 2.0f);
            setMouseCursor(selectCursor);
            break;
        }
    }
}

ANALYSE_FILE_END
