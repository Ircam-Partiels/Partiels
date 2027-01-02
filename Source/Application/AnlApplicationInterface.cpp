#include "AnlApplicationInterface.h"
#include "AnlApplicationInstance.h"
#include "AnlApplicationTools.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Application::Interface::ReaderLayoutPanel::ReaderLayoutPanel()
: mReaderLayoutContent(Instance::get().getDocumentDirector())
{
    setContent(juce::translate("Audio Files Layout"), std::addressof(mReaderLayoutContent));
}

Application::Interface::ReaderLayoutPanel::~ReaderLayoutPanel()
{
    setContent("", nullptr);
}

void Application::Interface::ReaderLayoutPanel::askToHide(std::function<void(bool)> callback)
{
    mReaderLayoutContent.askToClose(std::move(callback));
}

Application::Interface::PluginSearchPathPanel::PluginSearchPathPanel()
: mPluginSearchPath(Instance::get().getPluginListAccessor())
{
    setContent("Plugin Settings", std::addressof(mPluginSearchPath));
}

Application::Interface::PluginSearchPathPanel::~PluginSearchPathPanel()
{
    setContent("", nullptr);
}

void Application::Interface::PluginSearchPathPanel::askToHide(std::function<void(bool)> callback)
{
    mPluginSearchPath.askToClose(std::move(callback));
}

Application::Interface::RightBorder::RightBorder()
: pluginListButton(ScalableImage::fromSvg(AnlIconsData::Plugin_svg, AnlIconsData::Plugin_svgSize))
, neuralyzerButton(ScalableImage::fromSvg(AnlIconsData::Neuralyzer_svg, AnlIconsData::Neuralyzer_svgSize))
{
    pluginListButton.setToggleable(true);
    pluginListButton.setPadding(3);
    pluginListButton.onClick = []()
    {
        if(auto* window = Instance::get().getWindow())
        {
            window->getInterface().togglePluginListTablePanel();
        }
    };

    neuralyzerButton.setToggleable(true);
    neuralyzerButton.setPadding(3);
    neuralyzerButton.onClick = []()
    {
        if(auto* window = Instance::get().getWindow())
        {
            window->getInterface().toggleNeuralyzerPanel();
        }
    };
    addAndMakeVisible(pluginListButton);
    addAndMakeVisible(neuralyzerButton);

    Instance::get().getApplicationCommandManager().addListener(this);
    applicationCommandListChanged();
}

Application::Interface::RightBorder::~RightBorder()
{
    Instance::get().getApplicationCommandManager().removeListener(this);
}

void Application::Interface::RightBorder::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void Application::Interface::RightBorder::resized()
{
    auto bounds = getLocalBounds();
    pluginListButton.setBounds(bounds.removeFromTop(bounds.getWidth()).reduced(1));
    neuralyzerButton.setBounds(bounds.removeFromTop(bounds.getWidth()).reduced(1));
}

void Application::Interface::RightBorder::applicationCommandInvoked([[maybe_unused]] juce::ApplicationCommandTarget::InvocationInfo const& info)
{
}

void Application::Interface::RightBorder::applicationCommandListChanged()
{
    auto& commandManager = Instance::get().getApplicationCommandManager();
    pluginListButton.setTooltip(Utils::getCommandDescriptionWithKey(commandManager, ApplicationCommandIDs::editNewTrack));
    neuralyzerButton.setTooltip(Utils::getCommandDescriptionWithKey(commandManager, ApplicationCommandIDs::viewShowNeuralyzerPanel));
}

