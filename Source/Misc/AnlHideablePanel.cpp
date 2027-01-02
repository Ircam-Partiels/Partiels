#include "AnlHideablePanel.h"

ANALYSE_FILE_BEGIN

HideablePanel::Packager::Packager(juce::String const& title, juce::Component& content)
: mTitle("Title", title)
, mContent(content)
{
    mTitle.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(mTitle);
    addAndMakeVisible(mSeparator);
    addAndMakeVisible(mContent);
}

void HideablePanel::Packager::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void HideablePanel::Packager::resized()
{
    auto bounds = getLocalBounds();
    mTitle.setBounds(bounds.removeFromTop(headerHeight - 1));
    mSeparator.setBounds(bounds.removeFromTop(1));
    mContent.setBounds(bounds);
}

void HideablePanel::Packager::colourChanged()
{
    setOpaque(findColour(juce::ResizableWindow::backgroundColourId).isOpaque());
}

void HideablePanel::Packager::parentHierarchyChanged()
{
    colourChanged();
}

HideablePanel::Container::Container(juce::String const& title, juce::Component& content)
: mPackager(title, content)
, mContent(content)
{
    mListener.onComponentResized = [this](juce::Component& component)
    {
        setSize(component.getWidth() + shadowRadius * 2, component.getHeight() + headerHeight + shadowRadius * 2);
    };
    mListener.attachTo(mContent);
    mListener.onComponentResized(mContent);
    setComponentEffect(&mDropShadowEffect);
    addAndMakeVisible(mPackager);
}

HideablePanel::Container::~Container()
{
    mListener.detachFrom(mContent);
}

void HideablePanel::Container::resized()
{
    mPackager.setBounds(getLocalBounds().reduced(8));
}

void HideablePanel::Container::colourChanged()
{
    mDropShadowEffect.setShadowProperties({juce::Colours::black.withAlpha(0.5f), shadowRadius, {0, 0}});
}

void HideablePanel::Container::parentHierarchyChanged()
{
    colourChanged();
}

HideablePanel::HideablePanel()
{
}

void HideablePanel::resized()
{
    if(mContainer != nullptr)
    {
        mContainer->setBounds(getLocalBounds());
    }
}

void HideablePanel::childBoundsChanged([[maybe_unused]] juce::Component* child)
{
    MiscWeakAssert(child == mContainer.get());
    if(mContainer != nullptr)
    {
        setSize(mContainer->getWidth(), mContainer->getHeight());
    }
}

void HideablePanel::askToHide(std::function<void(bool)> callback)
{
    if(callback != nullptr)
    {
        callback(true);
    }
}

void HideablePanel::hide()
{
    if(auto* parent = dynamic_cast<HideablePanelManager*>(getParentComponent()))
    {
        parent->hide();
    }
    else
    {
        juce::Component::SafePointer<HideablePanel> safePointer(this);
        askToHide([=](bool result)
                  {
                      if(result && safePointer != nullptr)
                      {
                          safePointer->setVisible(false);
                      }
                  });
    }
}

bool HideablePanel::escapeKeyPressed()
{
    hide();
    return true;
}

bool HideablePanel::keyPressed(juce::KeyPress const& key)
{
    if(key == juce::KeyPress::escapeKey && escapeKeyPressed())
    {
        return true;
    }
    return false;
}

void HideablePanel::setContent(juce::String const& title, juce::Component* content)
{
    if(content == nullptr)
    {
        mContainer.reset();
    }
    else
    {
        mContainer = std::make_unique<Container>(title, *content);
        addAndMakeVisible(mContainer.get());
        setSize(mContainer->getWidth(), mContainer->getHeight());
    }
}

HideablePanelManager::HideablePanelManager()
{
    mComponentListener.onComponentMoved = [this]([[maybe_unused]] juce::Component& component)
    {
        resized();
    };

    mComponentListener.onComponentResized = [this]([[maybe_unused]] juce::Component& component)
    {
        resized();
    };
}

