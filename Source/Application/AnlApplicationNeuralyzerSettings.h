#pragma once

#include "AnlApplicationNeuralyzerDownloader.h"
#include "AnlApplicationNeuralyzerModel.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    namespace Neuralyzer
    {
        class SettingsContent
        : public juce::Component
        , private juce::ChangeListener
        {
        public:
            SettingsContent(Accessor& accessor);
            ~SettingsContent() override;

            // juce::Component
            void resized() override;
            void visibilityChanged() override;
            void handleCommandMessage(int commandId) override;

        private:
            // juce::ChangeListener
            void changeListenerCallback(juce::ChangeBroadcaster* source) override;

            void showModelMenu();

            Accessor& mAccessor;
            Accessor::Listener mListener{typeid(*this).name()};
            PropertyList mBackend;
            ColouredPanel mBackendSeparator;
            PropertyText mRemoteUrl;
            PropertyList mModel;
            PropertyToggle mShowAdvancedSettings;
            PropertyList mReasoning;
            std::vector<juce::String> mReasoningValues; // The reasoning values of the list after the default one
            PropertyNumber mContextSize;
            PropertyNumber mBatchSize;
            PropertyNumber mMinP;
            PropertyNumber mTemperature;
            PropertyNumber mTopP;
            PropertyNumber mTopK;
            PropertyNumber mPresencePenalty;
            PropertyNumber mRepetitionPenalty;
            PropertyTextButton mNeuralyzerDirectory;
            PropertyTextButton mContextDirectory;
            Icon mReloadContextButton;
            PropertyTextButton mRagEngineDownload;
            std::vector<std::unique_ptr<Neuralyzer::Downloader::View>> mDownloadViews;
            ColouredPanel mMcpSeparator;
            PropertyToggle mMcpServer;
            PropertyTextButton mMcpForClaudeApp;
            PropertyToggle mMcpForCopilotApp;
            PropertyToggle mMcpForClaudeCode;
            PropertyToggle mMcpForCodex;
            PropertyToggle mMcpForLlamaCpp;
            PropertyToggle mMcpDocumentationTools;
            std::unique_ptr<juce::FileChooser> mFileChooser;

            JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsContent)
        };

        class SettingsPanel
        : public HideablePanel
        {
        public:
            SettingsPanel(Accessor& accessor);
            ~SettingsPanel() override;

            // juce::Component
            void visibilityChanged() override;

        private:
            SettingsContent mContent;
        };
    } // namespace Neuralyzer
} // namespace Application

ANALYSE_FILE_END
