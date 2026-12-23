#include "AnlDocumentDirector.h"
#include "../Group/AnlGroupTools.h"
#include "../Plugin/AnlPluginListScanner.h"
#include "../Plugin/AnlPluginTools.h"
#include "../Track/AnlTrackTools.h"
#include "AnlDocumentAudioReader.h"
#include "AnlDocumentTools.h"

ANALYSE_FILE_BEGIN

Document::Director::Director(Accessor& accessor, juce::AudioFormatManager& audioFormatManager, juce::UndoManager& undoManager)
: mAccessor(accessor)
, mAudioFormatManager(audioFormatManager)
, mUndoManager(undoManager)
{
    mAccessor.onAttrUpdated = [&](AttrType attribute, NotificationType notification)
    {
        switch(attribute)
        {
            case AttrType::reader:
            {
                FileWatcher::clearAllFiles();
                auto const reader = mAccessor.getAttr<AttrType::reader>();
                if(std::none_of(reader.cbegin(), reader.cend(), [](auto const& channelLayout)
                                {
                                    auto const file = channelLayout.file;
                                    return file != juce::File{} && !file.existsAsFile();
                                }))
                {
                    for(auto const& channelLayout : reader)
                    {
                        FileWatcher::addFile(channelLayout.file);
                    }
                    initializeAudioReaders(notification);
                }
                else
                {
                    auto newReader = reader;
                    if(mFileMapper.first != juce::File() && mFileMapper.second != juce::File())
                    {
                        for(auto& channelLayout : newReader)
                        {
                            if(!channelLayout.file.existsAsFile())
                            {
                                auto const relativePath = channelLayout.file.getRelativePathFrom(mFileMapper.first);
                                auto const newPath = mFileMapper.second.getSiblingFile(relativePath);
                                if(newPath.existsAsFile())
                                {
                                    channelLayout.file = newPath;
                                }
                            }
                        }
                    }
                    mFileMapper.first = juce::File{};
                    mFileMapper.second = juce::File{};
                    if(newReader != reader)
                    {
                        mAccessor.setAttr<AttrType::reader>(newReader, notification);
                        return;
                    }

                    auto const options = juce::MessageBoxOptions()
                                             .withIconType(juce::AlertWindow::WarningIcon)
                                             .withTitle(juce::translate("Audio file(s) cannot be found!"))
                                             .withMessage(juce::translate("Audio file(s) cannot be found. Would you like to use the audio files layout panel to restore the file(s)?"))
                                             .withButton(juce::translate("Open Panel"), 1)
                                             .withButton(juce::translate("Ignore"), 0);

                    juce::WeakReference<Director> weakReference(this);
                    juce::AlertWindow::showAsync(options, [=, this](int result)
                                                 {
                                                     if(weakReference.get() == nullptr)
                                                     {
                                                         return;
                                                     }
                                                     if(result == 1)
                                                     {
                                                         mAccessor.sendSignal(SignalType::showReaderLayoutPanel, {}, NotificationType::asynchronous);
                                                     }
                                                 });
                }
            }
            break;
            case AttrType::grid:
            {
                auto const mode = mAccessor.getAttr<AttrType::grid>();
                auto trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
                for(auto trackAcsr : trackAcsrs)
                {
                    trackAcsr.get().setAttr<Track::AttrType::grid>(mode, notification);
                }
            }
            break;
            case AttrType::layout:
            {
                mHierarchyManager.notifyHierarchyChanged(notification);
                [[fallthrough]];
            }
            case AttrType::autoresize:
            case AttrType::viewport:
            case AttrType::path:
            case AttrType::samplerate:
            case AttrType::channels:
            case AttrType::editMode:
            case AttrType::interactionMode:
            case AttrType::navigationTool:
            case AttrType::editionTool:
            case AttrType::description:
            case AttrType::mutedChannels:
            case AttrType::soloedChannels:
                break;
        }
    };

    mAccessor.onAccessorInserted = [&](AcsrType type, size_t index, NotificationType notification)
    {
        switch(type)
        {
            case AcsrType::tracks:
            {
                auto trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
                MiscStrongAssert(index <= mTracks.size() && index < trackAcsrs.size());
                if(index > mTracks.size() || index >= trackAcsrs.size())
                {
                    return;
                }
                auto& trackAcsr = trackAcsrs[index].get();
                trackAcsr.setAttr<Track::AttrType::grid>(mAccessor.getAttr<AttrType::grid>(), notification);
                trackAcsr.setAttr<Track::AttrType::pitchNotation>(mPitchNotation, notification);
                auto director = std::make_unique<Track::Director>(trackAcsr, mUndoManager, mHierarchyManager, std::get<0>(createAudioFormatReader(mAccessor, mAudioFormatManager)));
                director->setAlertCatcher(mAlertCatcher);
                director->setPluginTable(mPluginTable, mPluginTableShowHideFn);
                director->setBackupDirectory(mBackupDirectory);
                director->setSilentResultsFileManagement(mSilentResultsFileManagement);
                director->setPreserveFullDurationWhenEditing(mIsPreserveFullDurationWhenEditingEnabled);
                director->onIdentifierUpdated = [this, ptr = director.get()](NotificationType localNotification)
                {
                    for(auto& group : mGroups)
                    {
                        if(group != nullptr)
                        {
                            group->updateTracks(localNotification);
                        }
                    }
                    Track::SafeAccessorRetriever sav;
                    sav.getAccessorFn = getSafeTrackAccessorFn(ptr->getAccessor().getAttr<Track::AttrType::identifier>());
                    sav.getTimeZoomAccessorFn = getSafeTimeZoomAccessorFn();
                    sav.getTransportAccessorFn = getSafeTransportZoomAccessorFn();
                    ptr->setSafeAccessorRetriever(sav);
                    mHierarchyManager.notifyHierarchyChanged(localNotification);
                };
                director->onNameUpdated = [this](NotificationType localNotification)
                {
                    mHierarchyManager.notifyHierarchyChanged(localNotification);
                };
                director->onInputUpdated = [this](NotificationType localNotification)
                {
                    mHierarchyManager.notifyHierarchyChanged(localNotification);
                };
                director->onResultsUpdated = [this, ptr = director.get()](NotificationType localNotification)
                {
                    updateMarkers(localNotification);
                    mHierarchyManager.notifyHierarchyChanged(localNotification);
                    mHierarchyManager.notifyResultsChanged(ptr->getAccessor().getAttr<Track::AttrType::identifier>(), Track::HierarchyManager::InputChangeType::results, localNotification);
                };
                director->onExtraThresholdsUpdated = [this, ptr = director.get()](NotificationType localNotification)
                {
                    mHierarchyManager.notifyResultsChanged(ptr->getAccessor().getAttr<Track::AttrType::identifier>(), Track::HierarchyManager::InputChangeType::extraThresholds, localNotification);
                };
                director->onChannelsLayoutUpdated = [this](NotificationType localNotification)
                {
                    updateMarkers(localNotification);
                };
                director->onFocusUpdated = [this](NotificationType localNotification)
                {
                    updateMarkers(localNotification);
                };
                director->onLinkedAnalysisRequested = [this, ptr = director.get()]([[maybe_unused]] NotificationType localNotification)
                {
                    mLinkedAnalysisRequests.insert(ptr->getAccessor().getAttr<Track::AttrType::voiceLink>());
                    triggerAsyncUpdate();
                };
                director->onLinkedAnalysisEnded = [this, ptr = director.get()](juce::Result const& result, std::vector<Track::Processor::FeatureResult> const& featureResults)
                {
                    dispatchLinkedAnalysisResults(*ptr, result, featureResults);
                };
                director->onLinkedAnalysisInterrupted = [this](juce::String const& voiceLink)
                {
                    for(auto linkedDirector : getLinkedTrackDirectors(voiceLink))
                    {
                        linkedDirector.get().requestLinkedAnalysis();
                    }
                };
                director->onVoiceCountRequested = [this, ptr = director.get()](size_t count)
                {
                    // The action is performed asynchronously because it can remove the track that requests the change
                    // (and the component of the track that performs the request)
                    auto const voiceLink = ptr->getAccessor().getAttr<Track::AttrType::voiceLink>();
                    juce::WeakReference<Director> weakReference(this);
                    juce::MessageManager::callAsync([=, this]()
                                                    {
                                                        if(weakReference.get() == nullptr || mIsPerformingAction)
                                                        {
                                                            return;
                                                        }
                                                        startAction();
                                                        auto const result = setVoiceCount(voiceLink, count, NotificationType::synchronous);
                                                        endAction(result.wasOk() ? ActionState::newTransaction : ActionState::abort, juce::translate("Change the number of tracks"));
                                                        if(result.failed())
                                                        {
                                                            auto const options = juce::MessageBoxOptions()
                                                                                     .withIconType(juce::AlertWindow::WarningIcon)
                                                                                     .withTitle(juce::translate("The number of tracks cannot be changed!"))
                                                                                     .withMessage(result.getErrorMessage())
                                                                                     .withButton(juce::translate("Ok"), 0);
                                                            juce::AlertWindow::showAsync(options, nullptr);
                                                        }
                                                    });
                };
                director->onZoomLogScaleRequested = [this, ptr = director.get()](bool state)
                {
                    // The tracks of the group with a linked zoom are modified with the track in the same action
                    auto& requestingTrackAcsr = ptr->getAccessor();
                    auto const& groupAcsr = Tools::getGroupAcsrForTrack(mAccessor, requestingTrackAcsr.getAttr<Track::AttrType::identifier>());
                    startAction();
                    Track::Tools::setZoomLogScale(Group::Tools::getZoomLogScaleTrackAcsrs(groupAcsr, requestingTrackAcsr), state, NotificationType::synchronous);
                    endAction(ActionState::newTransaction, juce::translate("Change track log scale"));
                };
                director->onLinkedAttrUpdated = [this, ptr = director.get()](Track::AttrType attribute, NotificationType localNotification)
                {
                    synchronizeLinkedTracks(*ptr, attribute, localNotification);
                };
                director->onLinkedActionStarted = [this]()
                {
                    if(mLinkedActionDepth++ == 0_z && !mIsPerformingAction)
                    {
                        startAction();
                        mIsLinkedActionStarted = true;
                    }
                };
                director->onLinkedActionEnded = [this](ActionState state, juce::String const& name)
                {
                    MiscWeakAssert(mLinkedActionDepth > 0_z);
                    mLinkedActionDepth = mLinkedActionDepth > 0_z ? mLinkedActionDepth - 1_z : 0_z;
                    if(mLinkedActionDepth == 0_z && std::exchange(mIsLinkedActionStarted, false))
                    {
                        endAction(state, name);
                    }
                };

                Track::SafeAccessorRetriever sav;
                sav.getAccessorFn = getSafeTrackAccessorFn(trackAcsr.getAttr<Track::AttrType::identifier>());
                sav.getTimeZoomAccessorFn = getSafeTimeZoomAccessorFn();
                sav.getTransportAccessorFn = getSafeTransportZoomAccessorFn();
                director->setSafeAccessorRetriever(sav);
                mTracks.insert(mTracks.begin() + static_cast<long>(index), std::move(director));

                auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
                for(auto& groupAcsr : groupAcsrs)
                {
                    groupAcsr.get().setAttr<Group::AttrType::tracks>(trackAcsrs, notification);
                }
                mHierarchyManager.notifyHierarchyChanged(notification);
            }
            break;
            case AcsrType::groups:
            {
                auto const groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
                MiscStrongAssert(index < groupAcsrs.size());
                if(index > mGroups.size() || index >= groupAcsrs.size())
                {
                    return;
                }
                auto& groupAcsr = groupAcsrs[index].get();
                auto director = std::make_unique<Group::Director>(groupAcsr, *this, mHierarchyManager, mUndoManager);
                director->onIdentifierUpdated = [this, ptr = director.get()](NotificationType n)
                {
                    juce::ignoreUnused(n);
                    ptr->setSafeAccessorRetriever(getSafeGroupAccessorFn(ptr->getAccessor().getAttr<Group::AttrType::identifier>()));
                };
                director->onNameUpdated = [this](NotificationType n)
                {
                    mHierarchyManager.notifyHierarchyChanged(n);
                };
                director->onLayoutUpdated = [this](NotificationType n)
                {
                    mHierarchyManager.notifyHierarchyChanged(n);
                };
                director->onFocusUpdated = [this](NotificationType n)
                {
                    updateMarkers(n);
                };
                director->setSafeAccessorRetriever(getSafeGroupAccessorFn(groupAcsr.getAttr<Group::AttrType::identifier>()));
                mGroups.insert(mGroups.begin() + static_cast<long>(index), std::move(director));

                groupAcsr.setAttr<Group::AttrType::tracks>(mAccessor.getAcsrs<AcsrType::tracks>(), notification);
                mHierarchyManager.notifyHierarchyChanged(notification);
                break;
            }
            case AcsrType::transport:
            case AcsrType::timeZoom:
                break;
        }
    };

    mAccessor.onAccessorErased = [&](AcsrType type, size_t index, NotificationType notification)
    {
        switch(type)
        {
            case AcsrType::tracks:
            {
                MiscStrongAssert(index < mTracks.size());
                if(index >= mTracks.size())
                {
                    return;
                }
                auto trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
                auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
                for(auto& groupAcsr : groupAcsrs)
                {
                    groupAcsr.get().setAttr<Group::AttrType::tracks>(trackAcsrs, notification);
                }
                updateMarkers(notification);
                mHierarchyManager.notifyHierarchyChanged(notification);
                // If the track performs the analysis of linked tracks, the analysis must be performed by another track
                auto const& erasedDirector = mTracks.at(index);
                auto const voiceLink = erasedDirector != nullptr ? erasedDirector->getAccessor().getAttr<Track::AttrType::voiceLink>() : juce::String{};
                auto const wasAnalyzing = erasedDirector != nullptr && erasedDirector->getAnalysisAdvancement().has_value();
                mTracks.erase(mTracks.begin() + static_cast<long>(index));
                if(voiceLink.isNotEmpty() && wasAnalyzing)
                {
                    for(auto linkedDirector : getLinkedTrackDirectors(voiceLink))
                    {
                        linkedDirector.get().requestLinkedAnalysis();
                    }
                }
            }
            break;
            case AcsrType::groups:
            {
                MiscStrongAssert(index < mGroups.size());
                if(index >= mGroups.size())
                {
                    return;
                }
                mHierarchyManager.notifyHierarchyChanged(notification);
                mGroups.erase(mGroups.begin() + static_cast<long>(index));
                break;
            }
            case AcsrType::transport:
            case AcsrType::timeZoom:
                break;
        }
    };

    auto& transportAcsr = mAccessor.getAcsr<AcsrType::transport>();
    transportAcsr.onAttrUpdated = [&](Transport::AttrType attribute, NotificationType notification)
    {
        auto& zoomAcsr = mAccessor.getAcsr<AcsrType::timeZoom>();
        auto updateTime = [&](double time)
        {
            auto const range = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>();
            if(!range.contains(time))
            {
                zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(range.movedToStartAt(time), notification);
            }
        };
        switch(attribute)
        {
            case Transport::AttrType::playback:
                break;
            case Transport::AttrType::startPlayhead:
            {
                // Moving the playhead cancels the pause so the next playback starts from the new position
                transportAcsr.setAttr<Transport::AttrType::paused>(false, notification);
                auto const time = transportAcsr.getAttr<Transport::AttrType::startPlayhead>();
                if(!transportAcsr.getAttr<Transport::AttrType::playback>())
                {
                    updateTime(time);
                }
                zoomAcsr.setAttr<Zoom::AttrType::anchor>(std::make_tuple(false, time), notification);
            }
            break;
            case Transport::AttrType::runningPlayhead:
            {
                auto const time = transportAcsr.getAttr<Transport::AttrType::runningPlayhead>();
                updateTime(time);
            }
            break;
            case Transport::AttrType::looping:
            case Transport::AttrType::loopRange:
            case Transport::AttrType::stopAtLoopEnd:
            case Transport::AttrType::gain:
            case Transport::AttrType::markers:
            case Transport::AttrType::magnetize:
            case Transport::AttrType::autoScroll:
            case Transport::AttrType::selection:
            case Transport::AttrType::paused:
                break;
        }
    };

    auto& zoomAcsr = mAccessor.getAcsr<AcsrType::timeZoom>();
    zoomAcsr.onAttrUpdated = [&](Zoom::AttrType attribute, NotificationType notification)
    {
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            {
                auto const globalRange = Zoom::Range{0.0, mDuration > 0.0 ? mDuration : 1.0};
                zoomAcsr.setAttr<Zoom::AttrType::globalRange>(globalRange, notification);
                auto const loopRange = transportAcsr.getAttr<Transport::AttrType::loopRange>();
                transportAcsr.setAttr<Transport::AttrType::loopRange>(globalRange.getIntersectionWith(loopRange), notification);
                auto const selection = transportAcsr.getAttr<Transport::AttrType::selection>();
                transportAcsr.setAttr<Transport::AttrType::selection>(globalRange.getIntersectionWith(selection), notification);
            }
            break;
            case Zoom::AttrType::minimumLength:
            {
                auto const sampleRate = mAccessor.getAttr<AttrType::samplerate>();
                zoomAcsr.setAttr<Zoom::AttrType::minimumLength>(sampleRate > 0.0 ? 512.0 / sampleRate : mDuration, notification);
            }
            break;
            case Zoom::AttrType::visibleRange:
            case Zoom::AttrType::anchor:
                break;
        }
    };

    auto& gridAcsr = zoomAcsr.getAcsr<Zoom::AcsrType::grid>();
    gridAcsr.onAttrUpdated = [&](Zoom::Grid::AttrType attribute, NotificationType notification)
    {
        juce::ignoreUnused(attribute);
        gridAcsr.setAttr<Zoom::Grid::AttrType::tickReference>(0.0, notification);
        gridAcsr.setAttr<Zoom::Grid::AttrType::mainTickInterval>(0_z, notification);
        gridAcsr.setAttr<Zoom::Grid::AttrType::tickPowerBase>(2.0, notification);
        gridAcsr.setAttr<Zoom::Grid::AttrType::tickDivisionFactor>(10.0, notification);
    };
    gridAcsr.onAttrUpdated(Zoom::Grid::AttrType::tickReference, NotificationType::synchronous);
    resetSavedState();
}

