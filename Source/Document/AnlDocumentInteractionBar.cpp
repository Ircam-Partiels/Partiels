#include "AnlDocumentInteractionBar.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Document::InteractionBar::CommandButton::CommandButton(std::optional<int> cmd, std::vector<std::vector<int>> commands)
: Icon(getToolImage(cmd.value_or(CommandIDs::frameModeSelect)))
, command(cmd)
, menuCommands(std::move(commands))
{
    setWantsKeyboardFocus(false);
    setClickingTogglesState(false);
    setPadding(5);
}

void Document::InteractionBar::CommandButton::paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    Icon::paintButton(g, shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);
    if(menuCommands.empty())
    {
        return;
    }
    // The triangle in the bottom right corner indicates that a popup menu allows to select the tool,
    // it is drawn in the extra width of the button so it does not overlap the image
    auto const bounds = getLocalBounds().toFloat().reduced(1.5f);
    auto constexpr size = 4.0f;
    juce::Path triangle;
    triangle.addTriangle(bounds.getRight(), bounds.getBottom() - size, bounds.getRight(), bounds.getBottom(), bounds.getRight() - size, bounds.getBottom());
    g.setColour(findColour(getToggleState() ? Icon::ColourIds::downColourId : Icon::ColourIds::normalColourId));
    g.fillPath(triangle);
}

Document::InteractionBar::ToolItem::ToolItem(ScalableImage image, bool isActive, juce::String const& tooltip, int width, int height)
: juce::PopupMenu::CustomComponent(false)
, mIcon(image)
, mWidth(width)
, mHeight(height)
{
    mIcon.setWantsKeyboardFocus(false);
    mIcon.setClickingTogglesState(false);
    mIcon.setPadding(5);
    mIcon.setToggleState(isActive, juce::NotificationType::dontSendNotification);
    mIcon.setTooltip(tooltip);
    mIcon.onClick = [this]()
    {
        triggerMenuItem();
    };
    addAndMakeVisible(mIcon);
}

void Document::InteractionBar::ToolItem::getIdealSize(int& idealWidth, int& idealHeight)
{
    // The extra height separates the icons of the items (the icon keeps the size of the button and is centred)
    idealWidth = mWidth;
    idealHeight = mHeight + 6;
}

void Document::InteractionBar::ToolItem::paint(juce::Graphics& g)
{
    // The icon highlights itself when the mouse is over it, the item is highlighted here when it is selected with the keyboard
    if(isItemHighlighted() && !mIcon.isMouseOver())
    {
        auto const bounds = mIcon.getBounds().toFloat();
        g.setColour(findColour(Icon::ColourIds::overBackgroundColourId));
        g.fillRoundedRectangle(bounds, std::min(bounds.getWidth(), bounds.getHeight()) * 0.2f);
    }
}

void Document::InteractionBar::ToolItem::resized()
{
    mIcon.setBounds(getLocalBounds().withSizeKeepingCentre(mWidth, mHeight));
}

Document::InteractionBar::InteractionBar(juce::ApplicationCommandManager& commandManager)
: mApplicationCommandManager(commandManager)
, mCompactButton(std::nullopt, [&]()
                 {
                     std::vector<std::vector<int>> groups;
                     for(auto const& [modeCommand, toolCommands] : getModes())
                     {
                         groups.push_back(toolCommands.empty() ? std::vector<int>{modeCommand} : toolCommands);
                     }
                     return groups;
                 }())
{
    for(auto const& [modeCommand, toolCommands] : getModes())
    {
        mModeButtons.push_back(std::make_unique<CommandButton>(modeCommand, toolCommands.empty() ? std::vector<std::vector<int>>{} : std::vector<std::vector<int>>{toolCommands}));
        for(auto const toolCommand : toolCommands.empty() ? std::vector<int>{modeCommand} : toolCommands)
        {
            mToolButtons.push_back(std::make_unique<CommandButton>(toolCommand, std::vector<std::vector<int>>{}));
        }
    }

    auto const setupButton = [this](CommandButton& button)
    {
        addChildComponent(button);
        button.onClick = [this, &button]()
        {
            if(button.command.has_value() && (!button.getModifierKeys().isPopupMenu() || button.menuCommands.empty()))
            {
                mApplicationCommandManager.invokeDirectly(button.command.value(), true);
                return;
            }
            juce::PopupMenu menu;
            for(auto const& group : button.menuCommands)
            {
                if(menu.getNumItems() > 0)
                {
                    menu.addSeparator();
                }
                for(auto const menuCommand : group)
                {
                    auto const* commandInfo = mApplicationCommandManager.getCommandForID(menuCommand);
                    auto const name = commandInfo != nullptr ? commandInfo->shortName : juce::String{};
                    auto const tooltip = name + ": " + Utils::getCommandDescriptionWithKey(mApplicationCommandManager, menuCommand);
                    auto const isActive = button.activeCommand == menuCommand;
                    juce::PopupMenu::Item item(name);
                    item.setID(menuCommand);
                    item.setTicked(isActive);
                    item.setCustomComponent(new ToolItem(getToolImage(menuCommand), isActive, tooltip, button.getWidth(), button.getHeight()));
                    menu.addItem(std::move(item));
                }
            }
            juce::Component::SafePointer<InteractionBar> safePointer(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(button), [=](int result)
                               {
                                   if(safePointer.getComponent() != nullptr && result != 0)
                                   {
                                       safePointer->mApplicationCommandManager.invokeDirectly(result, true);
                                   }
                               });
        };
    };
    for(auto const& button : mToolButtons)
    {
        setupButton(*button);
    }
    for(auto const& button : mModeButtons)
    {
        setupButton(*button);
    }
    setupButton(mCompactButton);

    mApplicationCommandManager.addListener(this);
    applicationCommandListChanged();
    setSize(getRequiredWidth(Layout::modes, 30), 30);
}

