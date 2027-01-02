#include "AnlDetachablePanel.h"
#include "AnlTestSnapshot.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

DetachablePanel::Window::Window(DetachablePanel& panel)
: FloatingWindow(panel.getName(), false, false)
, mPanel(panel)
{
    setTitleBarButtonsRequired(0, false);
    setTitleBarHeight(0);
    setResizable(true, false);
    // The panel keeps its size when it is added to the window to avoid resizing its content, which can be slow
    auto const border = getContentComponentBorder();
    setSize(panel.getWidth() + border.getLeftAndRight(), panel.getHeight() + border.getTopAndBottom());
    setContentNonOwned(&panel, false);
    mBoundsConstrainer.setSizeLimits(minimumWidth, minimumHeight, std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
    mBoundsConstrainer.setMinimumOnscreenAmounts(std::numeric_limits<int>::max(), 40, 40, 40);
    setConstrainer(&mBoundsConstrainer);
}

DetachablePanel::Window::~Window()
{
    handleUpdateNowIfNeeded();
}

void DetachablePanel::Window::closeButtonPressed()
{
    // The window is deleted by the container
    mPanel.hide();
}

void DetachablePanel::Window::moved()
{
    juce::DialogWindow::moved();
    triggerAsyncUpdate();
}

void DetachablePanel::Window::resized()
{
    juce::DialogWindow::resized();
    triggerAsyncUpdate();
}

void DetachablePanel::Window::handleAsyncUpdate()
{
    // The state is only updated by the window while it is displayed
    if(isShowing())
    {
        mPanel.setWindowState(getWindowStateAsString());
    }
}

DetachablePanel::DetachablePanel(juce::String const& name, juce::String const& title, juce::Component& content)
: juce::Component(name)
, closeButton(ScalableImage::fromSvg(AnlIconsData::Cancel_svg, AnlIconsData::Cancel_svgSize))
, detachButton(ScalableImage::fromSvg(AnlIconsData::Detach_svg, AnlIconsData::Detach_svgSize))
, settingsButton(ScalableImage::fromSvg(AnlIconsData::Settings_svg, AnlIconsData::Settings_svgSize))
, mTitleLabel("Title", title)
, mContent(content)
{
    closeButton.setPadding(3);
    closeButton.onClick = [this]()
    {
        hide();
    };
    // The images of the button are square and would look larger than the round ones of the other buttons with the same padding
    detachButton.setPadding(4);
    detachButton.onClick = [this]()
    {
        setState(mState == State::visibleDetached ? State::visibleAttached : State::visibleDetached);
    };
    settingsButton.setPadding(3);
    mTitleLabel.setJustificationType(juce::Justification::centred);
    // The clicks on the header are received by the window of the detached panel so it can be dragged
    mTitleLabel.setInterceptsMouseClicks(false, false);
    setInterceptsMouseClicks(false, true);
    addAndMakeVisible(mTitleLabel);
    addAndMakeVisible(closeButton);
    addAndMakeVisible(detachButton);
    addAndMakeVisible(settingsButton);
    addAndMakeVisible(mTopSeparator);
    addAndMakeVisible(mLeftSeparator);
    addAndMakeVisible(mContent);
    parentHierarchyChanged();
}

DetachablePanel::State DetachablePanel::getState() const
{
    return mState;
}

void DetachablePanel::setState(State state)
{
    if(mState == state)
    {
        return;
    }
    mState = state;
    if(mUpdateContainer != nullptr)
    {
        mUpdateContainer();
    }
    if(onStateChanged != nullptr)
    {
        onStateChanged(mState);
    }
}

void DetachablePanel::show()
{
    auto const isDetached = mState == State::closedDetached || mState == State::visibleDetached;
    setState(isDetached ? State::visibleDetached : State::visibleAttached);
}

void DetachablePanel::hide()
{
    auto const isDetached = mState == State::closedDetached || mState == State::visibleDetached;
    setState(isDetached ? State::closedDetached : State::closedAttached);
}

void DetachablePanel::toggle()
{
    if(mState == State::visibleAttached || mState == State::visibleDetached)
    {
        hide();
    }
    else
    {
        show();
    }
}

juce::String DetachablePanel::getWindowState() const
{
    return mWindowState;
}

void DetachablePanel::setWindowState(juce::String const& state)
{
    if(mWindowState == state)
    {
        return;
    }
    mWindowState = state;
    if(onWindowStateChanged != nullptr)
    {
        onWindowStateChanged(mWindowState);
    }
}

void DetachablePanel::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void DetachablePanel::resized()
{
    auto bounds = getLocalBounds();
    // The space of the separator is preserved when it is hidden to avoid resizing the content, which can be slow
    mLeftSeparator.setBounds(bounds.removeFromLeft(1));
    auto top = bounds.removeFromTop(24);
    closeButton.setBounds(top.removeFromLeft(24).reduced(1));
    detachButton.setBounds(top.removeFromLeft(24).reduced(1));
    settingsButton.setBounds(top.removeFromRight(24).reduced(1));
    // The title remains centred in the header
    mTitleLabel.setBounds(top.withTrimmedRight(24));
    mTopSeparator.setBounds(bounds.removeFromTop(1));
    mContent.setBounds(bounds);
}

void DetachablePanel::parentHierarchyChanged()
{
    // The header depends on where the panel is displayed, which can differ from the state during the animations
    if(dynamic_cast<Window*>(getParentComponent()) != nullptr)
    {
        detachButton.setImages(ScalableImage::fromSvg(AnlIconsData::Attach_svg, AnlIconsData::Attach_svgSize));
        detachButton.setTooltip(juce::translate("Attach the panel to the main window"));
        mLeftSeparator.setVisible(false);
    }
    else
    {
        detachButton.setImages(ScalableImage::fromSvg(AnlIconsData::Detach_svg, AnlIconsData::Detach_svgSize));
        detachButton.setTooltip(juce::translate("Detach the panel from the main window"));
        mLeftSeparator.setVisible(true);
    }
}

DetachablePanelContainer::DetachablePanelContainer()
{
    juce::Desktop::getInstance().getAnimator().addChangeListener(this);
}

DetachablePanelContainer::~DetachablePanelContainer()
{
    juce::Desktop::getInstance().getAnimator().removeChangeListener(this);
    setContent(nullptr, {});
}

void DetachablePanelContainer::setContent(juce::Component* content, std::vector<std::reference_wrapper<DetachablePanel>> panels)
{
    for(auto& item : mItems)
    {
        item.panel.get().mUpdateContainer = nullptr;
    }
    mItems.clear();
    removeAllChildren();

    mContent = content;
    if(mContent != nullptr)
    {
        addAndMakeVisible(mContent);
    }
    for(auto& panel : panels)
    {
        panel.get().mUpdateContainer = [this]()
        {
            updateWindows();
            if(isShowing())
            {
                updateLayout(true);
            }
            else
            {
                updateLayout(false);
                triggerAsyncUpdate();
            }
        };
        // Each panel is placed under the previous ones
        addAndMakeVisible(panel.get(), mContent != nullptr ? 1 : 0);
        mItems.push_back({panel, nullptr});
    }
    updateLayout(false);
    triggerAsyncUpdate();
}

void DetachablePanelContainer::resized()
{
    updateLayout(false);
}

void DetachablePanelContainer::parentHierarchyChanged()
{
    // The windows can only be opened once the container is on the desktop and entirely initialized
    triggerAsyncUpdate();
}

void DetachablePanelContainer::handleAsyncUpdate()
{
    updateWindows();
}

void DetachablePanelContainer::changeListenerCallback([[maybe_unused]] juce::ChangeBroadcaster* source)
{
    MiscWeakAssert(source == std::addressof(juce::Desktop::getInstance().getAnimator()));
    updateWindows();
}

void DetachablePanelContainer::updateLayout(bool animate)
{
    auto const setComponentBounds = [=](juce::Component& component, juce::Rectangle<int> const& bounds, bool useProxy)
    {
        auto& animator = juce::Desktop::getInstance().getAnimator();
        if(animate)
        {
            animator.animateComponent(&component, bounds, 1.0f, HideablePanelManager::fadeTime, useProxy, 1.0, 1.0);
        }
        else
        {
            animator.cancelAnimation(&component, false);
            component.setBounds(bounds);
        }
    };

    auto bounds = getLocalBounds();
    for(auto& item : mItems)
    {
        // The detached panels are managed by their windows
        if(item.window == nullptr)
        {
            auto const isVisible = item.panel.get().getState() == DetachablePanel::State::visibleAttached;
            auto const panelBounds = isVisible ? bounds.removeFromRight(panelWidth) : bounds.withX(getWidth());
            setComponentBounds(item.panel.get(), panelBounds.withWidth(panelWidth), true);
        }
    }
    if(mContent != nullptr)
    {
        setComponentBounds(*mContent, bounds, false);
    }
}

void DetachablePanelContainer::updateWindows()
{
    for(auto& item : mItems)
    {
        auto& panel = item.panel.get();
        auto const isDetached = panel.getState() == DetachablePanel::State::visibleDetached;
        if(!isDetached && item.window != nullptr)
        {
            item.window.reset();
            addAndMakeVisible(panel);
            for(auto it = mItems.rbegin(); it != mItems.rend(); ++it)
            {
                if(it->window == nullptr)
                {
                    it->panel.get().toFront(false);
                }
            }
            // The panel is placed on the right of the container, from where it is shown if it is attached
            panel.setBounds(getWidth(), 0, panelWidth, getHeight());
        }
        else if(isDetached && item.window == nullptr && getPeer() != nullptr && panel.getX() >= getWidth() && !juce::Desktop::getInstance().getAnimator().isAnimating(&panel))
        {
            auto const windowState = panel.getWindowState();
            auto const defaultBounds = panel.getScreenBounds().translated(-panelWidth - 30, 30);
            item.window = std::make_unique<DetachablePanel::Window>(panel);
            if(onWindowCreated != nullptr)
            {
                onWindowCreated(*item.window);
            }
            item.window->setAssociatedComponent(this);
            item.window->addToDesktop();
            if(!item.window->restoreWindowStateFromString(windowState))
            {
                item.window->restoreWindowStateFromString(defaultBounds.toString());
            }
            if(auto* panelManager = findParentComponentOfClass<HideablePanelManager>())
            {
                panelManager->showWindow(*item.window);
            }
            else
            {
                item.window->setVisible(true);
            }
        }
    }
}

class DetachablePanelTest
: public juce::UnitTest
{
public:
    DetachablePanelTest()
    : juce::UnitTest("DetachablePanel", "Misc")
    {
    }

    ~DetachablePanelTest() override = default;

    void runTest() override
    {
        using State = DetachablePanel::State;
        LookAndFeel lookAndFeel;
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        {
            juce::Component content;
            DetachablePanel panel("Panel", "Panel", content);

            beginTest("Attached");
            panel.setSize(240, 400);
            auto const attachedTooltip = panel.detachButton.getTooltip();
            expectEquals(content.getWidth(), 239);
            expectEquals(content.getHeight(), 375);
            expect(TestSnapshot::save(panel, "DetachablePanel Attached").wasOk());

            beginTest("Detached");
            {
                DetachablePanel::Window window(panel);
                expect(panel.detachButton.getTooltip() != attachedTooltip);
                expect(window.isResizable());
                expect(window.getContentComponent() == &panel);
                for(auto const& size : std::vector<juce::Point<int>>{{300, 400}, {600, 500}})
                {
                    window.setSize(size.x, size.y);
                    auto const border = window.getContentComponentBorder();
                    expectEquals(content.getWidth(), size.x - border.getLeftAndRight() - 1);
                    expectEquals(content.getHeight(), size.y - border.getTopAndBottom() - 25);
                    expect(TestSnapshot::save(window, "DetachablePanel Detached " + juce::String(size.x) + "x" + juce::String(size.y)).wasOk());
                }
                window.setBoundsConstrained({0, 0, 10, 10});
                expectEquals(window.getWidth(), DetachablePanel::Window::minimumWidth);
                expectEquals(window.getHeight(), DetachablePanel::Window::minimumHeight);
                // The header doesn't intercept the clicks so the window can be dragged
                expect(panel.getComponentAt(panel.getWidth() / 2, 12) == nullptr);
                expect(panel.getComponentAt(12, 12) == &panel.closeButton);
            }

            beginTest("Reattached");
            expect(panel.getParentComponent() == nullptr);
            expectEquals(panel.detachButton.getTooltip(), attachedTooltip);
        }

        beginTest("State");
        {
            juce::Component content;
            DetachablePanel panel("Panel", "Panel", content);
            std::vector<State> states;
            panel.onStateChanged = [&](State state)
            {
                states.push_back(state);
            };
            panel.hide();
            panel.show();
            panel.show();
            panel.detachButton.onClick();
            panel.closeButton.onClick();
            panel.toggle();
            panel.detachButton.onClick();
            panel.toggle();
            expect(states == std::vector<State>{State::visibleAttached, State::visibleDetached, State::closedDetached, State::visibleDetached, State::visibleAttached, State::closedAttached});
        }

        beginTest("Container");
        {
            auto constexpr panelWidth = DetachablePanelContainer::panelWidth;
            juce::Component content;
            juce::Component content1;
            juce::Component content2;
            DetachablePanel panel1("Panel 1", "Panel 1", content1);
            DetachablePanel panel2("Panel 2", "Panel 2", content2);
            DetachablePanelContainer container;
            container.setSize(1000, 600);
            container.setContent(&content, {std::ref(panel1), std::ref(panel2)});
            expect(content.getBounds() == juce::Rectangle<int>(0, 0, 1000, 600));
            expectEquals(panel1.getX(), 1000);
            expectEquals(panel2.getX(), 1000);
            // The second panel slides under the first one
            expect(container.getIndexOfChildComponent(&content) < container.getIndexOfChildComponent(&panel2));
            expect(container.getIndexOfChildComponent(&panel2) < container.getIndexOfChildComponent(&panel1));

            panel2.show();
            expect(panel2.getBounds() == juce::Rectangle<int>(1000 - panelWidth, 0, panelWidth, 600));
            expectEquals(content.getWidth(), 1000 - panelWidth);
            panel1.show();
            expect(panel1.getBounds() == juce::Rectangle<int>(1000 - panelWidth, 0, panelWidth, 600));
            expect(panel2.getBounds() == juce::Rectangle<int>(1000 - panelWidth * 2, 0, panelWidth, 600));
            expectEquals(content.getWidth(), 1000 - panelWidth * 2);
            // The window is not opened while the container is not on the desktop
            panel1.setState(State::visibleDetached);
            expect(panel1.getParentComponent() == &container);
            expectEquals(panel1.getX(), 1000);
            expectEquals(content.getWidth(), 1000 - panelWidth);
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }
};

static DetachablePanelTest detachablePanelTest;

ANALYSE_FILE_END
