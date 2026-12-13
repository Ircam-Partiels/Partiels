#pragma once

#include "MiscZoomModel.h"

MISC_FILE_BEGIN

namespace Zoom
{
    class Ruler
    : public juce::Component
    {
    public:
        // clang-format off
        enum ColourIds : int
        {
              backgroundColourId = 0x2010000
            , gridColourId
            , anchorColourId
            , selectionColourId
        };
        
        enum Orientation : bool
        {
              vertical
            , horizontal
        };
        
        enum class NavigationMode
        {
              zoom        //!< Drag to zoom around the clicked position
            , translate   //!< Drag to shift the visible range
            , select      //!< Drag to select a range and zoom into it
            , navigate    //!< Drag to zoom and shift the visible range
            , zoomToPoint //!< Click to zoom in towards the clicked position (zoom out with Alt) or drag to zoom around it
        };
        // clang-format on

        Ruler(Accessor& accessor, Orientation const orientation, std::function<juce::String(double)> valueToString = nullptr, int const maxStringWidth = 70);
        ~Ruler() override;

        std::function<void(juce::MouseEvent const& event)> onDoubleClick = nullptr;
        std::function<bool(juce::MouseEvent const& event)> onMouseDown = nullptr;

        // Juce::Component
        void mouseDown(juce::MouseEvent const& event) override;
        void mouseDrag(juce::MouseEvent const& event) override;
        void mouseUp(juce::MouseEvent const& event) override;
        void mouseDoubleClick(juce::MouseEvent const& event) override;
        void paint(juce::Graphics& g) override;

        static NavigationMode getNavigationMode(juce::ModifierKeys const& modifiers);

        //! @brief Forces the navigation mode used when the mouse is pressed
        //! @param mode The navigation mode, or nullopt to use the mode of the modifier keys (see getNavigationMode())
        void setNavigationMode(std::optional<NavigationMode> mode);

    private:
        Accessor& mAccessor;
        Accessor::Listener mListener{typeid(*this).name()};
        Grid::Accessor::Listener mGridListener{typeid(*this).name()};
        Orientation const mOrientation;
        std::function<juce::String(double)> const mValueToString;
        int const mMaximumStringWidth = 60;

        juce::Range<double> mInitialValueRange;
        juce::Range<double> mSelectedValueRange{0.0, 0.0};
        juce::Point<float> mPrevMousePos{0.0, 0.0};
        bool mMouseOverwritten{false};

        NavigationMode mNavigationMode{NavigationMode::zoom};
        std::optional<NavigationMode> mForcedNavigationMode;
    };
} // namespace Zoom

MISC_FILE_END
