#pragma once

#include "MiscBasics.h"

MISC_FILE_BEGIN

namespace Format
{
    //! @brief Converts a time in seconds to a string with the hours, the minutes, the seconds and the milliseconds
    //! @details Each unit is followed by its separator (e.g. 01h 02m 03s 004ms). The hours, the minutes and the
    //! seconds whose separators are empty are not displayed and their durations are carried over to the next
    //! displayed unit (e.g. 62m 03s 004ms without the hours). The milliseconds are always displayed.
    //! @param time The time in seconds
    //! @param separators The separators of the hours, the minutes, the seconds and the milliseconds
    //! @return The string representation of the time
    juce::String secondsToString(double time, std::array<juce::StringRef, 4> const separators = {"h ", "m ", "s ", "ms"});

    //! @brief Converts a time in seconds to a string with a fixed number of digits (h:mm:ss:mmm or m:ss:mmm)
    //! @details The time is rounded to the millisecond.
    //! @param time The time in seconds
    //! @param showHours If the hours are shown (otherwise the minutes can exceed 59)
    //! @return The string representation of the time
    juce::String secondsToClockString(double time, bool showHours);

    //! @brief Gets a copy of a text with the first character in upper case
    //! @param text The text
    //! @return The text with the first character in upper case
    std::string withFirstCharUpperCase(std::string text);

    //! @brief Converts a value to a string with a maximum number of decimals
    //! @details The trailing zeros and the trailing decimal point are removed (e.g. 1.50 becomes 1.5 and
    //! 2.00 becomes 2). If the number of decimals is 0, the value is truncated to an integer.
    //! @param value The value
    //! @param numDecimals The maximum number of decimals
    //! @return The string representation of the value
    juce::String valueToString(double value, int numDecimals);

    //! @brief Converts a value to a string with a maximum number of decimals
    //! @details The trailing zeros and the trailing decimal point are removed (e.g. 1.50 becomes 1.5 and
    //! 2.00 becomes 2). If the number of decimals is 0, the value is truncated to an integer.
    //! @param value The value
    //! @param numDecimals The maximum number of decimals
    //! @return The string representation of the value
    juce::String valueToString(float value, int numDecimals);

    //! @brief Converts font options to a string
    //! @details The string contains the typeface name followed by a semicolon (if it is not the default sans
    //! serif typeface), the height with one decimal and the style (if it is not the default style), e.g.
    //! "Arial; 12.0 Bold".
    //! @param options The font options
    //! @return The string representation of the font options
    juce::String fontOptionsToString(juce::FontOptions const& options);

    //! @brief Converts a string to font options
    //! @details The string is formatted as by fontOptionsToString(). The default sans serif typeface is used
    //! if the string has no typeface name and the height is 10 if the height is invalid.
    //! @param description The string representation of the font options
    //! @return The font options
    juce::FontOptions fontOptionsFromString(juce::String const& description);

    //! @brief The notation of the pitches
    // clang-format off
    enum class PitchNotation
    {
          scientific //!< The international scientific pitch notation (e.g. A4)
        , midi //!< The MIDI note number (e.g. 69)
    };
    // clang-format on

    //! @brief Converts a MIDI value to a string
    //! @details With the scientific notation, the value is rounded to the nearest note and the
    //! deviation is expressed in cents (e.g. A4+12c).
    //! @param midi The MIDI value
    //! @param notation The pitch notation
    //! @return The string representation of the pitch
    juce::String midiToString(double midi, PitchNotation notation);

    //! @brief Converts a string to a MIDI value
    //! @details With the scientific notation, the string is a note name (C, D, E, F, G, A or B),
    //! followed by optional accidentals (# or b), an octave and an optional deviation in cents
    //! (e.g. A4, C#-1, Bb3+12c). With the MIDI notation, the string is a number.
    //! @param text The string representation of the pitch
    //! @param notation The pitch notation
    //! @return The MIDI value or nothing if the string cannot be parsed
    std::optional<double> midiFromString(juce::String const& text, PitchNotation notation);
} // namespace Format

MISC_FILE_END
