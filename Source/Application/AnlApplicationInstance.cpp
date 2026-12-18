#include "AnlApplicationInstance.h"
#include "AnlApplicationFileManager.h"
#include "AnlApplicationTools.h"
#include <AnlNeuralyzerData.h>

ANALYSE_FILE_BEGIN

#if JUCE_LINUX
namespace
{
    //! @brief The file in which the crash handler saves the report (Linux doesn't generate crash reports)
    juce::File getCrashReportFile()
    {
        return juce::FileLogger::getSystemLogFileFolder().getChildFile(ProjectInfo::projectName).getChildFile("CrashReport.txt");
    }

    //! @brief The fraction of the scale of the system that JUCE doesn't apply
    //! @details JUCE only applies an integer scale (XSettings Gdk/WindowScalingFactor, gsettings scaling-factor or the
    //! rounded DPI of the monitor) and ignores the X resource Xft.dpi in which the desktop environments save the
    //! fractional scale for the X11 applications that apply the scaling themselves (e.g. KDE Plasma). The missing
    //! fraction is the scale of Xft.dpi divided by the scale already applied by JUCE (so that an integer scale is not
    //! applied twice).
    //! @return The missing fraction, or 1 if Xft.dpi is not defined or doesn't exceed the scale applied by JUCE
    float getSystemScaleFactor()
    {
        juce::ChildProcess xrdb;
        if(!xrdb.start("xrdb -query", juce::ChildProcess::wantStdOut) || !xrdb.waitForProcessToFinish(200) || xrdb.getExitCode() != 0)
        {
            return 1.0f;
        }
        auto const lines = juce::StringArray::fromLines(xrdb.readAllProcessOutput());
        for(auto const& line : lines)
        {
            if(line.startsWith("Xft.dpi:"))
            {
                auto const dpi = line.fromFirstOccurrenceOf(":", false, false).trim().getDoubleValue();
                auto const* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                if(dpi <= 0.0 || display == nullptr || display->scale <= 0.0)
                {
                    return 1.0f;
                }
                auto const juceScale = display->scale / static_cast<double>(juce::Desktop::getInstance().getGlobalScaleFactor());
                auto const ratio = (dpi / 96.0) / juceScale;
                MiscDebug("Application", "Xft.dpi " + juce::String(dpi) + " JUCE scale " + juce::String(juceScale) + " ratio " + juce::String(ratio));
                return ratio > 1.0 ? static_cast<float>(ratio) : 1.0f;
            }
        }
        return 1.0f;
    }
} // namespace
#endif

juce::String const Application::Instance::getApplicationName()
{
    return ProjectInfo::projectName;
}

juce::String const Application::Instance::getApplicationVersion()
{
    return juce::String(PARTIELS_BUILD_TAG).isEmpty() ? juce::String(ProjectInfo::versionString) : juce::String(PARTIELS_BUILD_TAG);
}

bool Application::Instance::moreThanOneInstanceAllowed()
{
    return true;
}

