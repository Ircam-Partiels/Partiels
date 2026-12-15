#include "AnlGroupPropertyProcessorsSection.h"
#include "../Plugin/AnlPluginTools.h"
#include "../Track/AnlTrackTools.h"
#include "AnlGroupTools.h"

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

// The values of the alias parameters are not part of the states of the tracks (they depend on the real parameters)
static bool hasParameter(Track::Accessor const& trackAcsr, std::string const& identifier)
{
    if(trackAcsr.getAttr<Track::AttrType::state>().parameters.count(identifier) > 0_z)
    {
        return true;
    }
    auto const& parameters = trackAcsr.getAttr<Track::AttrType::description>().parameters;
    return std::any_of(parameters.cbegin(), parameters.cend(), [&](auto const& parameter)
                       {
                           return parameter.isAlias && parameter.identifier == identifier;
                       });
}

static juce::StringArray getBlockSizeNames()
{
    return {"8", "16", "32", "64", "128", "256", "512", "1024", "2048", "4096", "8192", "16384"};
}

Group::PropertyProcessorsSection::PropertyProcessorsSection(Director& director)
: mDirector(director)
, mPropertyWindowType(juce::translate("Window Type"), juce::translate("The window type of the FFT used by the tracks of the group."), "", getWindowTypeNames(), [&](size_t index)
                      {
                          setWindowType(static_cast<Plugin::WindowType>(index));
                      })
, mPropertyBlockSize(juce::translate("Block Size"), juce::translate("The block size used by the tracks of the group."), "samples", getBlockSizeNames(), [&](size_t index)
                     {
                         juce::ignoreUnused(index);
                         auto const newValue = mPropertyBlockSize.entry.getText().getIntValue();
                         setBlockSize(static_cast<size_t>(std::clamp(newValue, 1, 65536)));
                     })
, mPropertyStepSize(juce::translate("Step Size"), juce::translate("The step size (overlapping) used by the tracks of the group."), "x", {}, [&](size_t index)
                    {
                        juce::ignoreUnused(index);
                        auto const newValue = mPropertyStepSize.entry.getText().getIntValue();
                        setStepSize(static_cast<size_t>(std::clamp(newValue, 1, 65536)));
                    })
, mPropertyUseInputResultsExtraThresholds(juce::translate("Apply Extra Thresholds"), juce::translate("Apply extra threshold filters to input results before preprocessing."), [this](bool state)
                                          {
                                              setUseInputResultsExtraThresholds(state);
                                          })
, mLayoutNotifier(mAccessor, [this]()
                  {
                      updateContent();
                  },
                  {Track::AttrType::identifier, Track::AttrType::name, Track::AttrType::key, Track::AttrType::description, Track::AttrType::file, Track::AttrType::results})
, mStateNotifier(mAccessor, [this]()
                 {
                     updateState();
                 },
                 {Track::AttrType::state, Track::AttrType::inputs, Track::AttrType::useInputResultsExtraThresholds, Track::AttrType::sampleRate})
{
    mPropertyBlockSize.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyBlockSize.entry.getProperties(), {1.0, 65536.0}, 1.0, 0, "samples");
    mPropertyStepSize.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyStepSize.entry.getProperties(), {1.0, 65536.0}, 1.0, 0, "samples");

    addAndMakeVisible(mPropertyWindowType);
    addAndMakeVisible(mPropertyBlockSize);
    addAndMakeVisible(mPropertyStepSize);
    addAndMakeVisible(mPropertyUseInputResultsExtraThresholds);
}

void Group::PropertyProcessorsSection::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    auto setBounds = [&](juce::Component& component)
    {
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromTop(component.getHeight()));
        }
    };
    for(auto& property : mPropertyInputTracks)
    {
        setBounds(*property.second.get());
    }
    setBounds(mPropertyUseInputResultsExtraThresholds);
    setBounds(mPropertyWindowType);
    setBounds(mPropertyBlockSize);
    setBounds(mPropertyStepSize);
    for(auto& property : mParameterProperties)
    {
        setBounds(*property.second.get());
    }
    setSize(getWidth(), bounds.getY());
}

