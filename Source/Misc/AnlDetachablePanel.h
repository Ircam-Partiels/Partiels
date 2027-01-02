#pragma once

#include "AnlHideablePanel.h"

ANALYSE_FILE_BEGIN

//! @brief A panel with a header that can be displayed on the side of a container or in its own window
//! @details The header contains the title and the buttons to close the panel, to detach or attach it and to show its settings.
//! The panel only manages its state: the layout and the window are managed by the DetachablePanelContainer.
class DetachablePanel
: public juce::Component
{
public:
    // clang-format off
    //! @brief The state of the panel
    enum class State
    {
          closedAttached //!< The panel is hidden and is displayed in the container when it is shown
        , closedDetached //!< The panel is hidden and is displayed in its own window when it is shown
        , visibleAttached //!< The panel is visible in the container
        , visibleDetached //!< The panel is visible in its own window
    };
    // clang-format on

    //! @brief The resizable window that displays the panel when it is detached
    //! @details The window has no title bar: it is moved by dragging the header of the panel.
    class Window
    : public FloatingWindow
    , private juce::AsyncUpdater
    {
    public:
        static auto constexpr minimumWidth = 240;
        static auto constexpr minimumHeight = 320;

        //! @brief Creates the window (that is not added to the desktop)
        //! @param panel The panel to display (it must outlive the window)
        Window(DetachablePanel& panel);
        ~Window() override;

    private:
        // FloatingWindow
        void closeButtonPressed() override;
        void moved() override;
        void resized() override;

        // juce::AsyncUpdater
        void handleAsyncUpdate() override;

        DetachablePanel& mPanel;
        juce::ComponentBoundsConstrainer mBoundsConstrainer;
    };

    //! @brief Creates the panel
    //! @param name The name of the panel and of its window
    //! @param title The title displayed in the header
    //! @param content The component displayed under the header (it must outlive the panel)
    DetachablePanel(juce::String const& name, juce::String const& title, juce::Component& content);
    ~DetachablePanel() override = default;

    State getState() const;
    void setState(State state);

    //! @brief Shows the panel in the container or in its own window, depending on where it was displayed
    void show();
    void hide();
    void toggle();

    //! @brief Gets the position and the size of the window
    juce::String getWindowState() const;

    //! @brief Sets the position and the size used the next time the window is opened
    void setWindowState(juce::String const& state);

    // juce::Component
    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

    std::function<void(State)> onStateChanged = nullptr;
    std::function<void(juce::String const&)> onWindowStateChanged = nullptr;

    Icon closeButton;
    Icon detachButton;
    Icon settingsButton;

private:
    friend class DetachablePanelContainer;

    State mState{State::closedAttached};
    juce::String mWindowState;
    std::function<void()> mUpdateContainer = nullptr;

    juce::Label mTitleLabel;
    ColouredPanel mTopSeparator;
    ColouredPanel mLeftSeparator;
    juce::Component& mContent;
};

//! @brief Displays a content with detachable panels on its right side
//! @details The container animates the panels and manages the windows of the detached ones.
class DetachablePanelContainer
: public juce::Component
, private juce::AsyncUpdater
, private juce::ChangeListener
{
public:
    static auto constexpr panelWidth = 240;

    DetachablePanelContainer();
    ~DetachablePanelContainer() override;

    //! @brief Sets the content and the panels
    //! @param content The main component, or nullptr to remove it
    //! @param panels The panels from right to left (a panel slides under the previous ones)
    void setContent(juce::Component* content, std::vector<std::reference_wrapper<DetachablePanel>> panels);

    // juce::Component
    void resized() override;
    void parentHierarchyChanged() override;

    //! @brief Called when the window of a detached panel has been created, before it is displayed
    //! @details A new window is created each time a panel is detached.
    std::function<void(juce::Component&)> onWindowCreated = nullptr;

private:
    struct Item
    {
        std::reference_wrapper<DetachablePanel> panel;
        std::unique_ptr<DetachablePanel::Window> window;
    };

    // juce::AsyncUpdater
    void handleAsyncUpdate() override;

    // juce::ChangeListener
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    void updateLayout(bool animate);

    //! @brief Creates or deletes the windows of the panels depending on their states
    //! @details The window of a panel displayed in the container is only created once the panel has been hidden by the animation.
    void updateWindows();

    juce::Component* mContent = nullptr;
    std::vector<Item> mItems;
};

ANALYSE_FILE_END
