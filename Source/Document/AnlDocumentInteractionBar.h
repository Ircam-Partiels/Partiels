#pragma once

#include "AnlDocumentDirector.h"

ANALYSE_FILE_BEGIN

namespace Document
{
    //! @brief A toolbar that selects the interaction mode of the mouse on the analyses and the tool of the mode
    //! @details The toolbar chooses its layout according to its width (see getRequiredWidth()):
    //! - tools: a button for the select mode and for each tool of the navigate and edit modes, with a separator between the modes.
    //! - modes: a mutually exclusive button for each mode. The buttons of the navigate and edit modes display the icon of the
    //! active tool of the mode (move view, zoom to selection or zoom to point for the navigate mode, draw, resize or inspect for
    //! the edit mode), and a right click on them displays a popup menu with the icons of the tools to select the tool.
    //! - compact: a single button that displays the icon of the active tool, and a click on it displays a popup menu with the icons
    //! of the select mode and of all the tools.
    //! The buttons trigger the commands of the modes and the tools, and reflect their states.
    class InteractionBar
    : public juce::Component
    , private juce::ApplicationCommandManagerListener
    {
    public:
        // clang-format off
        //! @brief The layouts of the toolbar from the largest to the smallest
        enum class Layout
        {
              tools   //!< A button for the select mode and for each tool
            , modes   //!< A button for each mode with a popup menu of the tools
            , compact //!< A button for the active tool with a popup menu of the select mode and all the tools
        };
        // clang-format on

        InteractionBar(juce::ApplicationCommandManager& commandManager);
        ~InteractionBar() override;

        //! @brief Gets the width required to display the buttons of a layout
        //! @param layout The layout of the toolbar
        //! @param height The height of the toolbar
        //! @return The width in pixels
        static int getRequiredWidth(Layout layout, int height);

        // juce::Component
        void resized() override;
        void paint(juce::Graphics& g) override;

    private:
        // juce::ApplicationCommandManagerListener
        void applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info) override;
        void applicationCommandListChanged() override;

        //! @brief A button that triggers a command or displays a popup menu with the icons of commands
        //! @details A small triangle indicates that the button displays a popup menu.
        class CommandButton
        : public Icon
        {
        public:
            //! @param command The command triggered by a left click (if none, the left click displays the popup menu)
            //! @param menuCommands The groups of commands of the popup menu, separated in the menu (displayed with a right click)
            CommandButton(std::optional<int> command, std::vector<std::vector<int>> menuCommands);
            ~CommandButton() override = default;

            std::optional<int> const command;
            std::vector<std::vector<int>> const menuCommands;
            //! @brief The command whose icon is displayed and that is ticked in the popup menu
            std::optional<int> activeCommand;

            // juce::Button
            void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
        };

        //! @brief An item of the popup menu of the tools that displays the icon of a tool with its name and its description as tooltip
        class ToolItem
        : public juce::PopupMenu::CustomComponent
        {
        public:
            ToolItem(ScalableImage image, bool isActive, juce::String const& tooltip, int width, int height);
            ~ToolItem() override = default;

            // juce::PopupMenu::CustomComponent
            void getIdealSize(int& idealWidth, int& idealHeight) override;

            // juce::Component
            void paint(juce::Graphics& g) override;
            void resized() override;

        private:
            Icon mIcon;
            int const mWidth;
            int const mHeight;
        };

        using CommandIDs = ApplicationCommandIDs;
        //! @brief Gets the commands of the modes with the commands of their tools (the select mode has no tool)
        static std::vector<std::pair<int, std::vector<int>>> getModes();
        static ScalableImage getToolImage(int command);
        static int getButtonWidth(int height);
        static auto constexpr buttonSpace = 4;
        static auto constexpr separatorWidth = buttonSpace * 2 + 1;

        juce::ApplicationCommandManager& mApplicationCommandManager;
        std::vector<std::unique_ptr<CommandButton>> mToolButtons;
        std::vector<std::unique_ptr<CommandButton>> mModeButtons;
        CommandButton mCompactButton;
        std::vector<int> mSeparators;
    };
} // namespace Document

ANALYSE_FILE_END