void Group::PropertyProcessorsSection::askToModifyProcessors(std::function<bool(bool)> prepare, std::function<void(void)> perform, std::function<bool(Track::Accessor const&)> trackFilter)
{
    auto unlockTracks = [=, this]()
    {
        auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
        for(auto& trackAcsr : trackAcsrs)
        {
            if(trackFilter == nullptr || trackFilter(trackAcsr.get()))
            {
                trackAcsr.get().setAttr<Track::AttrType::warnings>(Track::WarningType::none, NotificationType::synchronous);
                trackAcsr.get().setAttr<Track::AttrType::results>(Track::Results{}, NotificationType::synchronous);
                trackAcsr.get().setAttr<Track::AttrType::file>(Track::FileInfo{}, NotificationType::synchronous);
            }
        }
    };

    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    auto const shouldBeUnlock = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [=](auto const& trackAcsr)
                                            {
                                                auto const& file = trackAcsr.get().template getAttr<Track::AttrType::file>().file;
                                                auto const& key = trackAcsr.get().template getAttr<Track::AttrType::key>();
                                                return file != juce::File{} && !key.identifier.empty() && !key.feature.empty() && (trackFilter == nullptr || trackFilter(trackAcsr.get()));
                                            });
    if(shouldBeUnlock)
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::WarningIcon)
                                 .withTitle(juce::translate("Plugins' results are locked!"))
                                 .withMessage(juce::translate("The analysis results of one or more tracks were consolidated or loaded from a file. Do you want to detach the files to modify the parameters and restart the analyses?"))
                                 .withButton(juce::translate("Detach the files"), 1)
                                 .withButton(juce::translate("Cancel changes"), 0);
        juce::WeakReference<juce::Component> weakReference(this);
        juce::AlertWindow::showAsync(options, [=](auto result)
                                     {
                                         if(weakReference.get() == nullptr)
                                         {
                                             return;
                                         }
                                         auto const hasChanged = result == 1;
                                         MiscWeakAssert(prepare != nullptr);
                                         if(prepare != nullptr && prepare(hasChanged))
                                         {
                                             unlockTracks();
                                             MiscWeakAssert(perform != nullptr);
                                             if(perform != nullptr)
                                             {
                                                 perform();
                                             }
                                         }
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
    }
}

void Group::PropertyProcessorsSection::applyParameterValue(Plugin::Parameter const& parameter, float value)
{
    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(hasParameter(trackAcsr.get(), parameter.identifier))
                                  {
                                      MiscWeakAssert(value >= parameter.minValue && value <= parameter.maxValue);
                                      auto& trackDirector = mDirector.getTrackDirector(trackAcsr.get().getAttr<Track::AttrType::identifier>());
                                      auto const state = trackDirector.getStateWithParameterValue(parameter.identifier, std::min(std::max(value, parameter.minValue), parameter.maxValue));
                                      trackAcsr.get().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Change group properties"));
                          },
                          [=](Track::Accessor const& trackAcsr)
                          {
                              return hasParameter(trackAcsr, parameter.identifier);
                          });
}

void Group::PropertyProcessorsSection::setWindowType(Plugin::WindowType const& windowType)
{
    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(Track::Tools::supportsWindowType(trackAcsr.get()))
                                  {
                                      auto state = trackAcsr.get().getAttr<Track::AttrType::state>();
                                      state.windowType = windowType;
                                      trackAcsr.get().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Change group's window type"));
                          },
                          [=](Track::Accessor const& trackAcsr)
                          {
                              return Track::Tools::supportsWindowType(trackAcsr);
                          });
}

