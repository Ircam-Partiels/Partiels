#include "AnlTrackWriter.h"
#include "../AnlTrackTools.h"
#include "../Result/AnlTrackResultModifier.h"

ANALYSE_FILE_BEGIN

Track::Writer::Writer(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor)
: mDirector(director)
, mAccessor(mDirector.getAccessor())
, mTimeZoomAccessor(timeZoomAccessor)
, mTransportAccessor(transportAccessor)
{
}

void Track::Writer::setTool(Tool tool)
{
    if(std::exchange(mTool, tool) != tool && !isMouseButtonDownAnywhere())
    {
        updateActionMode(juce::ModifierKeys::getCurrentModifiers(), getMouseXYRelative());
    }
}

bool Track::Writer::isPerformingAction() const
{
    return isEnabled() && mActionMode != ActionMode::none;
}

double Track::Writer::getTimeEpsilon() const
{
    return 2.0 / static_cast<double>(std::max(getWidth(), 1)) * mTimeZoomAccessor.getAttr<Zoom::AttrType::visibleRange>().getLength();
}

void Track::Writer::mouseMove(juce::MouseEvent const& originalEvent)
{
    // The events can come from the selector when the writer follows the mouse over it
    auto const event = originalEvent.getEventRelativeTo(this);
    updateActionMode(event);
}

void Track::Writer::mouseEnter(juce::MouseEvent const& originalEvent)
{
    auto const event = originalEvent.getEventRelativeTo(this);
    updateActionMode(event);
}

