#include "AnlTrackPropertyProcessorSection.h"
#include "../Plugin/AnlPluginTools.h"
#include "AnlTrackExporter.h"
#include "AnlTrackTools.h"

ANALYSE_FILE_BEGIN

static juce::StringArray getWindowTypeNames()
{
    juce::StringArray names;
    for(auto const& name : magic_enum::enum_names<Plugin::WindowType>())
    {
        names.add(juce::String(std::string(name)).upToLastOccurrenceOf("Window", false, false));
    }
    return names;
}

static juce::StringArray getBlockSizeNames()
{
    return {"8", "16", "32", "64", "128", "256", "512", "1024", "2048", "4096", "8192", "16384"};
}

Track::PropertyProcessorSection::PropertyProcessorSection(Director& director, PresetList::Accessor& presetListAcsr)
: mDirector(director)
, mPresetListAccessor(presetListAcsr)
, mPropertyResultsFile(juce::translate("Results File"), juce::translate("The path of the results file"), [this]()
                       {
                           auto const file = mAccessor.getAttr<AttrType::file>();
                           if(juce::Desktop::getInstance().getMainMouseSource().getCurrentModifiers().isCtrlDown())
                           {
                               if(!Tools::hasPluginKey(mAccessor))
                               {
                                   getLookAndFeel().playAlertSound();
                               }
                               else
                               {
                                   mDirector.askToRemoveFile();
                               }
                           }
                           else if(file.file.existsAsFile())
                           {
                               file.file.revealToUser();
                           }
                           else if(file.file != juce::File{})
                           {
                               mDirector.askToReloadFile("The file cannot be found!");
                           }
                       })
, mPropertyWindowType(juce::translate("Window Type"), juce::translate("The window type of the FFT used by the track."), "", getWindowTypeNames(), [&](size_t index)
                      {
                          setWindowType(static_cast<Plugin::WindowType>(index));
                      })
, mPropertyBlockSize(juce::translate("Block Size"), juce::translate("The block size used by the track."), "samples", getBlockSizeNames(), [&](size_t index)
                     {
                         juce::ignoreUnused(index);
                         auto const newValue = mPropertyBlockSize.entry.getText().getIntValue();
                         setBlockSize(static_cast<size_t>(std::clamp(newValue, 1, 65536)));
                     })
, mPropertyStepSize(juce::translate("Step Size"), juce::translate("The step size (overlapping) used by the track."), "x", {}, [&](size_t index)
                    {
                        juce::ignoreUnused(index);
                        auto const newValue = mPropertyStepSize.entry.getText().getIntValue();
                        setStepSize(static_cast<size_t>(std::clamp(newValue, 1, 65536)));
                    })
, mPropertyUseInputResultsExtraThresholds(juce::translate("Use Input Track Extra Thresholds"), juce::translate("Apply extra threshold filters to input results before preprocessing."), [this](bool state)
                                          {
                                              setUseInputResultsExtraThresholds(state);
                                          })