Document::Director::~Director()
{
    cancelPendingUpdate();
    setPluginTable(nullptr, nullptr);
    auto& zoomAcsr = mAccessor.getAcsr<AcsrType::timeZoom>();
    zoomAcsr.onAttrUpdated = nullptr;
    mAccessor.onAttrUpdated = nullptr;
    mAccessor.onAccessorInserted = nullptr;
    mAccessor.onAccessorErased = nullptr;
}

Document::Accessor& Document::Director::getAccessor()
{
    return mAccessor;
}

Document::HierarchyManager& Document::Director::getHierarchyManager()
{
    return mHierarchyManager;
}

juce::AudioFormatManager& Document::Director::getAudioFormatManager()
{
    return mAudioFormatManager;
}

Group::Director& Document::Director::getGroupDirector(juce::String const& identifier)
{
    auto it = std::find_if(mGroups.begin(), mGroups.end(), [&](auto const& groupDirector)
                           {
                               auto const& groupAcsr = groupDirector->getAccessor();
                               return groupAcsr.template getAttr<Group::AttrType::identifier>() == identifier;
                           });
    MiscStrongAssert(it != mGroups.end());
    return *it->get();
}

Track::Director const& Document::Director::getTrackDirector(juce::String const& identifier) const
{
    auto const it = std::find_if(mTracks.cbegin(), mTracks.cend(), [&](auto const& trackDirector)
                                 {
                                     auto const& trackAcsr = trackDirector->getAccessor();
                                     return trackAcsr.template getAttr<Track::AttrType::identifier>() == identifier;
                                 });
    MiscStrongAssert(it != mTracks.cend());
    return *it->get();
}

Track::Director& Document::Director::getTrackDirector(juce::String const& identifier)
{
    auto it = std::find_if(mTracks.begin(), mTracks.end(), [&](auto const& trackDirector)
                           {
                               auto const& trackAcsr = trackDirector->getAccessor();
                               return trackAcsr.template getAttr<Track::AttrType::identifier>() == identifier;
                           });
    MiscStrongAssert(it != mTracks.end());
    return *it->get();
}

juce::UndoManager& Document::Director::getUndoManager()
{
    return mUndoManager;
}

std::function<Track::Accessor&()> Document::Director::getSafeTrackAccessorFn(juce::String const& identifier)
{
    return [this, identifier]() -> Track::Accessor&
    {
        MiscWeakAssert(identifier.isNotEmpty());
        return Tools::getTrackAcsr(mAccessor, identifier);
    };
}

std::function<Group::Accessor&()> Document::Director::getSafeGroupAccessorFn(juce::String const& identifier)
{
    return [this, identifier]() -> Group::Accessor&
    {
        MiscWeakAssert(identifier.isNotEmpty());
        return Tools::getGroupAcsr(mAccessor, identifier);
    };
}