void Application::Instance::initialise(juce::String const& commandLine)
{
    class Logger
    : public juce::Logger
    {
    public:
        Logger(juce::File const& logFile, bool useCerr)
        : mLogFile(logFile)
        , mUseCerr(useCerr)
        {
            juce::FileLogger::trimFileSize(mLogFile, 128 * 1024);
            logMessage(juce::String("NAME vVERSION (BUILD_ID - TIME)").replace("NAME", Instance::get().getApplicationName()).replace("VERSION", Instance::get().getApplicationVersion()).replace("BUILD_ID", PARTIELS_BUILD_ID).replace("TIME", juce::Time::getCompilationDate().toString(true, true)));
            logMessage(juce::String("Log started: TIME").replace("TIME", juce::Time::getCurrentTime().toString(true, true)));
        }

        // juce::Logger
        void logMessage(juce::String const& message) override
        {
            juce::ScopedLock const sl(mLogLock);
            if(mUseCerr)
            {
                std::cerr << message << std::endl;
            }
            else
            {
                DBG(message);
            }
            juce::FileOutputStream out(mLogFile, 256);
            out << message << juce::newLine;
        }

    private:
        juce::CriticalSection mLogLock;
        juce::File mLogFile;
        bool const mUseCerr;
    };

    auto const isMcpHost = commandLine.startsWith(Neuralyzer::Mcp::Host::defaultArg);
    auto const logFile = juce::FileLogger::getSystemLogFileFolder().getChildFile(ProjectInfo::projectName).getChildFile("Partiels.log");
    // The last modification of the log file is the end of the previous session: a more recent crash report of the
    // application means that the previous session crashed
    auto const previousSessionTime = logFile.getLastModificationTime();
    mLogger = std::make_unique<Logger>(logFile, isMcpHost);
    juce::Logger::setCurrentLogger(mLogger.get());

#if JUCE_LINUX
    // Linux doesn't generate crash reports: the crash handler saves a report with the backtrace (with the offsets of the
    // frames in the binary to symbolize with addr2line), then the signal is raised again with its default action so that
    // the system terminates the application (and saves a core dump if enabled) rather than JUCE that kills it
    juce::SystemStats::setApplicationCrashHandler([](void* data)
                                                  {
                                                      auto const signalNumber = static_cast<int>(reinterpret_cast<juce::pointer_sized_int>(data));
                                                      juce::String report;
                                                      report << ProjectInfo::projectName << " v" << PARTIELS_BUILD_TAG << " (" << PARTIELS_BUILD_ID << ")" << juce::newLine;
                                                      report << "Date: " << juce::Time::getCurrentTime().toString(true, true) << juce::newLine;
                                                      report << "System: " << juce::SystemStats::getOperatingSystemName() << juce::newLine;
                                                      report << "CPU: " << juce::SystemStats::getCpuModel() << " (" << juce::SystemStats::getNumCpus() << " cores)" << juce::newLine;
                                                      report << "Memory: " << juce::SystemStats::getMemorySizeInMegabytes() << " MB" << juce::newLine;
                                                      report << "Signal: " << signalNumber << " (" << strsignal(signalNumber) << ")" << juce::newLine;
                                                      report << "Backtrace:" << juce::newLine;
                                                      report << juce::SystemStats::getStackBacktrace();
                                                      getCrashReportFile().replaceWithText(report);

                                                      ::signal(signalNumber, SIG_DFL);
                                                      sigset_t signals;
                                                      sigemptyset(&signals);
                                                      sigaddset(&signals, signalNumber);
                                                      pthread_sigmask(SIG_UNBLOCK, &signals, nullptr);
                                                      ::raise(signalNumber);
                                                  });
#endif

    if(isMcpHost)
    {
#if JUCE_MAC
        juce::Process::setDockIconVisible(false);
#endif
        MiscDebug("Application", "Running as MCP host");
        // The port can be specified after the argument (used by the tests)
        auto const port = commandLine.fromFirstOccurrenceOf(Neuralyzer::Mcp::Host::defaultArg, false, false).trim().getIntValue();
        auto const result = Neuralyzer::Mcp::Host::run(port > 0 ? port : Neuralyzer::Mcp::Host::defaultPort);
        Instance::get().setApplicationReturnValue(result ? 0 : -1);
        Instance::get().systemRequestedQuit();
        return;
    }

    MiscDebug("Application", "Begin...");
    MiscDebug("Application", "Command line '" + commandLine + "'");

    mCommandLine = CommandLine::createAndRun(commandLine);
    if(mCommandLine != nullptr)
    {
        return;
    }

    MiscDebug("Application", "Running with GUI");

    // The temporary directory that contains the installers downloaded by the plugin list
    // is removed at startup so that the installers launched by a previous session are not
    // removed while they are running
    PluginList::WebDownloader::getInstallerDirectory().deleteRecursively();

    juce::File::getSpecialLocation(juce::File::SpecialLocationType::userDocumentsDirectory).getChildFile("Ircam").setAsCurrentWorkingDirectory();

    mLookAndFeel = std::make_unique<LookAndFeel>();
    juce::LookAndFeel::setDefaultLookAndFeel(mLookAndFeel.get());
    mApplicationCommandManager = std::make_unique<juce::ApplicationCommandManager>();
    mAudioFormatManager = std::make_unique<juce::AudioFormatManager>();
    mAudioFormatManager->registerBasicFormats();
    mAudioDeviceManager = std::make_unique<juce::AudioDeviceManager>();
    mUndoManager = std::make_unique<juce::UndoManager>();
    mApplicationAccessor = std::make_unique<Accessor>();
    mApplicationListener = std::make_unique<Accessor::Listener>(typeid(*this).name());
    mPluginListAccessor = std::make_unique<PluginList::Accessor>();
    mPluginListScanner = std::make_unique<PluginList::Scanner>();
    mOscSender = std::make_unique<Osc::Sender>(mApplicationAccessor->getAcsr<AcsrType::osc>());
    mDocumentAccessor = std::make_unique<Document::Accessor>();
    mDocumentDirector = std::make_unique<Document::Director>(*mDocumentAccessor.get(), *mAudioFormatManager.get(), *mUndoManager.get());
    mDocumentDirector->setBackupDirectory(getBackupFile().getSiblingFile("Tracks"));
    mTrackPresetListAccessor = std::make_unique<Track::PresetList::Accessor>();
    mAudioReader = std::make_unique<AudioReader>();
    mProperties = std::make_unique<Properties>();
    mDocumentFileBased = std::make_unique<Document::FileBased>(*mDocumentDirector.get(), getExtensionForDocumentFile(), getWildCardForDocumentFile(), juce::translate("Open a document"), juce::translate("Save the document"));
    mDownloader = std::make_unique<Downloader>();
    mOscTrackDispatcher = std::make_unique<Osc::TrackDispatcher>(getOscSender());
    mOscTransportDispatcher = std::make_unique<Osc::TransportDispatcher>(getOscSender());
    mOscMouseDispatcher = std::make_unique<Osc::MouseDispatcher>(getOscSender());
    mNeuralyzerMcpDispatcher = std::make_unique<Neuralyzer::Mcp::Dispatcher>(*this);
    mNeuralyzerDownloaderManager = std::make_unique<Neuralyzer::Downloader::Manager>();
    mNeuralyzerAgent = std::make_unique<Neuralyzer::BackgroundAgent>(mApplicationAccessor->getAcsr<AcsrType::neuralyzer>(), *mNeuralyzerMcpDispatcher.get(), *mPluginListAccessor.get());
    {
        // The external clients search the documentation with the RAG engine of the agent (created before the server
        // and destroyed after it)
        auto& ragEngine = mNeuralyzerAgent->getRagEngine();
        Neuralyzer::Mcp::DynamicToolMethods methods;
        methods.searchDocsFn = [&ragEngine](std::string const& query, size_t maxNumResources)
        {
            return ragEngine.searchDocs(query, maxNumResources);
        };
        methods.loadDocsFn = [&ragEngine](std::vector<std::string> const& ids)
        {
            return ragEngine.loadDocs(ids);
        };
        mNeuralyzerMcpServer = std::make_unique<Neuralyzer::Mcp::Server>(mApplicationAccessor->getAcsr<AcsrType::neuralyzer>(), *mNeuralyzerMcpDispatcher.get(), std::move(methods));
    }

    mDocumentFileBased->onLoaded = [this](juce::File const& file)
    {
        auto const sessionFile = Neuralyzer::getSessionFile(file);
        if(file != juce::File{} && file.existsAsFile() && sessionFile.existsAsFile())
        {
            mNeuralyzerAgent->loadSession(sessionFile);
        }
        else
        {
            mNeuralyzerAgent->startSession();
        }
    };

    mDocumentFileBased->onSaved = [this](juce::File const& file)
    {
        if(file != juce::File{})
        {
            mNeuralyzerAgent->saveSession(Neuralyzer::getSessionFile(file));
        }
    };

    checkPluginsQuarantine();

    // The scale of the system that JUCE doesn't apply, combined with the scale chosen by the user
#if JUCE_LINUX
    auto const systemScaleFactor = getSystemScaleFactor();
#else
    auto const systemScaleFactor = 1.0f;
#endif

    mApplicationListener->onAttrChanged = [&, systemScaleFactor](Accessor const& acsr, AttrType attribute)
    {
        auto const updateMainMenu = [this](bool refreshWindow = false)
        {
            if(mMainMenuModel != nullptr)
            {
                mMainMenuModel->menuItemsChanged();
#ifdef JUCE_MAC
                mMainMenuModel->updateAppleMenuItems();
#endif
            }
            if(refreshWindow && mWindow != nullptr)
            {
                mWindow->refreshInterface();
            }
        };

        switch(attribute)
        {
            case AttrType::currentDocumentFile:
            case AttrType::windowState:
            case AttrType::exportOptions:
            case AttrType::adaptationToSampleRate:
            case AttrType::routingMatrix:
            case AttrType::lastVersion:
            case AttrType::timeZoomAnchorOnPlayhead:
            case AttrType::globalGraphicPreset:
            case AttrType::playbackToggleMode:
                break;
            case AttrType::currentTranslationFile:
            {
                auto const file = acsr.getAttr<AttrType::currentTranslationFile>();
                juce::LocalisedStrings::setCurrentMappings(std::make_unique<juce::LocalisedStrings>(file.existsAsFile() ? file : MainMenuModel::getSystemDefaultTranslationFile(), false).release());
                updateMainMenu(true);
                break;
            }
            case AttrType::autoUpdate:
            case AttrType::includePreReleases:
            case AttrType::recentlyOpenedFilesList:
            case AttrType::defaultTemplateFile:
            case AttrType::quickExportDirectory:
            case AttrType::showInfoBubble:
            case AttrType::ignoreTimeSelectionDuringQuickExport:
            {
                updateMainMenu();
                break;
            }
            case AttrType::desktopGlobalScaleFactor:
            {
                auto const windowState = acsr.getAttr<AttrType::windowState>();
                auto const scale = acsr.getAttr<AttrType::desktopGlobalScaleFactor>();
                juce::Desktop::getInstance().setGlobalScaleFactor(scale * systemScaleFactor);
                updateMainMenu();
                break;
            }
            case AttrType::colourMode:
            {
                updateLookAndFeel();
                break;
            }
            case AttrType::silentFileManagement:
            {
                mDocumentDirector->setSilentResultsFileManagement(acsr.getAttr<AttrType::silentFileManagement>());
                break;
            }
            case AttrType::preserveFullDurationWhenEditing:
            {
                updateMainMenu();
                mDocumentDirector->setPreserveFullDurationWhenEditing(acsr.getAttr<AttrType::preserveFullDurationWhenEditing>());
                break;
            }
            case AttrType::showTooltipBubble:
            {
                updateMainMenu();
                if(!acsr.getAttr<AttrType::showTooltipBubble>())
                {
                    mTooltipWindow.reset();
                }
                else if(mTooltipWindow == nullptr)
                {
                    mTooltipWindow = std::make_unique<Tooltip::Window>();
                }
                break;
            }
        }
    };
    mApplicationAccessor->addListener(*mApplicationListener.get(), NotificationType::synchronous);

    mWindow = std::make_unique<Window>();
    mMainMenuModel = std::make_unique<MainMenuModel>(*mWindow.get());

    juce::Desktop::getInstance().addDarkModeSettingListener(this);

    // The user is asked whether the crash report should be sent once the startup files are opened (after the restoration of
    // the document) so that the alert windows don't overlap
    mCrashReport = findCrashReport(previousSessionTime);

    Neuralyzer::Rag::askToDownloadModels([]()
                                         {
                                             Neuralyzer::AgentLocal::askToDownloadModelBundle();
                                         });

    MiscDebug("Application", "Ready!");

    juce::ArgumentList const args("Partiels", commandLine);
    mCommandFiles.clear();
    for(int i = 0; i < args.size(); ++i)
    {
        auto const file = args[i].resolveAsFile();
        if(file.existsAsFile())
        {
            mCommandFiles.push_back(file);
        }
    }
    mPreviousFile = mApplicationAccessor->getAttr<AttrType::currentDocumentFile>();
    triggerAsyncUpdate();
}