void Group::PropertyProcessorsSection::setBlockSize(size_t const blockSize)
{
    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              else
                              {
                                  updateBlockSize();
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(Track::Tools::supportsBlockSize(trackAcsr.get()))
                                  {
                                      auto state = trackAcsr.get().getAttr<Track::AttrType::state>();
                                      auto const overlapping = static_cast<double>(state.blockSize) / static_cast<double>(state.stepSize);
                                      state.blockSize = blockSize;
                                      auto const defaultStep = trackAcsr.get().getAttr<Track::AttrType::description>().defaultState.stepSize;
                                      if(defaultStep == 0_z)
                                      {
                                          state.stepSize = state.blockSize;
                                      }
                                      else
                                      {
                                          state.stepSize = static_cast<size_t>(std::round(static_cast<double>(state.blockSize) / overlapping));
                                      }
                                      trackAcsr.get().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Change group's block size"));
                              updateBlockSize();
                          },
                          [=](Track::Accessor const& trackAcsr)
                          {
                              return Track::Tools::supportsBlockSize(trackAcsr);
                          });
}

void Group::PropertyProcessorsSection::setStepSize(size_t const stepSize)
{
    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              else
                              {
                                  updateStepSize();
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(Track::Tools::supportsStepSize(trackAcsr.get()))
                                  {
                                      auto state = trackAcsr.get().getAttr<Track::AttrType::state>();
                                      state.stepSize = stepSize;
                                      trackAcsr.get().setAttr<Track::AttrType::state>(state, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Change group's step size"));
                              updateStepSize();
                          },
                          [=](Track::Accessor const& trackAcsr)
                          {
                              return Track::Tools::supportsStepSize(trackAcsr);
                          });
}

void Group::PropertyProcessorsSection::setInputTrack(juce::String const& inputIdentifier, juce::String const& trackIdentifier)
{
    auto const supportsInputTrack = [=, this](Track::Accessor const& acsr)
    {
        auto const& hierarchyManager = mDirector.getHierarchyManager();
        return trackIdentifier.isEmpty() || hierarchyManager.isTrackValidFor(acsr.getAttr<Track::AttrType::identifier>(), inputIdentifier, trackIdentifier);
    };

    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              else
                              {
                                  updateState();
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(supportsInputTrack(trackAcsr.get()))
                                  {
                                      auto inputs = trackAcsr.get().getAttr<Track::AttrType::inputs>();
                                      inputs[inputIdentifier] = trackIdentifier;
                                      trackAcsr.get().setAttr<Track::AttrType::inputs>(inputs, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Change group's input track"));
                              updateState();
                          },
                          supportsInputTrack);
}

void Group::PropertyProcessorsSection::setUseInputResultsExtraThresholds(bool state)
{

    askToModifyProcessors([this](bool result)
                          {
                              if(result)
                              {
                                  mDirector.startAction(true);
                              }
                              else
                              {
                                  updateState();
                              }
                              return result;
                          },
                          [=, this]()
                          {
                              auto trackAcsrs = Tools::getTrackAcsrs(mAccessor);
                              for(auto& trackAcsr : trackAcsrs)
                              {
                                  if(Track::Tools::supportsInputTracks(trackAcsr.get()))
                                  {
                                      trackAcsr.get().setAttr<Track::AttrType::useInputResultsExtraThresholds>(state, NotificationType::synchronous);
                                  }
                              }
                              mDirector.endAction(true, ActionState::newTransaction, juce::translate("Toggle input extra thresholds"));
                              updateState();
                          },
                          [](Track::Accessor const& trackAcsr)
                          {
                              return Track::Tools::supportsInputTracks(trackAcsr);
                          });
}

void Group::PropertyProcessorsSection::updateContent()
{
    updateInputTracks();
    updateParameters();
    updateState();
    resized();
}

void Group::PropertyProcessorsSection::updateWindowType()
{
    juce::StringArray trackNames;
    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    std::set<Plugin::WindowType> windowTypes;
    for(auto const& trackAcsr : trackAcsrs)
    {
        if(Track::Tools::supportsWindowType(trackAcsr.get()))
        {
            auto const windowType = trackAcsr.get().getAttr<Track::AttrType::state>().windowType;
            windowTypes.insert(windowType);
            trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
        }
    }
    mPropertyWindowType.setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + juce::translate("The window type of the FFT used by the tracks of the group."));
    mPropertyWindowType.setVisible(!windowTypes.empty());
    if(windowTypes.size() == 1_z)
    {
        mPropertyWindowType.entry.setSelectedId(static_cast<int>(*windowTypes.cbegin()) + 1, juce::NotificationType::dontSendNotification);
    }
    else
    {
        mPropertyWindowType.entry.setText(juce::translate("Multiple Values"), juce::NotificationType::dontSendNotification);
    }
    auto const hasPlugin = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                       {
                                           return Track::Tools::supportsWindowType(trackAcsr.get()) && Track::Tools::hasPluginKey(trackAcsr.get());
                                       });
    mPropertyWindowType.setEnabled(hasPlugin);
}