Document::InteractionBar::~InteractionBar()
{
    mApplicationCommandManager.removeListener(this);
}

std::vector<std::pair<int, std::vector<int>>> Document::InteractionBar::getModes()
{
    return {{CommandIDs::frameModeSelect, {}}, {CommandIDs::frameModeNavigate, {CommandIDs::frameToolMoveView, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolZoomToPoint}}, {CommandIDs::frameModeEdit, {CommandIDs::frameToolDraw, CommandIDs::frameToolResize, CommandIDs::frameToolInspect}}};
}

int Document::InteractionBar::getButtonWidth(int height)
{
    static auto constexpr menuIndicatorWidth = 6;
    return height + menuIndicatorWidth;
}

int Document::InteractionBar::getRequiredWidth(Layout layout, int height)
{
    auto const modes = getModes();
    auto const numModes = static_cast<int>(modes.size());
    switch(layout)
    {
        case Layout::tools:
        {
            // The buttons of the tools don't have popup menus, and the modes are separated
            auto const numButtons = std::accumulate(modes.cbegin(), modes.cend(), 0, [](int count, auto const& mode)
                                                    {
                                                        return count + std::max(static_cast<int>(mode.second.size()), 1);
                                                    });
            return numButtons * height + (numButtons - numModes) * buttonSpace + (numModes - 1) * separatorWidth;
        }
        case Layout::modes:
            return numModes * getButtonWidth(height) + (numModes - 1) * buttonSpace;
        case Layout::compact:
            return getButtonWidth(height);
    }
    return 0;
}

void Document::InteractionBar::resized()
{
    // The largest layout that fits in the width is used
    auto bounds = getLocalBounds();
    auto const height = bounds.getHeight();
    auto const layout = [&]()
    {
        for(auto const candidate : {Layout::tools, Layout::modes})
        {
            if(bounds.getWidth() >= getRequiredWidth(candidate, height))
            {
                return candidate;
            }
        }
        return Layout::compact;
    }();

    mSeparators.clear();
    for(auto const& button : mToolButtons)
    {
        button->setVisible(layout == Layout::tools);
    }
    for(auto const& button : mModeButtons)
    {
        button->setVisible(layout == Layout::modes);
    }
    mCompactButton.setVisible(layout == Layout::compact);
    switch(layout)
    {
        case Layout::tools:
        {
            auto buttonIt = mToolButtons.begin();
            for(auto const& [modeCommand, toolCommands] : getModes())
            {
                if(buttonIt != mToolButtons.begin())
                {
                    mSeparators.push_back(bounds.getX() + buttonSpace);
                    bounds.removeFromLeft(separatorWidth);
                }
                for(auto index = 0_z; index < std::max(toolCommands.size(), 1_z) && buttonIt != mToolButtons.end(); ++index, ++buttonIt)
                {
                    if(index > 0_z)
                    {
                        bounds.removeFromLeft(buttonSpace);
                    }
                    (*buttonIt)->setBounds(bounds.removeFromLeft(height));
                }
            }
        }
        break;
        case Layout::modes:
        {
            auto const buttonWidth = getButtonWidth(height);
            for(auto const& button : mModeButtons)
            {
                button->setBounds(bounds.removeFromLeft(buttonWidth));
                bounds.removeFromLeft(buttonSpace);
            }
        }
        break;
        case Layout::compact:
            mCompactButton.setBounds(bounds.removeFromLeft(getButtonWidth(height)));
            break;
    }
    repaint();
}