void Application::Instance::anotherInstanceStarted(juce::String const& commandLine)
{
    if(mWindow == nullptr)
    {
        MiscDebug("Application", "Failed: not initialized.");
        return;
    }
    MiscDebug("Application", "Another instance started with command line '" + commandLine + "'");

    juce::ArgumentList const args("Partiels", commandLine);
    std::vector<juce::File> files;
    for(int i = 0; i < args.size(); ++i)
    {
        auto const file = args[i].resolveAsFile();
        if(file.existsAsFile())
        {
            files.push_back(file);
        }
    }
    if(!mStartupFilesAreLoaded)
    {
        mCommandFiles = std::move(files);
        triggerAsyncUpdate();
    }
    else
    {
        MiscDebug("Application", "Opening new file(s)...");
        FileManager::openFiles(files);
    }
}

void Application::Instance::systemRequestedQuit()
{
    auto delaySystemRequestedQuit = [this]()
    {
        MiscDebug("Application", "Delay System Requested Quit...");
        juce::WeakReference<Instance> weakReference(this);
        juce::Timer::callAfterDelay(500, [=, this]()
                                    {
                                        if(weakReference.get() == nullptr)
                                        {
                                            return;
                                        }
                                        systemRequestedQuit();
                                    });
    };

    MiscDebug("Application", "Begin...");
    if(mCommandLine != nullptr && mCommandLine->isRunning())
    {
        delaySystemRequestedQuit();
        return;
    }

    if(mApplicationAccessor != nullptr)
    {
        mApplicationAccessor->setAttr<AttrType::currentDocumentFile>(mDocumentFileBased->getFile(), NotificationType::synchronous);
    }

    if(auto* modalComponentManager = juce::ModalComponentManager::getInstance())
    {
        if(modalComponentManager->cancelAllModalComponents())
        {
            delaySystemRequestedQuit();
            return;
        }
    }

    if(mDocumentAccessor != nullptr)
    {
        auto const trackAcsrs = mDocumentAccessor->getAcsrs<Document::AcsrType::tracks>();
        auto const isRunning = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                           {
                                               auto const& processing = trackAcsr.get().template getAttr<Track::AttrType::processing>();
                                               return std::get<0>(processing) || std::get<2>(processing);
                                           });
        if(isRunning)
        {
            auto const options = juce::MessageBoxOptions()
                                     .withIconType(juce::AlertWindow::QuestionIcon)
                                     .withTitle(juce::translate("Some analyses are still running!"))
                                     .withMessage(juce::translate("Do you still want to quit the app? Note that a running analysis may block the application from closing until it completes."))
                                     .withButton(juce::translate("Quit"), 1)
                                     .withButton(juce::translate("Cancel"), 0);

            juce::AlertWindow::showAsync(options, [this](int result)
                                         {
                                             if(result == 1)
                                             {
                                                 if(mDocumentFileBased != nullptr)
                                                 {
                                                     FileManager::saveAndQuit();
                                                 }
                                                 else
                                                 {
                                                     MiscDebug("Application", "Ready to Quit");
                                                     quit();
                                                 }
                                             }
                                         });
            return;
        }
    }
    if(mDocumentFileBased != nullptr)
    {
        FileManager::saveAndQuit();
    }
    else
    {
        MiscDebug("Application", "Ready to Quit");
        quit();
    }
}

