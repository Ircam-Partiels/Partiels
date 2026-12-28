#include "AnlTrackPropertyGraphicalSection.h"
#include "../Plugin/AnlPluginTools.h"
#include "AnlTrackExporter.h"
#include "AnlTrackTools.h"
#include "AnlTrackTooltip.h"

ANALYSE_FILE_BEGIN

static juce::StringArray getColourMapNames()
{
    juce::StringArray names;
    for(auto const& name : magic_enum::enum_names<Track::ColourMap>())
    {
        names.add(juce::String(std::string(name)));
    }
    return names;
}

static juce::StringArray getFontSizes()
{
    juce::StringArray names;
    for(auto size = 8; size <= 20; size += 2)
    {
        names.add(juce::String(size));
    }
    return names;
}

static juce::StringArray getLabelJustifications()
{
    return {juce::translate("Top"), juce::translate("Centred"), juce::translate("Bottom")};
}

static juce::StringArray getMarkerStyles()
{
    return {juce::translate("Bar"), juce::translate("Underline")};
}

Track::PropertyGraphicalSection::PropertyGraphicalSection(Director& director, PresetList::Accessor& presetListAcsr)
: mDirector(director)
, mPresetListAccessor(presetListAcsr)
, mZoomGridPropertyWindow(juce::translate("Grid Properties"), mZoomGridPropertyPanel)
, mPropertyColourMap(juce::translate("Color Map"), juce::translate("The color map of the graphical renderer."), "", getColourMapNames(), [&](size_t index)
                     {
                         mDirector.startAction();
                         setColourMap(static_cast<ColourMap>(index));
                         mDirector.endAction(ActionState::newTransaction, juce::translate("Change track color map"));
                     })
, mPropertyForegroundColour(juce::translate("Foreground Color"), juce::translate("The foreground color of the graphical renderer."), juce::translate("Select the foreground color"), [&](juce::Colour const& colour)
                            {
                                if(!mPropertyForegroundColour.entry.isColourSelectorVisible())
                                {
                                    mDirector.startAction();
                                }
                                setForegroundColour(colour);
                                if(!mPropertyForegroundColour.entry.isColourSelectorVisible())
                                {
                                    mDirector.endAction(ActionState::newTransaction, juce::translate("Change track foreground color"));
                                }
                            },
                            [&]()
                            {
                                mDirector.startAction();
                            },
                            [&]()
                            {
                                mDirector.endAction(ActionState::newTransaction, juce::translate("Change track foreground color"));
                            })
, mPropertyDurationColour(juce::translate("Duration Color"), juce::translate("The duration color of the graphical renderer."), juce::translate("Select the duration color"), [&](juce::Colour const& colour)
                          {
                              if(!mPropertyDurationColour.entry.isColourSelectorVisible())
                              {
                                  mDirector.startAction();
                              }
                              setDurationColour(colour);
                              if(!mPropertyDurationColour.entry.isColourSelectorVisible())
                              {
                                  mDirector.endAction(ActionState::newTransaction, juce::translate("Change track duration color"));
                              }
                          },
                          [&]()
                          {
                              mDirector.startAction();
                          },
                          [&]()
                          {
                              mDirector.endAction(ActionState::newTransaction, juce::translate("Change track duration color"));
                          })
, mPropertyBackgroundColour(juce::translate("Background Color"), juce::translate("The background color of the graphical renderer."), juce::translate("Select the background color"), [&](juce::Colour const& colour)
                            {
                                if(!mPropertyBackgroundColour.entry.isColourSelectorVisible())
                                {
                                    mDirector.startAction();
                                }
                                setBackgroundColour(colour);
                                if(!mPropertyBackgroundColour.entry.isColourSelectorVisible())
                                {
                                    mDirector.endAction(ActionState::newTransaction, juce::translate("Change track background color"));
                                }
                            },
                            [&]()
                            {
                                mDirector.startAction();
                            },
                            [&]()
                            {
                                mDirector.endAction(ActionState::newTransaction, juce::translate("Change track background color"));
                            })
, mPropertyTextColour(juce::translate("Text Color"), juce::translate("The text color of the graphical renderer."), juce::translate("Select the text color"), [&](juce::Colour const& colour)
                      {
                          if(!mPropertyTextColour.entry.isColourSelectorVisible())
                          {
                              mDirector.startAction();
                          }
                          setTextColour(colour);
                          if(!mPropertyTextColour.entry.isColourSelectorVisible())
                          {
                              mDirector.endAction(ActionState::newTransaction, juce::translate("Change track text color"));
                          }
                      },
                      [&]()
                      {
                          mDirector.startAction();
                      },
                      [&]()
                      {
                          mDirector.endAction(ActionState::newTransaction, juce::translate("Change track text color"));
                      })
, mPropertyShadowColour(juce::translate("Shadow Color"), juce::translate("The shadow color of the graphical renderer."), juce::translate("Select the shadow color"), [&](juce::Colour const& colour)
                        {
                            if(!mPropertyShadowColour.entry.isColourSelectorVisible())
                            {
                                mDirector.startAction();
                            }
                            setShadowColour(colour);
                            if(!mPropertyShadowColour.entry.isColourSelectorVisible())
                            {
                                mDirector.endAction(ActionState::newTransaction, juce::translate("Change track shadow color"));
                            }
                        },
                        [&]()
                        {
                            mDirector.startAction();
                        },
                        [&]()
                        {
                            mDirector.endAction(ActionState::newTransaction, juce::translate("Change track shadow color"));
                        })
, mPropertyFontName(juce::translate("Font Name"), juce::translate("The name of the font for the graphical renderer."), "", juce::Font::findAllTypefaceNames(), [&]([[maybe_unused]] size_t index)
                    {
                        mDirector.startAction();
                        auto const name = mPropertyFontName.entry.getText();
                        auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
                        auto newFont = juce::FontOptions(name, settings.font.getHeight(), juce::Font::FontStyleFlags::plain);
                        if(juce::Font(newFont).getAvailableStyles().contains(settings.font.getStyle()))
                        {
                            newFont = newFont.withStyle(settings.font.getStyle());
                        }
                        settings.font = newFont;
                        mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
                        mDirector.endAction(ActionState::newTransaction, juce::translate("Change track font name"));
                    })
, mPropertyFontStyle(juce::translate("Font Style"), juce::translate("The style of the font for the graphical renderer."), "", {}, [&]([[maybe_unused]] size_t index)
                     {
                         mDirector.startAction();
                         auto const style = mPropertyFontStyle.entry.getText();
                         auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
                         settings.font = settings.font.withStyle(style);
                         mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
                         mDirector.endAction(ActionState::newTransaction, juce::translate("Change track font style"));
                     })
