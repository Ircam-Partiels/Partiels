#pragma once

#include "../AnlTrackDirector.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    class Navigator
    : public juce::Component
    {
    public:
        using NavigationMode = Zoom::Ruler::NavigationMode;

        Navigator(Accessor& accessor, Zoom::Accessor& timeZoomAccessor);
        ~Navigator() override;

        //! @brief Sets the navigation mode of the time and vertical rulers used by the mouse
        //! @param mode The navigation mode (translate for the move view tool, select to zoom into a rectangle or zoomToPoint to zoom towards a position)
        void setNavigationMode(NavigationMode mode);

        // juce::Component
        void resized() override;

    private:
        void updateRulers();
        void updateNavigationCursor();
        std::unique_ptr<Zoom::Ruler> createVerticalRuler(Zoom::Accessor& zoomAccessor);

        Accessor& mAccessor;
        Accessor::Listener mListener{typeid(*this).name()};
        std::vector<std::unique_ptr<Zoom::Ruler>> mVerticalRulers;
        std::optional<std::reference_wrapper<Zoom::Accessor>> mVerticalZoomAcsr;
        Zoom::Ruler mTimeRuler;
        NavigationMode mNavigationMode{NavigationMode::translate};
    };
} // namespace Track

ANALYSE_FILE_END