std::function<Zoom::Accessor&()> Document::Director::getSafeTimeZoomAccessorFn()
{
    return [this]() -> Zoom::Accessor&
    {
        return mAccessor.getAcsr<AcsrType::timeZoom>();
    };
}

std::function<Transport::Accessor&()> Document::Director::getSafeTransportZoomAccessorFn()
{
    return [this]() -> Transport::Accessor&
    {
        return mAccessor.getAcsr<AcsrType::transport>();
    };
}

void Document::Director::setAlertCatcher(AlertWindow::Catcher* catcher)
{
    if(mAlertCatcher != catcher)
    {
        mAlertCatcher = catcher;
        for(auto& track : mTracks)
        {
            if(track != nullptr)
            {
                track->setAlertCatcher(catcher);
            }
        }
    }
}

void Document::Director::setFileMapper(juce::File const& saved, juce::File const& current)
{
    mFileMapper = std::make_pair(saved, current);
}

void Document::Director::setPluginTable(PluginList::Table* table, std::function<void(bool)> showHideFn)
{
    mPluginTable = table;
    mPluginTableShowHideFn = showHideFn;
    for(auto& track : mTracks)
    {
        if(track != nullptr)
        {
            track->setPluginTable(table, showHideFn);
        }
    }
}

void Document::Director::resetSavedState()
{
    mSavedState.copyFrom(mAccessor, NotificationType::synchronous);
    for(auto& track : mTracks)
    {
        if(track != nullptr)
        {
            track->resetSavedState();
        }
    }
    for(auto& group : mGroups)
    {
        if(group != nullptr)
        {
            group->resetSavedState(false);
        }
    }
}

bool Document::Director::hasChanged() const
{
    return !mAccessor.isEquivalentTo(mSavedState);
}

bool Document::Director::isPerformingAction() const
{
    return mIsPerformingAction;
}

void Document::Director::startAction()
{
    MiscDebug("Document::Director", "startAction");
    MiscWeakAssert(mIsPerformingAction == false);
    if(!std::exchange(mIsPerformingAction, true))
    {
#if PARTIELS_DEBUG_DIFF
        MiscWeakAssert(!hasChanged());
        if(hasChanged())
        {
            MiscDebug("Document::Director", mAccessor.getDiff(mSavedState).dump());
        }
#endif
        resetSavedState();
    }
}

void Document::Director::endAction(ActionState state, juce::String const& name)
{
    MiscDebug("Document::Director", "endAction");
    MiscWeakAssert(mIsPerformingAction == true);
    mIsPerformingAction = false;
    if(!hasChanged())
    {
        return;
    }

    class Action
    : public juce::UndoableAction
    {
    public:
        Action(Accessor& accessor, Accessor const& undoAcsr, std::function<void()> resetFn)
        : mAccessor(accessor)
        , mResetFn(std::move(resetFn))
        {
            mRedoAccessor.copyFrom(mAccessor, NotificationType::synchronous);
            mUndoAccessor.copyFrom(undoAcsr, NotificationType::synchronous);
        }

        ~Action() override = default;

        bool perform() override
        {
            mAccessor.copyFrom(mRedoAccessor, NotificationType::synchronous);
            if(mResetFn != nullptr)
            {
                mResetFn();
            }
            return true;
        }

        bool undo() override
        {
            mAccessor.copyFrom(mUndoAccessor, NotificationType::synchronous);
            if(mResetFn != nullptr)
            {
                mResetFn();
            }
            return true;
        }

    private:
        Accessor& mAccessor;
        std::function<void()> mResetFn;
        Accessor mRedoAccessor;
        Accessor mUndoAccessor;
    };

    juce::WeakReference<Director> weakThis(this);
    auto action = std::make_unique<Action>(mAccessor, mSavedState, [weakThis]()
                                           {
                                               if(weakThis != nullptr)
                                               {
                                                   weakThis->resetSavedState();
                                               }
                                           });
    switch(state)
    {
        case ActionState::abort:
        {
            action->undo();
        }
        break;
        case ActionState::newTransaction:
        {
            mUndoManager.beginNewTransaction(name);
            mUndoManager.perform(action.release());
        }
        break;
        case ActionState::continueTransaction:
        {
            mUndoManager.perform(action.release());
        }
        break;
    }
}

std::tuple<juce::Result, juce::String> Document::Director::addTrack(juce::String const groupIdentifier, size_t position, NotificationType const notification)
{
    MiscStrongAssert(Tools::hasGroupAcsr(mAccessor, groupIdentifier));
    if(!Tools::hasGroupAcsr(mAccessor, groupIdentifier))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", groupIdentifier)), juce::String());
    }

    auto const index = mAccessor.getNumAcsrs<AcsrType::tracks>();
    if(!mAccessor.insertAcsr<AcsrType::tracks>(index, notification))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("Could not insert new track into the document.")), juce::String());
    }

    auto const identifier = createNextUuid();
    auto& trackAcsr = mAccessor.getAcsr<AcsrType::tracks>(index);
    trackAcsr.setAttr<Track::AttrType::identifier>(identifier, notification);

    auto& groupAcsr = Tools::getGroupAcsr(mAccessor, groupIdentifier);
    auto layout = groupAcsr.getAttr<Group::AttrType::layout>();
    MiscWeakAssert(position <= layout.size());
    position = std::min(position, layout.size());
    layout.insert(layout.begin() + static_cast<long>(position), identifier);
    groupAcsr.setAttr<Group::AttrType::layout>(layout, NotificationType::synchronous);
    return std::make_tuple(juce::Result::ok(), identifier);
}

juce::Result Document::Director::removeTrack(juce::String const identifier, NotificationType const notification)
{
    auto const trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
    auto const it = std::find_if(trackAcsrs.cbegin(), trackAcsrs.cend(), [&](Track::Accessor const& acsr)
                                 {
                                     return acsr.getAttr<Track::AttrType::identifier>() == identifier;
                                 });
    MiscStrongAssert(it != trackAcsrs.cend());
    if(it == trackAcsrs.cend())
    {
        return juce::Result::fail(juce::translate("The specified track \"TRACKID\" does not exist.").replace("TRACKID", identifier));
    }

    auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
    for(auto& groupAcsr : groupAcsrs)
    {
        auto const groupLayout = copy_with_erased(groupAcsr.get().getAttr<Group::AttrType::layout>(), identifier);
        groupAcsr.get().setAttr<Group::AttrType::layout>(groupLayout, notification);
    }

    auto const index = static_cast<size_t>(std::distance(trackAcsrs.cbegin(), it));
    mAccessor.eraseAcsr<AcsrType::tracks>(index, notification);
    return juce::Result::ok();
}

juce::Result Document::Director::moveTrack(juce::String const groupIdentifier, size_t index, juce::String const trackIdentifier, NotificationType const notification)
{
    MiscStrongAssert(Tools::hasGroupAcsr(mAccessor, groupIdentifier));
    if(!Tools::hasGroupAcsr(mAccessor, groupIdentifier))
    {
        return juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", groupIdentifier));
    }
    MiscStrongAssert(Tools::hasTrackAcsr(mAccessor, trackIdentifier));
    if(!Tools::hasTrackAcsr(mAccessor, trackIdentifier))
    {
        return juce::Result::fail(juce::translate("The specified track \"TRACKID\" does not exist.").replace("TRACKID", trackIdentifier));
    }
    MiscStrongAssert(Tools::isTrackInGroup(mAccessor, trackIdentifier));
    if(!Tools::isTrackInGroup(mAccessor, trackIdentifier))
    {
        return juce::Result::fail(juce::translate("The track \"TRACKID\" is not part of any group.").replace("TRACKID", trackIdentifier));
    }

    {
        auto& groupAcsr = Tools::getGroupAcsrForTrack(mAccessor, trackIdentifier);
        auto layout = copy_with_erased(groupAcsr.getAttr<Group::AttrType::layout>(), trackIdentifier);
        groupAcsr.setAttr<Group::AttrType::layout>(layout, notification);
    }

    {
        auto& groupAcsr = Tools::getGroupAcsr(mAccessor, groupIdentifier);
        auto layout = copy_with_erased(groupAcsr.getAttr<Group::AttrType::layout>(), trackIdentifier);
        layout.insert(layout.cbegin() + static_cast<long>(index), trackIdentifier);
        groupAcsr.setAttr<Group::AttrType::layout>(layout, notification);
        groupAcsr.setAttr<Group::AttrType::expanded>(true, notification);
    }
    return juce::Result::ok();
}

std::tuple<juce::Result, juce::String> Document::Director::copyTrack(juce::String const groupIdentifier, size_t index, juce::String const trackIdentifier, NotificationType const notification)
{
    MiscStrongAssert(Tools::hasGroupAcsr(mAccessor, groupIdentifier));
    if(!Tools::hasGroupAcsr(mAccessor, groupIdentifier))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", groupIdentifier)), juce::String());
    }
    MiscStrongAssert(Tools::hasTrackAcsr(mAccessor, trackIdentifier));
    if(!Tools::hasTrackAcsr(mAccessor, trackIdentifier))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The specified track \"TRACKID\" does not exist.").replace("TRACKID", trackIdentifier)), juce::String());
    }
    MiscStrongAssert(Tools::isTrackInGroup(mAccessor, trackIdentifier));
    if(!Tools::isTrackInGroup(mAccessor, trackIdentifier))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The track \"TRACKID\" is not part of any group.").replace("TRACKID", trackIdentifier)), juce::String());
    }

    auto const [addResult, newTrackIdentifier] = addTrack(groupIdentifier, index, notification);
    if(addResult.failed())
    {
        return std::make_tuple(addResult, juce::String());
    }

    // Create a copy of the original track with the new identifier and
    // use it to copy all attributes to the new track
    auto& newTrackAcsr = Tools::getTrackAcsr(mAccessor, newTrackIdentifier);
    Track::Accessor copy;
    copy.copyFrom(Tools::getTrackAcsr(mAccessor, trackIdentifier), NotificationType::synchronous);
    copy.setAttr<Track::AttrType::identifier>(newTrackIdentifier, NotificationType::synchronous);
    // The copy of a track is not linked to the other voices of the analysis
    copy.setAttr<Track::AttrType::voiceLink>(juce::String{}, NotificationType::synchronous);
    newTrackAcsr.copyFrom(copy, notification);
    return std::make_tuple(juce::Result::ok(), newTrackIdentifier);
}