, mPropertyFontSize(juce::translate("Font Size"), juce::translate("The size of the font for the graphical renderer."), "", getFontSizes(), [&]([[maybe_unused]] size_t index)
                    {
                        mDirector.startAction();
                        auto const size = mPropertyFontSize.entry.getText().getFloatValue();
                        auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
                        settings.font = settings.font.withHeight(size);
                        mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
                        mDirector.endAction(ActionState::newTransaction, juce::translate("Change track font size"));
                    })
, mPropertyLineWidth(juce::translate("Line Width"), juce::translate("The line width for the graphical renderer."), "", {1.0, 100.0}, 0.5, [&](double value)
                     {
                         mDirector.startAction();
                         auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
                         settings.lineWidth = static_cast<float>(value);
                         mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
                         mDirector.endAction(ActionState::newTransaction, juce::translate("Change the line width for the graphical renderer"));
                     })
, mPropertyUnit(juce::translate("Unit"), juce::translate("The unit of the values"), [&](juce::String text)
                {
                    setUnit(text);
                })
, mPropertyLabelJustification(juce::translate("Label Justification"), juce::translate("The justification of the labels."), "", getLabelJustifications(), [&](size_t index)
                              {
                                  mDirector.startAction();
                                  auto fallbackJustification = mAccessor.getAttr<AttrType::graphicsSettings>().labelLayout.justification;
                                  setLabelJustification(magic_enum::enum_cast<LabelLayout::Justification>(static_cast<int>(index)).value_or(fallbackJustification));
                                  mDirector.endAction(ActionState::newTransaction, juce::translate("Change the justification of the labels"));
                              })
, mPropertyLabelPosition(juce::translate("Label Position"), juce::translate("The position of the labels."), "", {-120.0, 120.0}, 0.1, [this](double position)
                         {
                             mDirector.startAction();
                             setLabelPosition(static_cast<float>(position));
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change the position of the labels"));
                         })
, mPropertyMarkerStyle(juce::translate("Marker Style"), juce::translate("The style of the markers."), "", getMarkerStyles(), [&](size_t index)
                       {
                           mDirector.startAction();
                           auto const fallbackMarkerStyle = mAccessor.getAttr<AttrType::graphicsSettings>().markerStyle;
                           setMarkerStyle(magic_enum::enum_cast<MarkerStyle>(static_cast<int>(index)).value_or(fallbackMarkerStyle));
                           mDirector.endAction(ActionState::newTransaction, juce::translate("Change the style of the markers"));
                       })
, mPropertyValueRangeMode(juce::translate("Value Range Mode"), juce::translate("The mode of the value range."), "", {juce::translate("Default"), juce::translate("Results"), juce::translate("Manual")}, [&](size_t index)
                          {
                              switch(index)
                              {
                                  case 0:
                                  {
                                      mDirector.startAction();
                                      setPluginValueRange();
                                      mDirector.endAction(ActionState::newTransaction, juce::translate("Change track minimum and maximum values"));
                                  }
                                  break;
                                  case 1:
                                  {
                                      mDirector.startAction();
                                      setResultValueRange();
                                      mDirector.endAction(ActionState::newTransaction, juce::translate("Change track minimum and maximum values"));
                                  }
                                  break;
                                  default:
                                      break;
                              }
                          })
, mPropertyValueRangeMin(juce::translate("Minimum Range Value"), juce::translate("The minimum value of the output."), "", {static_cast<double>(Zoom::lowest()), static_cast<double>(Zoom::max())}, 0.0, [&](double value)
                         {
                             mDirector.startAction();
                             setValueRangeMin(value);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track value range"));
                         })
, mPropertyValueRangeMax(juce::translate("Maximum Range Value"), juce::translate("The maximum value of the output."), "", {static_cast<double>(Zoom::lowest()), static_cast<double>(Zoom::max())}, 0.0, [&](double value)
                         {
                             mDirector.startAction();
                             setValueRangeMax(value);
                             mDirector.endAction(ActionState::newTransaction, juce::translate("Change track value range"));
                         })
, mPropertyValueRange(juce::translate("Value Range"), juce::translate("The range of the output."), "", {static_cast<float>(Zoom::lowest()), static_cast<float>(Zoom::max())}, 0.0f, [&]()
                      {
                          mDirector.startAction();
                      },
                      [&](float min, float max)
                      {
                          setValueRange(Zoom::Range(min, max));
                      },
                      [&]()
                      {
                          mDirector.endAction(ActionState::newTransaction, juce::translate("Change track value range"));
                      })
, mPropertyValueRangeLogScale(juce::translate("Value Log. Scale"), juce::translate("Toggle the logarithmic scale of the zoom range."), [&](bool value)
                              {
                                  mDirector.startAction();
                                  Tools::setZoomLogScale({std::ref(mAccessor)}, value, NotificationType::synchronous);
                                  mDirector.endAction(ActionState::newTransaction, juce::translate("Change track log scale"));
                              })
, mPropertyGrid(juce::translate("Grid"), juce::translate("Edit the grid properties"), [&]()
                {
                    updateGridPanel();
                    mZoomGridPropertyWindow.show(*this);
                })
, mPropertyRangeLink(juce::translate("Value Range Link"), juce::translate("Toggle the link with the group for zoom range."), [&](bool value)
                     {
                         mDirector.startAction();
                         mAccessor.setAttr<AttrType::zoomLink>(value, NotificationType::synchronous);
                         mDirector.endAction(ActionState::newTransaction, juce::translate("Change track zoom link"));
                     })
, mPropertyNumBins(juce::translate("Num Bins"), juce::translate("The number of bins."), "", {0.0, static_cast<double>(Zoom::max())}, 1.0, nullptr)
, mPropertyChannelLayout(juce::translate("Channel Layout"), juce::translate("The visible state of the channels."), [&]()
                         {
                             showChannelLayout();
                         })
, mPropertyShowInGroup(juce::translate("Show in the group overlay view"), juce::translate("Toggle the visibility of the track in the group overlay view."), [&](bool state)
                       {
                           mDirector.startAction();
                           mAccessor.setAttr<AttrType::showInGroup>(state, NotificationType::synchronous);
                           mDirector.endAction(ActionState::newTransaction, juce::translate("Change the visibility of the track in the group overlay view"));
                       })