void Document::InteractionBar::paint(juce::Graphics& g)
{
    // The separators between the modes of the tools layout are vertical lines shorter than the buttons
    g.setColour(findColour(Icon::ColourIds::normalColourId).withMultipliedAlpha(0.5f));
    for(auto const x : mSeparators)
    {
        g.fillRect(juce::Rectangle<int>(x, 0, 1, getHeight()).reduced(0, getHeight() / 5));
    }
}

ScalableImage Document::InteractionBar::getToolImage(int command)
{
    switch(command)
    {
        case CommandIDs::frameToolMoveView:
            return ScalableImage::fromSvg(AnlIconsData::ToolMoveView_svg, AnlIconsData::ToolMoveView_svgSize);
        case CommandIDs::frameToolZoomToSelection:
            return ScalableImage::fromSvg(AnlIconsData::ToolZoomToSelection_svg, AnlIconsData::ToolZoomToSelection_svgSize);
        case CommandIDs::frameToolZoomToPoint:
            return ScalableImage::fromSvg(AnlIconsData::ToolZoomToPoint_svg, AnlIconsData::ToolZoomToPoint_svgSize);
        case CommandIDs::frameToolResize:
            return ScalableImage::fromSvg(AnlIconsData::ToolResize_svg, AnlIconsData::ToolResize_svgSize);
        case CommandIDs::frameToolInspect:
            return ScalableImage::fromSvg(AnlIconsData::ToolInspect_svg, AnlIconsData::ToolInspect_svgSize);
        case CommandIDs::frameToolDraw:
        case CommandIDs::frameModeEdit:
            return ScalableImage::fromSvg(AnlIconsData::Edit_svg, AnlIconsData::Edit_svgSize);
        default:
            return ScalableImage::fromSvg(AnlIconsData::ModeSelect_svg, AnlIconsData::ModeSelect_svgSize);
    }
}

void Document::InteractionBar::applicationCommandInvoked([[maybe_unused]] juce::ApplicationCommandTarget::InvocationInfo const& info)
{
    // The command manager notifies the listeners before performing the commands, so the states of the buttons
    // are updated when the command status changes after the invocation (see applicationCommandListChanged())
}

void Document::InteractionBar::applicationCommandListChanged()
{
    auto const isTicked = [this](int command)
    {
        return Utils::isCommandTicked(mApplicationCommandManager, command);
    };
    auto const getShortName = [this](int command)
    {
        auto const* commandInfo = mApplicationCommandManager.getCommandForID(command);
        return commandInfo != nullptr ? commandInfo->shortName : juce::String{};
    };
    auto const getTooltip = [&](int command)
    {
        return getShortName(command) + ": " + Utils::getCommandDescriptionWithKey(mApplicationCommandManager, command);
    };
    auto const setActiveCommand = [&](CommandButton& button, int command)
    {
        if(std::exchange(button.activeCommand, command) != command)
        {
            button.setImages(getToolImage(command));
        }
    };

    // The active tool of a mode is the last tool selected of the mode (the select mode has no tool)
    auto modeButtonIt = mModeButtons.begin();
    auto toolButtonIt = mToolButtons.begin();
    for(auto const& [modeCommand, toolCommands] : getModes())
    {
        auto const isModeActive = isTicked(modeCommand);
        auto const toolIt = std::find_if(toolCommands.cbegin(), toolCommands.cend(), isTicked);
        auto const activeTool = toolCommands.empty() ? modeCommand : (toolIt != toolCommands.cend() ? *toolIt : toolCommands.front());

        if(modeButtonIt != mModeButtons.end())
        {
            auto& button = **modeButtonIt++;
            button.setToggleState(isModeActive, juce::NotificationType::dontSendNotification);
            setActiveCommand(button, activeTool);
            auto tooltip = getTooltip(modeCommand);
            if(!toolCommands.empty())
            {
                tooltip << "\n"
                        << juce::translate("TLNAME (right-click to select the tool)").replace("TLNAME", getShortName(activeTool));
            }
            button.setTooltip(tooltip);
        }

        for(auto const toolCommand : toolCommands.empty() ? std::vector<int>{modeCommand} : toolCommands)
        {
            if(toolButtonIt != mToolButtons.end())
            {
                auto& button = **toolButtonIt++;
                button.setToggleState(isModeActive && toolCommand == activeTool, juce::NotificationType::dontSendNotification);
                button.setTooltip(getTooltip(toolCommand));
            }
        }

        if(isModeActive)
        {
            // The compact button displays the active tool of the active mode
            mCompactButton.setToggleState(true, juce::NotificationType::dontSendNotification);
            setActiveCommand(mCompactButton, activeTool);
            mCompactButton.setTooltip(getTooltip(activeTool) + "\n" + juce::translate("Click to select another tool"));
        }
    }
}