void Group::PropertyProcessorsSection::updateBlockSize()
{
    juce::StringArray trackNames;
    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    std::set<size_t> blockSizes;
    for(auto const& trackAcsr : trackAcsrs)
    {
        if(Track::Tools::supportsBlockSize(trackAcsr.get()))
        {
            auto const blockSize = trackAcsr.get().getAttr<Track::AttrType::state>().blockSize;
            blockSizes.insert(blockSize);
            trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
        }
    }
    mPropertyBlockSize.setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + juce::translate("The block size used by the tracks of the group."));
    mPropertyBlockSize.setVisible(!blockSizes.empty());
    if(blockSizes.size() == 1_z)
    {
        mPropertyBlockSize.entry.setText(juce::String(*blockSizes.cbegin()) + "samples", juce::NotificationType::dontSendNotification);
    }
    else
    {
        mPropertyBlockSize.entry.setText(juce::translate("Multiple Values"), juce::NotificationType::dontSendNotification);
    }
    auto const hasPlugin = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                       {
                                           return Track::Tools::supportsBlockSize(trackAcsr.get()) && Track::Tools::hasPluginKey(trackAcsr.get());
                                       });
    mPropertyBlockSize.setEnabled(hasPlugin);
    auto const isTimeDomainOnly = std::all_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                              {
                                                  return !Track::Tools::supportsBlockSize(trackAcsr.get()) || trackAcsr.get().template getAttr<Track::AttrType::description>().inputDomain == Plugin::InputDomain::TimeDomain;
                                              });
    mPropertyBlockSize.entry.setEditableText(isTimeDomainOnly);
}

void Group::PropertyProcessorsSection::updateStepSize()
{
    juce::StringArray trackNames;
    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    std::set<size_t> stepSizes;
    for(auto const& trackAcsr : trackAcsrs)
    {
        if(Track::Tools::supportsStepSize(trackAcsr.get()))
        {
            auto const stepSize = trackAcsr.get().getAttr<Track::AttrType::state>().stepSize;
            stepSizes.insert(stepSize);
            trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
        }
    }
    auto const blockSize = std::accumulate(trackAcsrs.cbegin(), trackAcsrs.cend(), 16384_z, [](auto blkSize, auto const& trackAcsr)
                                           {
                                               if(Track::Tools::supportsStepSize(trackAcsr.get()))
                                               {
                                                   return std::min(blkSize, trackAcsr.get().template getAttr<Track::AttrType::state>().blockSize);
                                               }
                                               return blkSize;
                                           });
    mPropertyStepSize.setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + juce::translate("The step size (overlapping) used by the tracks of the group."));
    mPropertyStepSize.setVisible(!stepSizes.empty());
    mPropertyStepSize.entry.clear(juce::NotificationType::dontSendNotification);
    for(int i = 1; static_cast<size_t>(i) <= blockSize; i *= 2)
    {
        mPropertyStepSize.entry.addItem(juce::String(i) + "samples", i);
    }
    if(stepSizes.size() == 1_z)
    {
        mPropertyStepSize.entry.setText(juce::String(*stepSizes.cbegin()) + "samples", juce::NotificationType::dontSendNotification);
    }
    else
    {
        mPropertyStepSize.entry.setText(juce::translate("Multiple Values"), juce::NotificationType::dontSendNotification);
    }
    auto const hasPlugin = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                       {
                                           return Track::Tools::supportsStepSize(trackAcsr.get()) && Track::Tools::hasPluginKey(trackAcsr.get());
                                       });
    mPropertyStepSize.setEnabled(hasPlugin);
    auto const isTimeDomainOnly = std::all_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                              {
                                                  return !Track::Tools::supportsStepSize(trackAcsr.get()) || trackAcsr.get().template getAttr<Track::AttrType::description>().inputDomain == Plugin::InputDomain::TimeDomain;
                                              });
    mPropertyStepSize.entry.setEditableText(isTimeDomainOnly);
}