, mPropertyPreset(juce::translate("Preset"), juce::translate("The graphic preset of the track"), "", {}, [&]([[maybe_unused]] size_t index)
                  {
                      auto const selectedId = mPropertyPreset.entry.getSelectedId();
                      switch(selectedId)
                      {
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
                              break;
                      };
                  })
{
    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::description:
            case AttrType::results:
            case AttrType::channelsLayout:
            case AttrType::zoomValueMode:
            case AttrType::graphicsSettings:
            {
                updateExtraThresholdProperties();
                auto const& channelsLayout = acsr.getAttr<AttrType::channelsLayout>();
                auto const numChannels = channelsLayout.size();
                auto const frameType = Tools::getFrameType(acsr);
                auto const isLabel = frameType == Track::FrameType::label;
                auto const isValue = frameType == Track::FrameType::value;
                auto const isVector = frameType == Track::FrameType::vector;
                if(isValue || isVector)
                {
                    auto const unit = Tools::getUnit(acsr);
                    mPropertyValueRangeMin.entry.setTextValueSuffix(unit);
                    mPropertyValueRangeMax.entry.setTextValueSuffix(unit);
                    mPropertyValueRange.numberFieldLow.setTextValueSuffix(unit);
                    mPropertyValueRange.numberFieldHigh.setTextValueSuffix(unit);
                    mPropertyUnit.entry.setText(unit.isEmpty() ? " " : unit, juce::NotificationType::dontSendNotification);
                    mPropertyValueRangeLogScale.title.setText((isVector ? juce::translate("Bin Log. Scale") : juce::translate("Value Log. Scale")) + ":", juce::NotificationType::dontSendNotification);
                    mPropertyRangeLink.title.setText((isVector ? juce::translate("Bin Range Link") : juce::translate("Value Range Link")) + ":", juce::NotificationType::dontSendNotification);
                }

                // The visibility of each property is set once to preserve the keyboard focus
                mPropertyColourMap.setVisible(isVector);
                mPropertyForegroundColour.setVisible(isLabel || isValue);
                mPropertyDurationColour.setVisible(isLabel);
                mPropertyTextColour.setVisible(isLabel || isValue);
                mPropertyBackgroundColour.setVisible(isLabel || isValue);
                mPropertyShadowColour.setVisible(isLabel || isValue);
                mPropertyFontName.setVisible(isLabel || isValue);
                mPropertyFontStyle.setVisible(isLabel || isValue);
                mPropertyFontSize.setVisible(isLabel || isValue);
                mPropertyLineWidth.setVisible(isLabel || isValue);
                mPropertyUnit.setVisible(isValue || isVector);
                mPropertyLabelJustification.setVisible(isLabel);
                mPropertyLabelPosition.setVisible(isLabel);
                mPropertyMarkerStyle.setVisible(isLabel);
                mPropertyValueRangeMode.setVisible(isValue || isVector);
                mPropertyValueRangeLogScale.setVisible((isValue || isVector) && Tools::hasVerticalZoomInHertz(acsr));
                mPropertyValueRangeMin.setVisible(isValue || isVector);
                mPropertyValueRangeMax.setVisible(isValue || isVector);
                mPropertyValueRange.setVisible(isVector);
                mPropertyNumBins.setVisible(isVector);
                mPropertyRangeLink.setVisible(isValue || isVector);
                mPropertyGrid.setVisible(isValue || isVector);
                mPropertyChannelLayout.setVisible(frameType.has_value() && numChannels > 1_z);
                mPropertyShowInGroup.setVisible(frameType.has_value());
                mPropertyPreset.setVisible(frameType.has_value());
                mProgressBarRendering.setVisible(isVector);
                updateZoomMode();
                updateExtraTheshold();
                resized();
                auto const settings = acsr.getAttr<AttrType::graphicsSettings>();
                // Update colours
                mPropertyBackgroundColour.entry.setCurrentColour(settings.colours.background, juce::NotificationType::dontSendNotification);
                mPropertyForegroundColour.entry.setCurrentColour(settings.colours.foreground, juce::NotificationType::dontSendNotification);
                mPropertyDurationColour.entry.setCurrentColour(settings.colours.duration, juce::NotificationType::dontSendNotification);
                mPropertyTextColour.entry.setCurrentColour(settings.colours.text, juce::NotificationType::dontSendNotification);
                mPropertyShadowColour.entry.setCurrentColour(settings.colours.shadow, juce::NotificationType::dontSendNotification);
                mPropertyColourMap.entry.setSelectedItemIndex(static_cast<int>(settings.colours.map), juce::NotificationType::dontSendNotification);

                // Update font
                mPropertyFontName.entry.setText(settings.font.getName(), juce::NotificationType::dontSendNotification);
                mPropertyFontName.entry.setEnabled(mPropertyFontName.entry.getNumItems() > 1);

                mPropertyFontStyle.entry.clear(juce::NotificationType::dontSendNotification);
                mPropertyFontStyle.entry.addItemList(juce::Font(settings.font).getAvailableStyles(), 1);
                mPropertyFontStyle.entry.setText(settings.font.getStyle(), juce::NotificationType::dontSendNotification);
                mPropertyFontStyle.entry.setEnabled(mPropertyFontStyle.entry.getNumItems() > 1);

                auto const roundedHeight = std::round(settings.font.getHeight());
                if(std::abs(settings.font.getHeight() - roundedHeight) < 0.1f)
                {
                    mPropertyFontSize.entry.setText(juce::String(static_cast<int>(roundedHeight)), juce::NotificationType::dontSendNotification);
                }
                else
                {
                    mPropertyFontSize.entry.setText(juce::String(settings.font.getHeight(), 1), juce::NotificationType::dontSendNotification);
                }

                // Update lineWidth
                mPropertyLineWidth.entry.setValue(static_cast<double>(settings.lineWidth), juce::NotificationType::dontSendNotification);

                // Update labelLayout
                auto const index = magic_enum::enum_index(settings.labelLayout.justification).value_or(mPropertyLabelJustification.entry.getSelectedItemIndex());
                mPropertyLabelJustification.entry.setSelectedItemIndex(static_cast<int>(index), juce::NotificationType::dontSendNotification);
                mPropertyLabelPosition.entry.setValue(static_cast<double>(settings.labelLayout.position), juce::NotificationType::dontSendNotification);

                // Update markerStyle
                auto const markerStyleIndex = magic_enum::enum_index(settings.markerStyle).value_or(mPropertyMarkerStyle.entry.getSelectedItemIndex());
                mPropertyMarkerStyle.entry.setSelectedItemIndex(static_cast<int>(markerStyleIndex), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::zoomLink:
            {
                mPropertyRangeLink.entry.setToggleState(acsr.getAttr<AttrType::zoomLink>(), juce::NotificationType::dontSendNotification);
            }
            break;
            case AttrType::zoomLogScale:
            {
                mPropertyValueRangeLogScale.entry.setToggleState(acsr.getAttr<AttrType::zoomLogScale>(), juce::NotificationType::dontSendNotification);
            }
            break;
            case AttrType::showInGroup:
            {
                mPropertyShowInGroup.entry.setToggleState(acsr.getAttr<AttrType::showInGroup>(), juce::NotificationType::dontSendNotification);
            }
            break;
            case AttrType::extraThresholds:
            {
                updateExtraTheshold();
            }
            break;
            case AttrType::edit:
            case AttrType::name:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::file:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::state:
            case AttrType::graphics:
            case AttrType::processing:
            case AttrType::warnings:
            case AttrType::identifier:
            case AttrType::height:
            case AttrType::zoomAcsr:
            case AttrType::focused:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::sampleRate:
                break;
        }
    };

    mValueZoomListener.onAttrChanged = [=, this](Zoom::Accessor const& acsr, Zoom::AttrType attribute)
    {
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            case Zoom::AttrType::minimumLength:
            {
                auto const range = acsr.getAttr<Zoom::AttrType::globalRange>();
                auto const isEnable = !range.isEmpty();
                mPropertyValueRangeMode.entry.setEnabled(isEnable);
                mPropertyValueRangeMin.entry.setEnabled(isEnable);
                mPropertyValueRangeMax.entry.setEnabled(isEnable);
                mPropertyValueRange.entry.setEnabled(isEnable);
                if(isEnable)
                {
                    MiscWeakAssert(std::isfinite(range.getStart()) && std::isfinite(range.getEnd()));
                    auto const interval = acsr.getAttr<Zoom::AttrType::minimumLength>();
                    // The minimum and maximum values are expressed in values (the range of the value zoom depends on the log scale)
                    auto const valueRange = Tools::getValueRangeFromValueZoomRange(mAccessor, range);
                    mPropertyValueRangeMin.entry.setValue(valueRange.getStart(), juce::NotificationType::dontSendNotification);
                    mPropertyValueRangeMax.entry.setValue(valueRange.getEnd(), juce::NotificationType::dontSendNotification);
                    mPropertyValueRange.entry.setRange(range.getStart(), range.getEnd(), interval);
                    mPropertyValueRange.numberFieldLow.setRange(range, interval, juce::NotificationType::dontSendNotification);
                    mPropertyValueRange.numberFieldHigh.setRange(range, interval, juce::NotificationType::dontSendNotification);
                }

                updateZoomMode();
                mPropertyValueRange.repaint();
            }
            break;
            case Zoom::AttrType::visibleRange:
            {
                auto const range = acsr.getAttr<Zoom::AttrType::visibleRange>();
                mPropertyValueRange.entry.setMinAndMaxValues(range.getStart(), range.getEnd(), juce::NotificationType::dontSendNotification);
                mPropertyValueRange.numberFieldLow.setValue(range.getStart(), juce::NotificationType::dontSendNotification);
                mPropertyValueRange.numberFieldHigh.setValue(range.getEnd(), juce::NotificationType::dontSendNotification);
            }
            break;
            case Zoom::AttrType::anchor:
                break;
        }
    };

    mBinZoomListener.onAttrChanged = [&]([[maybe_unused]] Zoom::Accessor const& acsr, Zoom::AttrType attribute)
    {
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            {
                auto const numBins = Tools::getNumBins(mAccessor);
                mPropertyNumBins.entry.setValue(numBins.has_value() ? static_cast<double>(numBins.value()) : 0.0, juce::NotificationType::dontSendNotification);
            }
            break;
            case Zoom::AttrType::minimumLength:
            case Zoom::AttrType::visibleRange:
            case Zoom::AttrType::anchor:
                break;
        }
    };

    mZoomGridPropertyPanel.onChangeBegin = [this]([[maybe_unused]] Zoom::Grid::Accessor const& acsr)
    {
        mDirector.startAction();
    };

    mZoomGridPropertyPanel.onChangeEnd = [this](Zoom::Grid::Accessor const& acsr)
    {
        auto& zoomAcsr = getCurrentZoomAcsr();
        auto& gridAcsr = zoomAcsr.getAcsr<Zoom::AcsrType::grid>();
        auto const isLog = mAccessor.getAttr<AttrType::zoomLogScale>() && Tools::hasVerticalZoomInHertz(mAccessor);
        if(isLog)
        {
            Zoom::Grid::Accessor temp;
            temp.copyFrom(acsr, NotificationType::synchronous);
            auto const reference = temp.getAttr<Zoom::Grid::AttrType::tickReference>();
            auto const nyquist = mAccessor.getAttr<AttrType::sampleRate>() / 2.0;
            auto const scaleRatio = static_cast<float>(nyquist / std::max(Tools::getMidiFromHertz(nyquist), 1.0));
            temp.setAttr<Zoom::Grid::AttrType::tickReference>(Tools::getMidiFromHertz(reference) * scaleRatio, NotificationType::synchronous);
            gridAcsr.copyFrom(temp, NotificationType::synchronous);
        }
        else
        {
            gridAcsr.copyFrom(acsr, NotificationType::synchronous);
        }
        updateGridPanel();
        mDirector.endAction(ActionState::newTransaction, juce::translate("Edit Grid Properties"));
    };

    mPropertyNumBins.entry.setEnabled(false);
    mProgressBarRendering.setSize(300, 36);
    mPropertyFontSize.entry.setEditableText(true);
    mPropertyFontSize.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyFontSize.entry.getProperties(), {4.0, 200.0}, 0.1, 1, "");
    mPropertyLineWidth.entry.getProperties().set("isNumber", true);
    NumberField::Label::storeProperties(mPropertyLineWidth.entry.getProperties(), {1.0, 100.0}, 0.5, 1, "");
    addAndMakeVisible(mPropertyColourMap);
    addAndMakeVisible(mPropertyForegroundColour);
    addAndMakeVisible(mPropertyDurationColour);
    addAndMakeVisible(mPropertyTextColour);
    addAndMakeVisible(mPropertyBackgroundColour);
    addAndMakeVisible(mPropertyShadowColour);
    addAndMakeVisible(mPropertyFontName);
    addAndMakeVisible(mPropertyFontStyle);
    addAndMakeVisible(mPropertyFontSize);
    addAndMakeVisible(mPropertyLineWidth);
    addAndMakeVisible(mPropertyUnit);
    addAndMakeVisible(mPropertyLabelJustification);
    addAndMakeVisible(mPropertyLabelPosition);
    addAndMakeVisible(mPropertyMarkerStyle);
    addAndMakeVisible(mPropertyValueRangeMode);
    addAndMakeVisible(mPropertyValueRangeLogScale);
    addAndMakeVisible(mPropertyValueRangeMin);
    addAndMakeVisible(mPropertyValueRangeMax);
    addAndMakeVisible(mPropertyValueRange);
    addAndMakeVisible(mPropertyNumBins);
    addAndMakeVisible(mPropertyRangeLink);
    addAndMakeVisible(mPropertyGrid);
    addAndMakeVisible(mPropertyChannelLayout);
    addAndMakeVisible(mPropertyShowInGroup);
    addAndMakeVisible(mPropertyPreset);
    addAndMakeVisible(mProgressBarRendering);
    setSize(300, 400);

    // Setup graphic preset menu
    mPropertyPreset.entry.clear(juce::NotificationType::dontSendNotification);
    mPropertyPreset.entry.addItem(juce::translate("Load graphic track preset..."), MenuPresetId::loadPresetId);
    mPropertyPreset.entry.addItem(juce::translate("Save graphic track preset..."), MenuPresetId::savePresetId);
    mPropertyPreset.entry.addSeparator();
    mPropertyPreset.entry.addItem(juce::translate("Save as default graphic preset for track"), MenuPresetId::saveDefaultPresetId);
    mPropertyPreset.entry.addItem(juce::translate("Delete the default graphic preset for the track"), MenuPresetId::deleteDefaultPresetId);
    updatePresetState();

    mAccessor.getAcsr<AcsrType::valueZoom>().addListener(mValueZoomListener, NotificationType::synchronous);
    mAccessor.getAcsr<AcsrType::binZoom>().addListener(mBinZoomListener, NotificationType::synchronous);
    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Track::PropertyGraphicalSection::~PropertyGraphicalSection()
{
    mAccessor.removeListener(mListener);
    mAccessor.getAcsr<AcsrType::binZoom>().removeListener(mBinZoomListener);
    mAccessor.getAcsr<AcsrType::valueZoom>().removeListener(mValueZoomListener);
}

