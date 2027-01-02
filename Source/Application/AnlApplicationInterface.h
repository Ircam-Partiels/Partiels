#pragma once

#include "../Document/AnlDocumentFileInfo.h"
#include "../Document/AnlDocumentReaderLayout.h"
#include "../Document/AnlDocumentSection.h"
#include "../Plugin/AnlPluginListSearchPath.h"
#include "AnlApplicationAbout.h"
#include "AnlApplicationAudioSettings.h"
#include "AnlApplicationBatcher.h"
#include "AnlApplicationExporter.h"
#include "AnlApplicationGlobalSettings.h"
#include "AnlApplicationGraphicPreset.h"
#include "AnlApplicationKeyMappings.h"
#include "AnlApplicationLoader.h"
#include "AnlApplicationNeuralyzerChat.h"
#include "AnlApplicationNeuralyzerSettings.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    class Interface
    : public juce::Component
    {
    public:
        Interface();
        ~Interface() override;

        juce::Component const* getPlot(juce::String const& identifier) const;
        PluginList::Table& getPluginListTable();

        // juce::Component
        void resized() override;

        void hideCurrentPanel();
        void showAboutPanel();
        void showAudioSettingsPanel();
        void showOscSettingsPanel();
        void showNeuralyzerSettingsPanel();
        void showGraphicPresetPanel();
        void showBatcherPanel();
        void showExporterPanel();
        void showPluginSearchPathPanel();
        void showGlobalSettingsPanel();
        void showReaderLayoutPanel();
        void showDocumentFileInfoPanel();
        void showKeyMappingsPanel();
        void showTrackLoaderPanel();

        void showPluginListTablePanel();
        void hidePluginListTablePanel();
        void togglePluginListTablePanel();

        void showNeuralyzerPanel();
        void hideNeuralyzerPanel();
        void toggleNeuralyzerPanel();

    private:
        class ReaderLayoutPanel
        : public HideablePanel
        {
        public:
            ReaderLayoutPanel();
            ~ReaderLayoutPanel() override;

            // HideablePanel
            void askToHide(std::function<void(bool)> callback) override;

        private:
            Document::ReaderLayoutContent mReaderLayoutContent;
        };

        class PluginSearchPathPanel
        : public HideablePanel
        {
        public:
            PluginSearchPathPanel();
            ~PluginSearchPathPanel() override;

            // HideablePanel
            void askToHide(std::function<void(bool)> callback) override;

        private:
            PluginList::SearchPath mPluginSearchPath;
        };

        class RightBorder
        : public juce::Component
        , private juce::ApplicationCommandManagerListener
        {
        public:
            RightBorder();
            ~RightBorder() override;

            // juce::Component
            void paint(juce::Graphics& g) override;
            void resized() override;

            Icon pluginListButton;
            Icon neuralyzerButton;

        private:
            // juce::ApplicationCommandManagerListener
            void applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info) override;
            void applicationCommandListChanged() override;
        };

        class DocumentContainer
        : public DragAndDropTarget
        {
        public:
            DocumentContainer();
            ~DocumentContainer() override;

            // juce::Component
            void resized() override;

            Document::Section const& getDocumentSection() const;
            PluginList::Table& getPluginListTable();
            DetachablePanel& getPluginListTablePanel();
            DetachablePanel& getNeuralyzerPanel();

        private:
            Accessor::Listener mApplicationListener{typeid(*this).name()};
            Document::Accessor::Listener mDocumentListener{typeid(*this).name()};

            ColouredPanel mToolTipSeparator;
            Tooltip::Display mToolTipDisplay;
            juce::Label mCreditsLabel;
            Document::Section mDocumentSection;
            LoaderContent mLoaderContent;
            Decorator mLoaderDecorator{mLoaderContent};
            RightBorder mRightBorder;
            ColouredPanel mRightSeparator;
            PluginList::Table mPluginListTable;
            DetachablePanel mPluginListTablePanel;
            Neuralyzer::Chat mNeuralyzerChat;
            DetachablePanel mNeuralyzerChatPanel;
            DetachablePanelContainer mPanelContainer;
            ComponentListener mComponentListener;
            static auto constexpr rightBorderWidth = 30;
            static auto constexpr rightSeparatorWidth = 1;
        };

        Document::Accessor::Receiver mDocumentReceiver;

        DocumentContainer mDocumentContainer;
        AboutPanel mAboutPanel;
        AudioSettingsPanel mAudioSettingsPanel;
        Osc::SettingsPanel mOscSettingsPanel;
        Neuralyzer::SettingsPanel mNeuralyzerSettingsPanel;
        GraphicPresetPanel mGraphicPresetPanel;
        BatcherPanel mBatcherPanel;
        ExporterPanel mExporterPanel;
        PluginSearchPathPanel mPluginSearchPathPanel;
        GlobalSettingsPanel mGlobalSettingsPanel;
        ReaderLayoutPanel mReaderLayoutPanel;
        Document::FileInfoPanel mDocumentFileInfoPanel;
        KeyMappingsPanel mKeyMappingsPanel;
        HideablePanelManager mPanelManager;
    };
} // namespace Application

ANALYSE_FILE_END
