#pragma once

#include "../AnlTrackDirector.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    namespace Result
    {
        namespace Modifier
        {
            enum class DurationResetMode
            {
                toZero,
                toFull
            };

            juce::Range<double> getTimeRange(ChannelData const& data);
            std::optional<double> getTime(Accessor const& accessor, size_t const channel, size_t index);

            bool isEmpty(ChannelData const& data);
            bool matchFrame(Accessor const& accessor, size_t const channel, double const time, bool const ignoreDuration = true, double const epsilon = 0.0);
            bool canBreak(Accessor const& accessor, size_t const channel, double const time);
            bool containFrames(Accessor const& accessor, size_t const channel, juce::Range<double> const& range);
            ChannelData createFrame(Accessor const& accessor, size_t const channel, double const time);
            ChannelData copyFrames(Accessor const& accessor, size_t const channel, juce::Range<double> const& range);
            ChannelData duplicateFrames(ChannelData const& data, double const destinationTime);
            bool eraseFrames(Accessor& accessor, size_t const channel, juce::Range<double> const& range, bool preserveFullDuration, double endTime, juce::String const& commit);
            bool insertFrames(Accessor& accessor, size_t const channel, ChannelData const& data, bool preserveFullDuration, double endTime, juce::String const& commit);
            bool resetFrameDurations(Accessor& accessor, size_t const channel, juce::Range<double> const& range, DurationResetMode const mode, double endTime, juce::String const& commit);

            template <int D, typename T>
            bool updateFrame(Accessor& accessor, size_t const channel, size_t const index, juce::String const& commit, T const fn)
            {
                auto const applyChange = [&](auto& resultPtr)
                {
                    auto& results = *resultPtr;
                    if(channel >= results.size())
                    {
                        return false;
                    }
                    auto& channelFrames = results[channel];
                    if(index >= channelFrames.size())
                    {
                        return false;
                    }
                    return fn(channelFrames[index]);
                };

                auto const getAccessAndParse = [&](auto& results)
                {
                    auto const access = results.getWriteAccess();
                    if(!static_cast<bool>(access))
                    {
                        auto const options = juce::MessageBoxOptions()
                                                 .withIconType(juce::AlertWindow::WarningIcon)
                                                 .withTitle(juce::translate("Results cannot be accessed!"))
                                                 .withMessage(juce::translate("The results are already used by another process and cannot be modified. Please wait for a valid access before modifying results."))
                                                 .withButton(juce::translate("Ok"), 0);
                        juce::AlertWindow::showAsync(options, nullptr);
                        return false;
                    }
                    if constexpr(static_cast<bool>(D & Data::Type::marker))
                    {
                        if(auto markers = results.getMarkers())
                        {
                            return applyChange(markers);
                        }
                    }
                    if constexpr(static_cast<bool>(D & Data::Type::point))
                    {
                        if(auto points = results.getPoints())
                        {
                            return applyChange(points);
                        }
                    }
                    if constexpr(static_cast<bool>(D & Data::Type::column))
                    {
                        if(auto columns = results.getColumns())
                        {
                            return applyChange(columns);
                        }
                    }
                    return false;
                };

                auto results(accessor.getAttr<AttrType::results>());
                if(getAccessAndParse(results))
                {
                    auto file = accessor.getAttr<AttrType::file>();
                    file.commit = commit;
                    accessor.setAttr<AttrType::results>(results, NotificationType::synchronous);
                    accessor.setAttr<AttrType::file>(file, NotificationType::synchronous);
                    return true;
                }
                return false;
            }

            class ActionBase
            : public juce::UndoableAction
            {
            public:
                ActionBase(std::function<Accessor&()> fn, size_t const channel);
                ~ActionBase() override = default;

            protected:
                std::function<Accessor&()> mGetAccessorFn;
                size_t const mChannel;
                juce::String const mCurrentCommit;
                juce::String const mNewCommit;
            };

            class ActionErase
            : public ActionBase
            {
            public:
                ActionErase(std::function<Accessor&()> fn, size_t const channel, juce::Range<double> const& selection, bool preserveFullDuration, double endTime);
                ~ActionErase() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            private:
                ChannelData const mSavedData;
                bool mPreserveFullDuration;
                double mEndTime;
            };

            class ActionPaste
            : public ActionBase
            {
            public:
                ActionPaste(std::function<Accessor&()> fn, size_t const channel, ChannelData const& data, double destination, bool preserveFullDuration, double endTime);
                ~ActionPaste() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            private:
                ChannelData const mSavedData;
                ChannelData const mChannelData;
                bool mPreserveFullDuration;
                double mEndTime;
            };

            class ActionResetDuration
            : public ActionBase
            {
            public:
                ActionResetDuration(std::function<Accessor&()> fn, size_t const channel, juce::Range<double> const& selection, DurationResetMode mode, double endTime);
                ~ActionResetDuration() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            private:
                ChannelData const mSavedData;
                DurationResetMode const mResetMode;
                double const mEndTime;
            };

            //! @brief An undoable action that changes the label of a marker
            //! @details The current label of the marker is retrieved when the action is created to be restored by undo().
            class ActionSetLabel
            : public ActionBase
            {
            public:
                //! @param fn The function that returns the accessor of the track
                //! @param channel The channel of the marker
                //! @param index The index of the marker in the channel
                //! @param newLabel The label of the marker after the action
                ActionSetLabel(std::function<Accessor&()> fn, size_t const channel, size_t const index, std::string newLabel);
                ~ActionSetLabel() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            private:
                size_t const mIndex;
                std::string const mCurrentLabel;
                std::string const mNewLabel;
            };

            //! @brief An undoable action that changes the value of a point
            //! @details The current value of the point is retrieved when the action is created to be restored by undo().
            class ActionSetValue
            : public ActionBase
            {
            public:
                //! @param fn The function that returns the accessor of the track
                //! @param channel The channel of the point
                //! @param index The index of the point in the channel
                //! @param newValue The value of the point after the action (no value for a break)
                ActionSetValue(std::function<Accessor&()> fn, size_t const channel, size_t const index, std::optional<float> newValue);
                ~ActionSetValue() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            private:
                size_t const mIndex;
                std::optional<float> const mCurrentValue;
                std::optional<float> const mNewValue;
            };

            class FocusRestorer
            : public juce::UndoableAction
            {
            public:
                FocusRestorer(std::function<Accessor&()> fn);
                ~FocusRestorer() override = default;

                // juce::UndoableAction
                bool perform() override;
                bool undo() override;

            protected:
                std::function<Accessor&()> mGetAccessorFn;
                FocusInfo const mFocus;
            };
        } // namespace Modifier
    } // namespace Result
} // namespace Track

ANALYSE_FILE_END