void Track::Writer::mouseDown(juce::MouseEvent const& originalEvent)
{
    auto const event = originalEvent.getEventRelativeTo(this);
    // The popup menu is managed by the editor
    if(event.mods.isPopupMenu())
    {
        return;
    }
    updateActionMode(event);
    switch(mActionMode)
    {
        case ActionMode::none:
            break;
        case ActionMode::create:
        {
            auto const channel = Tools::getChannelVerticalRange(mAccessor, getLocalBounds(), event.y, false);
            if(!channel.has_value())
            {
                break;
            }

            auto const getDefaultExtra = [this]()
            {
                std::vector<float> extras;
                auto const& extraOutputs = mAccessor.getAttr<AttrType::description>().extraOutputs;
                extras.reserve(extraOutputs.size());
                for(auto index = 0_z; index < extraOutputs.size(); ++index)
                {
                    auto const extraRange = Tools::getExtraRange(mAccessor, index);
                    extras.push_back(extraRange.has_value() ? static_cast<float>(extraRange->getEnd()) : 1.0f);
                }
                return extras;
            };

            auto const frameType = Tools::getFrameType(mAccessor);
            if(frameType.has_value())
            {
                switch(frameType.value())
                {
                    case Track::FrameType::label:
                    {
                        auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                        mCurrentEdition.channel = std::get<0_z>(channel.value());
                        mCurrentEdition.data = std::vector<Result::Data::Marker>{{time, 0.0, "", getDefaultExtra()}};
                        mAccessor.setAttr<AttrType::edit>(mCurrentEdition, NotificationType::synchronous);
                        // The new marker follows the mouse until the button is released
                        setMouseCursor(juce::MouseCursor::StandardCursorType::LeftRightResizeCursor);
                        break;
                    }
                    case Track::FrameType::value:
                    {
                        auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                        auto const& valueZoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
                        auto const range = valueZoomAcsr.getAttr<Zoom::AttrType::visibleRange>();
                        auto const top = static_cast<float>(std::get<1_z>(*channel).getStart());
                        auto const bottom = static_cast<float>(std::get<1_z>(*channel).getEnd());
                        auto value = Tools::pixelToValue(static_cast<float>(event.y), range, {0.0f, top, 1.0f, bottom - top});
                        auto const isLog = mAccessor.getAttr<AttrType::zoomLogScale>() && Tools::hasVerticalZoomInHertz(mAccessor);
                        if(isLog)
                        {
                            auto const nyquist = mAccessor.getAttr<AttrType::sampleRate>() / 2.0;
                            auto const scaleRatio = static_cast<float>(std::max(Tools::getMidiFromHertz(nyquist), 1.0) / nyquist);
                            value = Tools::getHertzFromMidi(value * scaleRatio);
                        }
                        mCurrentEdition.channel = std::get<0_z>(channel.value());
                        mCurrentEdition.data = std::vector<Result::Data::Point>{{time, 0.0, value, getDefaultExtra()}};
                        mMouseDownTime = time;
                        break;
                    }
                    case Track::FrameType::vector:
                        break;
                }
            }
        }
        break;
        case ActionMode::move:
        {
            auto const channel = Tools::getChannelVerticalRange(mAccessor, getLocalBounds(), event.y, false);
            if(!channel.has_value())
            {
                break;
            }
            auto const& results = mAccessor.getAttr<AttrType::results>();
            auto const access = results.getReadAccess();
            if(!static_cast<bool>(access))
            {
                break;
            }
            auto const markers = results.getMarkers();
            auto const channelIndex = std::get<0_z>(channel.value());
            if(markers == nullptr || markers->size() <= channelIndex || markers->at(channelIndex).empty())
            {
                break;
            }

            auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
            auto const epsilon = getTimeEpsilon();
            auto const& markerChannel = markers->at(channelIndex);
            mCurrentEdition.channel = channelIndex;
            mMouseDownTime = time;
            auto const it = std::lower_bound(markerChannel.cbegin(), markerChannel.cend(), time - epsilon, Result::lower_cmp<Results::Marker>);
            if(it == markerChannel.cend())
            {
                break;
            }
            mInitialDuration = std::get<1_z>(*it);
            if(std::get<0_z>(*it) > time + epsilon)
            {
                break;
            }
            mCurrentEdition.data = std::vector<Result::Data::Marker>{{time, std::get<1_z>(*it), std::get<2_z>(*it), std::get<3_z>(*it)}};
            mCurrentEdition.range.setStart(std::get<0_z>(*it));
            auto const next = std::next(it);
            mCurrentEdition.range.setEnd(next == markerChannel.cend() ? std::numeric_limits<double>::max() : std::get<0_z>(*next));
        }
        break;
        case ActionMode::resize:
        {
            auto const channel = Tools::getChannelVerticalRange(mAccessor, getLocalBounds(), event.y, false);
            if(!channel.has_value())
            {
                break;
            }
            auto const& results = mAccessor.getAttr<AttrType::results>();
            auto const access = results.getReadAccess();
            if(!static_cast<bool>(access))
            {
                break;
            }

            auto const channelIndex = std::get<0_z>(channel.value());
            auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
            auto const epsilon = getTimeEpsilon();
            auto const selectFrame = [&](auto const& channels)
            {
                using frame_type = typename std::decay_t<decltype(channels)>::value_type::value_type;
                if(channels.size() <= channelIndex || channels.at(channelIndex).empty())
                {
                    return;
                }
                auto const& frames = channels.at(channelIndex);
                auto const it = std::prev(std::upper_bound(std::next(frames.cbegin()), frames.cend(), time, Result::upper_cmp<frame_type>));
                if(time < std::get<0_z>(*it) - epsilon || time > std::get<0_z>(*it) + std::get<1_z>(*it) + epsilon)
                {
                    return;
                }
                mCurrentEdition.channel = channelIndex;
                mMouseDownTime = time;
                mInitialDuration = std::get<1_z>(*it);
                mCurrentEdition.data = std::vector<frame_type>{*it};
                mCurrentEdition.range.setStart(std::get<0_z>(*it));
                auto const next = std::next(it);
                mCurrentEdition.range.setEnd(next == frames.cend() ? std::numeric_limits<double>::max() : std::get<0_z>(*next));
            };
            if(auto const markers = results.getMarkers())
            {
                selectFrame(*markers);
            }
            else if(auto const points = results.getPoints())
            {
                selectFrame(*points);
            }
        }
        break;
    }
}

