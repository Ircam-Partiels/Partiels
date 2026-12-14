#include "AnlTrackValueEditor.h"
#include "../AnlTrackTools.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Track::ValueEditor::ValueEditor(Accessor const& accessor, juce::Range<double> const& timeRange, size_t channel, size_t index)
: mName("Name", accessor.getAttr<AttrType::name>())
, mPropertyTime(juce::translate("Time"), juce::translate("The time of the marker or the point"), [this](double time)
                {
                    if(onTimeChanged != nullptr)
                    {
                        onTimeChanged(time);
                    }
                })
, mPropertyDuration(juce::translate("Duration"), juce::translate("The duration of the marker or the point"), [this](double duration)
                    {
                        if(onDurationChanged != nullptr)
                        {
                            onDurationChanged(duration);
                        }
                    })
, mLabelTitle("Label", juce::translate("Label") + ":")
, mPropertyValue(juce::translate("Value"), juce::translate("The value of the point"), Tools::getUnit(accessor), {0.0, 0.0}, 0.0, [this](double value)
                 {
                     if(onValueChanged != nullptr)
                     {
                         onValueChanged(mPropertyValue.entry.isOptional() ? std::optional<float>{} : std::optional<float>(static_cast<float>(value)));
                     }
                 })
, mPreviousIcon(ScalableImage::fromSvg(AnlIconsData::ChevronLeft_svg, AnlIconsData::ChevronLeft_svgSize))
, mApplyButton(juce::translate("Apply"))
, mNextIcon(ScalableImage::fromSvg(AnlIconsData::ChevronRight_svg, AnlIconsData::ChevronRight_svgSize))
{
    addAndMakeVisible(mName);
    addAndMakeVisible(mIndex);
    mIndex.setJustificationType(juce::Justification::centredRight);
    mIndex.setTooltip(juce::translate("The index of the result and the number of results of the channel"));
    addAndMakeVisible(mPropertyTime);
    addAndMakeVisible(mPropertyDuration);
    mPropertyTime.entry.setRange(timeRange, juce::NotificationType::dontSendNotification);
    mPropertyDuration.entry.setRange({0.0, timeRange.getLength()}, juce::NotificationType::dontSendNotification);
    addChildComponent(mLabelTitle);
    addChildComponent(mLabelEditor);
    addChildComponent(mPropertyValue);
    addAndMakeVisible(mPreviousButton);
    addAndMakeVisible(mApplyButton);
    addAndMakeVisible(mNextButton);
    // The editor receives the keys when no field is edited
    setWantsKeyboardFocus(true);

    // The buttons don't take the focus of the fields, and display the keys that perform the same actions
    for(auto* button : {&mPreviousButton, &mApplyButton, &mNextButton})
    {
        button->setWantsKeyboardFocus(false);
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    // The chevrons are drawn over the previous and next buttons
    for(auto* icon : {&mPreviousIcon, &mNextIcon})
    {
        icon->setInterceptsMouseClicks(false, false);
        icon->setWantsKeyboardFocus(false);
    }
    mPreviousButton.addAndMakeVisible(mPreviousIcon);
    mNextButton.addAndMakeVisible(mNextIcon);
    lookAndFeelChanged();
    auto const getTooltip = [](juce::String const& description, juce::KeyPress const& key)
    {
        return description + " [" + key.getTextDescription() + "]";
    };
    mPreviousButton.setTooltip(getTooltip(juce::translate("Validate and edit the previous result"), juce::KeyPress(juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0)));
    mPreviousButton.onClick = [this]()
    {
        navigate(false);
    };
    mApplyButton.setTooltip(juce::translate("Apply the changes without closing the window"));
    mApplyButton.onClick = [this]()
    {
        validateFields();
    };
    mNextButton.setTooltip(getTooltip(juce::translate("Validate and edit the next result"), juce::KeyPress(juce::KeyPress::tabKey)));
    mNextButton.onClick = [this]()
    {
        navigate(true);
    };

    // The call-out box is dismissed asynchronously, so the changes notified after the end of the edition are still received
    auto const closeCallOutBox = [this]()
    {
        if(auto* box = findParentComponentOfClass<juce::CallOutBox>())
        {
            box->dismiss();
        }
    };

    mLabelEditor.setMultiLine(true, true);
    mLabelEditor.setReturnKeyStartsNewLine(false);
    mLabelEditor.setScrollbarsShown(true);
    mLabelEditor.setTooltip(juce::translate("The label of the marker (shift + return or alt/option + return inserts a line break)"));
    mLabelTitle.setTooltip(mLabelEditor.getTooltip());
    mLabelEditor.onReturnKey = [=, this]()
    {
        validateLabel();
        closeCallOutBox();
    };
    mLabelEditor.onEscapeKey = [=, this]()
    {
        mIsCancelled = true;
        closeCallOutBox();
    };

    // The field of the value ends its edition when it is validated or cancelled, when it loses the focus, before editing
    // another frame or when the call-out box is dismissed. The field is in a modal state while editing, so a click on the
    // other fields or on the buttons also validates the edition (as the return key), but the call-out box stays open.
    mPropertyValue.entry.onEditorHide = [=, this]()
    {
        if(!mIsValidating && !isMouseButtonDown(true))
        {
            closeCallOutBox();
        }
    };

    setFrame(accessor, channel, index);
}

Track::ValueEditor::~ValueEditor()
{
    // The call-out box is dismissed without notifying the content when the mouse clicks outside
    if(!mIsCancelled)
    {
        validateFields();
    }
}

void Track::ValueEditor::setFrame(Accessor const& accessor, size_t channel, size_t index)
{
    mIsCancelled = false;
    mPreviousIndex.reset();
    mNextIndex.reset();
    mLabelTitle.setVisible(false);
    mLabelEditor.setVisible(false);
    mPropertyValue.setVisible(false);
    mPropertyTime.setEnabled(false);
    mPropertyDuration.setEnabled(false);
    mIndex.setText("", juce::NotificationType::dontSendNotification);
    // The position of the frame in the channel is displayed, and its time and its duration are edited with the fields
    auto const setFrameInfo = [&](auto const& frames)
    {
        auto const& frame = frames.at(index);
        mIndex.setText(juce::String(index + 1_z) + "/" + juce::String(frames.size()), juce::NotificationType::dontSendNotification);
        mPropertyTime.entry.setTime(std::get<0_z>(frame), juce::NotificationType::dontSendNotification);
        mPropertyDuration.entry.setTime(std::get<1_z>(frame), juce::NotificationType::dontSendNotification);
        mPropertyTime.setEnabled(true);
        mPropertyDuration.setEnabled(true);
    };

    // The previous and next frames hidden by the extra thresholds are skipped
    auto const& thresholds = accessor.getAttr<AttrType::extraThresholds>();
    auto const findAdjacentFrames = [&](auto const& frames)
    {
        for(auto i = std::min(index, frames.size()); i > 0_z; --i)
        {
            if(Result::passThresholds(frames.at(i - 1_z), thresholds))
            {
                mPreviousIndex = i - 1_z;
                break;
            }
        }
        for(auto i = index + 1_z; i < frames.size(); ++i)
        {
            if(Result::passThresholds(frames.at(i), thresholds))
            {
                mNextIndex = i;
                break;
            }
        }
    };

    auto const& results = accessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    if(static_cast<bool>(access))
    {
        if(auto const markers = results.getMarkers())
        {
            if(channel < markers->size() && index < markers->at(channel).size())
            {
                auto const& marker = markers->at(channel).at(index);
                setFrameInfo(markers->at(channel));
                mLabel = juce::String(std::get<2_z>(marker));
                mLabelEditor.setText(mLabel, false);
                mLabelTitle.setVisible(true);
                mLabelEditor.setVisible(true);
                findAdjacentFrames(markers->at(channel));
            }
        }
        else if(auto const points = results.getPoints())
        {
            if(channel < points->size() && index < points->at(channel).size())
            {
                auto const& point = points->at(channel).at(index);
                auto& field = mPropertyValue.entry;
                auto const& output = accessor.getAttr<AttrType::description>().output;
                if(output.hasKnownExtents)
                {
                    auto const interval = output.isQuantized ? static_cast<double>(output.quantizeStep) : 0.0;
                    field.setRange({static_cast<double>(output.minValue), static_cast<double>(output.maxValue)}, interval, juce::NotificationType::dontSendNotification);
                }
                field.setNumDecimalsDisplayed(4);
                field.setOptionalSupported(true, " - ");
                setFrameInfo(points->at(channel));
                if(std::get<2_z>(point).has_value())
                {
                    field.setValue(static_cast<double>(std::get<2_z>(point).value()), juce::NotificationType::dontSendNotification);
                }
                else
                {
                    field.setText(" - ", juce::NotificationType::dontSendNotification);
                }
                mPropertyValue.setVisible(true);
                findAdjacentFrames(points->at(channel));
            }
        }
    }

    mPreviousButton.setEnabled(mPreviousIndex.has_value());
    mNextButton.setEnabled(mNextIndex.has_value());

    // The call-out box takes the current size of the content into account (the markers and the points have the same width)
    auto const fieldsHeight = 24 + PropertyComponentBase::defaultHeight * 3 + buttonHeight + buttonMargin * 2;
    auto const labelEditorHeight = [this]()
    {
        if(!mLabelEditor.isVisible())
        {
            return 0;
        }
        auto const textHeight = static_cast<int>(std::ceil(mLabelEditor.getFont().getHeight() * static_cast<float>(numLabelLines)));
        return textHeight + mLabelEditor.getTopIndent() * 2 + mLabelEditor.getBorder().getTopAndBottom();
    }();
    setSize(320, fieldsHeight + labelEditorHeight);
    resized();
}

void Track::ValueEditor::validateLabel()
{
    if(!mLabelEditor.isVisible())
    {
        return;
    }
    auto const text = mLabelEditor.getText().replace("\r\n", "\n");
    if(text != mLabel)
    {
        mLabel = text;
        if(onLabelChanged != nullptr)
        {
            onLabelChanged(text.toStdString());
        }
    }
}

bool Track::ValueEditor::keyPressed(juce::KeyPress const& key)
{
    // The keys that are not used by the text editors of the fields are received here
    if(key.isKeyCode(juce::KeyPress::tabKey))
    {
        navigate(!key.getModifiers().isShiftDown());
        return true;
    }
    // The return key validates the edition and closes the call-out box when no field is edited
    if(key == juce::KeyPress(juce::KeyPress::returnKey))
    {
        if(auto* box = findParentComponentOfClass<juce::CallOutBox>())
        {
            box->dismiss();
            return true;
        }
    }
    // Shift + return is the usual shortcut of the chat applications, alt (option) + return the one of the spreadsheets
    auto const insertsLineBreak = key == juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::shiftModifier, 0) || key == juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::altModifier, 0);
    if(insertsLineBreak && mLabelEditor.isVisible())
    {
        mLabelEditor.insertTextAtCaret("\n");
        return true;
    }
    return false;
}

