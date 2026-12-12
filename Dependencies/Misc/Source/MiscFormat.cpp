#include "MiscFormat.h"

MISC_FILE_BEGIN

juce::String Format::secondsToString(double time, std::array<juce::StringRef, 4> const separators)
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

juce::String Format::secondsToClockString(double time, bool showHours)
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

std::string Format::withFirstCharUpperCase(std::string text)
{
    text[0_z] = static_cast<std::string::value_type>(std::toupper(static_cast<int>(text[0_z])));
    return text;
}

juce::String Format::valueToString(double value, int numDecimals)
{
    if(numDecimals == 0)
    {
        return juce::String(static_cast<int>(value));
    }
    return juce::String(value, numDecimals).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
}

juce::String Format::valueToString(float value, int numDecimals)
{
    if(numDecimals == 0)
    {
        return juce::String(static_cast<int>(value));
    }
    return juce::String(value, numDecimals).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
}

juce::String Format::fontOptionsToString(juce::FontOptions const& options)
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

juce::FontOptions Format::fontOptionsFromString(juce::String const& description)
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

class FormatUnitTest
: public juce::UnitTest
{
public:
    FormatUnitTest()
    : juce::UnitTest("Format", "Format")
    {
    }

    ~FormatUnitTest() override = default;

    void runTest() override
    {
        beginTest("secondsToClockString");
        {
            expectEquals(Format::secondsToClockString(0.0, false), juce::String("0:00:000"));
            expectEquals(Format::secondsToClockString(1.0, false), juce::String("0:01:000"));
            expectEquals(Format::secondsToClockString(72.25, false), juce::String("1:12:250"));
            expectEquals(Format::secondsToClockString(725.0, false), juce::String("12:05:000"));
            expectEquals(Format::secondsToClockString(3728.5, true), juce::String("1:02:08:500"));
            expectEquals(Format::secondsToClockString(128.0, true), juce::String("0:02:08:000"));
            expectEquals(Format::secondsToClockString(59.9996, false), juce::String("1:00:000"));
            expectEquals(Format::secondsToClockString(2.0000000001, false), juce::String("0:02:000"));
            expectEquals(Format::secondsToClockString(-1.5, false), juce::String("-0:01:500"));
            expectEquals(Format::secondsToClockString(-0.0001, false), juce::String("0:00:000"));
        }
    }
};

static FormatUnitTest formatUnitTest;

MISC_FILE_END