void Group::PropertyProcessorsSection::updateInputTracks()
{
    juce::WeakReference<juce::Component> weakReference(this);
    auto const applyTrack = [=, this](auto const& input, juce::String const& trackId)
    {
        if(weakReference.get() == nullptr)
        {
            return;
        }
        setInputTrack(input.identifier, trackId);
    };

    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);

    // The properties are only recreated if their description changed to preserve the keyboard focus
    decltype(mPropertyInputTracks) inputProperties;
    for(auto const& trackAcsr : trackAcsrs)
    {
        auto const& description = trackAcsr.get().getAttr<Track::AttrType::description>();
        for(auto const& input : description.inputs)
        {
            if(inputProperties.count(input) > 0_z)
            {
                continue;
            }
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
    }
    mPropertyInputTracks = std::move(inputProperties);

    for(auto& input : mPropertyInputTracks)
    {
        juce::StringArray trackNames;
        for(auto& trackAcsr : trackAcsrs)
        {
            if(Track::Tools::supportsInputTrack(trackAcsr.get(), input.first.identifier))
            {
                trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
            }
        }
        input.second->setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + Plugin::InputProperty::getInputTooltip(input.first));
    }
}

void Group::PropertyProcessorsSection::updateParameters()
{
    juce::WeakReference<juce::Component> weakReference(this);
    auto changeValue = [=, this](auto const& parameter, auto value)
    {
        if(weakReference.get() == nullptr)
        {
            return;
        }
        applyParameterValue(parameter, value);
    };

    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    auto const hasPlugin = std::any_of(trackAcsrs.cbegin(), trackAcsrs.cend(), [](auto const& trackAcsr)
                                       {
                                           return Track::Tools::hasPluginKey(trackAcsr.get());
                                       });

    // The properties are only recreated if their description changed to preserve the keyboard focus
    decltype(mParameterProperties) parameterProperties;
    for(auto const& trackAcsr : trackAcsrs)
    {
        auto const& description = trackAcsr.get().getAttr<Track::AttrType::description>();
        for(auto const& parameter : description.parameters)
        {
            if(std::any_of(parameterProperties.cbegin(), parameterProperties.cend(), [&](auto const& property)
                           {
                               return property.first.identifier == parameter.identifier;
                           }))
            {
                continue;
            }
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
                property = Plugin::Tools::createProperty(parameter, changeValue);
                addAndMakeVisible(property.get());
            }
            property->setEnabled(hasPlugin);
            parameterProperties.emplace_back(parameter, std::move(property));
        }
    }
    mParameterProperties = std::move(parameterProperties);

    for(auto& parameter : mParameterProperties)
    {
        if(auto* tooltipClient = dynamic_cast<juce::SettableTooltipClient*>(parameter.second.get()))
        {
            juce::StringArray trackNames;
            for(auto& trackAcsr : trackAcsrs)
            {
                if(hasParameter(trackAcsr.get(), parameter.first.identifier))
                {
                    trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
                }
            }
            tooltipClient->setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + Plugin::Tools::getParameterTooltip(parameter.first));
        }
    }
}