void Application::Instance::shutdown()
{
    MiscDebug("Application", "Begin...");
    if(mCommandLine != nullptr)
    {
        // The command line is deleted first so the analysis threads are stopped before the logger is deleted
        mCommandLine.reset();
        juce::Logger::setCurrentLogger(nullptr);
        mLogger.reset();
        return;
    }

    juce::Desktop::getInstance().removeDarkModeSettingListener(this);
    if(mApplicationAccessor != nullptr)
    {
        mApplicationAccessor->removeListener(*mApplicationListener.get());
    }
    if(mDocumentFileBased != nullptr)
    {
        mDocumentFileBased->removeChangeListener(this);
        mDocumentFileBased->onLoaded = nullptr;
        mDocumentFileBased->onSaved = nullptr;
    }
    auto backupFile = getBackupFile();
    backupFile.deleteFile();
    backupFile.getSiblingFile("Tracks").deleteRecursively();
    Document::FileBased::getConsolidateDirectory(backupFile).deleteRecursively();

    mTooltipWindow.reset();
    mMainMenuModel.reset();
    mWindow.reset();

    // The pending calls of the tools on the message thread and the indexation of the documentation are aborted so
    // the threads can be stopped
    if(mNeuralyzerMcpDispatcher != nullptr)
    {
        mNeuralyzerMcpDispatcher->abort();
    }
    if(mNeuralyzerAgent != nullptr)
    {
        mNeuralyzerAgent->getRagEngine().setShouldQuit(true);
    }
    // The server uses the RAG engine of the agent
    mNeuralyzerMcpServer.reset();
    mNeuralyzerAgent.reset();
    mNeuralyzerMcpDispatcher.reset();
    mOscMouseDispatcher.reset();
    mOscTransportDispatcher.reset();
    mOscTrackDispatcher.reset();
    mDownloader.reset();
    mDocumentFileBased.reset();
    mAudioReader.reset();
    mProperties.reset();
    mTrackPresetListAccessor.reset();
    mDocumentDirector.reset();
    mDocumentAccessor.reset();
    mOscSender.reset();
    mPluginListScanner.reset();
    mPluginListAccessor.reset();
    mApplicationListener.reset();
    mApplicationAccessor.reset();
    mUndoManager.reset();
    mAudioDeviceManager.reset();
    mAudioFormatManager.reset();
    mApplicationCommandManager.reset();

    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    mLookAndFeel.reset();

    MiscDebug("Application", "Done");

    juce::Logger::setCurrentLogger(nullptr);
    mLogger.reset();
}