void Track::PropertyGraphicalSection::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    auto const setBounds = [&](juce::Component& component)
    {
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromTop(component.getHeight()));
        }
    };
    setBounds(mPropertyColourMap);
    setBounds(mPropertyForegroundColour);
    setBounds(mPropertyDurationColour);
    setBounds(mPropertyTextColour);
    setBounds(mPropertyBackgroundColour);
    setBounds(mPropertyShadowColour);
    setBounds(mPropertyFontName);
    setBounds(mPropertyFontStyle);
    setBounds(mPropertyFontSize);
    setBounds(mPropertyLineWidth);
    setBounds(mPropertyUnit);
    setBounds(mPropertyLabelJustification);
    setBounds(mPropertyLabelPosition);
    setBounds(mPropertyMarkerStyle);
    // The log scale and the link of the zoom range follow the value range mode for the points and the number
    // of bins for the columns (because they apply to the bins and not to the values of the columns)
    auto const isVector = Tools::getFrameType(mAccessor) == FrameType::vector;
    setBounds(mPropertyValueRangeMode);
    if(!isVector)
    {
        setBounds(mPropertyValueRangeLogScale);
        setBounds(mPropertyRangeLink);
    }
    setBounds(mPropertyValueRangeMin);
    setBounds(mPropertyValueRangeMax);
    setBounds(mPropertyValueRange);
    for(auto& property : mPropertyExtraThresholds)
    {
        setBounds(*property.second.get());
    }
    setBounds(mPropertyNumBins);
    if(isVector)
    {
        setBounds(mPropertyValueRangeLogScale);
        setBounds(mPropertyRangeLink);
    }
    setBounds(mPropertyShowInGroup);
    setBounds(mPropertyGrid);
    setBounds(mPropertyChannelLayout);
    setBounds(mPropertyPreset);
    setBounds(mProgressBarRendering);
    setSize(getWidth(), bounds.getY());
}