Application::Interface::DocumentContainer::DocumentContainer()
: mDocumentSection(Instance::get().getDocumentDirector(), Instance::get().getApplicationCommandManager(), Instance::get().getTrackPresetListAccessor())
, mPluginListTable(Instance::get().getPluginListAccessor(), Instance::get().getPluginListScanner(), Instance::get().getApplicationCommandManager())
, mPluginListTablePanel(juce::translate("Plugins"), juce::String::fromUTF8("\xf0\x9f\x94\x8c ") + juce::translate("Plugins"), mPluginListTable) // 🔌
, mNeuralyzerChat(Instance::get().getNeuralyzerAgent())
, mNeuralyzerChatPanel(juce::translate("Agent (Beta)"), juce::String::fromUTF8("\xf0\x9f\xa4\x96 ") + juce::translate("Agent (Beta)"), mNeuralyzerChat) // 🤖
{
    mPluginListTablePanel.onStateChanged = [](DetachablePanel::State state)
    {
        Instance::get().getApplicationAccessor().setAttr<AttrType::pluginListPanelState>(state, NotificationType::synchronous);
    };
    mPluginListTablePanel.onWindowStateChanged = [](juce::String const& state)
    {
        Instance::get().getApplicationAccessor().setAttr<AttrType::pluginListWindowState>(state, NotificationType::synchronous);
    };
    mPluginListTablePanel.settingsButton.onClick = []()
    {
        if(auto* window = Instance::get().getWindow())
        {
            window->getInterface().showPluginSearchPathPanel();
        }
    };
    mNeuralyzerChatPanel.onStateChanged = [](DetachablePanel::State state)
    {
        Instance::get().getApplicationAccessor().setAttr<AttrType::neuralyzerPanelState>(state, NotificationType::synchronous);
    };
    mNeuralyzerChatPanel.onWindowStateChanged = [](juce::String const& state)
    {
        Instance::get().getApplicationAccessor().setAttr<AttrType::neuralyzerWindowState>(state, NotificationType::synchronous);
    };
    mNeuralyzerChatPanel.settingsButton.onClick = []()
    {
        if(auto* window = Instance::get().getWindow())
        {
            window->getInterface().showNeuralyzerSettingsPanel();
        }
    };

    auto const resetPluginListTable = [this]()
    {
        mPluginListTable.setMultipleSelectionEnabled(true);
        mPluginListTable.onAddPlugins = [this](std::vector<Plugin::Key> keys)
        {
            auto const groupIdentifier = Tools::getNewTrackGroup();
            Tools::addPluginTracks(groupIdentifier, keys, &mPluginListTable);
        };
    };
    resetPluginListTable();

    mCreditsLabel.setText(juce::translate("Partiels by DEVNAME at COMPANYNAME").replace("DEVNAME", "Pierre Guillot").replace("COMPANYNAME", "IRCAM - Centre Pompidou - IMR department"), juce::NotificationType::dontSendNotification);
    mCreditsLabel.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::FontStyleFlags::italic)));
    mCreditsLabel.setJustificationType(juce::Justification::centredRight);
    mCreditsLabel.setBorderSize({});
    mCreditsLabel.setInterceptsMouseClicks(false, false);

    mPanelContainer.onWindowCreated = [](juce::Component& window)
    {
        // The shortcuts of the application remain available while the window of a detached panel is focused
        window.addKeyListener(Instance::get().getApplicationCommandManager().getKeyMappings());
    };
    mPanelContainer.setContent(&mDocumentSection, {std::ref(mNeuralyzerChatPanel), std::ref(mPluginListTablePanel)});
    addAndMakeVisible(mPanelContainer);
    addChildComponent(mLoaderDecorator);
    addAndMakeVisible(mRightBorder);
    addAndMakeVisible(mRightSeparator);
    addAndMakeVisible(mToolTipSeparator);
    addAndMakeVisible(mToolTipDisplay);
    addAndMakeVisible(mCreditsLabel);

    // The loader remains centred over the document while the panels are shown or hidden
    mComponentListener.onComponentResized = [this](juce::Component& component)
    {
        auto bounds = getLocalArea(&component, component.getLocalBounds());
        Document::Section::getMainSectionBorderSize().subtractFrom(bounds);
        bounds.reduce(4, 4);
        mLoaderDecorator.setBounds(bounds.withSizeKeepingCentre(std::min(800, bounds.getWidth()), std::min(600, bounds.getHeight())));
    };
    mComponentListener.attachTo(mDocumentSection);

    auto const showHideLoader = [this]()
    {
        auto const& documentAccessor = Instance::get().getDocumentAccessor();
        auto const noAudioFiles = documentAccessor.getAttr<Document::AttrType::reader>().empty();
        auto const noTrackNorGroup = documentAccessor.getNumAcsrs<Document::AcsrType::tracks>() == 0_z && documentAccessor.getNumAcsrs<Document::AcsrType::groups>() == 0_z;
        mLoaderDecorator.setVisible(noAudioFiles || noTrackNorGroup);
        mDocumentSection.setEnabled(!mLoaderDecorator.isVisible());
    };

    mDocumentListener.onAttrChanged = [=]([[maybe_unused]] Document::Accessor const& acsr, Document::AttrType attribute)
    {
        switch(attribute)
        {
            case Document::AttrType::reader:
            {
                showHideLoader();
            }
            break;
            case Document::AttrType::layout:
            case Document::AttrType::viewport:
            case Document::AttrType::path:
            case Document::AttrType::grid:
            case Document::AttrType::autoresize:
            case Document::AttrType::samplerate:
            case Document::AttrType::channels:
            case Document::AttrType::editMode:
            case Document::AttrType::interactionMode:
            case Document::AttrType::navigationTool:
            case Document::AttrType::editionTool:
            case Document::AttrType::description:
            case Document::AttrType::mutedChannels:
            case Document::AttrType::soloedChannels:
                break;
        }
    };

    mDocumentListener.onAccessorErased = mDocumentListener.onAccessorInserted = [=]([[maybe_unused]] Document::Accessor const& acsr, [[maybe_unused]] Document::AcsrType type, [[maybe_unused]] size_t index)
    {
        showHideLoader();
    };

    mApplicationListener.onAttrChanged = [=, this]([[maybe_unused]] Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::pluginListPanelState:
            {
                auto const state = acsr.getAttr<AttrType::pluginListPanelState>();
                auto const isVisible = state == DetachablePanel::State::visibleAttached || state == DetachablePanel::State::visibleDetached;
                mRightBorder.pluginListButton.setToggleState(isVisible, juce::NotificationType::dontSendNotification);
                // A track can use the table to replace its plugin (see Track::Director::askToReloadPlugin()) until the panel is hidden
                if(!isVisible)
                {
                    resetPluginListTable();
                }
                mPluginListTablePanel.setState(state);
            }
            break;
            case AttrType::pluginListWindowState:
            {
                mPluginListTablePanel.setWindowState(acsr.getAttr<AttrType::pluginListWindowState>());
            }
            break;
            case AttrType::neuralyzerPanelState:
            {
                auto const state = acsr.getAttr<AttrType::neuralyzerPanelState>();
                auto const isVisible = state == DetachablePanel::State::visibleAttached || state == DetachablePanel::State::visibleDetached;
                mRightBorder.neuralyzerButton.setToggleState(isVisible, juce::NotificationType::dontSendNotification);
                mNeuralyzerChatPanel.setState(state);
            }
            break;
            case AttrType::neuralyzerWindowState:
            {
                mNeuralyzerChatPanel.setWindowState(acsr.getAttr<AttrType::neuralyzerWindowState>());
            }
            break;
            case AttrType::desktopGlobalScaleFactor:
            case AttrType::windowState:
            case AttrType::recentlyOpenedFilesList:
            case AttrType::currentDocumentFile:
            case AttrType::defaultTemplateFile:
            case AttrType::quickExportDirectory:
            case AttrType::currentTranslationFile:
            case AttrType::colourMode:
            case AttrType::showInfoBubble:
            case AttrType::exportOptions:
            case AttrType::adaptationToSampleRate:
            case AttrType::silentFileManagement:
            case AttrType::routingMatrix:
            case AttrType::autoUpdate:
            case AttrType::lastVersion:
            case AttrType::includePreReleases:
            case AttrType::timeZoomAnchorOnPlayhead:
            case AttrType::globalGraphicPreset:
            case AttrType::ignoreTimeSelectionDuringQuickExport:
            case AttrType::preserveFullDurationWhenEditing:
            case AttrType::showTooltipBubble:
            case AttrType::pitchNotation:
            case AttrType::playbackToggleMode:
                break;
        }
    };

    Instance::get().getDocumentAccessor().addListener(mDocumentListener, NotificationType::synchronous);
    Instance::get().getApplicationAccessor().addListener(mApplicationListener, NotificationType::synchronous);
}