std::tuple<juce::Result, juce::String> Document::Director::addGroup(size_t position, NotificationType const notification)
{
    auto const index = mAccessor.getNumAcsrs<AcsrType::groups>();
    if(!mAccessor.insertAcsr<AcsrType::groups>(index, notification))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("Could not insert new group into the document.")), juce::String());
    }

    auto const getNonExistingName = [this](auto groupIndex)
    {
        auto name = juce::String("Group ") + juce::String(groupIndex);
        auto const& groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
        while(std::any_of(groupAcsrs.cbegin(), groupAcsrs.cend(), [&name](auto const& groupAcsr)
                          {
                              return groupAcsr.get().template getAttr<Group::AttrType::name>() == name;
                          }))
        {
            name = juce::String("Group ") + juce::String(++groupIndex);
        }
        return name;
    };

    auto const identifier = createNextUuid();
    auto& groupAcsr = mAccessor.getAcsr<AcsrType::groups>(index);
    groupAcsr.setAttr<Group::AttrType::identifier>(identifier, notification);
    groupAcsr.setAttr<Group::AttrType::name>(getNonExistingName(index + 1_z), notification);

    auto layout = mAccessor.getAttr<AttrType::layout>();
    MiscStrongAssert(position <= layout.size());
    position = std::min(position, layout.size());
    layout.insert(layout.begin() + static_cast<long>(position), identifier);
    mAccessor.setAttr<AttrType::layout>(layout, notification);
    return std::make_tuple(juce::Result::ok(), identifier);
}

juce::Result Document::Director::removeGroup(juce::String const identifier, NotificationType const notification)
{
    auto const groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
    auto const it = std::find_if(groupAcsrs.cbegin(), groupAcsrs.cend(), [&](Group::Accessor const& acsr)
                                 {
                                     return acsr.getAttr<Group::AttrType::identifier>() == identifier;
                                 });
    MiscStrongAssert(it != groupAcsrs.cend());
    if(it == groupAcsrs.cend())
    {
        return juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", identifier));
    }

    auto const groupLayout = it->get().getAttr<Group::AttrType::layout>();
    for(auto const& trackIdentifier : groupLayout)
    {
        auto const trackResult = removeTrack(trackIdentifier, notification);
        if(trackResult.failed())
        {
            return trackResult;
        }
    }

    auto const layout = copy_with_erased(mAccessor.getAttr<AttrType::layout>(), identifier);
    mAccessor.setAttr<AttrType::layout>(layout, notification);

    auto const index = static_cast<size_t>(std::distance(groupAcsrs.cbegin(), it));
    mAccessor.eraseAcsr<AcsrType::groups>(index, notification);
    return juce::Result::ok();
}

juce::Result Document::Director::moveGroup(juce::String const groupIdentifier, size_t index, NotificationType const notification)
{
    MiscStrongAssert(Tools::hasGroupAcsr(mAccessor, groupIdentifier));
    if(!Tools::hasGroupAcsr(mAccessor, groupIdentifier))
    {
        return juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", groupIdentifier));
    }
    auto layout = copy_with_erased(mAccessor.getAttr<AttrType::layout>(), groupIdentifier);
    layout.insert(layout.begin() + static_cast<long>(index), groupIdentifier);
    mAccessor.setAttr<AttrType::layout>(layout, notification);
    return juce::Result::ok();
}

std::tuple<juce::Result, juce::String> Document::Director::copyGroup(juce::String const groupIdentifier, size_t index, NotificationType const notification)
{
    MiscStrongAssert(Tools::hasGroupAcsr(mAccessor, groupIdentifier));
    if(!Tools::hasGroupAcsr(mAccessor, groupIdentifier))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The specified group \"GROUPID\" does not exist.").replace("GROUPID", groupIdentifier)), juce::String());
    }

    auto const [result, newGroupIdentifier] = addGroup(index, notification);
    if(result.failed())
    {
        return std::make_tuple(result, juce::String());
    }

    // Create a copy of the original group with the new identifier and
    // use it to copy all attributes to the new group
    auto const& groupAcsr = Tools::getGroupAcsr(mAccessor, groupIdentifier);
    Group::Accessor copyAcsr;
    copyAcsr.copyFrom(groupAcsr, notification);
    copyAcsr.setAttr<Group::AttrType::identifier>(newGroupIdentifier, NotificationType::synchronous);
    copyAcsr.setAttr<Group::AttrType::layout>(std::vector<juce::String>(), NotificationType::synchronous);
    auto& newGroupAcsr = Tools::getGroupAcsr(mAccessor, newGroupIdentifier);
    newGroupAcsr.copyFrom(copyAcsr, notification);

    // Copy all the tracks of the original group into the new group, the copies
    // of linked tracks are linked together (but not with the original tracks)
    auto const trackIdentifiers = groupAcsr.getAttr<Group::AttrType::layout>();
    std::map<juce::String, juce::String> voiceLinks;
    for(size_t i = 0; i < trackIdentifiers.size(); ++i)
    {
        auto const [newTrackResult, trackIdentifier] = copyTrack(newGroupIdentifier, i, trackIdentifiers.at(i), notification);
        if(newTrackResult.failed())
        {
            return std::make_tuple(newTrackResult, juce::String());
        }
        auto const voiceLink = Tools::getTrackAcsr(mAccessor, trackIdentifiers.at(i)).getAttr<Track::AttrType::voiceLink>();
        if(voiceLink.isNotEmpty())
        {
            auto const it = voiceLinks.try_emplace(voiceLink, juce::Uuid().toString()).first;
            Tools::getTrackAcsr(mAccessor, trackIdentifier).setAttr<Track::AttrType::voiceLink>(it->second, notification);
        }
    }
    return std::make_tuple(juce::Result::ok(), newGroupIdentifier);
}

std::map<juce::String, juce::String> Document::Director::sanitize(NotificationType const notification)
{
    std::map<juce::String, juce::String> references;
    if(mAccessor.getNumAcsrs<AcsrType::tracks>() == 0_z && mAccessor.getNumAcsrs<AcsrType::groups>() == 0_z)
    {
        return references;
    }

    // Ensures that there is also at least one group if there is one or more tracks
    {
        auto const trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
        MiscWeakAssert(trackAcsrs.empty() || mAccessor.getNumAcsrs<AcsrType::groups>() != 0_z);
        if(!trackAcsrs.empty() && mAccessor.getNumAcsrs<AcsrType::groups>() == 0_z)
        {
            auto const [addGroupResult, newGroupId] = addGroup(0, notification);
            MiscStrongAssert(addGroupResult.wasOk());
            if(addGroupResult.failed())
            {
                return references;
            }
            juce::ignoreUnused(newGroupId);
        }
    }

    // Ensures all tracks and groups have a unique identifier
    {
        std::set<juce::String> identifiers;
        auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
        for(auto groupAcsr : groupAcsrs)
        {
            auto const identifier = groupAcsr.get().getAttr<Group::AttrType::identifier>();
            MiscWeakAssert(!identifier.isEmpty() && identifiers.count(identifier) == 0_z);
            if(identifier.isEmpty())
            {
                auto const newidentifier = createNextUuid();
                groupAcsr.get().setAttr<Group::AttrType::identifier>(newidentifier, notification);
                identifiers.insert(newidentifier);
            }
            else if(!identifiers.insert(identifier).second)
            {
                auto const newidentifier = createNextUuid();
                references[identifier] = newidentifier;
                groupAcsr.get().setAttr<Group::AttrType::identifier>(newidentifier, notification);
                identifiers.insert(newidentifier);
            }
        }

        auto trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
        for(auto trackAcsr : trackAcsrs)
        {
            auto const identifier = trackAcsr.get().getAttr<Track::AttrType::identifier>();
            MiscWeakAssert(!identifier.isEmpty() && identifiers.count(identifier) == 0_z);
            if(identifier.isEmpty())
            {
                auto const newidentifier = createNextUuid();
                trackAcsr.get().setAttr<Track::AttrType::identifier>(newidentifier, notification);
                identifiers.insert(newidentifier);
            }
            else if(!identifiers.insert(identifier).second)
            {
                auto const newidentifier = createNextUuid();
                references[identifier] = newidentifier;
                trackAcsr.get().setAttr<Track::AttrType::identifier>(newidentifier, notification);
                identifiers.insert(newidentifier);
            }
        }
    }

    // Ensures that document's layout is valid
    {
        MiscWeakAssert(mAccessor.getNumAcsrs<AcsrType::groups>() == mAccessor.getAttr<AttrType::layout>().size());
        // Remove layout
        auto layout = copy_with_erased_if(mAccessor.getAttr<AttrType::layout>(), [&](auto const identifier)
                                          {
                                              return !Tools::hasGroupAcsr(mAccessor, identifier);
                                          });
        auto const groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
        for(auto const& groupAcsr : groupAcsrs)
        {
            auto const identifier = groupAcsr.get().getAttr<Group::AttrType::identifier>();
            auto const it = std::find(layout.cbegin(), layout.cend(), identifier);
            if(it == layout.cend())
            {
                layout.push_back(identifier);
            }
        }
        mAccessor.setAttr<AttrType::layout>(layout, notification);
    }

    // Ensures that groups' layouts are valid
    {
        std::set<juce::String> usedTracks;
        auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
        for(auto groupAcsr : groupAcsrs)
        {
            auto const groupLayout = copy_with_erased_if(groupAcsr.get().getAttr<Group::AttrType::layout>(), [&](auto const identifier)
                                                         {
                                                             return !Tools::hasTrackAcsr(mAccessor, identifier) || !usedTracks.insert(identifier).second;
                                                         });
            MiscWeakAssert(groupAcsr.get().getAttr<Group::AttrType::layout>().size() == groupLayout.size());
            groupAcsr.get().setAttr<Group::AttrType::layout>(groupLayout, notification);
        }
    }

    // Ensures that all tracks are in one group
    MiscStrongAssert(mAccessor.getNumAcsrs<AcsrType::groups>() > 0_z);
    if(mAccessor.getNumAcsrs<AcsrType::groups>() != 0_z)
    {
        auto groupAcsrs = mAccessor.getAcsrs<AcsrType::groups>();
        auto const trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
        auto& lastAcsr = groupAcsrs.back().get();
        for(auto const& trackAcsr : trackAcsrs)
        {
            auto const trackIdentifier = trackAcsr.get().getAttr<Track::AttrType::identifier>();
            auto numGroupds = std::count_if(groupAcsrs.cbegin(), groupAcsrs.cend(), [&](auto const& groupAcsr)
                                            {
                                                return Group::Tools::hasTrackAcsr(groupAcsr.get(), trackIdentifier);
                                            });
            MiscWeakAssert(numGroupds == 1l);
            if(numGroupds == 0l)
            {
                auto groupLayout = lastAcsr.getAttr<Group::AttrType::layout>();
                groupLayout.push_back(trackIdentifier);
                lastAcsr.setAttr<Group::AttrType::layout>(groupLayout, notification);
            }
            while(numGroupds > 1l)
            {
                auto groupIt = std::find_if(groupAcsrs.begin(), groupAcsrs.end(), [&](auto const& groupAcsr)
                                            {
                                                return Group::Tools::hasTrackAcsr(groupAcsr.get(), trackIdentifier);
                                            });
                MiscStrongAssert(groupIt != groupAcsrs.end());
                if(groupIt != groupAcsrs.end())
                {
                    auto const groupLayout = copy_with_erased(groupIt->get().getAttr<Group::AttrType::layout>(), trackIdentifier);
                    groupIt->get().setAttr<Group::AttrType::layout>(groupLayout, notification);
                    --numGroupds;
                }
            }
        }
    }

    return references;
}

