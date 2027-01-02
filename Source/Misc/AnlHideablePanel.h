#pragma once

#include "AnlBase.h"

ANALYSE_FILE_BEGIN

class HideablePanel
: public juce::Component
{
public:
    static auto constexpr shadowRadius = 8;
    static auto constexpr headerHeight = 25;

    HideablePanel();
    ~HideablePanel() override = default;

    void setContent(juce::String const& title, juce::Component* content);

    //! @brief Asks the panel if it can be hidden.
    //! @details The default implementation accepts immediately. Override it to let the user resolve
    //! pending changes (apply, discard or cancel) before the panel is hidden.
    //! @param callback The function to call (possibly asynchronously) with true if the panel can be hidden or false otherwise.
    virtual void askToHide(std::function<void(bool)> callback);

    // juce::Component
    void resized() override;
    void childBoundsChanged(juce::Component* child) override;
    bool keyPressed(juce::KeyPress const& key) override;

protected:
    virtual bool escapeKeyPressed();
    void hide();

private:
    class Packager
    : public juce::Component
    {
    public:
        Packager(juce::String const& title, juce::Component& content);
        ~Packager() override = default;

        // juce::Component
        void paint(juce::Graphics& g) override;
        void resized() override;
        void colourChanged() override;
        void parentHierarchyChanged() override;

    protected:
        juce::Label mTitle;
        ColouredPanel mSeparator;
        juce::Component& mContent;
    };

    class Container
    : public juce::Component
    {
    public:
        Container(juce::String const& title, juce::Component& content);
        ~Container() override;

        // juce::Component
        void resized() override;
        void colourChanged() override;
        void parentHierarchyChanged() override;

    private:
        Packager mPackager;
        juce::Component& mContent;
        juce::DropShadowEffect mDropShadowEffect;
        Misc::ComponentListener mListener;
    };

    std::unique_ptr<juce::Component> mContainer;
};

template <class T>
class HideablePanelTyped
: public HideablePanel
{
public:
    HideablePanelTyped(juce::String const& title)
    {
        setContent(title, &mContent);
    }

    ~HideablePanelTyped() override
    {
        setContent("", nullptr);
    }

protected:
    T mContent;
};

class HideablePanelManager
: public juce::Component
{
public:
    static auto constexpr fadeTime = 250;
    HideablePanelManager();
    ~HideablePanelManager() override;

    void setContent(juce::Component* background, std::vector<std::reference_wrapper<HideablePanel>> panels);
    void show(HideablePanel& panel);
    void hide();

    //! @brief Shows a window, once the current panel is hidden if there is one
    //! @details The windows are hidden while a panel is displayed.
    //! @param window The window to show
    void showWindow(juce::Component& window);

    // juce::Component
    void resized() override;
    void mouseDown(juce::MouseEvent const& e) override;

private:
    void askToHide(std::vector<juce::Component::SafePointer<HideablePanel>> panels, std::function<void(bool)> callback);
    void performShow(HideablePanel& panel);
    void performHide();

    ComponentListener mComponentListener;
    juce::Component* mBackground = nullptr;
    std::vector<std::reference_wrapper<HideablePanel>> mHideablePanels;
    std::vector<juce::WeakReference<juce::Component>> mWindows;
    bool mIsAskingToHide = false;
    bool mIsShowingPanel = false;
};

ANALYSE_FILE_END