Application::Interface::DocumentContainer::~DocumentContainer()
{
    Instance::get().getApplicationAccessor().removeListener(mApplicationListener);
    Instance::get().getDocumentAccessor().removeListener(mDocumentListener);
}

void Application::Interface::DocumentContainer::resized()
{
    auto bounds = getLocalBounds();
    auto bottomBounds = bounds.removeFromBottom(22).withTrimmedRight(12);
    mCreditsLabel.setBounds(bottomBounds.removeFromRight(juce::GlyphArrangement::getStringWidthInt(mCreditsLabel.getFont(), mCreditsLabel.getText()) + 2));
    mToolTipDisplay.setBounds(bottomBounds);
    mToolTipSeparator.setBounds(bounds.removeFromBottom(1));
    mRightBorder.setBounds(bounds.removeFromRight(rightBorderWidth));
    mRightSeparator.setBounds(bounds.removeFromRight(rightSeparatorWidth));
    mPanelContainer.setBounds(bounds);
}

Document::Section const& Application::Interface::DocumentContainer::getDocumentSection() const
{
    return mDocumentSection;
}

PluginList::Table& Application::Interface::DocumentContainer::getPluginListTable()
{
    return mPluginListTable;
}

DetachablePanel& Application::Interface::DocumentContainer::getPluginListTablePanel()
{
    return mPluginListTablePanel;
}

DetachablePanel& Application::Interface::DocumentContainer::getNeuralyzerPanel()
{
    return mNeuralyzerChatPanel;
}