, mPropertyPreset(juce::translate("Preset"), juce::translate("The processor preset of the track"), "", {}, [&]([[maybe_unused]] size_t index)
                  {
                      auto const selectedId = mPropertyPreset.entry.getSelectedId();
                      switch(selectedId)
                      {
                          case MenuPresetId::factoryPresetId:
                          {
                              restoreDefaultPreset();
                              break;
                          }
                          case MenuPresetId::customPresetId:
                          {
                              // Ignore (custom)
                              updateState();
                              break;
                          }
                          case MenuPresetId::loadPresetId:
                          {
                              loadPreset();
                              break;
                          }
                          case MenuPresetId::savePresetId:
                          {
                              savePreset();
                              break;
                          }
                          case MenuPresetId::saveDefaultPresetId:
                          {
                              saveAsDefaultPreset();
                              break;
                          }
                          case MenuPresetId::deleteDefaultPresetId:
                          {
                              deleteDefaultPreset();
                              break;
                          }
                          default:
                          {
                              changePreset(selectedId);
                              break;
                          }
                      };
                  })
{
    mPropertyBlockSize.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyBlockSize.entry.getProperties(), {1.0, 65536.0}, 1.0, 0, "samples");
    mPropertyStepSize.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyStepSize.entry.getProperties(), {1.0, 65536.0}, 1.0, 0, "samples");

    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::voiceLink:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::description:
            case AttrType::file:
            {
                auto const& description = acsr.getAttr<AttrType::description>();
                auto const file = acsr.getAttr<AttrType::file>();
                mPropertyResultsFile.entry.setButtonText(file.file.getFileName());
                mPropertyResultsFile.entry.setTooltip(file.file.getFullPathName());
                mPropertyResultsFileInfo.setVisible(file.file != juce::File{});
                mPropertyResultsFile.setVisible(file.file != juce::File{});
                auto const hasPlugin = Tools::hasPluginKey(acsr);
                mPropertyPreset.setVisible(hasPlugin);

                mPropertyWindowType.setEnabled(hasPlugin);
                mPropertyBlockSize.setEnabled(hasPlugin);
                mPropertyStepSize.setEnabled(hasPlugin);

                mPropertyWindowType.setVisible(Tools::supportsWindowType(acsr));
                mPropertyBlockSize.setVisible(Tools::supportsBlockSize(acsr));
                mPropertyStepSize.setVisible(Tools::supportsStepSize(acsr));

                // The properties are only recreated if their description changed to preserve the keyboard focus
                juce::WeakReference<juce::Component> weakReference(this);
                auto const hasFile = file.file != juce::File{};
                auto const applyTrack = [=, this](auto const& input, juce::String const& trackId)
                {
                    if(weakReference.get() == nullptr)
                    {
                        return;
                    }
                    setInputTrack(input.identifier, trackId);
                    updateState();
                };
                auto const inputs = hasFile ? std::vector<Plugin::Input>{} : description.inputs;
                decltype(mPropertyInputTracks) inputProperties;
                for(auto const& input : inputs)
                {
                    auto& property = inputProperties[input];
                    auto it = mPropertyInputTracks.find(input);
                    if(it != mPropertyInputTracks.end() && it->first == input)
                    {
                        property = std::move(it->second);
                    }
                    else
                    {
                        property = std::make_unique<Plugin::InputProperty>(input, applyTrack);
                        addAndMakeVisible(property.get());
                    }
                }
                mPropertyInputTracks = std::move(inputProperties);
                mPropertyUseInputResultsExtraThresholds.setVisible(!mPropertyInputTracks.empty() && !hasFile);

                auto const applyValue = [=, this](auto const& parameter, float value)
                {
                    if(weakReference.get() == nullptr)
                    {
                        return;
                    }
                    applyParameterValue(parameter, value);
                };
                decltype(mParameterProperties) parameterProperties;
                for(auto const& parameter : description.parameters)
                {
                    auto it = std::find_if(mParameterProperties.begin(), mParameterProperties.end(), [&](auto const& property)
                                           {
                                               return property.first == parameter && property.second != nullptr;
                                           });
                    std::unique_ptr<juce::Component> property;
                    if(it != mParameterProperties.end())
                    {
                        property = std::move(it->second);
                    }
                    else
                    {
                        property = Plugin::Tools::createProperty(parameter, applyValue);
                        addAndMakeVisible(property.get());
                    }
                    property->setEnabled(hasPlugin);
                    parameterProperties.emplace_back(parameter, std::move(property));
                }
                mParameterProperties = std::move(parameterProperties);

                // The number of voices is changed by the document because it adds or removes linked tracks
                // (the property is only recreated if the descriptor changed to preserve the keyboard focus)
                auto const showVoices = description.hasVoices() && mDirector.isLinked();
                if(!showVoices || mVoiceProperty == nullptr || mVoiceDescriptor != description.voiceDescriptor)
                {
                    if(mVoiceProperty != nullptr)
                    {
                        removeChildComponent(mVoiceProperty.get());
                        mVoiceProperty.reset();
                    }
                    mVoiceDescriptor = description.voiceDescriptor;
                    if(showVoices)
                    {
                        mVoiceProperty = Plugin::Tools::createProperty(mVoiceDescriptor, [=, this]([[maybe_unused]] auto const& parameter, float value)
                                                                       {
                                                                           if(weakReference.get() == nullptr)
                                                                           {
                                                                               return;
                                                                           }
                                                                           mDirector.requestVoiceCount(static_cast<size_t>(std::max(std::round(value), 1.0f)));
                                                                           // The displayed value is updated after the change that is performed
                                                                           // asynchronously (and that can be clamped or rejected)
                                                                           juce::MessageManager::callAsync([=, this]()
                                                                                                           {
                                                                                                               if(weakReference.get() != nullptr)
                                                                                                               {
                                                                                                                   updateState();
                                                                                                               }
                                                                                                           });
                                                                       });
                        addAndMakeVisible(mVoiceProperty.get());
                    }
                }

                auto const& programs = acsr.getAttr<AttrType::description>().programs;
                mPropertyPreset.entry.clear(juce::NotificationType::dontSendNotification);

                mPropertyPreset.entry.addItem(juce::translate("Factory"), MenuPresetId::factoryPresetId);
                mPropertyPreset.entry.addItem(juce::translate("Custom"), MenuPresetId::customPresetId);
                mPropertyPreset.entry.setItemEnabled(MenuPresetId::customPresetId, false);
                mPropertyPreset.entry.addSeparator();
                juce::StringArray items;
                for(auto const& program : programs)
                {
                    auto const name = Format::withFirstCharUpperCase(program.first);
                    items.add(juce::String(name));
                }
                mPropertyPreset.entry.addItemList(items, MenuPresetId::pluginPresetId);
                mPropertyPreset.entry.addSeparator();
                mPropertyPreset.entry.addItem(juce::translate("Load processor track preset..."), MenuPresetId::loadPresetId);
                mPropertyPreset.entry.addItem(juce::translate("Save processor track preset..."), MenuPresetId::savePresetId);
                mPropertyPreset.entry.addSeparator();
                mPropertyPreset.entry.addItem(juce::translate("Save as default processor preset for track"), MenuPresetId::saveDefaultPresetId);
                mPropertyPreset.entry.addItem(juce::translate("Delete the default processor preset for the track"), MenuPresetId::deleteDefaultPresetId);
                resized();
                [[fallthrough]];
            }
            case AttrType::voiceCounts:
            case AttrType::state:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::sampleRate:
            {
                // The values of the alias parameters also depend on the sample rate
                updateState();
            }
            break;
            case AttrType::fileDescription:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::name:
            case AttrType::graphics:
            case AttrType::processing:
            case AttrType::warnings:
            case AttrType::graphicsSettings:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::height:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::focused:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomLogScale:
                break;
        }
    };

    mHierarchyListener.onHierarchyChanged = [this]([[maybe_unused]] HierarchyManager const& hierarchyManager)
    {
        if(!mAccessor.getAttr<AttrType::description>().inputs.empty())
        {
            updateState();
        }
    };

    addAndMakeVisible(mPropertyResultsFileInfo);
    addAndMakeVisible(mPropertyResultsFile);
    addAndMakeVisible(mPropertyWindowType);
    addAndMakeVisible(mPropertyBlockSize);
    addAndMakeVisible(mPropertyStepSize);
    addAndMakeVisible(mPropertyUseInputResultsExtraThresholds);
    addAndMakeVisible(mPropertyPreset);
    addAndMakeVisible(mProgressBarAnalysis);

    mProgressBarAnalysis.setSize(300, 36);
    mPropertyResultsFileInfo.setText(juce::translate("Analysis results were loaded from a file."), juce::NotificationType::dontSendNotification);
    mPropertyResultsFileInfo.setSize(300, 24);
    mAccessor.addListener(mListener, NotificationType::synchronous);
    mDirector.getHierarchyManager().addHierarchyListener(mHierarchyListener, NotificationType::synchronous);
}

