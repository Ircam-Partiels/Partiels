#pragma once

#include "../Misc/AnlMisc.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    class AboutContent
    : public juce::Component
    {
    public:
        AboutContent();
        ~AboutContent() override = default;

        //! @brief Sets the maximum height of the content
        //! @details The description can be scrolled if it is higher than the maximum height.
        //! @param maximumHeight The maximum height of the content
        void setMaximumHeight(int maximumHeight);

        // juce::Component
        void resized() override;

    private:
        class Description
        : public juce::Component
        {
        public:
            Description();
            ~Description() override = default;

            // juce::Component
            void paint(juce::Graphics& g) override;
            void resized() override;

        private:
            juce::TextLayout createTextLayout(juce::Colour const& colour, int width) const;

            juce::String const mText;
            Misc::Icon mImage;
        };

        void updateSize();

        Description mDescription;
        juce::Viewport mViewport;
        int mMaximumHeight = std::numeric_limits<int>::max();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AboutContent)
    };

    class AboutPanel
    : public HideablePanelTyped<AboutContent>
    {
    public:
        AboutPanel();
        ~AboutPanel() override = default;

        // juce::Component
        void parentSizeChanged() override;
        void parentHierarchyChanged() override;
    };
} // namespace Application

ANALYSE_FILE_END