void Document::Director::fileHasBeenRemoved(juce::File const& file)
{
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::WarningIcon)
                             .withTitle(juce::translate("Audio file has been removed!"))
                             .withMessage(juce::translate("The audio file FLNAME has been removed. Would you like to restore it?").replace("FLNAME", file.getFullPathName()))
                             .withButton(juce::translate("Restore"), 1)
                             .withButton(juce::translate("Cancel"), 0);

    juce::WeakReference<Director> weakReference(this);
    juce::AlertWindow::showAsync(options, [=, this](int result)
                                 {
                                     if(weakReference.get() == nullptr)
                                     {
                                         return;
                                     }
                                     if(result == 1)
                                     {
                                         restoreAudioFile(file);
                                     }
                                 });
}

void Document::Director::fileHasBeenRestored(juce::File const& file)
{
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::WarningIcon)
                             .withTitle(juce::translate("Audio file has been restored!"))
                             .withMessage(juce::translate("The audio file FLNAME has been restored. Would you like to reload it?").replace("FLNAME", file.getFullPathName()))
                             .withButton(juce::translate("Reload"), 1)
                             .withButton(juce::translate("Cancel"), 0);

    juce::WeakReference<Director> weakReference(this);
    juce::AlertWindow::showAsync(options, [=, this](int result)
                                 {
                                     if(weakReference.get() == nullptr || result != 1)
                                     {
                                         return;
                                     }
                                     initializeAudioReaders(NotificationType::synchronous);
                                 });
}

void Document::Director::fileHasBeenModified(juce::File const& file)
{
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::WarningIcon)
                             .withTitle(juce::translate("Audio file has been modified!"))
                             .withMessage(juce::translate("The audio file FLNAME has been modified. Would you like to reload it?").replace("FLNAME", file.getFullPathName()))
                             .withButton(juce::translate("Reload"), 1)
                             .withButton(juce::translate("Cancel"), 0);

    juce::WeakReference<Director> weakReference(this);
    juce::AlertWindow::showAsync(options, [=, this](int result)
                                 {
                                     if(weakReference.get() == nullptr || result != 1)
                                     {
                                         return;
                                     }
                                     initializeAudioReaders(NotificationType::synchronous);
                                 });
}

void Document::Director::restoreAudioFile(juce::File const& file)
{
    auto const wildcard = mAudioFormatManager.getWildcardForAllFormats();
    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Restore the audio file..."), file, wildcard);
    using Flags = juce::FileBrowserComponent::FileChooserFlags;
    juce::WeakReference<Director> weakReference(this);
    mFileChooser->launchAsync(Flags::openMode | Flags::canSelectFiles, [=, this](juce::FileChooser const& fileChooser)
                              {
                                  if(weakReference.get() == nullptr)
                                  {
                                      return;
                                  }
                                  auto const results = fileChooser.getResults();
                                  if(results.isEmpty())
                                  {
                                      return;
                                  }
                                  auto const newFile = results.getFirst();
                                  auto copyReader = mAccessor.getAttr<AttrType::reader>();
                                  for(auto& copyChannelLayout : copyReader)
                                  {
                                      if(copyChannelLayout.file == file)
                                      {
                                          copyChannelLayout.file = newFile;
                                      }
                                  }
                                  mAccessor.setAttr<AttrType::reader>(copyReader, NotificationType::synchronous);
                              });
}

void Document::Director::initializeAudioReaders(NotificationType notification)
{
    auto const channels = mAccessor.getAttr<AttrType::reader>();
    auto& transportAcsr = mAccessor.getAcsr<AcsrType::transport>();
    auto& zoomAcsr = mAccessor.getAcsr<AcsrType::timeZoom>();
    // The paused position is not relevant with a new audio format reader
    transportAcsr.setAttr<Transport::AttrType::paused>(false, notification);
    if(channels.empty())
    {
        mAccessor.setAttr<AttrType::samplerate>(0.0, notification);
        mAccessor.setAttr<AttrType::channels>(0_z, notification);
        mDuration = 0.0;
        zoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{0.0, 1.0}, notification);
        zoomAcsr.setAttr<Zoom::AttrType::minimumLength>(Zoom::epsilon(), notification);
        zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(Zoom::Range{0.0, 1.0}, notification);
        transportAcsr.setAttr<Transport::AttrType::startPlayhead>(0.0, notification);
        transportAcsr.setAttr<Transport::AttrType::runningPlayhead>(0.0, notification);
        transportAcsr.setAttr<Transport::AttrType::loopRange>(Zoom::Range{}, notification);
        return;
    }
    auto const result = createAudioFormatReader(mAccessor, mAudioFormatManager);
    auto const& reader = std::get<0>(result);
    auto const& errors = std::get<1>(result);
    if(reader == nullptr)
    {
        if(mAlertCatcher == nullptr)
        {
            auto const options = juce::MessageBoxOptions()
                                     .withIconType(juce::AlertWindow::WarningIcon)
                                     .withTitle(juce::translate("Audio format reader cannot be loaded!"))
                                     .withMessage(errors.joinIntoString("\n"))
                                     .withButton(juce::translate("Ok"), 0);
            juce::AlertWindow::showAsync(options, nullptr);
        }
        mAccessor.setAttr<AttrType::samplerate>(0.0, notification);
        mAccessor.setAttr<AttrType::channels>(0_z, notification);
        mDuration = 0.0;
        zoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{0.0, 1.0}, notification);
        zoomAcsr.setAttr<Zoom::AttrType::minimumLength>(Zoom::epsilon(), notification);
        zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(Zoom::Range{0.0, 1.0}, notification);
        transportAcsr.setAttr<Transport::AttrType::startPlayhead>(0.0, notification);
        transportAcsr.setAttr<Transport::AttrType::runningPlayhead>(0.0, notification);
        transportAcsr.setAttr<Transport::AttrType::loopRange>(Zoom::Range{}, notification);
        return;
    }
    else if(!errors.isEmpty() && mAlertCatcher == nullptr)
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::WarningIcon)
                                 .withTitle(juce::translate("Invalid audio format reader!"))
                                 .withMessage(errors.joinIntoString("\n"))
                                 .withButton(juce::translate("Ok"), 0);
        juce::AlertWindow::showAsync(options, nullptr);
    }

    mAccessor.setAttr<AttrType::samplerate>(reader->sampleRate, notification);
    mAccessor.setAttr<AttrType::channels>(static_cast<size_t>(reader->numChannels), notification);
    mDuration = reader->sampleRate > 0.0 ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;
    auto const visibleRange = zoomAcsr.getAttr<Zoom::AttrType::visibleRange>();
    zoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{0.0, mDuration}, notification);
    zoomAcsr.setAttr<Zoom::AttrType::minimumLength>(512.0 / reader->sampleRate, notification);
    if(visibleRange == Zoom::Range{0.0, 0.0})
    {
        zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(Zoom::Range{0.0, mDuration}, notification);
    }

    auto const startPlayhead = transportAcsr.getAttr<Transport::AttrType::startPlayhead>();
    if(startPlayhead >= mDuration)
    {
        transportAcsr.setAttr<Transport::AttrType::startPlayhead>(0.0, notification);
    }
    auto const runningPlayhead = transportAcsr.getAttr<Transport::AttrType::runningPlayhead>();
    if(runningPlayhead >= mDuration)
    {
        transportAcsr.setAttr<Transport::AttrType::runningPlayhead>(0.0, notification);
    }
    auto const loopRange = transportAcsr.getAttr<Transport::AttrType::loopRange>();
    transportAcsr.setAttr<Transport::AttrType::loopRange>(Zoom::Range(0.0, mDuration).getIntersectionWith(loopRange), notification);

    // The tracks that use the results of tracks that are going to be analyzed with the new audio
    // format reader are not analyzed now (the results of their inputs are outdated and can have a
    // different number of channels), they are analyzed when the results of their inputs are updated
    std::set<juce::String> analyzedTracks;
    for(auto const& anl : mTracks)
    {
        if(anl != nullptr)
        {
            auto const& trackAcsr = anl->getAccessor();
            auto const& key = trackAcsr.getAttr<Track::AttrType::key>();
            if(trackAcsr.getAttr<Track::AttrType::file>().isEmpty() && !key.identifier.empty() && !key.feature.empty())
            {
                analyzedTracks.insert(trackAcsr.getAttr<Track::AttrType::identifier>());
            }
        }
    }

    juce::StringArray files;
    for(auto const& anl : mTracks)
    {
        if(anl != nullptr)
        {
            auto const& trackAcsr = anl->getAccessor();
            if(!trackAcsr.getAttr<Track::AttrType::file>().isEmpty())
            {
                files.add(trackAcsr.getAttr<Track::AttrType::name>());
            }
            auto const inputs = trackAcsr.getAttr<Track::AttrType::inputs>();
            auto const deferAnalysis = std::any_of(inputs.cbegin(), inputs.cend(), [&](auto const& input)
                                                   {
                                                       return analyzedTracks.count(input.second) > 0_z;
                                                   });
            anl->setAudioFormatReader(std::get<0>(createAudioFormatReader(mAccessor, mAudioFormatManager)), notification, deferAnalysis);
        }
    }
    if(!files.isEmpty() && mAlertCatcher == nullptr)
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::InfoIcon)
                                 .withTitle(juce::translate("Audio files layout cannot be applied to all tracks!"))
                                 .withMessage(juce::translate("The analysis results of the track(s) \"TRACKNAMES\" were modified, consolidated, or loaded from file(s). The results of these tracks won't be updated by the new audio files layout but you can detach the files using the track properties panels to trigger and update the analyses.").replace("TRACKNAMES", files.joinIntoString(", ")))
                                 .withButton(juce::translate("Ok"), 0);
        juce::AlertWindow::showAsync(options, nullptr);
    }
}