void Application::Instance::unhandledException([[maybe_unused]] std::exception const* e, [[maybe_unused]] juce::String const& sourceFilename, [[maybe_unused]] int line)
{
    MiscDebug("Application", "Unhandled exception in " + sourceFilename + ":" + juce::String(line) + " - " + (e != nullptr ? e->what() : "unknown exception"));
    MiscWeakAssert(false);
}

juce::ApplicationCommandTarget* Application::Instance::getNextCommandTarget()
{
    return mWindow != nullptr ? dynamic_cast<juce::ApplicationCommandTarget*>(mWindow->getContentComponent()) : nullptr;
}

Application::Instance& Application::Instance::get()
{
    return *static_cast<Instance*>(JUCEApplication::getInstance());
}

juce::String Application::Instance::getExtensionForDocumentFile()
{
    return App::getFileExtensionFor("doc");
}

juce::String Application::Instance::getWildCardForDocumentFile()
{
    return App::getFileWildCardFor("doc");
}

juce::String Application::Instance::getWildCardForImportFormats()
{
    return Track::Loader::getWildCardForAllFormats();
}

juce::String Application::Instance::getWildCardForAudioFormats()
{
    return get().getAudioFormatManager().getWildcardForAllFormats();
}

juce::String Application::Instance::getWildCardForImageFormats()
{
    return "*.png;*.jpeg;*.jpg";
}

LookAndFeel::ColourChart Application::Instance::getColourChart()
{
    auto& instance = get();
    MiscWeakAssert(instance.mApplicationAccessor != nullptr);
    if(instance.mApplicationAccessor == nullptr)
    {
        return {LookAndFeel::ColourChart::Mode::night};
    }

    switch(instance.mApplicationAccessor->getAttr<AttrType::colourMode>())
    {
        case ColourMode::night:
            return {LookAndFeel::ColourChart::Mode::night};
        case ColourMode::day:
            return {LookAndFeel::ColourChart::Mode::day};
        case ColourMode::grass:
            return {LookAndFeel::ColourChart::Mode::grass};
        case ColourMode::automatic:
        {
            if(juce::Desktop::getInstance().isDarkModeActive())
            {
                return {LookAndFeel::ColourChart::Mode::night};
            }
            return {LookAndFeel::ColourChart::Mode::day};
        }
    }
    return {LookAndFeel::ColourChart::Mode::night};
}

Application::Accessor& Application::Instance::getApplicationAccessor()
{
    return *mApplicationAccessor.get();
}

Application::Window* Application::Instance::getWindow()
{
    return mWindow.get();
}