void Track::Writer::mouseDrag(juce::MouseEvent const& originalEvent)
{
    auto const event = originalEvent.getEventRelativeTo(this);
    if(event.mods.isPopupMenu())
    {
        return;
    }
    switch(mActionMode)
    {
        case ActionMode::none:
            break;
        case ActionMode::create:
        {
            auto const frameType = Tools::getFrameType(mAccessor);
            if(frameType.has_value())
            {
                switch(frameType.value())
                {
                    case Track::FrameType::label:
                    {
                        auto* markersData = std::get_if<std::vector<Result::Data::Marker>>(&mCurrentEdition.data);
                        MiscWeakAssert(markersData != nullptr && !markersData->empty());
                        if(markersData == nullptr || markersData->empty())
                        {
                            return;
                        }
                        std::get<0_z>(markersData->front()) = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                        mAccessor.setAttr<AttrType::edit>(mCurrentEdition, NotificationType::synchronous);
                    }
                    break;
                    case Track::FrameType::value:
                    {
                        auto* pointsData = std::get_if<std::vector<Result::Data::Point>>(&mCurrentEdition.data);
                        MiscWeakAssert(pointsData != nullptr && !pointsData->empty());
                        if(pointsData == nullptr || pointsData->empty())
                        {
                            return;
                        }
                        auto const channels = Tools::getChannelVerticalRanges(mAccessor, getLocalBounds());
                        if(channels.empty() || channels.count(mCurrentEdition.channel) == 0_z)
                        {
                            return;
                        }
                        auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                        auto const& valueZoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
                        auto const range = valueZoomAcsr.getAttr<Zoom::AttrType::visibleRange>();
                        auto const top = static_cast<float>(channels.at(mCurrentEdition.channel).getStart());
                        auto const bottom = static_cast<float>(channels.at(mCurrentEdition.channel).getEnd());
                        auto value = Tools::pixelToValue(static_cast<float>(event.y), range, {0.0f, top, 1.0f, bottom - top});
                        auto const isLog = mAccessor.getAttr<AttrType::zoomLogScale>() && Tools::hasVerticalZoomInHertz(mAccessor);
                        if(isLog)
                        {
                            auto const nyquist = mAccessor.getAttr<AttrType::sampleRate>() / 2.0;
                            auto const scaleRatio = static_cast<float>(std::max(Tools::getMidiFromHertz(nyquist), 1.0) / nyquist);
                            value = Tools::getHertzFromMidi(value * scaleRatio);
                        }

                        auto const epsilon = getTimeEpsilon();

                        // remove points before time is necessary
                        auto const minTime = std::min(mMouseDownTime, time);
                        auto const startIt = std::lower_bound(pointsData->begin(), pointsData->end(), minTime, Result::lower_cmp<Result::Data::Point>);
                        if(startIt != pointsData->begin())
                        {
                            pointsData->erase(pointsData->begin(), std::prev(startIt));
                        }
                        MiscWeakAssert(!pointsData->empty());

                        // remove points after time is necessary
                        auto const maxTime = std::max(mMouseDownTime, time);
                        auto const endIt = std::upper_bound(pointsData->begin(), pointsData->end(), maxTime, Result::upper_cmp<Result::Data::Point>);
                        if(endIt != pointsData->end())
                        {
                            pointsData->erase(endIt, pointsData->end());
                        }
                        MiscWeakAssert(!pointsData->empty());

                        if(time > std::get<0_z>(pointsData->back()) + epsilon)
                        {
                            pointsData->push_back({time, 0.0, value, std::vector<float>{}});
                        }
                        else if(std::abs(time - std::get<0_z>(pointsData->back())) < epsilon)
                        {
                            std::get<2_z>(pointsData->back()) = value;
                        }
                        else if(time < std::get<0_z>(pointsData->front()) - epsilon)
                        {
                            pointsData->insert(pointsData->begin(), {time, 0.0, value, std::vector<float>{}});
                        }
                        else if(std::abs(time - std::get<0_z>(pointsData->front())) < epsilon)
                        {
                            std::get<2_z>(pointsData->front()) = value;
                        }
                        mAccessor.setAttr<AttrType::edit>(mCurrentEdition, NotificationType::synchronous);
                    }
                    break;
                    case Track::FrameType::vector:
                        break;
                }
            }
        }
        break;
        case ActionMode::move:
        {
            auto* markersData = std::get_if<std::vector<Result::Data::Marker>>(&mCurrentEdition.data);
            if(markersData == nullptr || markersData->empty())
            {
                return;
            }
            mMouseWasDragged = mMouseWasDragged || static_cast<double>(std::abs(event.getDistanceFromDragStartX())) > getTimeEpsilon();
            if(mMouseWasDragged)
            {
                std::get<0_z>(markersData->front()) = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                mAccessor.setAttr<AttrType::edit>(mCurrentEdition, NotificationType::synchronous);
            }
        }
        break;
        case ActionMode::resize:
        {
            if(Result::Modifier::isEmpty(mCurrentEdition.data))
            {
                return;
            }
            mMouseWasDragged = mMouseWasDragged || static_cast<double>(std::abs(event.getDistanceFromDragStartX())) > getTimeEpsilon();
            if(!mMouseWasDragged)
            {
                return;
            }
            auto const currentTime = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
            auto const frameStart = mCurrentEdition.range.getStart();
            auto const rangeEnd = mCurrentEdition.range.getEnd();
            auto const maxDuration = rangeEnd < std::numeric_limits<double>::max() ? rangeEnd - frameStart : std::numeric_limits<double>::max();
            auto const duration = std::clamp(mInitialDuration + (currentTime - mMouseDownTime), 0.0, maxDuration);
            auto const resizeFrame = [&](auto& frames)
            {
                if(!frames.empty())
                {
                    std::get<1_z>(frames.front()) = duration;
                }
            };
            if(auto* markersData = std::get_if<std::vector<Result::Data::Marker>>(&mCurrentEdition.data))
            {
                resizeFrame(*markersData);
            }
            else if(auto* pointsData = std::get_if<std::vector<Result::Data::Point>>(&mCurrentEdition.data))
            {
                resizeFrame(*pointsData);
            }
            mAccessor.setAttr<AttrType::edit>(mCurrentEdition, NotificationType::synchronous);
        }
        break;
    }
}