Zoom::Accessor& Track::PropertyGraphicalSection::getCurrentZoomAcsr()
{
    return Tools::getFrameType(mAccessor) == FrameType::vector ? mAccessor.getAcsr<AcsrType::binZoom>() : mAccessor.getAcsr<AcsrType::valueZoom>();
}

void Track::PropertyGraphicalSection::updateExtraThresholdProperties()
{
    // The properties are only recreated if their description changed to preserve the keyboard focus
    auto const isVector = Tools::getFrameType(mAccessor) == FrameType::vector;
    auto const extraOutputs = isVector ? std::vector<Plugin::OutputExtra>{} : mAccessor.getAttr<AttrType::description>().extraOutputs;
    decltype(mPropertyExtraThresholds) properties;
    for(auto index = 0_z; index < extraOutputs.size(); ++index)
    {
        auto const& output = extraOutputs.at(index);
        if(index < mPropertyExtraThresholds.size() && mPropertyExtraThresholds.at(index).first == output)
        {
            properties.push_back(std::move(mPropertyExtraThresholds.at(index)));
            continue;
        }

        auto const vname = output.name.empty() ? juce::translate("Extra OUTIDX").replace("OUTIDX", juce::String(index))
                                               : juce::String(output.name);
        auto const name = juce::translate("OUTNAME Threshold").replace("OUTNAME", vname);
        auto const step = output.isQuantized ? output.quantizeStep : 0.0f;

        juce::WeakReference<juce::Component> weakReference(this);
        auto const startChange = [=, this]()
        {
            if(weakReference.get() == nullptr)
            {
                return;
            }
            mDirector.startAction();
        };
        auto const endChange = [=, this]()
        {
            if(weakReference.get() == nullptr)
            {
                return;
            }
            mDirector.endAction(ActionState::newTransaction, juce::translate("Modify the OUTNAME threshold").replace("OUTNAME", vname));
        };
        auto const applyChange = [=, this](float newValue)
        {
            if(weakReference.get() == nullptr)
            {
                return;
            }
            auto const range = Tools::getExtraRange(mAccessor, index);
            auto const start = range.has_value() ? static_cast<float>(range.value().getStart()) : 0.0f;
            auto thresholds = mAccessor.getAttr<AttrType::extraThresholds>();
            thresholds.resize(mPropertyExtraThresholds.size());
            if(newValue <= start)
            {
                thresholds[index].reset();
            }
            else
            {
                thresholds[index] = newValue;
            }
            mAccessor.setAttr<AttrType::extraThresholds>(thresholds, NotificationType::synchronous);
        };
        // The range and the tooltip are updated below
        std::unique_ptr<PropertyComponentBase> property;
        if(Plugin::Tools::isToggleExtraOutput(output))
        {
            // The threshold of an extra output that can only be 0 or 1 is either disabled or set to 1
            property = std::make_unique<PropertyToggle>(name, "", [=](bool state)
                                                        {
                                                            startChange();
                                                            applyChange(state ? 1.0f : 0.0f);
                                                            endChange();
                                                        });
        }
        else
        {
            property = std::make_unique<PropertySlider>(name, "", output.unit, juce::Range<float>{0.0f, 1.0f}, step, startChange, applyChange, endChange, true);
        }
        addAndMakeVisible(property.get());
        properties.push_back(std::make_pair(output, std::move(property)));
    }
    mPropertyExtraThresholds = std::move(properties);

    for(auto index = 0_z; index < mPropertyExtraThresholds.size(); ++index)
    {
        auto const& output = mPropertyExtraThresholds.at(index).first;
        auto& property = *mPropertyExtraThresholds.at(index).second.get();
        auto const range = Tools::getExtraRange(mAccessor, index);
        property.setTooltip(Tools::getExtraTooltip(mAccessor, index));
        property.setEnabled(range.has_value() && !range.value().isEmpty());
        if(auto* slider = dynamic_cast<PropertySlider*>(&property))
        {
            auto const start = range.has_value() ? static_cast<float>(range.value().getStart()) : 0.0f;
            auto const end = range.has_value() ? static_cast<float>(range.value().getEnd()) : 0.0f;
            auto const step = static_cast<double>(output.isQuantized ? output.quantizeStep : 0.0f);
            juce::Range<double> const sliderRange{static_cast<double>(start), static_cast<double>(std::max(end, start + std::numeric_limits<float>::epsilon() * 100.0f))};
            slider->entry.setRange(sliderRange, step);
            slider->numberField.setRange(sliderRange, step, juce::NotificationType::dontSendNotification);
            Plugin::Tools::setExtraValueConversion(slider->numberField, output, slider->numberField.getNumDecimalsDisplayed());
        }
    }
}