PluginList::Accessor& Application::Instance::getPluginListAccessor()
{
    return *mPluginListAccessor.get();
}

PluginList::Scanner& Application::Instance::getPluginListScanner()
{
    return *mPluginListScanner.get();
}

Application::Osc::Sender& Application::Instance::getOscSender()
{
    return *mOscSender.get();
}

Application::Neuralyzer::BackgroundAgent& Application::Instance::getNeuralyzerAgent()
{
    return *mNeuralyzerAgent.get();
}

Application::Neuralyzer::Downloader::Manager& Application::Instance::getNeuralyzerDownloaderManager()
{
    return *mNeuralyzerDownloaderManager.get();
}

Document::Accessor& Application::Instance::getDocumentAccessor()
{
    return *mDocumentAccessor.get();
}

Document::Director& Application::Instance::getDocumentDirector()
{
    return *mDocumentDirector.get();
}

Track::PresetList::Accessor& Application::Instance::getTrackPresetListAccessor()
{
    return *mTrackPresetListAccessor.get();
}

Document::FileBased& Application::Instance::getDocumentFileBased()
{
    return *mDocumentFileBased.get();
}

juce::ApplicationCommandManager& Application::Instance::getApplicationCommandManager()
{
    return *mApplicationCommandManager.get();
}

juce::AudioFormatManager& Application::Instance::getAudioFormatManager()
{
    return *mAudioFormatManager.get();
}

juce::AudioDeviceManager& Application::Instance::getAudioDeviceManager()
{
    return *mAudioDeviceManager.get();
}

juce::UndoManager& Application::Instance::getUndoManager()
{
    return *mUndoManager.get();
}

void Application::Instance::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if(source == mDocumentFileBased.get())
    {
        auto const result = mDocumentFileBased->saveBackup(getBackupFile());
        MiscWeakAssert(result.wasOk());
        if(result.failed())
        {
            MiscDebug("Application::Instance", result.getErrorMessage());
        }
    }
    else
    {
        MiscWeakAssert(false);
    }
}

void Application::Instance::handleAsyncUpdate()
{
    openStartupFiles();
}

juce::File Application::Instance::getBackupFile() const
{
    // The temporary directory is shared with other applications on Linux and Windows,
    // the backup files are stored in a directory specific to the application
    auto const directory = juce::File::getSpecialLocation(juce::File::SpecialLocationType::tempDirectory).getChildFile(ProjectInfo::projectName);
    [[maybe_unused]] auto const result = directory.createDirectory();
    MiscWeakAssert(result.wasOk());
    return directory.getChildFile("backup").withFileExtension(getExtensionForDocumentFile());
}

void Application::Instance::openStartupFiles()
{
    if(!mIsPluginListReady)
    {
        triggerAsyncUpdate();
        return;
    }

    auto const commandFiles = std::move(mCommandFiles);
    auto const previousFile = std::move(mPreviousFile);
    if(!commandFiles.empty())
    {
        mDocumentFileBased->addChangeListener(this);
        MiscDebug("Application", "Opening new file(s)...");
        FileManager::openFiles(commandFiles);
        mStartupFilesAreLoaded = true;

        completeStartup();
        return;
    }

    auto const backupFile = getBackupFile();
    if(backupFile.existsAsFile())
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::QuestionIcon)
                                 .withTitle(juce::translate("Do you want to restore your document?"))
                                 .withMessage(juce::translate("The application unexpectedly quit. Do you want to restore the last saved state of the document before this?"))
                                 .withButton(juce::translate("Restore"), 1)
                                 .withButton(juce::translate("Ignore"), 0);

        juce::WeakReference<Instance> weakReference(this);
        juce::AlertWindow::showAsync(options, [=, this](int result)
                                     {
                                         if(weakReference.get() == nullptr)
                                         {
                                             return;
                                         }
                                         if(result == 0)
                                         {
                                             mDocumentFileBased->addChangeListener(this);
                                             if(previousFile.existsAsFile())
                                             {
                                                 MiscDebug("Application", "Reopening last document...");
                                                 FileManager::openDocumentFile(previousFile);
                                             }
                                         }
                                         else
                                         {
                                             MiscDebug("Application", "Restoring backup document...");
                                             auto const loadResult = mDocumentFileBased->loadBackup(backupFile);
                                             MiscWeakAssert(!loadResult.failed());
                                             if(!loadResult.failed())
                                             {
                                                 mApplicationAccessor->setAttr<AttrType::currentDocumentFile>(backupFile, NotificationType::synchronous);
                                             }
                                             mDocumentFileBased->addChangeListener(this);
                                         }
                                         completeStartup();
                                     });
    }
    else
    {
        mDocumentFileBased->addChangeListener(this);
        if(previousFile.existsAsFile())
        {
            MiscDebug("Application", "Reopening last document...");
            FileManager::openDocumentFile(previousFile);
        }
        completeStartup();
    }
    mStartupFilesAreLoaded = true;
}