HideablePanelManager::~HideablePanelManager()
{
    setContent(nullptr, {});
}

void HideablePanelManager::resized()
{
    auto bounds = getLocalBounds();
    if(mBackground != nullptr)
    {
        mBackground->setBounds(bounds);
    }
    for(auto& panel : mHideablePanels)
    {
        panel.get().setBounds(bounds.withSizeKeepingCentre(panel.get().getWidth(), panel.get().getHeight()));
    }
}

void HideablePanelManager::mouseDown(juce::MouseEvent const& e)
{
    auto const& animator = juce::Desktop::getInstance().getAnimator();
    auto it = std::find_if(mHideablePanels.cbegin(), mHideablePanels.cend(), [&](std::reference_wrapper<HideablePanel> const& panel)
                           {
                               return panel.get().isVisible() && !animator.isAnimating(&panel.get());
                           });
    if(it != mHideablePanels.cend() && e.eventComponent != &(it->get()))
    {
        hide();
    }
}

void HideablePanelManager::setContent(juce::Component* background, std::vector<std::reference_wrapper<HideablePanel>> panels)
{
    if(mBackground != nullptr)
    {
        mBackground->removeMouseListener(this);
    }
    for(auto& panel : mHideablePanels)
    {
        mComponentListener.detachFrom(panel.get());
    }
    mHideablePanels = std::move(panels);
    mBackground = background;
    if(mBackground != nullptr)
    {
        mBackground->addMouseListener(this, true);
    }
    addAndMakeVisible(mBackground, 0);
    for(auto& panel : mHideablePanels)
    {
        mComponentListener.attachTo(panel.get());
        addChildComponent(panel.get());
    }
    resized();
}

void HideablePanelManager::show(HideablePanel& panel)
{
    if(mIsAskingToHide || std::none_of(mHideablePanels.cbegin(), mHideablePanels.cend(), [&](auto const cpanel)
                                       {
                                           return std::addressof(cpanel.get()) == std::addressof(panel);
                                       }))
    {
        return;
    }
    std::vector<juce::Component::SafePointer<HideablePanel>> panels;
    for(auto& cpanel : mHideablePanels)
    {
        if(std::addressof(cpanel.get()) != std::addressof(panel) && cpanel.get().isVisible())
        {
            panels.emplace_back(std::addressof(cpanel.get()));
        }
    }
    juce::Component::SafePointer<HideablePanel> safePanel(std::addressof(panel));
    askToHide(std::move(panels), [=, this](bool result)
              {
                  if(result && safePanel != nullptr)
                  {
                      performShow(*safePanel.getComponent());
                  }
              });
}

void HideablePanelManager::showWindow(juce::Component& window)
{
    if(mIsShowingPanel)
    {
        mWindows.emplace_back(std::addressof(window));
    }
    else
    {
        window.setVisible(true);
    }
}

void HideablePanelManager::performShow(HideablePanel& panel)
{
    mIsShowingPanel = true;
    auto& desktop = juce::Desktop::getInstance();

    // The windows already hidden by another panel are preserved so they are all restored when the last panel is hidden
    auto const numWindows = desktop.getNumComponents();
    for(auto index = 0; index < numWindows; ++index)
    {
        auto* window = desktop.getComponent(index);
        if(window != nullptr && !window->isParentOf(mBackground) && window->isOnDesktop() && window->isVisible())
        {
            mWindows.emplace_back(window);
            window->setVisible(false);
        }
    }

    auto& animator = desktop.getAnimator();
    if(mBackground != nullptr)
    {
        animator.animateComponent(mBackground, mBackground->getBounds(), 0.25f, fadeTime, true, 1.0, 1.0);
    }
    auto delay = false;
    for(auto& cpanel : mHideablePanels)
    {
        if(std::addressof(cpanel.get()) != std::addressof(panel))
        {
            delay = delay || cpanel.get().isVisible();
            animator.fadeOut(std::addressof(cpanel.get()), fadeTime);
        }
    }
    if(delay)
    {
        juce::WeakReference<juce::Component> weakReference(std::addressof(panel));
        juce::Timer::callAfterDelay(100, [weakReference, &panel]()
                                    {
                                        if(weakReference.get() == nullptr)
                                        {
                                            return;
                                        }
                                        juce::Desktop::getInstance().getAnimator().fadeIn(std::addressof(panel), fadeTime);
                                        panel.toFront(true);
                                    });
    }
    else
    {
        juce::Desktop::getInstance().getAnimator().fadeIn(std::addressof(panel), fadeTime);
        panel.toFront(false);
    }
}