Track::PropertyProcessorSection::~PropertyProcessorSection()
{
    mDirector.getHierarchyManager().removeHierarchyListener(mHierarchyListener);
    mAccessor.removeListener(mListener);
}

void Track::PropertyProcessorSection::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    auto setBounds = [&](juce::Component& component)
    {
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromTop(component.getHeight()));
        }
    };
    setBounds(mPropertyResultsFileInfo);
    setBounds(mPropertyResultsFile);
    setBounds(mPropertyWindowType);
    setBounds(mPropertyBlockSize);
    setBounds(mPropertyStepSize);
    for(auto& property : mPropertyInputTracks)
    {
        setBounds(*property.second.get());
    }
    setBounds(mPropertyUseInputResultsExtraThresholds);
    if(mVoiceProperty != nullptr)
    {
        setBounds(*mVoiceProperty.get());
    }
    for(auto& property : mParameterProperties)
    {
        setBounds(*property.second.get());
    }
    setBounds(mPropertyPreset);
    setBounds(mProgressBarAnalysis);
    setSize(getWidth(), bounds.getY());
}

void Track::PropertyProcessorSection::askToModifyProcessor(std::function<bool(bool)> prepare, std::function<void(void)> perform)
{
    auto const file = mAccessor.getAttr<AttrType::file>();
    auto const& key = mAccessor.getAttr<AttrType::key>();
    MiscWeakAssert(!key.identifier.empty() && !key.feature.empty());
    if(!file.isEmpty() && !key.identifier.empty() && !key.feature.empty())
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::WarningIcon)
                                 .withTitle(juce::translate("Plugin results are locked!"))
                                 .withMessage(juce::translate("The plugin analysis results were modified, consolidated or loaded from a file. Do you want to detach the file to modify the parameters and restart the analysis?"))
                                 .withButton(juce::translate("Detach the file"), 1)
                                 .withButton(juce::translate("Cancel changes"), 0);
        juce::WeakReference<juce::Component> weakReference(this);
        juce::AlertWindow::showAsync(options, [=, this](auto result)
                                     {
                                         if(weakReference.get() == nullptr)
                                         {
                                             return;
                                         }
                                         auto const hasChanged = result == 1;
                                         MiscWeakAssert(prepare != nullptr);
                                         if(prepare != nullptr && prepare(hasChanged))
                                         {
                                             mAccessor.setAttr<AttrType::warnings>(WarningType::none, NotificationType::synchronous);
                                             mAccessor.setAttr<AttrType::results>(Results{}, NotificationType::synchronous);
                                             mAccessor.setAttr<AttrType::file>(FileInfo{}, NotificationType::synchronous);
                                             MiscWeakAssert(perform != nullptr);
                                             if(perform != nullptr)
                                             {
                                                 perform();
                                             }
                                         }
                                         updateState();
                                     });
    }
    else
    {
        MiscWeakAssert(prepare != nullptr);
        if(prepare != nullptr && prepare(true))
        {
            MiscWeakAssert(perform != nullptr);
            if(perform != nullptr)
            {
                perform();
            }
        }
        updateState();
    }
}