juce::File Application::Instance::findCrashReport(juce::Time const& previousSessionTime)
{
    // A crash report of the application more recent than the end of the previous session means that the previous session crashed
    juce::Array<juce::File> crashReports;
#if JUCE_MAC
    auto const reportsDir = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Logs/DiagnosticReports");
    crashReports = reportsDir.findChildFiles(juce::File::findFiles, false, "Partiels-*.ips;Partiels_*.crash");
#elif JUCE_WINDOWS
    // Windows Error Reporting saves a report in the queue (until it is sent) or in the archive, and a dump if the
    // LocalDumps key of the application is defined in the registry (by the installers)
    auto const appDataDir = juce::File::getSpecialLocation(juce::File::windowsLocalAppData);
    auto const windowsDir = appDataDir.getChildFile("Microsoft\\Windows");
    for(auto const& reportsDir : {windowsDir.getChildFile("WER\\ReportQueue"), windowsDir.getChildFile("WER\\ReportArchive")})
    {
        for(auto const& reportDirectory : reportsDir.findChildFiles(juce::File::findDirectories, false, "AppCrash_Partiels.exe_*"))
        {
            crashReports.add(reportDirectory.getChildFile("Report.wer"));
        }
    }
    crashReports.addArray(appDataDir.getChildFile("CrashDumps").findChildFiles(juce::File::findFiles, false, "Partiels.exe.*.dmp"));
#elif JUCE_LINUX
    crashReports.add(getCrashReportFile());
#endif
    crashReports.removeIf([&](auto const& file)
                          {
                              return !file.existsAsFile() || file.getLastModificationTime() <= previousSessionTime;
                          });
    // The most recent report is sent, a dump being preferred because it contains the backtraces of all the threads
    auto const crashReport = std::max_element(crashReports.begin(), crashReports.end(), [](auto const& lhs, auto const& rhs)
                                              {
                                                  return std::make_tuple(lhs.hasFileExtension("dmp"), lhs.getLastModificationTime()) < std::make_tuple(rhs.hasFileExtension("dmp"), rhs.getLastModificationTime());
                                              });
    return crashReport != crashReports.end() ? *crashReport : juce::File{};
}

void Application::Instance::completeStartup()
{
    // The report is cleared so that the user is asked only once
    auto const crashReport = std::exchange(mCrashReport, {});
    if(!crashReport.existsAsFile())
    {
        if(mApplicationAccessor->getAttr<AttrType::autoUpdate>())
        {
            checkForNewVersion(false, false);
        }
        return;
    }

    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::WarningIcon)
                             .withTitle(juce::translate("The application crashed during the previous session"))
                             .withMessage(juce::translate("Do you want to send the crash report to the developers to help them fix the problem? An email will be prepared in your email application and the report will be shown in the file browser so that you can attach it to the email before sending it."))
                             .withButton(juce::translate("Send the report"), 1)
                             .withButton(juce::translate("Ignore"), 0);

    juce::WeakReference<Instance> weakReference(this);
    juce::AlertWindow::showAsync(options, [=, this](int result)
                                 {
                                     if(weakReference.get() == nullptr)
                                     {
                                         return;
                                     }
                                     if(result == 1)
                                     {
                                         // The report is shown in the file browser, then the email is prepared after a delay: the system
                                         // only brings to front the last application requested, so if both were requested at the same time,
                                         // the file browser would remain behind the application (the email application ending up in front)
                                         crashReport.revealToUser();
                                         juce::String body;
                                         body << juce::translate("Please attach the crash report FLNAME to this email and describe what you were doing when the application crashed:").replace("FLNAME", crashReport.getFileName());
                                         body << juce::newLine << juce::newLine << juce::newLine;
                                         body << getApplicationName() << " v" << getApplicationVersion() << " (" << PARTIELS_BUILD_ID << ") - " << juce::SystemStats::getOperatingSystemName() << juce::newLine;
                                         auto const url = juce::URL("mailto:partiels-dev@ircam.fr").withParameter("subject", juce::String("Partiels crash report (VERSION)").replace("VERSION", getApplicationVersion())).withParameter("body", body);
                                         juce::Timer::callAfterDelay(500, [crashReport, url]()
                                                                     {
                                                                         if(!url.launchInDefaultBrowser())
                                                                         {
                                                                             auto const failureOptions = juce::MessageBoxOptions()
                                                                                                             .withIconType(juce::AlertWindow::WarningIcon)
                                                                                                             .withTitle(juce::translate("The email application cannot be opened"))
                                                                                                             .withMessage(juce::translate("Please send the crash report FLNAME to partiels-dev@ircam.fr.").replace("FLNAME", crashReport.getFullPathName()))
                                                                                                             .withButton(juce::translate("Ok"), 0);
                                                                             juce::AlertWindow::showAsync(failureOptions, nullptr);
                                                                         }
                                                                     });
                                     }
                                     if(mApplicationAccessor->getAttr<AttrType::autoUpdate>())
                                     {
                                         checkForNewVersion(false, false);
                                     }
                                 });
}

