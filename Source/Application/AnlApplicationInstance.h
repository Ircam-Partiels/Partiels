#pragma once

#include "AnlApplicationAudioReader.h"
#include "AnlApplicationCommandLine.h"
#include "AnlApplicationInterface.h"
#include "AnlApplicationLookAndFeel.h"
#include "AnlApplicationMainMenuModel.h"
#include "AnlApplicationModel.h"
#include "AnlApplicationNeuralyzerBackgroundAgent.h"
#include "AnlApplicationNeuralyzerDownloader.h"
#include "AnlApplicationProperties.h"
#include "AnlApplicationWindow.h"

#include "../Document/AnlDocumentDirector.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    class Instance
    : public juce::JUCEApplication
    , private juce::ChangeListener
    , private juce::AsyncUpdater
    , private juce::DarkModeSettingListener
    {
    public:
        Instance() = default;
        ~Instance() override = default;

        // juce::JUCEApplication
        juce::String const getApplicationName() override;
        juce::String const getApplicationVersion() override;
        bool moreThanOneInstanceAllowed() override;
        void initialise(juce::String const& commandLine) override;
        void anotherInstanceStarted(juce::String const& commandLine) override;
        void systemRequestedQuit() override;
        void shutdown() override;
        void unhandledException(std::exception const* e, juce::String const& sourceFilename, int line) override;

        // ApplicationCommandTarget
        juce::ApplicationCommandTarget* getNextCommandTarget() override;

        static Instance& get();
        static juce::String getExtensionForDocumentFile();
        static juce::String getWildCardForDocumentFile();
        static juce::String getWildCardForImportFormats();
        static juce::String getWildCardForAudioFormats();
        static juce::String getWildCardForImageFormats();
        static LookAndFeel::ColourChart getColourChart();

        Accessor& getApplicationAccessor();
        Window* getWindow();

        PluginList::Accessor& getPluginListAccessor();
        PluginList::Scanner& getPluginListScanner();
        Osc::Sender& getOscSender();
        Neuralyzer::BackgroundAgent& getNeuralyzerAgent();
        Neuralyzer::Downloader::Manager& getNeuralyzerDownloaderManager();
        Document::Accessor& getDocumentAccessor();
        Document::Director& getDocumentDirector();
        Document::FileBased& getDocumentFileBased();
        Track::PresetList::Accessor& getTrackPresetListAccessor();

        juce::ApplicationCommandManager& getApplicationCommandManager();
        juce::AudioFormatManager& getAudioFormatManager();
        juce::AudioDeviceManager& getAudioDeviceManager();
        juce::UndoManager& getUndoManager();

        void checkForNewVersion(bool useActiveVersionOnly, bool warnIfUpToDate);

    private:
        // juce::ChangeListener
        void changeListenerCallback(juce::ChangeBroadcaster* source) override;

        // juce::AsyncUpdater
        void handleAsyncUpdate() override;

        // juce::DarkModeSettingListener
        void darkModeSettingChanged() override;

        void updateLookAndFeel();
        juce::File getBackupFile() const;
        void openStartupFiles();

        //! @brief Finds the crash report of the previous session
        //! @param previousSessionTime The end of the previous session
        //! @return The crash report or an empty file if the previous session didn't crash
        static juce::File findCrashReport(juce::Time const& previousSessionTime);

        //! @brief Asks the user whether the crash report of the previous session should be sent (if any), then checks for a new version
        void completeStartup();

        void checkPluginsQuarantine();
        static Misc::Version parseVersion(juce::String const& content);

        std::unique_ptr<juce::Logger> mLogger;
        std::unique_ptr<juce::ApplicationCommandManager> mApplicationCommandManager;
        std::unique_ptr<juce::AudioFormatManager> mAudioFormatManager;
        std::unique_ptr<juce::AudioDeviceManager> mAudioDeviceManager;
        std::unique_ptr<juce::UndoManager> mUndoManager;

        std::unique_ptr<Accessor> mApplicationAccessor;
        std::unique_ptr<Accessor::Listener> mApplicationListener;

        std::unique_ptr<PluginList::Accessor> mPluginListAccessor;
        std::unique_ptr<PluginList::Scanner> mPluginListScanner;
        std::unique_ptr<Osc::Sender> mOscSender;
        std::unique_ptr<Document::Accessor> mDocumentAccessor;
        std::unique_ptr<Document::Director> mDocumentDirector;
        std::unique_ptr<Track::PresetList::Accessor> mTrackPresetListAccessor;

        std::unique_ptr<AudioReader> mAudioReader;
        std::unique_ptr<LookAndFeel> mLookAndFeel;
        std::unique_ptr<Properties> mProperties;
        std::unique_ptr<Document::FileBased> mDocumentFileBased;

        std::unique_ptr<Downloader> mDownloader;
        std::unique_ptr<Osc::TrackDispatcher> mOscTrackDispatcher;
        std::unique_ptr<Osc::TransportDispatcher> mOscTransportDispatcher;
        std::unique_ptr<Osc::MouseDispatcher> mOscMouseDispatcher;
        std::unique_ptr<Neuralyzer::Mcp::Dispatcher> mNeuralyzerMcpDispatcher;
        std::unique_ptr<Neuralyzer::Downloader::Manager> mNeuralyzerDownloaderManager;
        std::unique_ptr<Neuralyzer::BackgroundAgent> mNeuralyzerAgent;
        std::unique_ptr<Neuralyzer::Mcp::Server> mNeuralyzerMcpServer;

        std::unique_ptr<Window> mWindow;
        std::unique_ptr<MainMenuModel> mMainMenuModel;
        std::unique_ptr<Tooltip::Window> mTooltipWindow;

        std::unique_ptr<CommandLine> mCommandLine;

        std::atomic<bool> mIsPluginListReady{true};
        juce::File mPreviousFile{};
        juce::File mCrashReport{};
        std::vector<juce::File> mCommandFiles;
        bool mStartupFilesAreLoaded{false};

        JUCE_DECLARE_WEAK_REFERENCEABLE(Instance)
    };
} // namespace Application

ANALYSE_FILE_END
