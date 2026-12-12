#pragma once

#include "MiscBasics.h"

MISC_FILE_BEGIN

namespace Format
{
    inline juce::String secondsToString(double time, std::array<juce::StringRef, 4> const separators = {"h ", "m ", "s ", "ms"})
    {
        std::array<int, 4> values;
        values[0] = separators[0].isEmpty() ? 0 : static_cast<int>(std::floor(time / 3600.0));
        values[1] = separators[1].isEmpty() ? 0 : static_cast<int>(std::floor((time - static_cast<double>(values[0] * 3600)) / 60.0));
        values[2] = separators[2].isEmpty() ? 0 : static_cast<int>(std::floor(time - static_cast<double>(values[0] * 3600) - static_cast<double>(values[1] * 60)));
        values[3] = static_cast<int>(std::round(std::fmod(time * 1000.0, 1000.0)));
        juce::String text;
        for(size_t i = 0; i < 3; ++i)
        {
            if(separators[i].isNotEmpty())
            {
                text += juce::String::formatted("%02d" + separators[i], values[i]);
            }
        }
        return text + juce::String::formatted("%03d" + separators[3], values[3]);
    }

    //! @brief Converts a time in seconds to a string with a fixed number of digits (h:mm:ss:mmm or m:ss:mmm)
    //! @param time The time in seconds
    //! @param showHours If the hours are shown
    //! @return The string
    inline juce::String secondsToClockString(double time, bool showHours)
    {
        // The time is rounded to the millisecond before being split so the seconds never reach 60
        auto const total = std::llround(std::abs(time) * 1000.0);
        auto const totalSeconds = total / 1000;
        auto const minutes = showHours ? (totalSeconds / 60) % 60 : totalSeconds / 60;
        juce::String text(time < 0.0 && total > 0 ? "-" : "");
        if(showHours)
        {
            text += juce::String(totalSeconds / 3600) + ":" + juce::String::formatted("%02lld", minutes);
        }
        else
        {
            text += juce::String(minutes);
        }
        return text + juce::String::formatted(":%02lld:%03lld", totalSeconds % 60, total % 1000);
    }

    inline std::string withFirstCharUpperCase(std::string text)
    {
        text[0_z] = static_cast<std::string::value_type>(std::toupper(static_cast<int>(text[0_z])));
        return text;
    }

    inline juce::String valueToString(double value, int numDecimals)
    {
        if(numDecimals == 0)
        {
            return juce::String(static_cast<int>(value));
        }
        return juce::String(value, numDecimals).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    }

    inline juce::String valueToString(float value, int numDecimals)
    {
        if(numDecimals == 0)
        {
            return juce::String(static_cast<int>(value));
        }
        return juce::String(value, numDecimals).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    }

    inline juce::String fontOptionsToString(juce::FontOptions const& options)
    {
        juce::String s;
        juce::Font f(options);
        if(f.getTypefaceName() != juce::Font::getDefaultSansSerifFontName())
        {
            s << f.getTypefaceName() << "; ";
        }
        s << juce::String(f.getHeight(), 1);
        if(f.getTypefaceStyle() != juce::Font::getDefaultStyle())
        {
            s << ' ' << f.getTypefaceStyle();
        }
        return s;
    }

    inline juce::FontOptions fontOptionsFromString(juce::String const& description)
    {
        auto const separator = description.indexOfChar(';');
        juce::String name;
        if(separator > 0)
        {
            name = description.substring(0, separator).trim();
        }
        if(name.isEmpty())
        {
            name = juce::Font::getDefaultSansSerifFontName();
        }
        auto const sizeAndStyle(description.substring(separator + 1).trimStart());
        auto const height = sizeAndStyle.getFloatValue();
        auto const style(sizeAndStyle.fromFirstOccurrenceOf(" ", false, false));
        return juce::FontOptions(name, style, height <= 0 ? 10 : height);
    }
} // namespace Format

MISC_FILE_END