void Track::PropertyGraphicalSection::setColourMap(ColourMap const& colourMap)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.map = colourMap;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setForegroundColour(juce::Colour const& colour)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.foreground = colour;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setDurationColour(juce::Colour const& colour)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.duration = colour;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setBackgroundColour(juce::Colour const& colour)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.background = colour;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setTextColour(juce::Colour const& colour)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.text = colour;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setShadowColour(juce::Colour const& colour)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.colours.shadow = colour;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setUnit(juce::String const& unit)
{
    if(unit.isEmpty() && !mAccessor.getAttr<AttrType::description>().output.unit.empty())
    {
        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::QuestionIcon)
                                 .withTitle("Would you like to reset the unit to default?")
                                 .withMessage("The specified unit is empty. Would you like remove the unit or to reset the unit to default using the one provided by the plugin?")
                                 .withButton(juce::translate("Remove the unit"), 1)
                                 .withButton(juce::translate("Reset the unit to default"), 0);
        juce::WeakReference<juce::Component> weakReference(this);
        juce::AlertWindow::showAsync(options, [=, this](int result)
                                     {
                                         mDirector.startAction();
                                         auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
                                         if(result == 1)
                                         {
                                             settings.unit = juce::String();
                                         }
                                         else
                                         {
                                             settings.unit = std::optional<juce::String>();
                                         }
                                         mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
                                         mDirector.endAction(ActionState::newTransaction, juce::translate("Change the unit of the values"));
                                     });
    }
    else
    {
        mDirector.startAction();
        auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
        settings.unit = unit;
        mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
        mDirector.endAction(ActionState::newTransaction, juce::translate("Change the unit of the values"));
    }
}

