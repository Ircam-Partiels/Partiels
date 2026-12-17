#include "AnlApplicationMainMenuModel.h"
#include "AnlApplicationCommandTarget.h"
#include "AnlApplicationFileManager.h"
#include "AnlApplicationInstance.h"

ANALYSE_FILE_BEGIN

Application::MainMenuModel::MainMenuModel([[maybe_unused]] juce::DocumentWindow& window)
#ifndef JUCE_MAC
: mWindow(window)
#endif
{
    setApplicationCommandManagerToWatch(std::addressof(Instance::get().getApplicationCommandManager()));
#ifdef JUCE_MAC
    updateAppleMenuItems();
#else
    mWindow.setMenuBar(this);
#endif
}

Application::MainMenuModel::~MainMenuModel()
{
#ifdef JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(nullptr, nullptr);
#else
    mWindow.setMenuBar(nullptr);
#endif
}

juce::StringArray Application::MainMenuModel::getMenuBarNames()
{
    return {juce::translate("File"), juce::translate("Edit"), juce::translate("Frame"), juce::translate("Transport"), juce::translate("View"), juce::translate("Help")};
}

juce::PopupMenu Application::MainMenuModel::getMenuForIndex(int topLevelMenuIndex, juce::String const& menuName)
{
    juce::ignoreUnused(topLevelMenuIndex);

    using CommandIDs = CommandTarget::CommandIDs;
    auto& commandManager = Instance::get().getApplicationCommandManager();
    juce::PopupMenu menu;
    if(menuName == juce::translate("File"))
    {
        menu.addCommandItem(&commandManager, CommandIDs::documentNew);
        menu.addCommandItem(&commandManager, CommandIDs::documentOpen);

        juce::PopupMenu recentFilesMenu;
        auto const& recentFiles = Instance::get().getApplicationAccessor().getAttr<AttrType::recentlyOpenedFilesList>();
        for(auto const& recentFile : recentFiles)
        {
            auto const fileName = recentFile.getFileNameWithoutExtension();
            auto const hasDuplicate = std::count_if(recentFiles.cbegin(), recentFiles.cend(), [&](auto const file)
                                                    {
                                                        return fileName == file.getFileNameWithoutExtension();
                                                    }) > 1l;
            auto const isActive = Instance::get().getDocumentFileBased().getFile() != recentFile;
            auto const name = fileName + (hasDuplicate ? " (" + recentFile.getParentDirectory().getFileName() + ")" : "");
            recentFilesMenu.addItem(name, isActive, !isActive, [=]()
                                    {
                                        FileManager::openDocumentFile(recentFile);
                                    });
        }

        menu.addSubMenu(juce::translate("Open Recent"), recentFilesMenu);
        menu.addCommandItem(&commandManager, CommandIDs::documentSave);
        menu.addCommandItem(&commandManager, CommandIDs::documentDuplicate);
        menu.addCommandItem(&commandManager, CommandIDs::documentConsolidate);
        menu.addCommandItem(&commandManager, CommandIDs::documentExport);
        menu.addCommandItem(&commandManager, CommandIDs::documentImport);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::documentBatch);
    }
    else if(menuName == juce::translate("Edit"))
    {
        menu.addCommandItem(&commandManager, CommandIDs::editUndo);
        menu.addCommandItem(&commandManager, CommandIDs::editRedo);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::editRemoveItem);
        menu.addCommandItem(&commandManager, CommandIDs::editNewTrack);
        menu.addCommandItem(&commandManager, CommandIDs::editNewGroup);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::viewShowNeuralyzerPanel);
    }
    else if(menuName == juce::translate("Frame"))
    {
        menu.addCommandItem(&commandManager, CommandIDs::frameSelectAll);
        menu.addCommandItem(&commandManager, CommandIDs::frameDelete);
        menu.addCommandItem(&commandManager, CommandIDs::frameCopy);
        menu.addCommandItem(&commandManager, CommandIDs::frameCut);
        menu.addCommandItem(&commandManager, CommandIDs::framePaste);
        menu.addCommandItem(&commandManager, CommandIDs::frameDuplicate);
        menu.addCommandItem(&commandManager, CommandIDs::frameInsert);
        menu.addCommandItem(&commandManager, CommandIDs::frameBreak);
        menu.addCommandItem(&commandManager, CommandIDs::frameResetDurationToZero);
        menu.addCommandItem(&commandManager, CommandIDs::frameResetDurationToFull);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::frameExport);
        menu.addCommandItem(&commandManager, CommandIDs::frameExportTo);
        menu.addCommandItem(&commandManager, CommandIDs::frameOverwriteOriginal);
        menu.addCommandItem(&commandManager, CommandIDs::frameSystemCopy);
        menu.addSeparator();
        // The submenu displays the select mode and all the tools of the navigate and edit modes (selecting a tool selects its mode)
        juce::PopupMenu interactionMenu;
        interactionMenu.addCommandItem(&commandManager, CommandIDs::frameModeSelect);
        for(auto const& [modeCommand, toolCommands] : {std::make_pair(CommandIDs::frameModeNavigate, std::vector<int>{CommandIDs::frameToolMoveView, CommandIDs::frameToolZoomToSelection, CommandIDs::frameToolZoomToPoint}), std::make_pair(CommandIDs::frameModeEdit, std::vector<int>{CommandIDs::frameToolDraw, CommandIDs::frameToolResize, CommandIDs::frameToolInspect})})
        {
            interactionMenu.addSeparator();
            // The commands of the tools are ticked when they are the last tools selected of their modes,
            // so only the tool of the active mode is ticked
            auto const isModeTicked = Utils::isCommandTicked(commandManager, modeCommand);
            for(auto const toolCommand : toolCommands)
            {
                if(auto const* toolInfo = commandManager.getCommandForID(toolCommand))
                {
                    juce::PopupMenu::Item item(toolInfo->shortName);
                    item.setID(toolCommand);
                    item.setTicked(isModeTicked && Utils::isCommandTicked(commandManager, toolCommand));
                    // The command manager displays the keyboard shortcut of the command
                    item.commandManager = &commandManager;
                    interactionMenu.addItem(std::move(item));
                }
            }
        }
        menu.addSubMenu(juce::translate("Interaction Mode"), interactionMenu);
    }
    else if(menuName == juce::translate("Transport"))
    {
        menu.addCommandItem(&commandManager, CommandIDs::transportTogglePlayback);
        menu.addCommandItem(&commandManager, CommandIDs::transportStartPlayback);
        menu.addCommandItem(&commandManager, CommandIDs::transportPausePlayback);
        menu.addCommandItem(&commandManager, CommandIDs::transportStopPlayback);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::transportToggleLooping);
        menu.addCommandItem(&commandManager, CommandIDs::transportToggleStopAtLoopEnd);
        menu.addCommandItem(&commandManager, CommandIDs::transportToggleMagnetism);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::transportRewindPlayHead);
        menu.addCommandItem(&commandManager, CommandIDs::transportMovePlayHeadBackward);
        menu.addCommandItem(&commandManager, CommandIDs::transportMovePlayHeadForward);
    }
    else if(menuName == juce::translate("View"))
    {
        juce::PopupMenu scaleMenu;
        auto const currentScale = Instance::get().getApplicationAccessor().getAttr<AttrType::desktopGlobalScaleFactor>();
        for(auto i = 0; i <= 4; ++i)
        {
            auto const scale = 1.0f + static_cast<float>(i) / 4.0f;
            auto const difference = std::abs(currentScale - scale);
            scaleMenu.addItem(juce::String(static_cast<int>(std::round(scale * 100.0f))) + "%", difference >= 0.01f, difference < 0.01f, [=]()
                              {
                                  Instance::get().getApplicationAccessor().setAttr<AttrType::desktopGlobalScaleFactor>(scale, NotificationType::synchronous);
                              });
        }
        menu.addSubMenu(juce::translate("Scale"), scaleMenu);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::viewTimeZoomIn);
        menu.addCommandItem(&commandManager, CommandIDs::viewTimeZoomOut);
        menu.addCommandItem(&commandManager, CommandIDs::viewTimeZoomReset);
        menu.addCommandItem(&commandManager, CommandIDs::viewVerticalZoomIn);
        menu.addCommandItem(&commandManager, CommandIDs::viewVerticalZoomOut);
        menu.addCommandItem(&commandManager, CommandIDs::viewVerticalZoomReset);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::viewTimeZoomAnchorOnPlayhead);
        menu.addCommandItem(&commandManager, CommandIDs::viewInfoBubble);
        menu.addCommandItem(&commandManager, CommandIDs::viewTooltipBubble);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::viewShowItemProperties);
    }
    else if(menuName == juce::translate("Help"))
    {
#ifndef JUCE_MAC
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenAbout);
#endif
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenProjectPage);
#ifndef JUCE_MAC
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenAudioSettings);
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenOscSettings);
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenPluginSettings);
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenGlobalSettings);
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenGraphicPreset);
        menu.addCommandItem(&commandManager, CommandIDs::helpOpenKeyMappings);