void Track::PropertyProcessorSection::applyParameterValue(Plugin::Parameter const& parameter, float value)
{
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             MiscWeakAssert(value >= parameter.minValue && value <= parameter.maxValue);
                             auto const state = mDirector.getStateWithParameterValue(parameter.identifier, std::clamp(value, parameter.minValue, parameter.maxValue));
                             mAccessor.setAttr<AttrType::state>(state, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track property"));
                         });
}

void Track::PropertyProcessorSection::setInputTrack(juce::String const& inputIdentifier, juce::String const& trackIdentifier)
{
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             auto inputs = mAccessor.getAttr<AttrType::inputs>();
                             inputs[inputIdentifier] = trackIdentifier;
                             mAccessor.setAttr<AttrType::inputs>(inputs, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's input"));
                         });
}

void Track::PropertyProcessorSection::setUseInputResultsExtraThresholds(bool state)
{
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             mAccessor.setAttr<AttrType::useInputResultsExtraThresholds>(state, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Toggle input extra thresholds"));
                         });
}

void Track::PropertyProcessorSection::setWindowType(Plugin::WindowType const& windowType)
{
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             auto state = mAccessor.getAttr<AttrType::state>();
                             state.windowType = windowType;
                             mAccessor.setAttr<AttrType::state>(state, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's window type"));
                         });
}