void Track::PropertyGraphicalSection::setLabelJustification(LabelLayout::Justification justification)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.labelLayout.justification = justification;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setLabelPosition(float position)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.labelLayout.position = position;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setMarkerStyle(MarkerStyle markerStyle)
{
    auto settings = mAccessor.getAttr<AttrType::graphicsSettings>();
    settings.markerStyle = markerStyle;
    mAccessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setPluginValueRange()
{
    auto globalRange = Tools::getValueRange(mAccessor.getAttr<AttrType::description>());
    if(!globalRange.has_value() || globalRange->isEmpty())
    {
        return;
    }
    auto& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
    auto const visibleRange = Zoom::Tools::getScaledVisibleRange(zoomAcsr, Tools::getValueZoomRangeFromValueRange(mAccessor, globalRange.value()));
    mDirector.setGlobalValueRange(globalRange.value(), NotificationType::synchronous);
    zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(visibleRange, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setResultValueRange()
{
    auto globalRange = Tools::getResultRange(mAccessor);
    if(!globalRange.has_value() || globalRange->isEmpty())
    {
        return;
    }
    auto& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
    auto const visibleRange = Zoom::Tools::getScaledVisibleRange(zoomAcsr, Tools::getValueZoomRangeFromValueRange(mAccessor, globalRange.value()));
    mDirector.setGlobalValueRange(globalRange.value(), NotificationType::synchronous);
    zoomAcsr.setAttr<Zoom::AttrType::visibleRange>(visibleRange, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setValueRangeMin(double value)
{
    auto const& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
    auto const end = std::max(Tools::getValueRangeFromValueZoomRange(mAccessor, zoomAcsr.getAttr<Zoom::AttrType::globalRange>()).getEnd(), value);
    mDirector.setGlobalValueRange({value, end}, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setValueRangeMax(double value)
{
    auto const& zoomAcsr = mAccessor.getAcsr<AcsrType::valueZoom>();
    auto const start = std::min(Tools::getValueRangeFromValueZoomRange(mAccessor, zoomAcsr.getAttr<Zoom::AttrType::globalRange>()).getStart(), value);
    mDirector.setGlobalValueRange({start, value}, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::setValueRange(juce::Range<double> const& range)
{
    mAccessor.getAcsr<AcsrType::valueZoom>().setAttr<Zoom::AttrType::visibleRange>(range, NotificationType::synchronous);
}

void Track::PropertyGraphicalSection::showChannelLayout()
{
    auto const channelsLayout = mAccessor.getAttr<AttrType::channelsLayout>();
    auto const numChannels = channelsLayout.size();
    auto const numVisibleChannels = static_cast<size_t>(std::count(channelsLayout.cbegin(), channelsLayout.cend(), true));
    juce::PopupMenu menu;
    juce::WeakReference<juce::Component> safePointer(this);
    if(numChannels > 2_z)
    {
        auto const allActive = numChannels != numVisibleChannels;
        menu.addItem(juce::translate("All Channels"), allActive, !allActive, [=, this]()
                     {
                         if(safePointer.get() == nullptr)
                         {
                             return;
                         }
                         auto copy = mAccessor.getAttr<AttrType::channelsLayout>();
                         std::fill(copy.begin(), copy.end(), true);
                         mAccessor.setAttr<AttrType::channelsLayout>(copy, NotificationType::synchronous);
                         showChannelLayout();
                     });

        auto const oneActive = !channelsLayout[0_z] || numVisibleChannels > 1_z;
        menu.addItem(juce::translate("Channel 1 Only"), oneActive, !oneActive, [=, this]()
                     {
                         if(safePointer.get() == nullptr)
                         {
                             return;
                         }
                         auto copy = mAccessor.getAttr<AttrType::channelsLayout>();
                         copy[0_z] = true;
                         std::fill(std::next(copy.begin()), copy.end(), false);
                         mAccessor.setAttr<AttrType::channelsLayout>(copy, NotificationType::synchronous);
                         showChannelLayout();
                     });
    }
    for(size_t channel = 0_z; channel < channelsLayout.size(); ++channel)
    {
        menu.addItem(juce::translate("Channel CHINDEX").replace("CHINDEX", juce::String(channel + 1)), numChannels > 1_z, channelsLayout[channel], [=, this]()
                     {
                         if(safePointer.get() == nullptr)
                         {
                             return;
                         }
                         auto copy = mAccessor.getAttr<AttrType::channelsLayout>();
                         copy[channel] = !copy[channel];
                         if(std::none_of(copy.cbegin(), copy.cend(), [](auto const& state)
                                         {
                                             return state == true;
                                         }))
                         {
                             if(channel < copy.size() - 1_z)
                             {
                                 copy[channel + 1_z] = true;
                             }
                             else
                             {
                                 copy[channel - 1_z] = true;
                             }
                         }
                         mAccessor.setAttr<AttrType::channelsLayout>(copy, NotificationType::synchronous);
                         showChannelLayout();
                     });
    }
    if(!std::exchange(mChannelLayoutActionStarted, true))
    {
        mDirector.startAction();
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mPropertyChannelLayout.entry), [=, this](int menuResult)
                       {
                           if(safePointer.get() != nullptr && menuResult == 0 && std::exchange(mChannelLayoutActionStarted, false))
                           {
                               mDirector.endAction(ActionState::newTransaction, juce::translate("Change track channels layout"));
                           }
                       });
}

void Track::PropertyGraphicalSection::updateZoomMode()
{
    mPropertyValueRangeMode.entry.setItemEnabled(1, Tools::getValueRange(mAccessor.getAttr<AttrType::description>()).has_value());
    mPropertyValueRangeMode.entry.setItemEnabled(2, Tools::getResultRange(mAccessor).has_value());
    mPropertyValueRangeMode.entry.setItemEnabled(3, false);
    switch(mAccessor.getAttr<AttrType::zoomValueMode>())
    {
        case ZoomValueMode::plugin:
            mPropertyValueRangeMode.entry.setSelectedId(1, juce::NotificationType::dontSendNotification);
            break;
        case ZoomValueMode::results:
            mPropertyValueRangeMode.entry.setSelectedId(2, juce::NotificationType::dontSendNotification);
            break;
        case ZoomValueMode::undefined:
        case ZoomValueMode::custom:
            mPropertyValueRangeMode.entry.setSelectedId(3, juce::NotificationType::dontSendNotification);
            break;
    }
}

void Track::PropertyGraphicalSection::updateExtraTheshold()
{
    auto const& thresholds = mAccessor.getAttr<AttrType::extraThresholds>();
    for(auto index = 0_z; index < mPropertyExtraThresholds.size(); ++index)
    {
        auto const value = index < thresholds.size() ? thresholds.at(index) : std::optional<float>();
        auto* property = mPropertyExtraThresholds[index].second.get();
        if(auto* toggle = dynamic_cast<PropertyToggle*>(property))
        {
            toggle->entry.setToggleState(value.has_value() && value.value() > 0.0f, juce::NotificationType::dontSendNotification);
        }
        else if(auto* slider = dynamic_cast<PropertySlider*>(property))
        {
            auto const effective = value.has_value() ? static_cast<double>(value.value()) : slider->entry.getRange().getStart();
            slider->entry.setValue(effective, juce::NotificationType::dontSendNotification);
            slider->numberField.setValue(effective, juce::NotificationType::dontSendNotification);
        }
    }
}

void Track::PropertyGraphicalSection::updateGridPanel()
{
    auto const isLog = mAccessor.getAttr<AttrType::zoomLogScale>() && Tools::hasVerticalZoomInHertz(mAccessor);
    if(isLog)
    {
        Zoom::Grid::Accessor temp;
        temp.copyFrom(getCurrentZoomAcsr().getAcsr<Zoom::AcsrType::grid>(), NotificationType::synchronous);
        auto const reference = temp.getAttr<Zoom::Grid::AttrType::tickReference>();
        auto const nyquist = mAccessor.getAttr<AttrType::sampleRate>() / 2.0;
        auto const scaleRatio = static_cast<float>(std::max(Tools::getMidiFromHertz(nyquist), 1.0) / nyquist);
        temp.setAttr<Zoom::Grid::AttrType::tickReference>(Tools::getHertzFromMidi(reference * scaleRatio), NotificationType::synchronous);
        mZoomGridPropertyPanel.setGrid(temp);
    }
    else
    {
        mZoomGridPropertyPanel.setGrid(getCurrentZoomAcsr().getAcsr<Zoom::AcsrType::grid>());
    }
}

void Track::PropertyGraphicalSection::loadPreset()
{
    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Load graphic preset from file..."), juce::File{}, App::getFileWildCardFor("graphic"));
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
                                      updatePresetState();
                                      return;
                                  }
                                  mDirector.startAction();
                                  auto const exportResult = Exporter::fromGraphicPreset(mAccessor, results.getFirst());
                                  if(exportResult.failed())
                                  {
                                      mDirector.endAction(ActionState::abort);
                                      auto const options = juce::MessageBoxOptions()
                                                               .withIconType(juce::AlertWindow::WarningIcon)
                                                               .withTitle(juce::translate("Failed to load from graphic preset file!"))
                                                               .withMessage(exportResult.getErrorMessage())
                                                               .withButton(juce::translate("Ok"), 0);
                                      juce::AlertWindow::showAsync(options, nullptr);
                                  }
                                  else
                                  {
                                      mDirector.endAction(ActionState::newTransaction, juce::translate("Change track's graphic properties from preset file"));
                                  }
                                  updatePresetState();
                              });
}

void Track::PropertyGraphicalSection::savePreset()
{
    mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Save as graphic preset..."), juce::File{}, App::getFileWildCardFor("graphic"));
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
                                      updatePresetState();
                                      return;
                                  }

                                  auto const result = Exporter::toGraphicPreset(mAccessor, results.getFirst());
                                  if(result.failed())
                                  {
                                      auto const options = juce::MessageBoxOptions()
                                                               .withIconType(juce::AlertWindow::WarningIcon)
                                                               .withTitle(juce::translate("Failed to save a graphic preset file!"))
                                                               .withMessage(result.getErrorMessage())
                                                               .withButton(juce::translate("Ok"), 0);
                                      juce::AlertWindow::showAsync(options, nullptr);
                                  }
                                  updatePresetState();
                              });
}

void Track::PropertyGraphicalSection::saveAsDefaultPreset()
{
    auto preset = mPresetListAccessor.getAttr<PresetList::AttrType::graphic>();
    preset[Tools::getPresetKey(mAccessor)] = mAccessor.getAttr<AttrType::graphicsSettings>();
    mPresetListAccessor.setAttr<PresetList::AttrType::graphic>(preset, NotificationType::synchronous);
    updatePresetState();
}

void Track::PropertyGraphicalSection::deleteDefaultPreset()
{
    auto preset = mPresetListAccessor.getAttr<PresetList::AttrType::graphic>();
    preset.erase(Tools::getPresetKey(mAccessor));
    mPresetListAccessor.setAttr<PresetList::AttrType::graphic>(preset, NotificationType::synchronous);
    updatePresetState();
}

void Track::PropertyGraphicalSection::updatePresetState()
{
    auto const key = Tools::getPresetKey(mAccessor);
    auto const& preset = mPresetListAccessor.getAttr<PresetList::AttrType::graphic>();
    mPropertyPreset.entry.setItemEnabled(MenuPresetId::deleteDefaultPresetId, preset.count(key) > 0_z);
    // There is nothing to mark as selected
    mPropertyPreset.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
}

class TrackPropertyGraphicalSectionUnitTest
: public juce::UnitTest
{
public:
    TrackPropertyGraphicalSectionUnitTest()
    : juce::UnitTest("PropertyGraphicalSection", "Track")
    {
    }

    ~TrackPropertyGraphicalSectionUnitTest() override = default;

    void runTest() override
    {
        using namespace Track;

        // The track has no input, so the hierarchy manager only gives access to the track itself
        class Hierarchy
        : public HierarchyManager
        {
        public:
            Hierarchy(Accessor& accessor)
            : mAccessor(accessor)
            {
            }

            ~Hierarchy() override = default;

            std::vector<TrackInfo> getAvailableTracksFor([[maybe_unused]] juce::String const& ownerIdentifier, [[maybe_unused]] juce::String const& inputIdentifier) const override
            {
                return {};
            }

            bool isTrackValidFor([[maybe_unused]] juce::String const& ownerIdentifier, [[maybe_unused]] juce::String const& inputIdentifier, [[maybe_unused]] juce::String const& inputTrack) const override
            {
                return false;
            }

            bool hasAccessor(juce::String const& identifier) const override
            {
                return identifier == mAccessor.getAttr<AttrType::identifier>();
            }

            Accessor const& getAccessor([[maybe_unused]] juce::String const& identifier) const override
            {
                return mAccessor;
            }

        private:
            Accessor& mAccessor;
        };

        // The section is displayed in a panel, so it doesn't paint its background
        class Background
        : public juce::Component
        {
        public:
            void paint(juce::Graphics& g) override
            {
                g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
            }
        };

        LookAndFeel lookAndFeel;
        lookAndFeel.setColourChart({LookAndFeel::ColourChart::Mode::day});
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        for(auto const isVector : {true, false})
        {
            beginTest(isVector ? "vector" : "value");
            // The values of the columns (e.g. a spectrogram) are not in hertz but their bins correspond to frequencies
            Accessor accessor;
            Plugin::Description description;
            description.output.hasFixedBinCount = true;
            description.output.binCount = isVector ? 513_z : 1_z;
            description.output.unit = isVector ? "dB" : "Hz";
            description.output.hasKnownExtents = true;
            description.output.minValue = isVector ? -120.0f : 0.0f;
            description.output.maxValue = isVector ? 0.0f : 22050.0f;
            if(isVector)
            {
                for(auto index = 0_z; index < description.output.binCount; ++index)
                {
                    description.output.binNames.push_back(juce::String(static_cast<double>(index) * 22050.0 / 512.0, 2).toStdString() + "Hz");
                }
            }
            accessor.setAttr<AttrType::description>(description, NotificationType::synchronous);
            accessor.setAttr<AttrType::sampleRate>(44100.0, NotificationType::synchronous);
            expect(Tools::hasVerticalZoomInHertz(accessor));

            juce::UndoManager undoManager;
            Hierarchy hierarchy(accessor);
            Director director(accessor, undoManager, hierarchy, nullptr);
            PresetList::Accessor presetListAcsr;
            PropertyGraphicalSection section(director, presetListAcsr);
            section.setSize(300, section.getHeight());
            // The analysis is not performed, so the value range of the plugin is applied manually
            auto& valueZoomAcsr = accessor.getAcsr<AcsrType::valueZoom>();
            accessor.setAttr<AttrType::zoomValueMode>(ZoomValueMode::plugin, NotificationType::synchronous);
            valueZoomAcsr.setAttr<Zoom::AttrType::globalRange>(Zoom::Range{description.output.minValue, description.output.maxValue}, NotificationType::synchronous);
            valueZoomAcsr.setAttr<Zoom::AttrType::visibleRange>(isVector ? Zoom::Range{-84.0, -32.0} : Zoom::Range{0.0, 22050.0}, NotificationType::synchronous);

            auto const getProperty = [&](juce::String const& name) -> juce::Component*
            {
                for(auto* child : section.getChildren())
                {
                    auto* property = dynamic_cast<PropertyComponentBase*>(child);
                    if(property != nullptr && property->isVisible() && property->title.getText() == name + ":")
                    {
                        return property;
                    }
                }
                return nullptr;
            };

            // The log scale and the link of the zoom range are placed after the number of bins for the columns
            // and after the value range mode for the points
            auto const* previous = getProperty(juce::translate(isVector ? "Num Bins" : "Value Range Mode"));
            auto const* logScale = getProperty(juce::translate(isVector ? "Bin Log. Scale" : "Value Log. Scale"));
            auto const* rangeLink = getProperty(juce::translate(isVector ? "Bin Range Link" : "Value Range Link"));
            expect(previous != nullptr && logScale != nullptr && rangeLink != nullptr);
            if(previous != nullptr && logScale != nullptr && rangeLink != nullptr)
            {
                expectEquals(logScale->getY(), previous->getBottom());
                expectEquals(rangeLink->getY(), logScale->getBottom());
            }
            Background background;
            background.setSize(section.getWidth(), section.getHeight());
            background.addAndMakeVisible(section);
            expect(TestSnapshot::save(background, isVector ? "Track Property Graphical Section Vector" : "Track Property Graphical Section Value").wasOk());
            background.removeChildComponent(&section);
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }
};

static TrackPropertyGraphicalSectionUnitTest trackPropertyGraphicalSectionUnitTest;

ANALYSE_FILE_END