void Track::ValueEditor::validateFields()
{
    validateLabel();
    // The fields of the time, the duration and the value are labels that notify the changes when their editors are
    // hidden (the time can change the index of the frame, so the adjacent frames are only used after the validation)
    juce::ScopedValueSetter<bool> const scopedValue(mIsValidating, true);
    auto const hideEditors = [](juce::Component& component, auto const& self) -> void
    {
        for(auto* child : component.getChildren())
        {
            if(auto* label = dynamic_cast<juce::Label*>(child); label != nullptr && label->isBeingEdited())
            {
                label->hideEditor(false);
            }
            else
            {
                self(*child, self);
            }
        }
    };
    hideEditors(*this, hideEditors);
}

void Track::ValueEditor::navigate(bool next)
{
    validateFields();
    auto const index = next ? mNextIndex : mPreviousIndex;
    if(index.has_value() && onNavigate != nullptr)
    {
        onNavigate(index.value());
    }
}

void Track::ValueEditor::lookAndFeelChanged()
{
    // The chevrons have the colour of the text of the buttons, so they are as visible as the text of the apply button
    // when the buttons are enabled (the icons are dimmed when the buttons are disabled)
    for(auto* icon : {&mPreviousIcon, &mNextIcon})
    {
        icon->setColour(Icon::ColourIds::normalColourId, findColour(juce::TextButton::ColourIds::textColourOffId));
    }
}

