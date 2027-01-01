#include "AnlApplicationExporter.h"
#include "../Document/AnlDocumentTools.h"
#include "../Group/AnlGroupExporter.h"
#include "../Track/AnlTrackExporter.h"
#include "../Track/AnlTrackTools.h"
#include "AnlApplicationInstance.h"

ANALYSE_FILE_BEGIN

Application::ExporterContent::ExporterContent()
: mExporterPanel(Instance::get().getDocumentAccessor(), true, true)
, mPropertyExport(juce::translate("Export"), juce::translate("Export the results"), [this]()
                  {
                      if(mProcess.valid())
                      {
                          mShoulAbort.store(true);
                          mPropertyExport.entry.setButtonText(juce::translate("Aborting..."));
                          mPropertyExport.entry.setTooltip(juce::translate("Aborting the export..."));
                          mPropertyExport.setEnabled(false);
                      }
                      else
                      {
                          exportToFile();
                      }
                  })
{
    addAndMakeVisible(mExporterPanel);
    addAndMakeVisible(mPropertyExport);
    mPropertyExport.entry.addShortcut(juce::KeyPress(juce::KeyPress::returnKey));
    addAndMakeVisible(mLoadingIcon);
    mComponentListener.onComponentResized = [this](juce::Component const&)
    {
        resized();
    };
    mComponentListener.attachTo(mExporterPanel);

    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::windowState:
            case AttrType::recentlyOpenedFilesList:
            case AttrType::currentDocumentFile:
            case AttrType::defaultTemplateFile:
            case AttrType::quickExportDirectory:
            case AttrType::currentTranslationFile:
            case AttrType::colourMode:
            case AttrType::showInfoBubble:
            case AttrType::adaptationToSampleRate:
            case AttrType::silentFileManagement:
            case AttrType::desktopGlobalScaleFactor:
            case AttrType::routingMatrix:
            case AttrType::autoUpdate:
            case AttrType::includePreReleases:
            case AttrType::lastVersion:
            case AttrType::timeZoomAnchorOnPlayhead:
            case AttrType::globalGraphicPreset:
            case AttrType::ignoreTimeSelectionDuringQuickExport:
            case AttrType::preserveFullDurationWhenEditing:
            case AttrType::showTooltipBubble:
            case AttrType::pitchNotation:
            case AttrType::playbackToggleMode:
            case AttrType::pluginListPanelState:
            case AttrType::pluginListWindowState:
            case AttrType::neuralyzerPanelState:
            case AttrType::neuralyzerWindowState:
                break;
            case AttrType::exportOptions:
            {
                mExporterPanel.setOptions(acsr.getAttr<AttrType::exportOptions>(), juce::NotificationType::dontSendNotification);
                updateExportButton();
            }
            break;
        }
    };

    mExporterPanel.onOptionsChanged = [this]()
    {
        auto& acsr = Instance::get().getApplicationAccessor();
        acsr.setAttr<AttrType::exportOptions>(mExporterPanel.getOptions(), NotificationType::synchronous);
    };

    mExporterPanel.onSelectionChanged = [this]()
    {
        updateExportButton();
    };

    auto& acsr = Instance::get().getApplicationAccessor();
    acsr.addListener(mListener, NotificationType::synchronous);
    setSize(300, 200);
}

Application::ExporterContent::~ExporterContent()
{
    auto& acsr = Instance::get().getApplicationAccessor();
    acsr.removeListener(mListener);
    mComponentListener.detachFrom(mExporterPanel);
    if(mProcess.valid())
    {
        [[maybe_unused]] auto const result = mProcess.get();
    }
}

void Application::ExporterContent::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    mExporterPanel.setBounds(bounds.removeFromTop(mExporterPanel.getHeight()));
    mPropertyExport.setBounds(bounds.removeFromTop(mPropertyExport.getHeight()));
    mLoadingIcon.setBounds(bounds.removeFromTop(22).withSizeKeepingCentre(22, 22));
    setSize(bounds.getWidth(), bounds.getY() + 2);
}

