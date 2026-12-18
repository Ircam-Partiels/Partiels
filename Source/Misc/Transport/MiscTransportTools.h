#pragma once

#include "MiscTransportModel.h"

MISC_FILE_BEGIN

namespace Transport
{
    namespace Tools
    {
        //! @brief Gets whether the running playhead is the current position of the transport
        //! @details The running playhead is the current position when the playback is running or paused,
        //! otherwise the start playhead is the current position.
        //! @param accessor The transport accessor
        //! @return True if the running playhead is the current position, otherwise false
        bool isRunningPlayheadCurrent(Accessor const& accessor);

        //! @brief Gets the current position of the transport
        //! @details Returns the running playhead when the playback is running or paused, otherwise the start playhead.
        //! @param accessor The transport accessor
        //! @return The current position in seconds
        double getCurrentPlayhead(Accessor const& accessor);

        //! @brief Starts the playback or resumes it from the paused position
        //! @param accessor The transport accessor
        //! @param notification The notification type
        void startPlayback(Accessor& accessor, NotificationType notification);

        //! @brief Pauses the playback and preserves the current position
        //! @details The next start of the playback resumes from the paused position.
        //! @param accessor The transport accessor
        //! @param notification The notification type
        void pausePlayback(Accessor& accessor, NotificationType notification);

        //! @brief Stops the playback and returns the playhead to the start position
        //! @details Also cancels the pause.
        //! @param accessor The transport accessor
        //! @param notification The notification type
        void stopPlayback(Accessor& accessor, NotificationType notification);

        bool canRewindPlayhead(Accessor const& accessor);
        bool canMovePlayheadBackward(Accessor const& accessor, std::optional<juce::Range<double>> const& range);
        bool canMovePlayheadForward(Accessor const& accessor, std::optional<juce::Range<double>> const& range);

        void rewindPlayhead(Accessor& accessor, NotificationType notification);
        void movePlayheadBackward(Accessor& accessor, std::optional<juce::Range<double>> const& range, NotificationType notification);
        void movePlayheadForward(Accessor& accessor, std::optional<juce::Range<double>> const& range, NotificationType notification);

        double getPreviousTime(Accessor const& accessor, double time, std::optional<juce::Range<double>> const& range, bool forceMagnetize = false);
        double getNextTime(Accessor const& accessor, double time, std::optional<juce::Range<double>> const& range, bool forceMagnetize = false);
    } // namespace Tools
} // namespace Transport

MISC_FILE_END