void HideablePanelManager::hide()
{
    if(mIsAskingToHide)
    {
        return;
    }
    std::vector<juce::Component::SafePointer<HideablePanel>> panels;
    for(auto& cpanel : mHideablePanels)
    {
        if(cpanel.get().isVisible())
        {
            panels.emplace_back(std::addressof(cpanel.get()));
        }
    }
    askToHide(std::move(panels), [this](bool result)
              {
                  if(result)
                  {
                      performHide();
                  }
              });
}

void HideablePanelManager::askToHide(std::vector<juce::Component::SafePointer<HideablePanel>> panels, std::function<void(bool)> callback)
{
    while(!panels.empty() && panels.back() == nullptr)
    {
        panels.pop_back();
    }
    if(panels.empty())
    {
        mIsAskingToHide = false;
        if(callback != nullptr)
        {
            callback(true);
        }
        return;
    }
    auto* panel = panels.back().getComponent();
    panels.pop_back();
    mIsAskingToHide = true;
    juce::WeakReference<juce::Component> weakReference(this);
    panel->askToHide([=, this](bool result)
                     {
                         if(weakReference.get() == nullptr)
                         {
                             return;
                         }
                         if(!result)
                         {
                             mIsAskingToHide = false;
                             if(callback != nullptr)
                             {
                                 callback(false);
                             }
                             return;
                         }
                         askToHide(panels, callback);
                     });
}

void HideablePanelManager::performHide()
{
    mIsShowingPanel = false;
    auto& animator = juce::Desktop::getInstance().getAnimator();
    if(mBackground != nullptr)
    {
        animator.animateComponent(mBackground, mBackground->getBounds(), 1.0f, fadeTime, true, 1.0, 1.0);
    }
    for(auto& cpanel : mHideablePanels)
    {
        animator.fadeOut(std::addressof(cpanel.get()), fadeTime);
    }
    for(auto& window : mWindows)
    {
        if(window.get() != nullptr)
        {
            window->setVisible(true);
        }
    }
    mWindows.clear();
}

class HideablePanelManagerTest
: public juce::UnitTest
{
public:
    HideablePanelManagerTest()
    : juce::UnitTest("HideablePanelManager", "Misc")
    {
    }

    ~HideablePanelManagerTest() override = default;

    void runTest() override
    {
        beginTest("Windows");
        juce::Component background;
        HideablePanel panel1;
        HideablePanel panel2;
        HideablePanelManager manager;
        manager.setContent(&background, {std::ref(panel1), std::ref(panel2)});

        juce::Component window1;
        manager.showWindow(window1);
        expect(window1.isVisible());

        // The window is only shown once the last panel is hidden
        juce::Component window2;
        manager.show(panel1);
        manager.showWindow(window2);
        expect(!window2.isVisible());
        manager.show(panel2);
        expect(!window2.isVisible());
        manager.hide();
        expect(window2.isVisible());

        juce::Desktop::getInstance().getAnimator().cancelAllAnimations(false);
        manager.setContent(nullptr, {});
    }
};

static HideablePanelManagerTest hideablePanelManagerTest;

ANALYSE_FILE_END
