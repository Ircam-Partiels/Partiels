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

juce::String Format::midiToString(double midi, PitchNotation notation)
{
    if(std::isnan(midi) || !std::isfinite(midi))
    {
        return {};
    }
    switch(notation)
    {
        case PitchNotation::scientific:
        {
            static constexpr std::array<char const*, 12_z> names{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            auto const note = static_cast<int>(std::round(midi));
            auto const cents = static_cast<int>(std::round((midi - static_cast<double>(note)) * 100.0));
            auto const pitchClass = ((note % 12) + 12) % 12;
            auto const octave = (note - pitchClass) / 12 - 1;
            auto const deviation = cents == 0 ? juce::String() : ((cents > 0 ? "+" : "") + juce::String(cents) + "c");
            return juce::String(names.at(static_cast<size_t>(pitchClass))) + juce::String(octave) + deviation;
        }
        case PitchNotation::midi:
        {
            return valueToString(midi, 2);
        }
    }
    return {};
}

std::optional<double> Format::midiFromString(juce::String const& text, PitchNotation notation)
{
    auto const parseNumber = [](juce::String const& number) -> std::optional<double>
    {
        if(number.isEmpty() || !number.containsOnly("+-0123456789.") || !number.containsAnyOf("0123456789") || number.lastIndexOfAnyOf("+-") > 0 || number.indexOfChar('.') != number.lastIndexOfChar('.'))
        {
            return {};
        }
        return number.getDoubleValue();
    };

    auto const trimmed = text.removeCharacters(" \t").toLowerCase();
    switch(notation)
    {
        case PitchNotation::scientific:
        {
            if(trimmed.isEmpty())
            {
                return {};
            }
            // The note name
            static std::array<int, 7_z> const pitchClasses{9, 11, 0, 2, 4, 5, 7};
            auto ptr = trimmed.getCharPointer();
            auto const letter = static_cast<int>(*ptr);
            if(letter < static_cast<int>('a') || letter > static_cast<int>('g'))
            {
                return {};
            }
            auto pitchClass = pitchClasses.at(static_cast<size_t>(letter - static_cast<int>('a')));
            ++ptr;
            // The accidentals
            while(*ptr == '#' || *ptr == 'b')
            {
                pitchClass += *ptr == '#' ? 1 : -1;
                ++ptr;
            }
            // The octave
            juce::String octave;
            if(*ptr == '-')
            {
                octave += "-";
                ++ptr;
            }
            while(juce::CharacterFunctions::isDigit(*ptr))
            {
                octave += *ptr;
                ++ptr;
            }
            if(!octave.containsAnyOf("0123456789"))
            {
                return {};
            }
            auto const midi = static_cast<double>((octave.getIntValue() + 1) * 12 + pitchClass);
            // The deviation in cents
            auto remaining = juce::String(ptr);
            if(remaining.isEmpty())
            {
                return midi;
            }
            for(auto const* suffix : {"cents", "cent", "ct", "c"})
            {
                if(remaining.endsWith(suffix))
                {
                    remaining = remaining.dropLastCharacters(static_cast<int>(std::strlen(suffix)));
                    break;
                }
            }
            if(!remaining.startsWithChar('+') && !remaining.startsWithChar('-'))
            {
                return {};
            }
            auto const cents = parseNumber(remaining);
            if(!cents.has_value())
            {
                return {};
            }
            return midi + cents.value() / 100.0;
        }
        case PitchNotation::midi:
        {
            return parseNumber(trimmed.startsWith("midi") ? trimmed.substring(4) : trimmed);
        }
    }
    return {};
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

        beginTest("midi to scientific pitch notation");
        {
            expectEquals(Format::midiToString(69.0, Format::PitchNotation::scientific), juce::String("A4"));
            expectEquals(Format::midiToString(60.0, Format::PitchNotation::scientific), juce::String("C4"));
            expectEquals(Format::midiToString(61.0, Format::PitchNotation::scientific), juce::String("C#4"));
            expectEquals(Format::midiToString(0.0, Format::PitchNotation::scientific), juce::String("C-1"));
            expectEquals(Format::midiToString(-1.0, Format::PitchNotation::scientific), juce::String("B-2"));
            expectEquals(Format::midiToString(69.12, Format::PitchNotation::scientific), juce::String("A4+12c"));
            expectEquals(Format::midiToString(68.7, Format::PitchNotation::scientific), juce::String("A4-30c"));
            expectEquals(Format::midiToString(71.6, Format::PitchNotation::scientific), juce::String("C5-40c"));
        }

        beginTest("scientific pitch notation to midi");
        {
            auto const expectMidi = [this](juce::String const& text, double expected)
            {
                auto const midi = Format::midiFromString(text, Format::PitchNotation::scientific);
                expect(midi.has_value(), text);
                expectWithinAbsoluteError(midi.value_or(-1000.0), expected, 1e-9, text);
            };
            expectMidi("A4", 69.0);
            expectMidi("a4", 69.0);
            expectMidi("C#4", 61.0);
            expectMidi("Db4", 61.0);
            expectMidi("Bb3", 58.0);
            expectMidi("B3", 59.0);
            expectMidi("Cb4", 59.0);
            expectMidi("C-1", 0.0);
            expectMidi("B-2", -1.0);
            expectMidi("A4+12c", 69.12);
            expectMidi("A4 -30 cents", 68.7);
            expectMidi("C-1+50", 0.5);
            expectMidi("G10", 139.0);

            expect(!Format::midiFromString("", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("H4", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("A", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("A#", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("A4x", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("A4c", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("A4+", Format::PitchNotation::scientific).has_value());
            expect(!Format::midiFromString("69", Format::PitchNotation::scientific).has_value());
        }

        beginTest("midi notation");
        {
            expectEquals(Format::midiToString(69.0, Format::PitchNotation::midi), juce::String("69"));
            expectEquals(Format::midiToString(69.123, Format::PitchNotation::midi), juce::String("69.12"));
            expectWithinAbsoluteError(Format::midiFromString("69", Format::PitchNotation::midi).value_or(-1000.0), 69.0, 1e-9);
            expectWithinAbsoluteError(Format::midiFromString("69.5", Format::PitchNotation::midi).value_or(-1000.0), 69.5, 1e-9);
            expectWithinAbsoluteError(Format::midiFromString("MIDI 60", Format::PitchNotation::midi).value_or(-1000.0), 60.0, 1e-9);
            expectWithinAbsoluteError(Format::midiFromString("-3", Format::PitchNotation::midi).value_or(-1000.0), -3.0, 1e-9);
            expect(!Format::midiFromString("", Format::PitchNotation::midi).has_value());
            expect(!Format::midiFromString("A4", Format::PitchNotation::midi).has_value());
            expect(!Format::midiFromString("6-9", Format::PitchNotation::midi).has_value());
            expect(!Format::midiFromString("6.9.1", Format::PitchNotation::midi).has_value());
        }

        beginTest("round trip");
        {
            for(auto midi = -12.0; midi < 140.0; midi += 0.37)
            {
                for(auto const notation : {Format::PitchNotation::scientific, Format::PitchNotation::midi})
                {
                    auto const parsed = Format::midiFromString(Format::midiToString(midi, notation), notation);
                    expect(parsed.has_value());
                    expectWithinAbsoluteError(parsed.value_or(-1000.0), midi, 0.005 + 1e-9);
                }
            }
        }
    }
};

static FormatUnitTest formatUnitTest;

MISC_FILE_END