void Document::Director::updateMarkers(NotificationType notification)
{
    std::set<double> markers;
    auto const& trackAcsrs = mAccessor.getAcsrs<AcsrType::tracks>();
    for(auto const& trackAcsr : trackAcsrs)
    {
        auto const channels = Tools::getEffectiveSelectedChannelsForTrack(mAccessor, trackAcsr.get());
        if(channels.empty())
        {
            continue;
        }
        auto const& results = trackAcsr.get().getAttr<Track::AttrType::results>();
        auto const access = results.getReadAccess();
        if(!static_cast<bool>(access))
        {
            continue;
        }
        auto const markerResults = results.getMarkers();
        if(markerResults == nullptr)
        {
            continue;
        }
        for(auto channelIndex = 0_z; channelIndex < markerResults->size(); ++channelIndex)
        {
            if(channels.count(channelIndex) > 0_z)
            {
                auto const& channelMarkers = markerResults->at(channelIndex);
                for(auto const& marker : channelMarkers)
                {
                    markers.insert(std::get<0_z>(marker));
                }
            }
        }
    }
    mAccessor.getAcsr<AcsrType::transport>().setAttr<Transport::AttrType::markers>(markers, notification);
}

void Document::Director::setBackupDirectory(juce::File const& directory)
{
    if(mBackupDirectory != directory)
    {
        mBackupDirectory = directory;
        for(auto& track : mTracks)
        {
            if(track != nullptr)
            {
                track->setBackupDirectory(mBackupDirectory);
            }
        }
    }
}

void Document::Director::setSilentResultsFileManagement(bool state)
{
    if(mSilentResultsFileManagement != state)
    {
        mSilentResultsFileManagement = state;
        for(auto& track : mTracks)
        {
            if(track != nullptr)
            {
                track->setSilentResultsFileManagement(mSilentResultsFileManagement);
            }
        }
    }
}

void Document::Director::setPreserveFullDurationWhenEditing(bool state)
{
    if(mIsPreserveFullDurationWhenEditingEnabled != state)
    {
        mIsPreserveFullDurationWhenEditingEnabled = state;
        for(auto& track : mTracks)
        {
            if(track != nullptr)
            {
                track->setPreserveFullDurationWhenEditing(mIsPreserveFullDurationWhenEditingEnabled);
            }
        }
    }
}

bool Document::Director::isPreserveFullDurationWhenEditingEnabled() const
{
    return mIsPreserveFullDurationWhenEditingEnabled;
}

void Document::Director::setPitchNotation(Format::PitchNotation notation, NotificationType const notification)
{
    mPitchNotation = notation;
    for(auto& trackAcsr : mAccessor.getAcsrs<AcsrType::tracks>())
    {
        trackAcsr.get().setAttr<Track::AttrType::pitchNotation>(mPitchNotation, notification);
    }
}

Format::PitchNotation Document::Director::getPitchNotation() const
{
    return mPitchNotation;
}

juce::String Document::Director::createNextUuid() const
{
    auto identifier = juce::Uuid().toString();
    while(Tools::hasItem(mAccessor, identifier))
    {
        identifier = juce::Uuid().toString();
    }
    return identifier;
}

std::vector<std::reference_wrapper<Track::Director>> Document::Director::getLinkedTrackDirectors(juce::String const& voiceLink)
{
    std::vector<std::reference_wrapper<Track::Director>> directors;
    if(voiceLink.isEmpty())
    {
        return directors;
    }
    for(auto& director : mTracks)
    {
        if(director != nullptr && director->isLinked() && director->getAccessor().getAttr<Track::AttrType::voiceLink>() == voiceLink)
        {
            directors.push_back(*director.get());
        }
    }
    return directors;
}

void Document::Director::synchronizeLinkedTracks(Track::Director& source, Track::AttrType attribute, NotificationType notification)
{
    // The linked tracks are only synchronized during the actions, the other changes (undo, redo, loading...)
    // restore the complete state of the document
    if(!mIsPerformingAction || mIsSynchronizingLinkedTracks)
    {
        return;
    }
    auto const& sourceAcsr = source.getAccessor();
    auto const voiceLink = sourceAcsr.getAttr<Track::AttrType::voiceLink>();
    if(voiceLink.isEmpty())
    {
        return;
    }

    juce::ScopedValueSetter<bool> const scopedValue(mIsSynchronizingLinkedTracks, true);
    auto const sourceIdentifier = sourceAcsr.getAttr<Track::AttrType::identifier>();
    for(auto director : getLinkedTrackDirectors(voiceLink))
    {
        auto& trackAcsr = director.get().getAccessor();
        if(trackAcsr.getAttr<Track::AttrType::identifier>() == sourceIdentifier)
        {
            continue;
        }
        if(attribute == Track::AttrType::state)
        {
            trackAcsr.setAttr<Track::AttrType::state>(sourceAcsr.getAttr<Track::AttrType::state>(), notification);
        }
        else if(attribute == Track::AttrType::inputs)
        {
            trackAcsr.setAttr<Track::AttrType::inputs>(sourceAcsr.getAttr<Track::AttrType::inputs>(), notification);
        }
        else if(attribute == Track::AttrType::useInputResultsExtraThresholds)
        {
            trackAcsr.setAttr<Track::AttrType::useInputResultsExtraThresholds>(sourceAcsr.getAttr<Track::AttrType::useInputResultsExtraThresholds>(), notification);
        }
        else
        {
            MiscWeakAssert(false && "unsupported attribute");
        }
    }
}

juce::Result Document::Director::setVoiceCount(juce::String const& voiceLink, size_t count, NotificationType const notification)
{
    // The tracks are already synchronized and the new tracks are copies of the existing ones
    juce::ScopedValueSetter<bool> const scopedValue(mIsSynchronizingLinkedTracks, true);
    auto const directors = getLinkedTrackDirectors(voiceLink);
    if(directors.empty())
    {
        return juce::Result::fail(juce::translate("The linked tracks cannot be found."));
    }

    // The reference track is the track of the highest voice that is used to create the new tracks
    auto const getVoiceIndex = [](Track::Director& director)
    {
        auto const& trackAcsr = director.getAccessor();
        auto const& voices = trackAcsr.getAttr<Track::AttrType::description>().voices;
        auto const it = std::find(voices.cbegin(), voices.cend(), trackAcsr.getAttr<Track::AttrType::key>().feature);
        return static_cast<size_t>(std::distance(voices.cbegin(), it));
    };
    auto const referenceIt = std::max_element(directors.cbegin(), directors.cend(), [&](auto const& lhs, auto const& rhs)
                                              {
                                                  return getVoiceIndex(lhs.get()) < getVoiceIndex(rhs.get());
                                              });
    auto const& referenceAcsr = referenceIt->get().getAccessor();
    auto const referenceIdentifier = referenceAcsr.getAttr<Track::AttrType::identifier>();
    auto const& referenceDescription = referenceAcsr.getAttr<Track::AttrType::description>();
    if(!referenceDescription.hasVoices() || referenceDescription.voices.empty())
    {
        return juce::Result::fail(juce::translate("The tracks don't belong to a multitrack output."));
    }
    auto const key = referenceAcsr.getAttr<Track::AttrType::key>();
    auto const previousVoices = referenceDescription.voices;
    auto voiceCounts = referenceAcsr.getAttr<Track::AttrType::voiceCounts>();
    voiceCounts[previousVoices.front()] = Plugin::Tools::clampVoiceCount(referenceDescription.voiceDescriptor, count);

    auto const descriptions = [&]()
    {
        try
        {
            return PluginList::Scanner::loadVoiceDescriptions({key.identifier, previousVoices.front()}, referenceAcsr.getAttr<Track::AttrType::sampleRate>(), referenceAcsr.getAttr<Track::AttrType::state>(), voiceCounts);
        }
        catch(...)
        {
        }
        return std::vector<Plugin::Description>{};
    }();
    if(descriptions.empty())
    {
        return juce::Result::fail(juce::translate("The tracks of the plugin output cannot be loaded."));
    }
    std::vector<std::string> voices;
    for(auto const& description : descriptions)
    {
        voices.push_back(description.output.identifier);
    }

    // Updates the numbers of voices and the voices of the descriptions of the tracks (without waiting for the
    // results of the analysis) and removes the tracks of the voices that no longer exist
    std::vector<juce::String> removedTracks;
    for(auto director : directors)
    {
        auto& trackAcsr = director.get().getAccessor();
        if(std::find(voices.cbegin(), voices.cend(), trackAcsr.getAttr<Track::AttrType::key>().feature) == voices.cend())
        {
            removedTracks.push_back(trackAcsr.getAttr<Track::AttrType::identifier>());
            continue;
        }
        auto description = trackAcsr.getAttr<Track::AttrType::description>();
        description.voices = voices;
        trackAcsr.setAttr<Track::AttrType::description>(description, notification);
        trackAcsr.setAttr<Track::AttrType::voiceCounts>(voiceCounts, notification);
    }

    // Adds the tracks of the new voices (the voices that existed but whose tracks have been removed are ignored)
    auto const isNewVoice = [&](std::string const& voice)
    {
        return std::find(previousVoices.cbegin(), previousVoices.cend(), voice) == previousVoices.cend() &&
               std::none_of(directors.cbegin(), directors.cend(), [&](auto const& director)
                            {
                                return director.get().getAccessor().template getAttr<Track::AttrType::key>().feature == voice;
                            });
    };
    if(std::any_of(voices.cbegin(), voices.cend(), isNewVoice))
    {
        // The new tracks are inserted above the reference track from the bottom to the top (the reference track must be
        // copied before being removed)
        Track::Accessor copy;
        copy.copyFrom(referenceAcsr, NotificationType::synchronous);
        copy.setAttr<Track::AttrType::voiceCounts>(voiceCounts, NotificationType::synchronous);
        auto const& groupAcsr = Tools::getGroupAcsrForTrack(mAccessor, referenceIdentifier);
        auto const groupIdentifier = groupAcsr.getAttr<Group::AttrType::identifier>();
        auto const layout = groupAcsr.getAttr<Group::AttrType::layout>();
        auto const it = std::find(layout.cbegin(), layout.cend(), referenceIdentifier);
        auto const position = it != layout.cend() ? static_cast<size_t>(std::distance(layout.cbegin(), it)) : 0_z;
        for(auto const& description : descriptions)
        {
            if(!isNewVoice(description.output.identifier))
            {
                continue;
            }
            auto const [result, newTrackIdentifier] = addTrack(groupIdentifier, position, notification);
            MiscWeakAssert(result.wasOk());
            if(result.failed())
            {
                continue;
            }
            copy.setAttr<Track::AttrType::identifier>(newTrackIdentifier, NotificationType::synchronous);
            copy.setAttr<Track::AttrType::name>(description.name + " - " + description.output.name, NotificationType::synchronous);
            copy.setAttr<Track::AttrType::description>(description, NotificationType::synchronous);
            copy.setAttr<Track::AttrType::key>(Plugin::Key{key.identifier, description.output.identifier}, NotificationType::synchronous);
            Tools::getTrackAcsr(mAccessor, newTrackIdentifier).copyFrom(copy, notification);
        }
    }

    for(auto const& identifier : removedTracks)
    {
        [[maybe_unused]] auto const result = removeTrack(identifier, notification);
        MiscWeakAssert(result.wasOk());
    }
    return juce::Result::ok();
}