void Track::ValueEditor::paintOverChildren(juce::Graphics& g)
{
    // The outline makes the field of the label visible on the background of the call-out box (it is drawn by the
    // editor because the outline of the text editor changes its thickness when it has the focus)
    if(mLabelEditor.isVisible())
    {
        g.setColour(findColour(Decorator::ColourIds::normalBorderColourId));
        g.drawRect(mLabelEditor.getBounds(), 1);
    }
}

void Track::ValueEditor::resized()
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop(24);
    mIndex.setBounds(header.removeFromRight(80));
    mName.setBounds(header);
    mPropertyTime.setBounds(bounds.removeFromTop(PropertyComponentBase::defaultHeight));
    mPropertyDuration.setBounds(bounds.removeFromTop(PropertyComponentBase::defaultHeight));
    auto const fieldBounds = bounds.removeFromTop(PropertyComponentBase::defaultHeight);
    mLabelTitle.setBounds(fieldBounds);
    mPropertyValue.setBounds(fieldBounds);
    // The buttons are below the fields: previous on the left, apply at the center and next on the right
    auto buttonBounds = bounds.removeFromBottom(buttonHeight + buttonMargin * 2).reduced(2, buttonMargin);
    mApplyButton.setBounds(buttonBounds.withSizeKeepingCentre(64, buttonHeight));
    mPreviousButton.setBounds(buttonBounds.removeFromLeft(28));
    mNextButton.setBounds(buttonBounds.removeFromRight(28));
    // The size of the chevrons keeps their proportions and centers them on whole pixels
    mPreviousIcon.setBounds(mPreviousButton.getLocalBounds().withSizeKeepingCentre(6, 10));
    mNextIcon.setBounds(mNextButton.getLocalBounds().withSizeKeepingCentre(6, 10));
    mLabelEditor.setBounds(bounds.reduced(2, 0));
}

