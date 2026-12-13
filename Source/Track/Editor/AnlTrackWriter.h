#pragma once

#include "../AnlTrackDirector.h"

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
              draw   //!< Adds markers or points and moves markers
            , resize //!< Changes the duration of markers or points
        };
        // clang-format on

        Writer(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor);
        ~Writer() override = default;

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
        };
        // clang-format on

        void updateActionMode(juce::ModifierKeys const& modifiers, juce::Point<int> const& point);
        void updateActionMode(juce::MouseEvent const& event);
        double getTimeEpsilon() const;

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
    };
} // namespace Track

ANALYSE_FILE_END
