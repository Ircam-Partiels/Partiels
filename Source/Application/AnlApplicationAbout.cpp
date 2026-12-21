#include "AnlApplicationAbout.h"
#include "AnlApplicationInstance.h"
#include "AnlApplicationLookAndFeel.h"
#include <AnlResourceData.h>

ANALYSE_FILE_BEGIN

namespace
{
    auto constexpr defaultWidth = 640;
    auto constexpr textMargin = 4;
    auto constexpr imageWidth = 220;
    auto constexpr imageMargin = 10;
    auto const imageHeight = static_cast<int>(std::round(170.58 * static_cast<double>(imageWidth) / 779.21));
} // namespace

Application::AboutContent::Description::Description()
: mText(juce::String::fromUTF8(AnlResourceData::About_txt))
, mImage(ScalableImage::fromSvg(AnlResourceData::CPLOGOIRCAMnoir_svg, AnlResourceData::CPLOGOIRCAMnoir_svgSize))
{
    mImage.onClick = []()
    {
        juce::URL("https://www.ircam.fr/").launchInDefaultBrowser();
    };
    addAndMakeVisible(mImage);
    auto const textHeight = static_cast<int>(std::ceil(createTextLayout(juce::Colours::black, defaultWidth).getHeight()));
    setSize(defaultWidth, textHeight + textMargin * 2 + imageHeight + imageMargin * 2);
}

juce::TextLayout Application::AboutContent::Description::createTextLayout(juce::Colour const& colour, int width) const
{
    juce::AttributedString text;
    text.setWordWrap(juce::AttributedString::WordWrap::byWord);
    text.setJustification(juce::Justification::topLeft);
    text.append(mText, juce::Font(juce::FontOptions()), colour);
    juce::TextLayout layout;
    layout.createLayout(text, static_cast<float>(std::max(width - textMargin * 2, 1)));
    return layout;
}

void Application::AboutContent::Description::paint(juce::Graphics& g)
{
    auto const layout = createTextLayout(findColour(juce::Label::ColourIds::textColourId, true), getWidth());
    layout.draw(g, getLocalBounds().withBottom(mImage.getY() - imageMargin).reduced(textMargin).toFloat());
}

void Application::AboutContent::Description::resized()
{
    mImage.setBounds(getLocalBounds().removeFromBottom(imageHeight + imageMargin * 2).withSizeKeepingCentre(imageWidth, imageHeight));
}

Application::AboutContent::AboutContent()
{
    mViewport.setViewedComponent(std::addressof(mDescription), false);
    mViewport.setScrollBarsShown(true, false, true, false);
    addAndMakeVisible(mViewport);
    updateSize();
}

void Application::AboutContent::setMaximumHeight(int maximumHeight)
{
    mMaximumHeight = std::max(maximumHeight, 0);
    updateSize();
}

void Application::AboutContent::updateSize()
{
    auto const descriptionHeight = mDescription.getHeight();
    auto const scrollBarWidth = descriptionHeight > mMaximumHeight ? mViewport.getScrollBarThickness() : 0;
    setSize(mDescription.getWidth() + scrollBarWidth, std::min(descriptionHeight, mMaximumHeight));
}

void Application::AboutContent::resized()
{
    mViewport.setBounds(getLocalBounds());
}

Application::AboutPanel::AboutPanel()
: HideablePanelTyped<AboutContent>(juce::translate("About APPNAME vAPPVER (BUILD_ID)").replace("APPNAME", Instance::get().getApplicationName()).replace("APPVER", Instance::get().getApplicationVersion()).replace("BUILD_ID", PARTIELS_BUILD_ID))
{
}

void Application::AboutPanel::parentSizeChanged()
{
    if(auto const* parent = getParentComponent())
    {
        mContent.setMaximumHeight(parent->getHeight() - headerHeight - shadowRadius * 2);
    }
}

void Application::AboutPanel::parentHierarchyChanged()
{
    parentSizeChanged();
}

class AboutTest
: public juce::UnitTest
{
public:
    AboutTest()
    : juce::UnitTest("About", "Application")
    {
    }

    ~AboutTest() override = default;

    void runTest() override
    {
        Application::LookAndFeel lookAndFeel;
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        {
            juce::Component background;
            Application::AboutPanel panel;
            HideablePanelManager manager;
            manager.setContent(&background, {std::ref<HideablePanel>(panel)});
            panel.setVisible(true);

            beginTest("Description");
            auto* viewport = TestSnapshot::findViewport(panel);
            expect(viewport != nullptr);
            auto* description = viewport != nullptr ? viewport->getViewedComponent() : nullptr;
            expect(description != nullptr);
            if(description != nullptr)
            {
                expectEquals(description->getWidth(), 640);
                for(auto const& size : std::vector<juce::Point<int>>{{900, 800}, {700, 360}, {500, 260}})
                {
                    auto const sizeName = juce::String(size.x) + "x" + juce::String(size.y);
                    beginTest(sizeName);
                    manager.setSize(size.x, size.y);
                    auto const isConstrained = description->getHeight() + HideablePanel::headerHeight + HideablePanel::shadowRadius * 2 > size.y;
                    expect(panel.getY() >= 0 && panel.getBottom() <= size.y);
                    expect(viewport->getVerticalScrollBar().isVisible() == isConstrained);
                    expect(!viewport->getHorizontalScrollBar().isVisible());
                    expectEquals(viewport->getMaximumVisibleWidth(), description->getWidth());
                    viewport->setViewPosition(0, 0);
                    expect(TestSnapshot::save(manager, "About " + sizeName + " Begin").wasOk());
                    viewport->setViewPosition(0, description->getHeight());
                    expect(TestSnapshot::save(manager, "About " + sizeName + " End").wasOk());
                }
            }
            manager.setContent(nullptr, {});
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }
};

static AboutTest aboutTest;

ANALYSE_FILE_END