Application::Interface::Interface()
: mOscSettingsPanel(Instance::get().getOscSender())
, mNeuralyzerSettingsPanel(Instance::get().getApplicationAccessor().getAcsr<AcsrType::neuralyzer>())
, mDocumentFileInfoPanel(Instance::get().getDocumentDirector(), Instance::get().getApplicationCommandManager())
{
    addAndMakeVisible(mPanelManager);
    // clang-format off
    mPanelManager.setContent(&mDocumentContainer,
                             std::vector<std::reference_wrapper<HideablePanel>>
                             { std::ref<HideablePanel>(mAboutPanel)
                             , std::ref<HideablePanel>(mAudioSettingsPanel)
                             , std::ref<HideablePanel>(mOscSettingsPanel)
                             , std::ref<HideablePanel>(mNeuralyzerSettingsPanel)
                             , std::ref<HideablePanel>(mBatcherPanel)
                             , std::ref<HideablePanel>(mExporterPanel)
                             , std::ref<HideablePanel>(mPluginSearchPathPanel)
                             , std::ref<HideablePanel>(mGlobalSettingsPanel)
                             , std::ref<HideablePanel>(mGraphicPresetPanel)
                             , std::ref<HideablePanel>(mReaderLayoutPanel)
                             , std::ref<HideablePanel>(mDocumentFileInfoPanel)
                             , std::ref<HideablePanel>(mKeyMappingsPanel)
                             });
    // clang-format on
    mDocumentReceiver.onSignal = [this]([[maybe_unused]] Document::Accessor const& acsr, Document::SignalType signal, [[maybe_unused]] juce::var value)
    {
        switch(signal)
        {
            case Document::SignalType::viewport:
            case Document::SignalType::isLoading:
                break;
            case Document::SignalType::showReaderLayoutPanel:
            {
                showReaderLayoutPanel();
            }
            break;
            case Document::SignalType::showDocumentFilePanel:
            {
                showDocumentFileInfoPanel();
            }
            break;
        }
    };
    Instance::get().getDocumentAccessor().addReceiver(mDocumentReceiver);
    Instance::get().getDocumentDirector().setPluginTable(std::addressof(getPluginListTable()), [this](bool show)
                                                         {
                                                             if(show)
                                                             {
                                                                 showPluginListTablePanel();
                                                             }
                                                             else
                                                             {
                                                                 hidePluginListTablePanel();
                                                             }
                                                         });
}

Application::Interface::~Interface()
{
    Instance::get().getDocumentDirector().setPluginTable(nullptr, nullptr);
    Instance::get().getDocumentAccessor().removeReceiver(mDocumentReceiver);
}

void Application::Interface::resized()
{
    mPanelManager.setBounds(getLocalBounds());
}

void Application::Interface::hideCurrentPanel()
{
    mPanelManager.hide();
}

void Application::Interface::showAboutPanel()
{
    mPanelManager.show(mAboutPanel);
}

void Application::Interface::showAudioSettingsPanel()
{
    mPanelManager.show(mAudioSettingsPanel);
}

void Application::Interface::showOscSettingsPanel()
{
    mPanelManager.show(mOscSettingsPanel);
}

void Application::Interface::showNeuralyzerSettingsPanel()
{
    mPanelManager.show(mNeuralyzerSettingsPanel);
}

void Application::Interface::showGraphicPresetPanel()
{
    mPanelManager.show(mGraphicPresetPanel);
}

void Application::Interface::showBatcherPanel()
{
    mPanelManager.show(mBatcherPanel);
}

void Application::Interface::showExporterPanel()
{
    mPanelManager.show(mExporterPanel);
}

void Application::Interface::showPluginSearchPathPanel()
{
    mPanelManager.show(mPluginSearchPathPanel);
}

void Application::Interface::showGlobalSettingsPanel()
{
    mPanelManager.show(mGlobalSettingsPanel);
}

void Application::Interface::showReaderLayoutPanel()
{
    mPanelManager.show(mReaderLayoutPanel);
}

void Application::Interface::showDocumentFileInfoPanel()
{
    mPanelManager.show(mDocumentFileInfoPanel);
}

void Application::Interface::showKeyMappingsPanel()
{
    mPanelManager.show(mKeyMappingsPanel);
}

void Application::Interface::showPluginListTablePanel()
{
    mDocumentContainer.getPluginListTablePanel().show();
}

void Application::Interface::hidePluginListTablePanel()
{
    mDocumentContainer.getPluginListTablePanel().hide();
}

void Application::Interface::togglePluginListTablePanel()
{
    mDocumentContainer.getPluginListTablePanel().toggle();
}

void Application::Interface::showNeuralyzerPanel()
{
    mDocumentContainer.getNeuralyzerPanel().show();
}

void Application::Interface::hideNeuralyzerPanel()
{
    mDocumentContainer.getNeuralyzerPanel().hide();
}

void Application::Interface::toggleNeuralyzerPanel()
{
    mDocumentContainer.getNeuralyzerPanel().toggle();
}

juce::Component const* Application::Interface::getPlot(juce::String const& identifier) const
{
    return mDocumentContainer.getDocumentSection().getPlot(identifier);
}

PluginList::Table& Application::Interface::getPluginListTable()
{
    return mDocumentContainer.getPluginListTable();
}

ANALYSE_FILE_END
