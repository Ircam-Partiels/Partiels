#pragma once

#include "../AnlTrackDirector.h"
#include "AnlTrackValueEditor.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    class Writer
    : public juce::Component
    {
    public:
        // clang-format off
        //! @brief The edition tools
        enum class Tool
        {
              draw    //!< Adds markers or points and moves markers
            , resize  //!< Changes the duration of markers or points
            , inspect //!< Edits the time, the duration and the label or the value of markers or points in a temporary window
        };
        // clang-format on

        Writer(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor);
        ~Writer() override;

        //! @brief Sets the edition tool used by the mouse
        //! @param tool The edition tool
        void setTool(Tool tool);

        bool isPerformingAction() const;
        std::function<void(void)> onModeUpdated = nullptr;

        // juce::Component
        void mouseMove(juce::MouseEvent const& event) override;
        void mouseEnter(juce::MouseEvent const& event) override;
        void mouseDown(juce::MouseEvent const& event) override;
        void mouseDrag(juce::MouseEvent const& event) override;
        void mouseUp(juce::MouseEvent const& event) override;
        void mouseDoubleClick(juce::MouseEvent const& event) override;

    private:
        // clang-format off
        enum class ActionMode
        {
              none
            , create
            , move
            , resize
            , inspect
        };
        // clang-format on

        void updateActionMode(juce::ModifierKeys const& modifiers, juce::Point<int> const& point);
        void updateActionMode(juce::MouseEvent const& event);
        double getTimeEpsilon() const;

        //! @brief Gets the visible marker or point under a position
        //! @details The frame is the last visible frame that starts before the position, if the position is
        //! within the frame (including its duration) with a tolerance of a few pixels.
        //! @param point The position in the component
        //! @return The channel and the index of the frame, or nothing if there is no frame under the position
        std::optional<std::tuple<size_t, size_t>> getFrameAt(juce::Point<int> const& point) const;

        //! @brief Shows the editor of a frame in a call-out box
        //! @details The playhead moves to the frame and the visible time range is moved if the frame is not visible. If the editor is already displayed,
        //! it edits the frame (see updateValueEditor()). The editor gets the keyboard focus without editing its fields.
        //! @param channel The channel of the frame
        //! @param index The index of the frame in the channel
        void showValueEditor(size_t channel, size_t index);

        //! @brief Edits another frame with the editor already displayed
        //! @details The call-out box stays in place and the visible time range moves so that the frame is displayed
        //! under the call-out box.
        //! @param channel The channel of the frame
        //! @param index The index of the frame in the channel
        void updateValueEditor(size_t channel, size_t index);

        Director& mDirector;
        Accessor& mAccessor;
        Zoom::Accessor& mTimeZoomAccessor;
        Transport::Accessor& mTransportAccessor;

        Tool mTool{Tool::draw};
        ActionMode mActionMode{ActionMode::none};
        bool mMouseWasDragged{false};
        double mMouseDownTime{0.0};
        double mInitialDuration{0.0};
        Edition mCurrentEdition;
        std::optional<std::tuple<size_t, size_t>> mEditedFrame;
        juce::Component::SafePointer<juce::CallOutBox> mValueEditorBox;
        juce::Component::SafePointer<ValueEditor> mValueEditor;
        std::optional<std::tuple<size_t, size_t, double>> mValueEditorFrame;
        double mValueEditorAnchor{0.5};
    };
} // namespace Track

ANALYSE_FILE_END