void Track::PropertyProcessorSection::setBlockSize(size_t const blockSize)
{
    auto const currentBlockSize = mAccessor.getAttr<AttrType::state>().blockSize;
    if(currentBlockSize == blockSize)
    {
        updateState();
        return;
    }
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             auto state = mAccessor.getAttr<AttrType::state>();
                             auto const overlapping = static_cast<double>(state.blockSize) / static_cast<double>(state.stepSize);
                             state.blockSize = blockSize;
                             auto const defaultStep = mAccessor.getAttr<AttrType::description>().defaultState.stepSize;
                             if(defaultStep == 0_z)
                             {
                                 state.stepSize = state.blockSize;
                             }
                             else
                             {
                                 state.stepSize = static_cast<size_t>(std::round(static_cast<double>(state.blockSize) / overlapping));
                             }
                             mAccessor.setAttr<AttrType::state>(state, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's block size"));
                         });
}

void Track::PropertyProcessorSection::setStepSize(size_t const stepSize)
{
    auto const currentStepSize = mAccessor.getAttr<AttrType::state>().stepSize;
    if(currentStepSize == stepSize)
    {
        updateState();
        return;
    }
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             auto state = mAccessor.getAttr<AttrType::state>();
                             state.stepSize = stepSize;
                             mAccessor.setAttr<AttrType::state>(state, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's step size"));
                         });
}