#endif
        menu.addSeparator();
        menu.addCommandItem(&commandManager, CommandIDs::helpCheckForUpdate);
    }
    else
    {
        MiscStrongAssert(false && "menu name is invalid");
    }
    return menu;
}

void Application::MainMenuModel::menuItemSelected(int menuItemID, int topLevelMenuIndex)
{
    juce::ignoreUnused(menuItemID, topLevelMenuIndex);
}

#ifdef JUCE_MAC
void Application::MainMenuModel::updateAppleMenuItems()
{
    juce::PopupMenu extraAppleMenuItems;
    using CommandIDs = CommandTarget::CommandIDs;
    auto& commandManager = Instance::get().getApplicationCommandManager();
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenAbout);
    extraAppleMenuItems.addSeparator();
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenAudioSettings);
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenOscSettings);
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenPluginSettings);
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenGlobalSettings);
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenGraphicPreset);
    extraAppleMenuItems.addCommandItem(&commandManager, CommandIDs::helpOpenKeyMappings);
    // This is a hack to update the main menu when the translation changes
    juce::MenuBarModel::setMacMainMenu(nullptr, nullptr);
    juce::MenuBarModel::setMacMainMenu(this, &extraAppleMenuItems);
}
#endif

juce::File Application::MainMenuModel::getEmbeddedTranslationsDirectory()
{
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::currentExecutableFile).getParentDirectory().getSiblingFile("Resources").getChildFile("Translations");
#else
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::hostApplicationPath).getSiblingFile("Translations");
#endif
}

juce::File Application::MainMenuModel::getUserTranslationsDirectory()
{
    return Properties::getFile("").getSiblingFile("Partiels").getChildFile("Translations");
}

juce::File Application::MainMenuModel::getSystemDefaultTranslationFile()
{
    auto const userLanguage = juce::SystemStats::getUserLanguage();
    auto translations = getEmbeddedTranslationsDirectory().findChildFiles(juce::File::TypesOfFileToFind::findFiles, false, "*.txt", juce::File::FollowSymlinks::no);
    getUserTranslationsDirectory().findChildFiles(translations, juce::File::TypesOfFileToFind::findFiles, false, "*.txt", juce::File::FollowSymlinks::no);
    for(auto const& file : translations)
    {
        if(juce::LocalisedStrings(file, false).getCountryCodes().contains(userLanguage))
        {
            return file;
        }
    }
    return juce::File();
}

ANALYSE_FILE_END