void Document::Director::dispatchLinkedAnalysisResults(Track::Director& source, juce::Result const& result, std::vector<Track::Processor::FeatureResult> const& featureResults)
{
    auto const& sourceAcsr = source.getAccessor();
    auto const sourceIdentifier = sourceAcsr.getAttr<Track::AttrType::identifier>();
    auto const voiceLink = sourceAcsr.getAttr<Track::AttrType::voiceLink>();
    for(auto director : getLinkedTrackDirectors(voiceLink))
    {
        auto const& trackAcsr = director.get().getAccessor();
        if(trackAcsr.getAttr<Track::AttrType::identifier>() == sourceIdentifier)
        {
            continue;
        }
        auto const& feature = trackAcsr.getAttr<Track::AttrType::key>().feature;
        auto const it = std::find_if(featureResults.cbegin(), featureResults.cend(), [&](auto const& featureResult)
                                     {
                                         return featureResult.feature == feature;
                                     });
        if(result.failed())
        {
            director.get().setLinkedAnalysisResults(result, {});
        }
        else if(it != featureResults.cend())
        {
            director.get().setLinkedAnalysisResults(result, *it);
        }
        else
        {
            // The track has been linked during the analysis so a new analysis is required
            mLinkedAnalysisRequests.insert(voiceLink);
            triggerAsyncUpdate();
        }
    }
}

void Document::Director::runLinkedAnalyses()
{
    auto const requests = std::exchange(mLinkedAnalysisRequests, {});
    for(auto const& voiceLink : requests)
    {
        auto const directors = getLinkedTrackDirectors(voiceLink);
        if(directors.empty())
        {
            continue;
        }
        std::vector<std::string> features;
        for(auto const& director : directors)
        {
            auto const& feature = director.get().getAccessor().getAttr<Track::AttrType::key>().feature;
            if(std::find(features.cbegin(), features.cend(), feature) == features.cend())
            {
                features.push_back(feature);
            }
        }

        // The first linked track performs the analysis of all the linked tracks
        auto& leader = directors.front().get();
        auto const launched = leader.runLinkedAnalysis(features);
        juce::WeakReference<Track::Director> weakLeader(&leader);
        for(auto index = 1_z; index < directors.size(); ++index)
        {
            auto& follower = directors.at(index).get();
            if(launched)
            {
                follower.setLinkedAnalysisAdvancementFn([weakLeader]() -> std::optional<float>
                                                        {
                                                            return weakLeader != nullptr ? weakLeader->getAnalysisAdvancement() : std::optional<float>{};
                                                        });
            }
            else
            {
                follower.setLinkedAnalysisAdvancementFn(nullptr);
                follower.getAccessor().setAttr<Track::AttrType::warnings>(leader.getAccessor().getAttr<Track::AttrType::warnings>(), NotificationType::synchronous);
            }
        }
    }
}

void Document::Director::handleAsyncUpdate()
{
    runLinkedAnalyses();
}

class Document::Director::LinkedTracksUnitTest
: public juce::UnitTest
{
public:
    LinkedTracksUnitTest()
    : juce::UnitTest("LinkedTracks", "Document")
    {
    }

    ~LinkedTracksUnitTest() override = default;

    void runTest() override
    {
        // The test requires the IVE example plugins (VAMP_PATH must contain their directory)
        static auto const identifier = std::string("ive_plugin_example:ivemultivoices");
        auto* pluginLoader = Vamp::HostExt::PluginLoader::getInstance();
        auto const pluginKeys = pluginLoader != nullptr ? pluginLoader->listPlugins(false) : std::vector<std::string>{};
        if(std::find(pluginKeys.cbegin(), pluginKeys.cend(), identifier) == pluginKeys.cend())
        {
            logMessage("The plugin " + identifier + " cannot be found, the test is skipped");
            return;
        }

        Accessor accessor;
        juce::AudioFormatManager audioFormatManager;
        juce::UndoManager undoManager;
        Director director(accessor, audioFormatManager, undoManager);

        auto const getTracks = [&](juce::String const& groupIdentifier)
        {
            std::vector<std::reference_wrapper<Track::Accessor>> trackAcsrs;
            for(auto const& trackIdentifier : Tools::getGroupAcsr(accessor, groupIdentifier).getAttr<Group::AttrType::layout>())
            {
                trackAcsrs.push_back(Tools::getTrackAcsr(accessor, trackIdentifier));
            }
            return trackAcsrs;
        };

        auto const getFeatures = [&](juce::String const& groupIdentifier)
        {
            std::vector<std::string> features;
            for(auto const& trackAcsr : getTracks(groupIdentifier))
            {
                features.push_back(trackAcsr.get().getAttr<Track::AttrType::key>().feature);
            }
            return features;
        };

        auto const getVoiceCount = [&](Track::Accessor const& trackAcsr)
        {
            auto const& voiceCounts = trackAcsr.getAttr<Track::AttrType::voiceCounts>();
            auto const it = voiceCounts.find("voice1");
            return it != voiceCounts.cend() ? it->second : 0_z;
        };

        // The features are expected from the bottom to the top of the group (the first voice at the bottom)
        auto const expectVoices = [&](juce::String const& groupIdentifier, std::vector<std::string> const& features, size_t voiceCount)
        {
            auto bottomToTopFeatures = getFeatures(groupIdentifier);
            std::reverse(bottomToTopFeatures.begin(), bottomToTopFeatures.end());
            expect(bottomToTopFeatures == features);
            std::vector<std::string> voices;
            for(auto index = 1_z; index <= voiceCount; ++index)
            {
                voices.push_back("voice" + std::to_string(index));
            }
            for(auto const& trackAcsr : getTracks(groupIdentifier))
            {
                expectEquals(getVoiceCount(trackAcsr.get()), voiceCount);
                expect(trackAcsr.get().getAttr<Track::AttrType::description>().voices == voices);
            }
        };

        auto const changeVoices = [&](juce::String const& link, size_t voiceCount)
        {
            director.startAction();
            expect(director.setVoiceCount(link, voiceCount, NotificationType::synchronous).wasOk());
            director.endAction(ActionState::newTransaction, "Change voices");
        };

        static auto const voiceLink = juce::String("link");
        juce::String groupIdentifier;
        beginTest("creation");
        {
            director.startAction();
            auto const [groupResult, newGroupIdentifier] = director.addGroup(0_z, NotificationType::synchronous);
            expect(groupResult.wasOk());
            groupIdentifier = newGroupIdentifier;
            auto const descriptions = PluginList::Scanner::loadVoiceDescriptions({identifier, "voice1"}, 48000.0, {}, {});
            expectEquals(descriptions.size(), 3_z);
            for(auto const& description : descriptions)
            {
                auto state = description.defaultState;
                state.stepSize = state.blockSize;
                auto const [result, trackIdentifier] = director.addTrack(groupIdentifier, 0_z, NotificationType::synchronous);
                expect(result.wasOk());
                auto& trackAcsr = Tools::getTrackAcsr(accessor, trackIdentifier);
                trackAcsr.setAttr<Track::AttrType::voiceLink>(voiceLink, NotificationType::synchronous);
                trackAcsr.setAttr<Track::AttrType::voiceCounts>(Plugin::VoiceCounts{{"voice1", descriptions.size()}}, NotificationType::synchronous);
                trackAcsr.setAttr<Track::AttrType::description>(description, NotificationType::synchronous);
                trackAcsr.setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
                trackAcsr.setAttr<Track::AttrType::key>(Plugin::Key{identifier, description.output.identifier}, NotificationType::synchronous);
            }
            director.endAction(ActionState::newTransaction, "New tracks");
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3"}, 3_z);
        }

        beginTest("new voices");
        {
            changeVoices(voiceLink, 5_z);
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5"}, 5_z);
            for(auto const& trackAcsr : getTracks(groupIdentifier))
            {
                expect(trackAcsr.get().getAttr<Track::AttrType::voiceLink>() == voiceLink);
            }
        }

        beginTest("undo and redo");
        {
            expect(undoManager.undo());
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3"}, 3_z);
            expect(undoManager.redo());
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5"}, 5_z);
        }

        beginTest("state synchronization");
        {
            // The modification of the state of a track is synchronized with the other tracks without changing the voices
            auto& trackDirector = director.getTrackDirector(getTracks(groupIdentifier).at(1_z).get().getAttr<Track::AttrType::identifier>());
            auto state = trackDirector.getAccessor().getAttr<Track::AttrType::state>();
            auto const previousWindowType = state.windowType;
            state.windowType = Plugin::WindowType::HammingWindow;
            expect(state.windowType != previousWindowType);
            trackDirector.startAction();
            trackDirector.getAccessor().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
            trackDirector.endAction(ActionState::newTransaction, "Change state");
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5"}, 5_z);
            for(auto const& trackAcsr : getTracks(groupIdentifier))
            {
                expect(trackAcsr.get().getAttr<Track::AttrType::state>().windowType == state.windowType);
            }
            expect(undoManager.undo());
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5"}, 5_z);
            for(auto const& trackAcsr : getTracks(groupIdentifier))
            {
                expect(trackAcsr.get().getAttr<Track::AttrType::state>().windowType == previousWindowType);
            }
        }

        beginTest("removed voices");
        {
            changeVoices(voiceLink, 2_z);
            expectVoices(groupIdentifier, {"voice1", "voice2"}, 2_z);
            expect(undoManager.undo());
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5"}, 5_z);
            expect(undoManager.redo());
            expectVoices(groupIdentifier, {"voice1", "voice2"}, 2_z);
        }

        beginTest("copies");
        {
            auto const trackIdentifier = getTracks(groupIdentifier).at(0_z).get().getAttr<Track::AttrType::identifier>();
            director.startAction();
            auto const [trackResult, copiedTrackIdentifier] = director.copyTrack(groupIdentifier, 2_z, trackIdentifier, NotificationType::synchronous);
            expect(trackResult.wasOk());
            expect(Tools::getTrackAcsr(accessor, copiedTrackIdentifier).getAttr<Track::AttrType::voiceLink>().isEmpty());
            expect(director.removeTrack(copiedTrackIdentifier, NotificationType::synchronous).wasOk());

            auto const [groupResult, copiedGroupIdentifier] = director.copyGroup(groupIdentifier, 1_z, NotificationType::synchronous);
            expect(groupResult.wasOk());
            director.endAction(ActionState::newTransaction, "Copy");
            auto const copiedTracks = getTracks(copiedGroupIdentifier);
            expectEquals(copiedTracks.size(), 2_z);
            auto const copiedVoiceLink = copiedTracks.empty() ? juce::String{} : copiedTracks.front().get().getAttr<Track::AttrType::voiceLink>();
            expect(copiedVoiceLink.isNotEmpty() && copiedVoiceLink != voiceLink);
            for(auto const& trackAcsr : copiedTracks)
            {
                expect(trackAcsr.get().getAttr<Track::AttrType::voiceLink>() == copiedVoiceLink);
            }

            // The tracks of the copied group are not synchronized with the original tracks
            changeVoices(copiedVoiceLink, 3_z);
            expectVoices(copiedGroupIdentifier, {"voice1", "voice2", "voice3"}, 3_z);
            expectVoices(groupIdentifier, {"voice1", "voice2"}, 2_z);
        }

        beginTest("removed track");
        {
            // The voice whose track has been removed is not restored
            auto const trackIdentifier = getTracks(groupIdentifier).at(0_z).get().getAttr<Track::AttrType::identifier>();
            expect(Tools::getTrackAcsr(accessor, trackIdentifier).getAttr<Track::AttrType::key>().feature == "voice2");
            director.startAction();
            expect(director.removeTrack(trackIdentifier, NotificationType::synchronous).wasOk());
            director.endAction(ActionState::newTransaction, "Remove track");
            changeVoices(voiceLink, 4_z);
            expectVoices(groupIdentifier, {"voice1", "voice3", "voice4"}, 4_z);
        }

        beginTest("range of the number of voices");
        {
            changeVoices(voiceLink, 0_z);
            expectVoices(groupIdentifier, {"voice1"}, 1_z);
            changeVoices(voiceLink, 20_z);
            expectVoices(groupIdentifier, {"voice1", "voice2", "voice3", "voice4", "voice5", "voice6", "voice7", "voice8"}, 8_z);
        }

        beginTest("unlinked tracks");
        {
            expect(director.setVoiceCount("unknown", 2_z, NotificationType::synchronous).failed());
        }
    }
};