void Application::ExporterContent::exportToFile()
{
    auto const& acsr = Instance::get().getApplicationAccessor();
    auto const& options = acsr.getAttr<AttrType::exportOptions>();
    auto const& documentAcsr = Instance::get().getDocumentAccessor();
    auto const identifiers = mExporterPanel.getSelectedIdentifiers();
    auto const timeRange = mExporterPanel.getTimeRange();
    // A group is exported as a single image (overlay) but as one file per track with text formats
    auto const numFiles = options.useImageFormat() ? identifiers.size() : Document::Exporter::getNumFilesToExport(documentAcsr, identifiers);
    auto const useDirectory = numFiles > 1_z;

    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Export as FORMATNAME").replace("FORMATNAME", options.getFormatName()), juce::File{}, useDirectory ? "" : options.getFormatWilcard());
    using Flags = juce::FileBrowserComponent::FileChooserFlags;
    auto const fcFlags = useDirectory ? (Flags::canSelectDirectories | Flags::openMode) : (Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting);
    mFileChooser->launchAsync(fcFlags, [=, this](juce::FileChooser const& fileChooser)
                              {
                                  auto const results = fileChooser.getResults();
                                  if(results.isEmpty())
                                  {
                                      return;
                                  }
                                  MiscWeakAssert(!mProcess.valid());
                                  if(mProcess.valid())
                                  {
                                      return;
                                  }

                                  mLoadingIcon.setActive(true);
                                  juce::MouseCursor::showWaitCursor();

                                  mExporterPanel.setEnabled(false);
                                  mPropertyExport.entry.setButtonText(juce::translate("Abort"));
                                  mPropertyExport.entry.setTooltip(juce::translate("Abort the export"));

                                  mShoulAbort.store(false);
                                  mProcess = std::async([=, this, file = results.getFirst()]() -> ProcessResult
                                                        {
                                                            juce::Thread::setCurrentThreadName("ExporterContent");
                                                            auto const result = Document::Exporter::exportTo(Instance::get().getDocumentAccessor(), file, timeRange, {}, "", identifiers, options, mShoulAbort);
                                                            triggerAsyncUpdate();
                                                            if(result.failed())
                                                            {
                                                                return std::make_tuple(AlertWindow::MessageType::warning, juce::translate("Export as FORMATNAME failed!").replace("FORMATNAME", options.getFormatName()), result.getErrorMessage());
                                                            }
                                                            return std::make_tuple(AlertWindow::MessageType::info, juce::translate("Export as FORMATNAME succeeded!").replace("FORMATNAME", options.getFormatName()), juce::translate("The analyses have been exported as FORMATNAME to FILENAME.").replace("FORMATNAME", options.getFormatName()).replace("FILENAME", file.getFullPathName()));
                                                        });
                              });
}

void Application::ExporterContent::updateExportButton()
{
    // The button is used to abort the export while the export is running
    if(mProcess.valid())
    {
        return;
    }
    auto const isProcessing = mExporterPanel.isProcessing();
    mPropertyExport.setEnabled(!isProcessing && mExporterPanel.getOptions().isValid() && !mExporterPanel.getSelectedIdentifiers().empty());
    mPropertyExport.entry.setButtonText(isProcessing ? juce::translate("Analyses in progress...") : juce::translate("Export"));
    mPropertyExport.entry.setTooltip(isProcessing ? juce::translate("The export will be available once the analyses of the selected items are complete") : juce::translate("Export the results"));
}

void Application::ExporterContent::handleAsyncUpdate()
{
    mExporterPanel.setEnabled(true);
    mShoulAbort.store(false);
    mLoadingIcon.setActive(false);
    juce::MouseCursor::hideWaitCursor();
    MiscWeakAssert(mProcess.valid());
    if(!mProcess.valid())
    {
        updateExportButton();
        return;
    }
    auto const result = mProcess.get();
    updateExportButton();
    auto const options = juce::MessageBoxOptions()
                             .withIconType(static_cast<juce::MessageBoxIconType>(std::get<0>(result)))
                             .withTitle(std::get<1>(result))
                             .withMessage(std::get<2>(result))
                             .withButton(juce::translate("Ok"), 0);
    juce::AlertWindow::showAsync(options, nullptr);
}

bool Application::ExporterContent::canCloseWindow() const
{
    return !mLoadingIcon.isActive();
}

void Application::ExporterContent::updateItems()
{
    if(mExporterPanel.getSelectedIdentifiers().empty())
    {
        mExporterPanel.setSelectedIdentifiers(mExporterPanel.getDefaultSelectedIdentifiers(), juce::NotificationType::dontSendNotification);
    }
    updateExportButton();
}

Application::ExporterPanel::ExporterPanel()
: HideablePanelTyped<ExporterContent>(juce::translate("Export..."))
{
}

void Application::ExporterPanel::askToHide(std::function<void(bool)> callback)
{
    // The panel remains displayed while the process is running, otherwise the interface could be recreated (by changing the
    // language) and would wait for the process that itself waits for the message thread
    if(callback != nullptr)
    {
        callback(mContent.canCloseWindow());
    }
}

bool Application::ExporterPanel::escapeKeyPressed()
{
    if(!mContent.canCloseWindow())
    {
        return false;
    }
    hide();
    return true;
}

void Application::ExporterPanel::setVisible(bool shouldBeVisible)
{
    if(shouldBeVisible)
    {
        mContent.updateItems();
    }
    HideablePanelTyped<ExporterContent>::setVisible(shouldBeVisible);
}

ANALYSE_FILE_END