class TrackValueEditorUnitTest
: public juce::UnitTest
{
public:
    TrackValueEditorUnitTest()
    : juce::UnitTest("Track", "ValueEditor")
    {
    }

    ~TrackValueEditorUnitTest() override = default;

    void runTest() override
    {
        using namespace Track;

        beginTest("marker label");
        {
            Accessor accessor;
            accessor.setAttr<AttrType::name>("Markers", NotificationType::synchronous);
            // The second marker is hidden by the threshold of the extra output
            accessor.setAttr<AttrType::results>(Results(std::vector<Results::Markers>{{{0.5, 0.0, "A", {1.0f}}, {1.0, 0.0, "Hidden", {0.0f}}, {1.5, 0.0, "Verse\nPiano", {1.0f}}, {2.0, 0.0, "C", {1.0f}}}}), NotificationType::synchronous);
            accessor.setAttr<AttrType::extraThresholds>(std::vector<std::optional<float>>{0.5f}, NotificationType::synchronous);

            std::vector<std::string> labels;
            std::vector<size_t> navigations;
            {
                ValueEditor editor(accessor, {0.0, 10.0}, 0_z, 2_z);
                editor.onLabelChanged = [&](std::string const& label)
                {
                    labels.push_back(label);
                };
                editor.onNavigate = [&](size_t index)
                {
                    navigations.push_back(index);
                };
                auto* textEditor = findChild<juce::TextEditor>(editor);
                auto* value = findChild<PropertyNumber>(editor);
                auto const buttons = findChildren<juce::TextButton>(editor);
                expect(textEditor != nullptr && value != nullptr && buttons.size() == 3_z);
                if(textEditor != nullptr && value != nullptr && buttons.size() == 3_z)
                {
                    auto& previousButton = *buttons.at(0_z);
                    auto& applyButton = *buttons.at(1_z);
                    auto& nextButton = *buttons.at(2_z);
                    // The tooltips of the buttons display their keys
                    expect(previousButton.getTooltip().contains(juce::KeyPress(juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0).getTextDescription()));
                    expect(nextButton.getTooltip().contains(juce::KeyPress(juce::KeyPress::tabKey).getTextDescription()));
                    expect(previousButton.isEnabled() && applyButton.isEnabled() && nextButton.isEnabled());
                    // The editor receives the keys when no field is edited
                    expect(editor.getWantsKeyboardFocus());
                    // The index of the marker and the number of markers are displayed next to the name of the track
                    auto const titles = findChildren<juce::Label>(editor);
                    expect(titles.size() > 1_z && titles.at(1_z)->getText() == "3/4");
                    expect(textEditor->isVisible() && textEditor->isMultiLine());
                    expect(!value->isVisible());
                    // The line breaks are displayed in the text editor
                    expectEquals(textEditor->getText(), juce::String("Verse\nPiano"));
                    expect(saveSnapshot(editor, "Track Value Editor Marker").wasOk());

                    // Shift + return and alt (option) + return insert a line break
                    textEditor->setText("Chorus", false);
                    textEditor->moveCaretToEnd();
                    expect(editor.keyPressed(juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::shiftModifier, 0)));
                    textEditor->insertTextAtCaret("Voice");
                    expect(editor.keyPressed(juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::altModifier, 0)));
                    textEditor->insertTextAtCaret("Choir");
                    expect(!editor.keyPressed(juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::commandModifier, 0)));
                    expectEquals(textEditor->getText(), juce::String("Chorus\nVoice\nChoir"));

                    // The tab key validates the label and asks for the next visible frame, shift + tab for the previous one
                    expect(editor.keyPressed(juce::KeyPress(juce::KeyPress::tabKey)));
                    expect(labels == std::vector<std::string>{"Chorus\nVoice\nChoir"});
                    expect(navigations == std::vector<size_t>{3_z});
                    expect(editor.keyPressed(juce::KeyPress(juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0)));
                    expectEquals(labels.size(), 1_z);
                    expect(navigations == std::vector<size_t>{3_z, 0_z});

                    // The buttons perform the same actions
                    textEditor->setText("D", false);
                    expect(nextButton.onClick != nullptr && previousButton.onClick != nullptr);
                    if(nextButton.onClick != nullptr && previousButton.onClick != nullptr)
                    {
                        nextButton.onClick();
                        previousButton.onClick();
                    }
                    expect(labels == std::vector<std::string>{"Chorus\nVoice\nChoir", "D"});
                    expect(navigations == std::vector<size_t>{3_z, 0_z, 3_z, 0_z});

                    // The apply button validates the label without navigating
                    textEditor->setText("E", false);
                    expect(applyButton.onClick != nullptr);
                    if(applyButton.onClick != nullptr)
                    {
                        applyButton.onClick();
                        applyButton.onClick();
                    }
                    expect(labels == std::vector<std::string>{"Chorus\nVoice\nChoir", "D", "E"});
                    expectEquals(navigations.size(), 4_z);

                    // Another frame can be edited with the same editor, the buttons are disabled without adjacent frame
                    editor.setFrame(accessor, 0_z, 0_z);
                    expectEquals(textEditor->getText(), juce::String("A"));
                    expect(!previousButton.isEnabled() && nextButton.isEnabled());
                    editor.setFrame(accessor, 0_z, 3_z);
                    expect(previousButton.isEnabled() && !nextButton.isEnabled());
                    textEditor->setText("B", false);
                }
            }
            // The label is validated when the editor is deleted (by a click outside the call-out box)
            expect(labels == std::vector<std::string>{"Chorus\nVoice\nChoir", "D", "E", "B"});

            {
                ValueEditor editor(accessor, {0.0, 10.0}, 0_z, 0_z);
                editor.onLabelChanged = [&](std::string const& label)
                {
                    labels.push_back(label);
                };
                auto* textEditor = findChild<juce::TextEditor>(editor);
                expect(textEditor != nullptr);
                if(textEditor != nullptr)
                {
                    // The escape key cancels the edition
                    textEditor->setText("C", false);
                    expect(textEditor->onEscapeKey != nullptr);
                    if(textEditor->onEscapeKey != nullptr)
                    {
                        textEditor->onEscapeKey();
                    }
                }
            }
            expectEquals(labels.size(), 4_z);
        }

        beginTest("point value");
        {
            Accessor accessor;
            accessor.setAttr<AttrType::name>("Points", NotificationType::synchronous);
            accessor.setAttr<AttrType::results>(Results(std::vector<Results::Points>{{{0.5, 0.0, 440.0f, {}}, {1.5, 0.0, std::optional<float>{}, {}}}}), NotificationType::synchronous);
            for(auto const index : {0_z, 1_z})
            {
                ValueEditor editor(accessor, {0.0, 10.0}, 0_z, index);
                auto* textEditor = findChild<juce::TextEditor>(editor);
                auto* value = findChild<PropertyNumber>(editor);
                expect(textEditor != nullptr && value != nullptr);
                if(textEditor == nullptr || value == nullptr)
                {
                    continue;
                }
                expect(!textEditor->isVisible());
                expect(value->isVisible());
                expect(value->entry.isOptional() == (index == 1_z));
                expect(index == 1_z || std::abs(value->entry.getValue() - 440.0) < 1e-6);
                expect(saveSnapshot(editor, "Track Value Editor Point " + juce::String(index)).wasOk());

                std::vector<std::optional<float>> newValues;
                std::vector<size_t> navigations;
                editor.onValueChanged = [&](std::optional<float> newValue)
                {
                    newValues.push_back(newValue);
                };
                editor.onNavigate = [&](size_t adjacentIndex)
                {
                    navigations.push_back(adjacentIndex);
                };
                value->entry.setText("220", juce::NotificationType::sendNotificationSync);
                // An empty text removes the value of the point
                value->entry.setText("", juce::NotificationType::sendNotificationSync);
                expectEquals(newValues.size(), 2_z);
                if(newValues.size() == 2_z)
                {
                    expect(newValues.front().has_value() && std::abs(*newValues.front() - 220.0f) < 1e-6f);
                    expect(!newValues.back().has_value());
                }
                expect(editor.keyPressed(juce::KeyPress(juce::KeyPress::tabKey, index == 1_z ? juce::ModifierKeys::shiftModifier : juce::ModifierKeys::noModifiers, 0)));
                expect(navigations == std::vector<size_t>{index == 1_z ? 0_z : 1_z});
            }
        }

        beginTest("time and duration");
        {
            Accessor accessor;
            accessor.setAttr<AttrType::results>(Results(std::vector<Results::Markers>{{{0.5, 0.25, "A", {}}, {1.5, 0.75, "B", {}}}}), NotificationType::synchronous);
            ValueEditor editor(accessor, {0.0, 10.0}, 0_z, 1_z);
            std::vector<double> times;
            std::vector<double> durations;
            editor.onTimeChanged = [&](double time)
            {
                times.push_back(time);
            };
            editor.onDurationChanged = [&](double duration)
            {
                durations.push_back(duration);
            };
            auto const fields = findChildren<PropertyHMSmsField>(editor);
            expectEquals(fields.size(), 2_z);
            if(fields.size() == 2_z)
            {
                auto& time = fields.front()->entry;
                auto& duration = fields.back()->entry;
                expectWithinAbsoluteError(time.getTime(), 1.5, 1e-6);
                expectWithinAbsoluteError(duration.getTime(), 0.75, 1e-6);

                // The changes of the fields are notified
                time.setTime(2.0, juce::NotificationType::sendNotificationSync);
                duration.setTime(0.5, juce::NotificationType::sendNotificationSync);
                expect(times.size() == 1_z && std::abs(times.front() - 2.0) < 1e-6);
                expect(durations.size() == 1_z && std::abs(durations.front() - 0.5) < 1e-6);

                // The fields are limited by the time range
                time.setTime(20.0, juce::NotificationType::sendNotificationSync);
                expect(times.size() == 2_z && std::abs(times.back() - 10.0) < 1e-6);

                // The fields are updated with the frame
                editor.setFrame(accessor, 0_z, 0_z);
                expectWithinAbsoluteError(time.getTime(), 0.5, 1e-6);
                expectWithinAbsoluteError(duration.getTime(), 0.25, 1e-6);
                expectEquals(times.size(), 2_z);
                expectEquals(durations.size(), 1_z);
            }
        }

        beginTest("invalid frame");
        {
            Accessor accessor;
            accessor.setAttr<AttrType::results>(Results(std::vector<Results::Markers>{{{0.5, 0.0, "A", {}}}}), NotificationType::synchronous);
            ValueEditor editor(accessor, {0.0, 10.0}, 0_z, 1_z);
            auto* textEditor = findChild<juce::TextEditor>(editor);
            auto* value = findChild<PropertyNumber>(editor);
            expect(textEditor != nullptr && !textEditor->isVisible());
            expect(value != nullptr && !value->isVisible());
        }
    }

private:
    template <typename T>
    static T* findChild(juce::Component& component)
    {
        for(auto* child : component.getChildren())
        {
            if(auto* typedChild = dynamic_cast<T*>(child))
            {
                return typedChild;
            }
        }
        return nullptr;
    }

    template <typename T>
    static std::vector<T*> findChildren(juce::Component& component)
    {
        std::vector<T*> children;
        for(auto* child : component.getChildren())
        {
            if(auto* typedChild = dynamic_cast<T*>(child))
            {
                children.push_back(typedChild);
            }
        }
        return children;
    }

    static juce::Result saveSnapshot(juce::Component& component, juce::String const& name)
    {
        // The editor is displayed in a call-out box, so it doesn't paint its background
        class Background
        : public juce::Component
        {
        public:
            void paint(juce::Graphics& g) override
            {
                g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
            }
        };

        Background background;
        background.setSize(component.getWidth(), component.getHeight());
        background.addAndMakeVisible(component);
        auto const result = TestSnapshot::save(background, name);
        background.removeChildComponent(&component);
        return result;
    }
};

static TrackValueEditorUnitTest trackValueEditorUnitTest;

ANALYSE_FILE_END