static Document::Director::LinkedTracksUnitTest documentDirectorLinkedTracksUnitTest;

class DocumentDirectorAliasParametersUnitTest
: public juce::UnitTest
{
public:
    DocumentDirectorAliasParametersUnitTest()
    : juce::UnitTest("AliasParameters", "Document")
    {
    }

    ~DocumentDirectorAliasParametersUnitTest() override = default;

    void runTest() override
    {
        // The test requires the IVE example plugins (VAMP_PATH must contain their directory)
        static auto const identifier = std::string("ive_plugin_example:ivealiasparameters");
        auto* pluginLoader = Vamp::HostExt::PluginLoader::getInstance();
        auto const pluginKeys = pluginLoader != nullptr ? pluginLoader->listPlugins(false) : std::vector<std::string>{};
        if(std::find(pluginKeys.cbegin(), pluginKeys.cend(), identifier) == pluginKeys.cend())
        {
            logMessage("The plugin " + identifier + " cannot be found, the test is skipped");
            return;
        }

        Document::Accessor accessor;
        juce::AudioFormatManager audioFormatManager;
        juce::UndoManager undoManager;
        Document::Director director(accessor, audioFormatManager, undoManager);

        static auto constexpr sampleRate = 48000.0;
        Plugin::Key const key{identifier, "window"};
        juce::String trackIdentifier;

        auto const getTrackAcsr = [&]() -> Track::Accessor&
        {
            return Document::Tools::getTrackAcsr(accessor, trackIdentifier);
        };

        auto const getDuration = [&]()
        {
            auto const& parameters = getTrackAcsr().getAttr<Track::AttrType::state>().parameters;
            auto const it = parameters.find("duration");
            return it != parameters.cend() ? it->second : -1.0f;
        };

        auto const getSize = [&]()
        {
            auto const values = director.getTrackDirector(trackIdentifier).getAliasParameterValues();
            auto const it = values.find("size");
            return it != values.cend() ? it->second : -1.0f;
        };

        auto const changeParameter = [&](std::string const& parameter, float value)
        {
            auto& trackDirector = director.getTrackDirector(trackIdentifier);
            auto const state = trackDirector.getStateWithParameterValue(parameter, value);
            trackDirector.startAction();
            trackDirector.getAccessor().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
            trackDirector.endAction(ActionState::newTransaction, "Change parameter");
        };

        beginTest("description");
        {
            auto const description = PluginList::Scanner::loadDescription(key, sampleRate);
            expect(description.parameters.size() == 2_z && !description.parameters.at(0_z).isAlias && description.parameters.at(1_z).isAlias);
            expect(description.defaultState.parameters.size() == 1_z && description.defaultState.parameters.count("duration") > 0_z);
        }

        beginTest("creation");
        {
            director.startAction();
            auto const [groupResult, groupIdentifier] = director.addGroup(0_z, NotificationType::synchronous);
            expect(groupResult.wasOk());
            auto const [trackResult, newTrackIdentifier] = director.addTrack(groupIdentifier, 0_z, NotificationType::synchronous);
            expect(trackResult.wasOk());
            trackIdentifier = newTrackIdentifier;
            getTrackAcsr().setAttr<Track::AttrType::sampleRate>(sampleRate, NotificationType::synchronous);
            getTrackAcsr().setAttr<Track::AttrType::key>(key, NotificationType::synchronous);
            director.endAction(ActionState::newTransaction, "New track");
            expectEquals(getDuration(), 20.0f);
            expectEquals(getSize(), 960.0f);
            // The plugin has no preferred step size so the step size is equal to the block size
            auto expectedState = getTrackAcsr().getAttr<Track::AttrType::description>().defaultState;
            expectedState.stepSize = expectedState.blockSize;
            expect(getTrackAcsr().getAttr<Track::AttrType::state>() == expectedState);
        }

        beginTest("parameters");
        {
            changeParameter("duration", 50.0f);
            expectEquals(getDuration(), 50.0f);
            expectEquals(getSize(), 2400.0f);
            changeParameter("size", 4800.0f);
            expectEquals(getDuration(), 100.0f);
            expectEquals(getSize(), 4800.0f);
            expect(getTrackAcsr().getAttr<Track::AttrType::state>().parameters.count("size") == 0_z);
        }

        beginTest("undo and redo");
        {
            expect(undoManager.undo());
            expectEquals(getDuration(), 50.0f);
            expectEquals(getSize(), 2400.0f);
            expect(undoManager.redo());
            expectEquals(getDuration(), 100.0f);
            expectEquals(getSize(), 4800.0f);
        }

        beginTest("sample rate");
        {
            // The real parameter doesn't depend on the sample rate, only the alias parameter does
            getTrackAcsr().setAttr<Track::AttrType::sampleRate>(44100.0, NotificationType::synchronous);
            expectEquals(getDuration(), 100.0f);
            expectEquals(getSize(), 4410.0f);
            getTrackAcsr().setAttr<Track::AttrType::sampleRate>(sampleRate, NotificationType::synchronous);
            expectEquals(getDuration(), 100.0f);
            expectEquals(getSize(), 4800.0f);
        }

        beginTest("state with alias values");
        {
            // The values of the alias parameters are removed from the states (e.g. loaded from a preset)
            auto state = getTrackAcsr().getAttr<Track::AttrType::state>();
            state.parameters["duration"] = 10.0f;
            state.parameters["size"] = 1200.0f;
            getTrackAcsr().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
            expect(getTrackAcsr().getAttr<Track::AttrType::state>().parameters.count("size") == 0_z);
            expectEquals(getDuration(), 10.0f);
            expectEquals(getSize(), 480.0f);
        }
    }
};

static DocumentDirectorAliasParametersUnitTest documentDirectorAliasParametersUnitTest;

class DocumentDirectorPitchNotationUnitTest
: public juce::UnitTest
{
public:
    DocumentDirectorPitchNotationUnitTest()
    : juce::UnitTest("PitchNotation", "Document")
    {
    }

    ~DocumentDirectorPitchNotationUnitTest() override = default;

    void runTest() override
    {
        Document::Accessor accessor;
        juce::AudioFormatManager audioFormatManager;
        juce::UndoManager undoManager;
        Document::Director director(accessor, audioFormatManager, undoManager);

        auto const groupResult = director.addGroup(0_z, NotificationType::synchronous);
        expect(std::get<0_z>(groupResult).wasOk());
        auto const groupIdentifier = std::get<1_z>(groupResult);

        beginTest("existing tracks");
        {
            auto const trackResult = director.addTrack(groupIdentifier, 0_z, NotificationType::synchronous);
            expect(std::get<0_z>(trackResult).wasOk());
            auto const& trackAcsr = Document::Tools::getTrackAcsr(accessor, std::get<1_z>(trackResult));
            expect(trackAcsr.getAttr<Track::AttrType::pitchNotation>() == Format::PitchNotation::scientific);
            director.setPitchNotation(Format::PitchNotation::midi, NotificationType::synchronous);
            expect(director.getPitchNotation() == Format::PitchNotation::midi);
            expect(trackAcsr.getAttr<Track::AttrType::pitchNotation>() == Format::PitchNotation::midi);
        }

        beginTest("new tracks");
        {
            auto const trackResult = director.addTrack(groupIdentifier, 0_z, NotificationType::synchronous);
            expect(std::get<0_z>(trackResult).wasOk());
            auto const& trackAcsr = Document::Tools::getTrackAcsr(accessor, std::get<1_z>(trackResult));
            expect(trackAcsr.getAttr<Track::AttrType::pitchNotation>() == Format::PitchNotation::midi);
        }
    }
};

static DocumentDirectorPitchNotationUnitTest documentDirectorPitchNotationUnitTest;

ANALYSE_FILE_END
