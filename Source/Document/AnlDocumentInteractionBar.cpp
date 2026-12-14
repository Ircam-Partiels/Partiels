#include "AnlDocumentInteractionBar.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Document::InteractionBar::ModeButton::ModeButton(ScalableImage image, int command, std::vector<int> tools)
: Icon(image)
, modeCommand(command)
, toolCommands(std::move(tools))
{
    setWantsKeyboardFocus(false);
    setClickingTogglesState(false);
    setPadding(5);
}

void Document::InteractionBar::ModeButton::paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    Icon::paintButton(g, shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);
    if(toolCommands.empty())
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
, mSelectButton(ScalableImage::fromSvg(AnlIconsData::ModeSelect_svg, AnlIconsData::ModeSelect_svgSize), CommandIDs::frameModeSelect, {})
, mNavigateButton(ScalableImage::fromSvg(AnlIconsData::ToolMoveView_svg, AnlIconsData::ToolMoveView_svgSize), CommandIDs::frameModeNavigate, {CommandIDs::frameToolMoveView, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolZoomToPoint})
, mEditButton(ScalableImage::fromSvg(AnlIconsData::Edit_svg, AnlIconsData::Edit_svgSize), CommandIDs::frameModeEdit, {CommandIDs::frameToolDraw, CommandIDs::frameToolResize, CommandIDs::frameToolInspect})
{
    for(auto& button : {std::ref(mSelectButton), std::ref(mNavigateButton), std::ref(mEditButton)})
    {
        addAndMakeVisible(button);
        button.get().onClick = [this, button]()
        {
            if(button.get().getModifierKeys().isPopupMenu() && !button.get().toolCommands.empty())
            {
                juce::PopupMenu menu;
                for(auto const toolCommand : button.get().toolCommands)
                {
                    auto const* commandInfo = mApplicationCommandManager.getCommandForID(toolCommand);
                    auto const name = commandInfo != nullptr ? commandInfo->shortName : juce::String{};
                    auto const tooltip = name + ": " + Utils::getCommandDescriptionWithKey(mApplicationCommandManager, toolCommand);
                    auto const isActive = Utils::isCommandTicked(mApplicationCommandManager, toolCommand);
                    juce::PopupMenu::Item item(name);
                    item.setID(toolCommand);
                    item.setTicked(isActive);
                    item.setCustomComponent(new ToolItem(getToolImage(toolCommand), isActive, tooltip, button.get().getWidth(), button.get().getHeight()));
                    menu.addItem(std::move(item));
                }
                juce::Component::SafePointer<InteractionBar> safePointer(this);
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(button.get()), [=](int result)
                                   {
                                       if(safePointer.getComponent() != nullptr && result != 0)
                                       {
                                           safePointer->mApplicationCommandManager.invokeDirectly(result, true);
                                       }
                                   });
            }
            else
            {
                mApplicationCommandManager.invokeDirectly(button.get().modeCommand, true);
            }
        };
    }

    mApplicationCommandManager.addListener(this);
    applicationCommandListChanged();
    setSize(getRequiredWidth(30), 30);
}

Document::InteractionBar::~InteractionBar()
{
    mApplicationCommandManager.removeListener(this);
}

int Document::InteractionBar::getButtonWidth(int height)
{
    static auto constexpr menuIndicatorWidth = 6;
    return height + menuIndicatorWidth;
}

int Document::InteractionBar::getRequiredWidth(int height)
{
    static auto constexpr numModes = 3;
    return numModes * getButtonWidth(height) + (numModes - 1) * buttonSpace;
}

void Document::InteractionBar::resized()
{
    auto bounds = getLocalBounds();
    auto const buttonWidth = getButtonWidth(bounds.getHeight());
    for(auto& button : {std::ref(mSelectButton), std::ref(mNavigateButton), std::ref(mEditButton)})
    {
        button.get().setBounds(bounds.removeFromLeft(buttonWidth));
        bounds.removeFromLeft(buttonSpace);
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
    auto const getShortName = [this](int command)
    {
        auto const* commandInfo = mApplicationCommandManager.getCommandForID(command);
        return commandInfo != nullptr ? commandInfo->shortName : juce::String{};
    };

    for(auto& button : {std::ref(mSelectButton), std::ref(mNavigateButton), std::ref(mEditButton)})
    {
        auto const isTicked = Utils::isCommandTicked(mApplicationCommandManager, button.get().modeCommand);
        auto const description = Utils::getCommandDescriptionWithKey(mApplicationCommandManager, button.get().modeCommand);
        button.get().setToggleState(isTicked, juce::NotificationType::dontSendNotification);
        auto tooltip = getShortName(button.get().modeCommand) + ": " + description;
        if(!button.get().toolCommands.empty())
        {
            // The button displays the icon of the active tool of the mode
            auto const it = std::find_if(button.get().toolCommands.cbegin(), button.get().toolCommands.cend(), [this](int toolCommand)
                                         {
                                             return Utils::isCommandTicked(mApplicationCommandManager, toolCommand);
                                         });
            auto const toolCommand = it != button.get().toolCommands.cend() ? *it : button.get().toolCommands.front();
            if(std::exchange(button.get().activeToolCommand, toolCommand) != toolCommand)
            {
                button.get().setImages(getToolImage(toolCommand));
            }
            tooltip << "\n"
                    << juce::translate("TLNAME (right-click to select the tool)").replace("TLNAME", getShortName(toolCommand));
        }
        button.get().setTooltip(tooltip);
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
            auto const checkState = [&](juce::String const& name, std::vector<int> const& commands, int expectedMode, int expectedNavigationTool, int expectedEditionTool)
            {
                beginTest(name);
                for(auto const commandId : commands)
                {
                    expect(commandManager.invokeDirectly(commandId, false));
                }
                Document::InteractionBar bar(commandManager);
                auto const height = 30;
                bar.setSize(Document::InteractionBar::getRequiredWidth(height), height);
                auto const buttons = getButtons(bar);
                auto const modes = std::vector<int>{CommandIDs::frameModeSelect, CommandIDs::frameModeNavigate, CommandIDs::frameModeEdit};
                expectEquals(static_cast<int>(buttons.size()), static_cast<int>(modes.size()));
                auto lastRight = 0;
                for(auto index = 0_z; index < buttons.size() && index < modes.size(); ++index)
                {
                    auto const& button = *buttons[index];
                    expect(button.isVisible());
                    expect(button.getToggleState() == (modes[index] == expectedMode), "Toggle state of mode " + juce::String(modes[index]));
                    // The buttons are ordered from left to right and fit in the toolbar
                    expect(button.getX() >= lastRight);
                    expect(button.getRight() <= bar.getWidth());
                    expectEquals(button.getHeight(), height);
                    expect(button.getWidth() > height);
                    lastRight = button.getRight();
                }
                if(buttons.size() == modes.size())
                {
                    // The tooltips of the modes with tools display the name of the active tool
                    expect(buttons[1_z]->getTooltip().contains(juce::String(expectedNavigationTool)));
                    expect(buttons[2_z]->getTooltip().contains(juce::String(expectedEditionTool)));
                }
                expect(TestSnapshot::save(bar, "InteractionBar " + name).wasOk());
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

    static std::vector<juce::Button*> getButtons(juce::Component& component)
    {
        std::vector<juce::Button*> buttons;
        for(auto* child : component.getChildren())
        {
            if(auto* button = dynamic_cast<juce::Button*>(child))
            {
                buttons.push_back(button);
            }
        }
        return buttons;
    }
};

static InteractionBarTest interactionBarTest;

ANALYSE_FILE_END