void Track::Writer::mouseUp(juce::MouseEvent const& originalEvent)
{
    auto const event = originalEvent.getEventRelativeTo(this);
    if(event.mods.isPopupMenu())
    {
        return;
    }
    auto& undoManager = mDirector.getUndoManager();
    switch(mActionMode)
    {
        case ActionMode::none:
            break;
        case ActionMode::create:
        {
            auto const frameType = Tools::getFrameType(mAccessor);
            if(frameType.has_value())
            {
                switch(frameType.value())
                {
                    case Track::FrameType::label:
                    {
                        mouseDrag(event);
                        auto const time = Result::Modifier::getTimeRange(mCurrentEdition.data).getStart();
                        auto const preserveFullDuration = mDirector.isPreserveFullDurationWhenEditingEnabled();
                        auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
                        undoManager.beginNewTransaction(juce::translate("Add Marker"));
                        undoManager.perform(std::make_unique<Result::Modifier::ActionPaste>(mDirector.getSafeAccessorFn(), mCurrentEdition.channel, mCurrentEdition.data, time, preserveFullDuration, endTime).release());
                    }
                    break;
                    case Track::FrameType::value:
                    {
                        mouseDrag(event);
                        auto const time = Result::Modifier::getTimeRange(mCurrentEdition.data).getStart();
                        auto const preserveFullDuration = mDirector.isPreserveFullDurationWhenEditingEnabled();
                        auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
                        undoManager.beginNewTransaction(juce::translate("Add Point"));
                        undoManager.perform(std::make_unique<Result::Modifier::ActionPaste>(mDirector.getSafeAccessorFn(), mCurrentEdition.channel, mCurrentEdition.data, time, preserveFullDuration, endTime).release());
                    }
                    break;
                    case Track::FrameType::vector:
                        break;
                }
            }
        }
        break;
        case ActionMode::move:
        case ActionMode::resize:
        {
            mouseDrag(event);
            if(Result::Modifier::isEmpty(mCurrentEdition.data))
            {
                break;
            }
            if(mMouseWasDragged || static_cast<double>(std::abs(event.getDistanceFromDragStartX())) > getTimeEpsilon())
            {
                auto const isResizing = mActionMode == ActionMode::resize;
                auto const isMarker = std::holds_alternative<std::vector<Result::Data::Marker>>(mCurrentEdition.data);
                auto const time = Result::Modifier::getTimeRange(mCurrentEdition.data).getStart();
                auto const preserveFullDuration = isResizing ? false : mDirector.isPreserveFullDurationWhenEditingEnabled();
                auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
                auto const& edition = mAccessor.getAttr<AttrType::edit>();
                auto const transactionName = isResizing ? (isMarker ? juce::translate("Resize Marker") : juce::translate("Resize Point")) : juce::translate("Move Marker");
                undoManager.beginNewTransaction(transactionName);
                undoManager.perform(std::make_unique<Result::Modifier::ActionErase>(mDirector.getSafeAccessorFn(), edition.channel, edition.range, preserveFullDuration, endTime).release());
                undoManager.perform(std::make_unique<Result::Modifier::ActionPaste>(mDirector.getSafeAccessorFn(), edition.channel, edition.data, time, preserveFullDuration, endTime).release());
            }
        }
        break;
    }
    mMouseWasDragged = false;
    mCurrentEdition = {};
    updateActionMode(event);
    mAccessor.setAttr<AttrType::edit>(Edition{}, NotificationType::synchronous);
}