void Application::Instance::checkPluginsQuarantine()
{
#if JUCE_MAC
    auto& pluginListAcsr = getPluginListAccessor();
    if(pluginListAcsr.getAttr<PluginList::AttrType::quarantineMode>() != PluginList::QuarantineMode::force)
    {
        return;
    }
    auto files = PluginList::findLibrariesInQuarantine(pluginListAcsr);
    if(files.empty())
    {
        return;
    }
    juce::String pluginNames;
    for(auto const& file : files)
    {
        pluginNames += file.getFullPathName() + "\n";
    }
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::WarningIcon)
                             .withTitle(juce::translate("Some plugins may not be loaded due to macOS quarantine!"))
                             .withMessage(juce::translate("Partiels can attempt to remove the plugins from quarantine. Would you like to proceed or ignore the plugins in quarantine?\n PLUGINLLIST").replace("PLUGINLLIST", pluginNames))
                             .withButton(juce::translate("Proceed"), 1)
                             .withButton(juce::translate("Ignore"), 0);
    mIsPluginListReady = false;
    juce::WeakReference<Instance> weakReference(this);
    juce::AlertWindow::showAsync(options, [this, weakReference, files](int result)
                                 {
                                     if(weakReference.get() == nullptr)
                                     {
                                         return;
                                     }
                                     if(result != 0 && PluginList::removeLibrariesFromQuarantine(files))
                                     {
                                         Instance::get().getPluginListAccessor().sendSignal(PluginList::SignalType::rescan, {true}, NotificationType::synchronous);
                                     }
                                     mIsPluginListReady = true;
                                 });
#endif
}

void Application::Instance::checkForNewVersion(bool useActiveVersionOnly, bool warnIfUpToDate)
{
    mDownloader->launch({"https://api.github.com/repos/Ircam-Partiels/Partiels/releases?per_page=30"}, {"Accept: application/vnd.github+json\nX-GitHub-Api-Version: 2022-11-28"}, [=](juce::File file)
                        {
                            // The current version includes the pre-release suffix of the build tag (for example 3.0.0-beta14)
                            static auto const currentVersion = []()
                            {
                                auto const buildVersion = Release::Version::fromString(PARTIELS_BUILD_TAG);
                                return buildVersion.isValid() ? buildVersion : Release::Version::fromString(ProjectInfo::versionString);
                            }();
                            auto& applicationAcsr = Instance::get().getApplicationAccessor();
                            auto const checkVersion = Release::Version::fromString(applicationAcsr.getAttr<AttrType::lastVersion>());
                            auto const usedVersion = useActiveVersionOnly ? currentVersion : std::max(checkVersion, currentVersion);
                            auto const releases = Release::parseList(file.loadFileAsString(), applicationAcsr.getAttr<AttrType::includePreReleases>());
                            auto const upstreamRelease = releases.empty() ? Release::Info{} : releases.front();
                            Tools::notifyForNewVersion(upstreamRelease.version, usedVersion, warnIfUpToDate, ProjectInfo::projectName, ProjectInfo::projectName, [=](int result)
                                                       {
                                                           if(!upstreamRelease.version.isValid())
                                                           {
                                                               return;
                                                           }
                                                           if(result != 0)
                                                           {
                                                               Instance::get().getApplicationAccessor().setAttr<AttrType::lastVersion>(upstreamRelease.version.toString(), NotificationType::synchronous);
                                                           }
                                                           if(result == 1)
                                                           {
                                                               juce::URL(upstreamRelease.pageUrl.isNotEmpty() ? upstreamRelease.pageUrl : juce::String("https://github.com/Ircam-Partiels/Partiels/releases")).launchInDefaultBrowser();
                                                           }
                                                       });
                        });
}

void Application::Instance::darkModeSettingChanged()
{
    updateLookAndFeel();
}

void Application::Instance::updateLookAndFeel()
{
    mLookAndFeel->setColourChart(getColourChart());
    juce::LookAndFeel::setDefaultLookAndFeel(mLookAndFeel.get());
    if(mMainMenuModel != nullptr)
    {
        mMainMenuModel->menuItemsChanged();
    }
    if(auto* modalComponentManager = juce::ModalComponentManager::getInstance())
    {
        for(int i = 0; i < modalComponentManager->getNumModalComponents(); ++i)
        {
            if(auto* resizableWindow = dynamic_cast<juce::ResizableWindow*>(modalComponentManager->getModalComponent(i)))
            {
                resizableWindow->setBackgroundColour(mLookAndFeel->findColour(juce::ResizableWindow::ColourIds::backgroundColourId));
            }
        }
    }
}

juce::Component const* Document::Exporter::getPlotComponent(juce::String const& identifier)
{
    auto* window = Application::Instance::get().getWindow();
    if(identifier.isEmpty() || window == nullptr)
    {
        return {};
    }
    return window->getInterface().getPlot(identifier);
}

ANALYSE_FILE_END
