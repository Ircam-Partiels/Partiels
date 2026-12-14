#pragma once

#include "../AnlTrackModel.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    //! @brief A component that edits a marker or a point
    //! @details The editor is displayed in a temporary window (a call-out box) by the inspect tool of the edit mode.
    //! It displays the name of the track and the fields of the time, the duration and the label or the value of the
    //! frame. The labels are edited in a multi-line text field where shift + return or alt (option) + return inserts
    //! a line break. No field is edited when the editor is displayed: the editor has the focus to receive the keys.
    //! The return key and a click outside the window validate the edition, and the escape key cancels it. The previous
    //! and next buttons, or the keys shift + tab and tab, validate the edition and ask to edit the previous or next
    //! visible frame of the channel. The editor closes its call-out box when the edition is validated or cancelled.
    class ValueEditor
    : public juce::Component
    {
    public:
        //! @brief Creates the editor of a marker or a point
        //! @param accessor The accessor of the track (only used to get the frame)
        //! @param timeRange The time range of the document that limits the time and the duration of the frame
        //! @param channel The channel of the frame
        //! @param index The index of the frame in the channel
        ValueEditor(Accessor const& accessor, juce::Range<double> const& timeRange, size_t channel, size_t index);

        //! @brief Validates the edition of the fields if it has not been validated or cancelled
        ~ValueEditor() override;

        //! @brief Called when the time of the frame is edited
        std::function<void(double time)> onTimeChanged = nullptr;

        //! @brief Called when the duration of the frame is edited
        std::function<void(double duration)> onDurationChanged = nullptr;

        //! @brief Called when the label of the marker is edited
        std::function<void(std::string const& label)> onLabelChanged = nullptr;

        //! @brief Called when the value of the point is edited (no value for a break)
        std::function<void(std::optional<float> value)> onValueChanged = nullptr;

        //! @brief Called after the validation of the edition to edit the previous or next visible frame
        //! @details The navigation is triggered by the previous and next buttons, or the keys shift + tab and tab.
        std::function<void(size_t index)> onNavigate = nullptr;

        //! @brief Sets the marker or the point to edit
        //! @param accessor The accessor of the track (only used to get the frame)
        //! @param channel The channel of the frame
        //! @param index The index of the frame in the channel
        void setFrame(Accessor const& accessor, size_t channel, size_t index);

        // juce::Component
        void resized() override;
        bool keyPressed(juce::KeyPress const& key) override;
        void lookAndFeelChanged() override;
        void paintOverChildren(juce::Graphics& g) override;

    private:
        void validateLabel();
        void validateFields();
        void navigate(bool next);

        //! @brief The number of lines displayed by the text field of the labels
        static auto constexpr numLabelLines = 2;
        //! @brief The height of the buttons below the fields
        static auto constexpr buttonHeight = 20;
        //! @brief The space around the buttons below the fields
        static auto constexpr buttonMargin = 4;

        juce::Label mName;
        juce::Label mIndex;
        PropertyHMSmsField mPropertyTime;
        PropertyHMSmsField mPropertyDuration;
        juce::Label mLabelTitle;
        juce::TextEditor mLabelEditor;
        PropertyNumber mPropertyValue;
        juce::TextButton mPreviousButton;
        Icon mPreviousIcon;
        juce::TextButton mApplyButton;
        juce::TextButton mNextButton;
        Icon mNextIcon;
        juce::String mLabel;
        std::optional<size_t> mPreviousIndex;
        std::optional<size_t> mNextIndex;
        bool mIsCancelled{false};
        bool mIsValidating{false};

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ValueEditor)
    };
} // namespace Track

ANALYSE_FILE_END