class InteractionBarTest
: public juce::UnitTest
{
public:
    InteractionBarTest()
    : juce::UnitTest("InteractionBar", "Document")
    {
    }

    ~InteractionBarTest() override = default;

    void runTest() override
    {
        using CommandIDs = ApplicationCommandIDs;
        LookAndFeel lookAndFeel;
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        {
            CommandTarget target;
            juce::ApplicationCommandManager commandManager;
            commandManager.registerAllCommandsForTarget(std::addressof(target));
            commandManager.setFirstCommandTarget(std::addressof(target));

            // The buttons update their states asynchronously when the command status changes,
            // so the toolbar is created after performing the commands
            auto const checkState = [&](juce::String const& stateName, std::vector<int> const& commands, int expectedMode, int expectedNavigationTool, int expectedEditionTool)
            {
                beginTest(stateName);
                for(auto const commandId : commands)
                {
                    expect(commandManager.invokeDirectly(commandId, false));
                }
                using Layout = Document::InteractionBar::Layout;
                auto const height = 30;
                auto const expectedTool = expectedMode == CommandIDs::frameModeNavigate ? expectedNavigationTool : (expectedMode == CommandIDs::frameModeEdit ? expectedEditionTool : CommandIDs::frameModeSelect);
                Document::InteractionBar bar(commandManager);
                for(auto const layout : {Layout::tools, Layout::modes, Layout::compact})
                {
                    auto const layoutName = juce::String(std::string(magic_enum::enum_name(layout)));
                    bar.setSize(Document::InteractionBar::getRequiredWidth(layout, height), height);
                    auto const buttons = getVisibleButtons(bar);
                    auto const expectedCommands = layout == Layout::tools ? std::vector<int>{CommandIDs::frameModeSelect, CommandIDs::frameToolMoveView, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolDraw, CommandIDs::frameToolResize, CommandIDs::frameToolInspect} : (layout == Layout::modes ? std::vector<int>{CommandIDs::frameModeSelect, CommandIDs::frameModeNavigate, CommandIDs::frameModeEdit} : std::vector<int>{expectedTool});
                    expectEquals(static_cast<int>(buttons.size()), static_cast<int>(expectedCommands.size()), layoutName);
                    auto lastRight = 0;
                    for(auto index = 0_z; index < buttons.size() && index < expectedCommands.size(); ++index)
                    {
                        auto const& button = *buttons[index];
                        // The tools layout highlights the active tool of the active mode, the modes layout the active mode
                        auto const isActive = layout == Layout::compact || expectedCommands[index] == (layout == Layout::tools ? expectedTool : expectedMode);
                        expect(button.getToggleState() == isActive, layoutName + ": toggle state of command " + juce::String(expectedCommands[index]));
                        // The buttons are ordered from left to right and fit in the toolbar
                        expect(button.getX() >= lastRight);
                        expect(button.getRight() <= bar.getWidth());
                        expectEquals(button.getHeight(), height);
                        lastRight = button.getRight();
                    }
                    if(layout == Layout::modes && buttons.size() == 3_z)
                    {
                        // The tooltips of the modes with tools display the name of the active tool
                        expect(buttons[1_z]->getTooltip().contains(juce::String(expectedNavigationTool)));
                        expect(buttons[2_z]->getTooltip().contains(juce::String(expectedEditionTool)));
                    }
                    if(layout == Layout::compact && buttons.size() == 1_z)
                    {
                        // The tooltip of the compact button displays the name of the active tool
                        expect(buttons[0_z]->getTooltip().startsWith(juce::String(expectedTool) + ":"));
                    }
                    expect(TestSnapshot::save(bar, "InteractionBar " + stateName + " " + layoutName).wasOk());
                }

                // The largest layout that fits in the width is used
                bar.setSize(Document::InteractionBar::getRequiredWidth(Layout::tools, height) - 1, height);
                expectEquals(static_cast<int>(getVisibleButtons(bar).size()), 3);
                bar.setSize(Document::InteractionBar::getRequiredWidth(Layout::modes, height) - 1, height);
                expectEquals(static_cast<int>(getVisibleButtons(bar).size()), 1);
            };

            checkState("Select", {}, CommandIDs::frameModeSelect, CommandIDs::frameToolMoveView, CommandIDs::frameToolDraw);
            checkState("Navigate", {CommandIDs::frameModeNavigate}, CommandIDs::frameModeNavigate, CommandIDs::frameToolMoveView, CommandIDs::frameToolDraw);
            checkState("Navigate Zoom To Point", {CommandIDs::frameToolZoomToPoint}, CommandIDs::frameModeNavigate, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolDraw);
            checkState("Edit Resize", {CommandIDs::frameToolResize}, CommandIDs::frameModeEdit, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolResize);
            // The modes restore the last tools selected
            checkState("Navigate Restored", {CommandIDs::frameModeSelect, CommandIDs::frameModeNavigate}, CommandIDs::frameModeNavigate, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolResize);
            checkState("Edit Inspect", {CommandIDs::frameToolInspect}, CommandIDs::frameModeEdit, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolInspect);
            checkState("Edit Draw", {CommandIDs::frameToolDraw}, CommandIDs::frameModeEdit, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolDraw);
            checkState("Navigate Zoom To Selection", {CommandIDs::frameToolZoomToSelection}, CommandIDs::frameModeNavigate, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolDraw);
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

private:
    //! @brief Gets the commands in the order of the buttons of the toolbar
    static std::vector<int> getCommandIds()
    {
        using CommandIDs = ApplicationCommandIDs;
        return {CommandIDs::frameModeSelect, CommandIDs::frameModeNavigate, CommandIDs::frameModeEdit, CommandIDs::frameToolMoveView, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolZoomToPoint, CommandIDs::frameToolDraw, CommandIDs::frameToolResize, CommandIDs::frameToolInspect};
    }

    //! @brief A command target that reproduces the modes and the tools of the document
    class CommandTarget
    : public juce::ApplicationCommandTarget
    {
    public:
        CommandTarget() = default;
        ~CommandTarget() override = default;

        // juce::ApplicationCommandTarget
        juce::ApplicationCommandTarget* getNextCommandTarget() override
        {
            return nullptr;
        }

        void getAllCommands(juce::Array<juce::CommandID>& commands) override
        {
            for(auto const commandId : getCommandIds())
            {
                commands.add(commandId);
            }
        }

        void getCommandInfo(juce::CommandID const commandID, juce::ApplicationCommandInfo& result) override
        {
            using CommandIDs = ApplicationCommandIDs;
            result.setInfo(juce::String(commandID), "", "Edit", 0);
            switch(commandID)
            {
                case CommandIDs::frameModeNavigate:
                case CommandIDs::frameModeSelect:
                case CommandIDs::frameModeEdit:
                    result.setTicked(mMode == commandID);
                    break;
                case CommandIDs::frameToolMoveView:
                case CommandIDs::frameToolZoomToSelection:
                case CommandIDs::frameToolZoomToPoint:
                    result.setTicked(mNavigationTool == commandID);
                    break;
                case CommandIDs::frameToolDraw:
                case CommandIDs::frameToolResize:
                case CommandIDs::frameToolInspect:
                    result.setTicked(mEditionTool == commandID);
                    break;
                default:
                    break;
            }
        }

        bool perform(juce::ApplicationCommandTarget::InvocationInfo const& info) override
        {
            using CommandIDs = ApplicationCommandIDs;
            switch(info.commandID)
            {
                case CommandIDs::frameModeNavigate:
                case CommandIDs::frameModeSelect:
                case CommandIDs::frameModeEdit:
                    mMode = info.commandID;
                    return true;
                case CommandIDs::frameToolMoveView:
                case CommandIDs::frameToolZoomToSelection:
                case CommandIDs::frameToolZoomToPoint:
                    mNavigationTool = info.commandID;
                    mMode = CommandIDs::frameModeNavigate;
                    return true;
                case CommandIDs::frameToolDraw:
                case CommandIDs::frameToolResize:
                case CommandIDs::frameToolInspect:
                    mEditionTool = info.commandID;
                    mMode = CommandIDs::frameModeEdit;
                    return true;
                default:
                    return false;
            }
        }

    private:
        int mMode{ApplicationCommandIDs::frameModeSelect};
        int mNavigationTool{ApplicationCommandIDs::frameToolMoveView};
        int mEditionTool{ApplicationCommandIDs::frameToolDraw};
    };

    static std::vector<juce::Button*> getVisibleButtons(juce::Component& component)
    {
        std::vector<juce::Button*> buttons;
        for(auto* child : component.getChildren())
        {
            if(auto* button = dynamic_cast<juce::Button*>(child); button != nullptr && button->isVisible())
            {
                buttons.push_back(button);
            }
        }
        return buttons;
    }
};

static InteractionBarTest interactionBarTest;

ANALYSE_FILE_END