void Track::PropertyProcessorSection::restoreDefaultPreset()
{
    askToModifyProcessor([this](bool result)
                         {
                             if(result)
                             {
                                 mDirector.startAction();
                             }
                             return result;
                         },
                         [=, this]()
                         {
                             mAccessor.setAttr<AttrType::state>(mAccessor.getAttr<AttrType::description>().defaultState, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Restore track's default properties"));
                         });
}

void Track::PropertyProcessorSection::loadPreset()
{
    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Load processor preset from file..."), juce::File{}, App::getFileWildCardFor("preset"));
    using Flags = juce::FileBrowserComponent::FileChooserFlags;
    juce::WeakReference<juce::Component> weakReference(this);
    mFileChooser->launchAsync(Flags::openMode | Flags::canSelectFiles, [=, this](juce::FileChooser const& fileChooser)
                              {
                                  auto const results = fileChooser.getResults();
                                  if(weakReference.get() == nullptr)
                                  {
                                      return;
                                  }
                                  if(results.isEmpty())
                                  {
                                      updateState();
                                      return;
                                  }
                                  askToModifyProcessor([this](bool result)
                                                       {
                                                           if(result)
                                                           {
                                                               mDirector.startAction();
                                                           }
                                                           return result;
                                                       },
                                                       [=, this, file = results.getFirst()]()
                                                       {
                                                           auto const exportResult = Exporter::fromProcessorPreset(mAccessor, file);
                                                           if(exportResult.failed())
                                                           {
                                                               mDirector.endAction(ActionState::abort);
                                                               auto const options = juce::MessageBoxOptions()
                                                                                        .withIconType(juce::AlertWindow::WarningIcon)
                                                                                        .withTitle(juce::translate("Failed to load from processor preset file!"))
                                                                                        .withMessage(exportResult.getErrorMessage())
                                                                                        .withButton(juce::translate("Ok"), 0);
                                                               juce::AlertWindow::showAsync(options, nullptr);
                                                           }
                                                           else
                                                           {
                                                               mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's properties from processor preset file"));
                                                           }
                                                       });
                              });
}

void Track::PropertyProcessorSection::savePreset()
{
    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Save as processor preset..."), juce::File{}, App::getFileWildCardFor("preset"));
    using Flags = juce::FileBrowserComponent::FileChooserFlags;
    juce::WeakReference<juce::Component> weakReference(this);
    mFileChooser->launchAsync(Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting, [=, this](juce::FileChooser const& fileChooser)
                              {
                                  auto const results = fileChooser.getResults();
                                  if(weakReference.get() == nullptr)
                                  {
                                      return;
                                  }
                                  if(results.isEmpty())
                                  {
                                      updateState();
                                      return;
                                  }
                                  auto const result = Exporter::toProcessorPreset(mAccessor, results.getFirst());
                                  if(result.failed())
                                  {
                                      auto const options = juce::MessageBoxOptions()
                                                               .withIconType(juce::AlertWindow::WarningIcon)
                                                               .withTitle(juce::translate("Failed to save a processor preset file!"))
                                                               .withMessage(result.getErrorMessage())
                                                               .withButton(juce::translate("Ok"), 0);
                                      juce::AlertWindow::showAsync(options, nullptr);
                                  }
                                  updateState();
                              });
}

void Track::PropertyProcessorSection::changePreset(int presetId)
{
    auto const index = static_cast<size_t>(presetId - MenuPresetId::pluginPresetId);
    askToModifyProcessor([=, this](bool result)
                         {
                             auto const& programs = mAccessor.getAttr<AttrType::description>().programs;
                             MiscWeakAssert(index < programs.size());
                             auto const isValid = result && index < programs.size();
                             if(isValid)
                             {
                                 mDirector.startAction();
                             }
                             return isValid;
                         },
                         [=, this]()
                         {
                             auto const& programs = mAccessor.getAttr<AttrType::description>().programs;
                             MiscWeakAssert(index < programs.size());
                             if(index >= programs.size())
                             {
                                 mDirector.endAction(ActionState::abort, juce::translate("Apply track processor preset"));
                                 return;
                             }

                             auto const it = std::next(programs.cbegin(), static_cast<long>(index));
                             mAccessor.setAttr<AttrType::state>(it->second, NotificationType::synchronous);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Apply track processor preset"));
                         });
}

void Track::PropertyProcessorSection::saveAsDefaultPreset()
{
    auto preset = mPresetListAccessor.getAttr<PresetList::AttrType::processor>();
    preset[Tools::getPresetKey(mAccessor)] = mAccessor.getAttr<AttrType::state>();
    mPresetListAccessor.setAttr<PresetList::AttrType::processor>(preset, NotificationType::synchronous);
    updateState();
}

void Track::PropertyProcessorSection::deleteDefaultPreset()
{
    auto preset = mPresetListAccessor.getAttr<PresetList::AttrType::processor>();
    preset.erase(Tools::getPresetKey(mAccessor));
    mPresetListAccessor.setAttr<PresetList::AttrType::processor>(preset, NotificationType::synchronous);
    updateState();
}

void Track::PropertyProcessorSection::updateState()
{
    auto constexpr silent = juce::NotificationType::dontSendNotification;
    auto const description = mAccessor.getAttr<AttrType::description>();

    auto const& identifier = mAccessor.getAttr<AttrType::identifier>();
    for(auto& property : mPropertyInputTracks)
    {
        auto const& hierarchyManager = mDirector.getHierarchyManager();
        auto const otherTracks = hierarchyManager.getAvailableTracksFor(identifier, property.first.identifier);
        juce::StringPairArray availableInputs;
        for(auto const& otherTrack : otherTracks)
        {
            if(otherTrack.identifier.isNotEmpty() && otherTrack.group.isNotEmpty() && otherTrack.name.isNotEmpty())
            {
                availableInputs.set(otherTrack.identifier, otherTrack.group + ": " + otherTrack.name);
            }
        }
        auto const& inputs = mAccessor.getAttr<AttrType::inputs>();
        auto const key = juce::String{property.first.identifier};
        auto const selectedInput = inputs.count(key) > 0_z ? inputs.at(key) : juce::String{};
        property.second->setInputs(availableInputs, juce::StringArray{selectedInput});
    }
    mPropertyUseInputResultsExtraThresholds.entry.setToggleState(mAccessor.getAttr<AttrType::useInputResultsExtraThresholds>(), silent);

    auto const state = mAccessor.getAttr<AttrType::state>();
    mPropertyWindowType.entry.setSelectedId(static_cast<int>(state.windowType) + 1, silent);
    mPropertyBlockSize.entry.setEditableText(description.inputDomain == Plugin::InputDomain::TimeDomain);
    mPropertyBlockSize.entry.setText(juce::String(state.blockSize) + "samples", silent);
    mPropertyStepSize.entry.setEditableText(description.inputDomain == Plugin::InputDomain::TimeDomain);
    mPropertyStepSize.entry.clear(silent);
    for(int i = 1; static_cast<size_t>(i) <= state.blockSize; i *= 2)
    {
        mPropertyStepSize.entry.addItem(juce::String(i) + "samples", i);
    }
    mPropertyStepSize.entry.setText(juce::String(state.stepSize) + "samples", silent);

    // The values of the alias parameters are not part of the state (they depend on the real parameters)
    auto const aliasValues = mDirector.getAliasParameterValues();
    for(auto const& property : mParameterProperties)
    {
        auto const& values = property.first.isAlias ? aliasValues : state.parameters;
        auto const it = values.find(property.first.identifier);
        if(it != values.cend())
        {
            Plugin::Tools::setPropertyValue(*property.second.get(), property.first, {it->second}, silent);
        }
    }

    if(mVoiceProperty != nullptr && !description.voices.empty())
    {
        auto const& voiceCounts = mAccessor.getAttr<AttrType::voiceCounts>();
        auto const it = voiceCounts.find(description.voices.front());
        auto const voiceCount = it != voiceCounts.cend() ? it->second : description.voices.size();
        Plugin::Tools::setPropertyValue(*mVoiceProperty.get(), mVoiceDescriptor, {static_cast<float>(voiceCount)}, silent);
    }

    auto const key = Tools::getPresetKey(mAccessor);
    auto const& preset = mPresetListAccessor.getAttr<PresetList::AttrType::processor>();
    mPropertyPreset.entry.setItemEnabled(MenuPresetId::deleteDefaultPresetId, preset.count(key) > 0_z);

    // The null step size of a preset is replaced by the director (see Track::Director)
    auto const isPresetState = [&](Plugin::State presetState)
    {
        if(presetState.blockSize != 0_z && presetState.stepSize == 0_z)
        {
            presetState.stepSize = description.defaultState.stepSize != 0_z ? description.defaultState.stepSize : presetState.blockSize;
        }
        return state == presetState;
    };

    if(isPresetState(description.defaultState))
    {
        mPropertyPreset.entry.setSelectedId(MenuPresetId::factoryPresetId, silent);
        return;
    }
    int presetId = MenuPresetId::pluginPresetId;
    for(auto const& program : mAccessor.getAttr<AttrType::description>().programs)
    {
        if(isPresetState(program.second))
        {
            mPropertyPreset.entry.setSelectedId(presetId, silent);
            return;
        }
        ++presetId;
    }
    mPropertyPreset.entry.setSelectedId(MenuPresetId::customPresetId, silent);
}

ANALYSE_FILE_END