void Group::PropertyProcessorsSection::updateState()
{
    updateWindowType();
    updateBlockSize();
    updateStepSize();

    auto const trackAcsrs = Tools::getTrackAcsrs(mAccessor);
    juce::StringArray trackNames;
    std::set<bool> inputResultsExtraThresholdStates;
    for(auto const& trackAcsr : trackAcsrs)
    {
        if(Track::Tools::supportsInputTracks(trackAcsr.get()))
        {
            inputResultsExtraThresholdStates.insert(trackAcsr.get().getAttr<Track::AttrType::useInputResultsExtraThresholds>());
            trackNames.add(trackAcsr.get().getAttr<Track::AttrType::name>());
        }
    }
    mPropertyUseInputResultsExtraThresholds.setTooltip(juce::translate("Track(s): ") + trackNames.joinIntoString(", ") + " - " + juce::translate("Apply extra threshold filters to input results before preprocessing."));
    mPropertyUseInputResultsExtraThresholds.setVisible(!inputResultsExtraThresholdStates.empty());
    if(inputResultsExtraThresholdStates.size() == 1_z)
    {
        mPropertyUseInputResultsExtraThresholds.entry.setToggleState(*inputResultsExtraThresholdStates.cbegin(), juce::NotificationType::dontSendNotification);
    }
    else
    {
        mPropertyUseInputResultsExtraThresholds.entry.setToggleState(false, juce::NotificationType::dontSendNotification);
    }
    mPropertyUseInputResultsExtraThresholds.entry.setAlpha(inputResultsExtraThresholdStates.size() > 1_z ? 0.5f : 1.0f);

    // The values of the alias parameters are not part of the states of the tracks (they depend on the real parameters)
    std::vector<std::map<std::string, float>> trackAliasValues;
    trackAliasValues.reserve(trackAcsrs.size());
    for(auto const& trackAcsr : trackAcsrs)
    {
        trackAliasValues.push_back(mDirector.getTrackDirector(trackAcsr.get().getAttr<Track::AttrType::identifier>()).getAliasParameterValues());
    }
    for(auto const& parameter : mParameterProperties)
    {
        std::set<float> values;
        for(auto trackIndex = 0_z; trackIndex < trackAcsrs.size(); ++trackIndex)
        {
            auto const& trackValues = parameter.first.isAlias ? trackAliasValues.at(trackIndex) : trackAcsrs.at(trackIndex).get().getAttr<Track::AttrType::state>().parameters;
            auto const it = trackValues.find(parameter.first.identifier);
            if(it != trackValues.cend())
            {
                values.insert(it->second);
            }
        }

        Plugin::Tools::setPropertyValue(*parameter.second.get(), parameter.first, values, juce::NotificationType::dontSendNotification);
    }

    auto const& hierarchyManager = mDirector.getHierarchyManager();
    for(auto const& input : mPropertyInputTracks)
    {
        juce::StringPairArray availableInputs;
        juce::StringArray selectedInputs;
        for(auto const& trackAcsr : trackAcsrs)
        {
            if(Track::Tools::supportsInputTrack(trackAcsr.get(), input.first.identifier))
            {
                auto const trackIdentifier = trackAcsr.get().getAttr<Track::AttrType::identifier>();
                auto const otherTracks = hierarchyManager.getAvailableTracksFor(trackIdentifier, input.first.identifier);
                for(auto const& otherTrack : otherTracks)
                {
                    if(otherTrack.identifier.isNotEmpty() && otherTrack.group.isNotEmpty() && otherTrack.name.isNotEmpty())
                    {
                        availableInputs.set(otherTrack.identifier, otherTrack.group + ": " + otherTrack.name);
                    }
                }
                auto const& inputs = trackAcsr.get().getAttr<Track::AttrType::inputs>();
                auto const key = juce::String{input.first.identifier};
                if(inputs.count(key) > 0_z)
                {
                    selectedInputs.addIfNotAlreadyThere(inputs.at(key));
                }
            }
        }
        input.second->setInputs(availableInputs, selectedInputs);
    }
}

ANALYSE_FILE_END