void Track::Writer::mouseDoubleClick(juce::MouseEvent const& originalEvent)
{
    auto const event = originalEvent.getEventRelativeTo(this);
    if(event.mods.isPopupMenu())
    {
        return;
    }
    auto const frameType = Tools::getFrameType(mAccessor);
    if(frameType.has_value())
    {
        switch(frameType.value())
        {
            case FrameType::label:
            {
                auto const channel = Tools::getChannelVerticalRange(mAccessor, getLocalBounds(), event.y, false);
                if(!channel.has_value())
                {
                    return;
                }
                auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, event.x);
                mTransportAccessor.setAttr<Transport::AttrType::startPlayhead>(time, NotificationType::synchronous);
                auto const epsilon = getTimeEpsilon();
                if(!Result::Modifier::matchFrame(mAccessor, std::get<0>(channel.value()), time, false, epsilon))
                {
                    return;
                }

                auto var = std::make_unique<juce::DynamicObject>();
                var->setProperty("x", event.getScreenX());
                var->setProperty("y", event.getScreenY() - 40);
                mAccessor.sendSignal(SignalType::showTable, var.release(), NotificationType::synchronous);
            }
            break;
            case FrameType::value:
                // Could be implemented for points
            case FrameType::vector:
                break;
        }
    }
}

void Track::Writer::updateActionMode(juce::MouseEvent const& event)
{
    updateActionMode(event.mods, event.getPosition());
}

void Track::Writer::updateActionMode(juce::ModifierKeys const& modifiers, juce::Point<int> const& point)
{
    auto const getCurrentAction = [&]()
    {
        if(modifiers.isPopupMenu())
        {
            return ActionMode::none;
        }
        auto const channel = Tools::getChannelVerticalRange(mAccessor, getLocalBounds(), point.y, false);
        if(!channel.has_value())
        {
            return ActionMode::none;
        }
        auto const frameType = Tools::getFrameType(mAccessor);
        if(!frameType.has_value() || frameType.value() == FrameType::vector)
        {
            return ActionMode::none;
        }

        auto const time = Zoom::Tools::getScaledValueFromWidth(mTimeZoomAccessor, *this, point.x);
        auto const epsilon = getTimeEpsilon();
        auto const channelIndex = std::get<0>(channel.value());
        switch(mTool)
        {
            case Tool::draw:
            {
                // Markers under the mouse are moved, otherwise a new marker or point is added
                if(frameType.value() == FrameType::label && Result::Modifier::matchFrame(mAccessor, channelIndex, time, true, epsilon))
                {
                    return ActionMode::move;
                }
                return ActionMode::create;
            }
            case Tool::resize:
            {
                return Result::Modifier::matchFrame(mAccessor, channelIndex, time, false, epsilon) ? ActionMode::resize : ActionMode::none;
            }
        }
        return ActionMode::none;
    };

    auto const currentAction = getCurrentAction();
    switch(currentAction)
    {
        case ActionMode::none:
            setMouseCursor(juce::MouseCursor::StandardCursorType::IBeamCursor);
            break;
        case ActionMode::create:
            setMouseCursor(juce::MouseCursor::StandardCursorType::CrosshairCursor);
            break;
        case ActionMode::move:
            setMouseCursor(juce::MouseCursor::StandardCursorType::LeftRightResizeCursor);
            break;
        case ActionMode::resize:
            setMouseCursor(juce::MouseCursor::StandardCursorType::RightEdgeResizeCursor);
            break;
    }
    if(std::exchange(mActionMode, currentAction) != currentAction)
    {
        if(onModeUpdated != nullptr)
        {
            onModeUpdated();
        }
    }
}

ANALYSE_FILE_END
