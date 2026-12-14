#pragma once

#include "AnlDocumentDirector.h"

ANALYSE_FILE_BEGIN

namespace Document
{
    //! @brief A toolbar that selects the interaction mode of the mouse on the analyses and the tool of the mode
    //! @details The select, navigate and edit modes are displayed as mutually exclusive buttons. The buttons of the
    //! navigate and edit modes display the icon of the active tool of the mode (move view, zoom to selection or zoom to point
    //! for the navigate mode, draw, resize or value for the edit mode), and a right click on them displays a popup menu with
    //! the icons of the tools to select the tool. The buttons trigger the commands of the modes and the tools, and reflect their states.
    class InteractionBar
    : public juce::Component
    , private juce::ApplicationCommandManagerListener
    {
    public:
        InteractionBar(juce::ApplicationCommandManager& commandManager);
        ~InteractionBar() override;

        //! @brief Gets the width required to display the buttons of the modes
        //! @param height The height of the toolbar
        //! @return The width in pixels
        static int getRequiredWidth(int height);

        // juce::Component
        void resized() override;

    private:
        // juce::ApplicationCommandManagerListener
        void applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info) override;
        void applicationCommandListChanged() override;

        //! @brief A button of a mode that displays a small triangle when the mode has tools to select with a popup menu
        class ModeButton
        : public Icon
        {
        public:
            ModeButton(ScalableImage image, int modeCommand, std::vector<int> toolCommands);
            ~ModeButton() override = default;

            int const modeCommand;
            std::vector<int> const toolCommands;
            std::optional<int> activeToolCommand;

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
        static ScalableImage getToolImage(int command);
        static int getButtonWidth(int height);
        static auto constexpr buttonSpace = 4;

        juce::ApplicationCommandManager& mApplicationCommandManager;
        ModeButton mSelectButton;
        ModeButton mNavigateButton;
        ModeButton mEditButton;
    };
} // namespace Document

ANALYSE_FILE_END
