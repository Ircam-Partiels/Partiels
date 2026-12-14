#include "AnlTrackExporter.h"
#include "AnlTrackRenderer.h"
#include "AnlTrackSection.h"
#include "AnlTrackTools.h"

ANALYSE_FILE_BEGIN

namespace
{
    juce::Result failed(juce::String const& name, juce::String const& format, juce::String const& reason)
    {
        return juce::Result::fail(juce::translate("The export of the track TKNAME as FORMATNAME failed because ERRSTR.").replace("TKNAME", name).replace("FORMATNAME", format).replace("ERRSTR", reason));
    }

    // clang-format off
    enum class ErrorType
    {
          dataLocked
        , dataInvalid
        , streamAccessFailure
        , streamWritingFailure
        , fileAccessFailure
    };
    // clang-format on

    juce::Result failed(juce::String const& name, juce::String const& format, ErrorType const error, juce::File const& file = {})
    {
        switch(error)
        {
            case ErrorType::dataLocked:
                return failed(name, format, "the result data are being processed");
            case ErrorType::dataInvalid:
                return failed(name, format, "the result data are invalid");
            case ErrorType::streamAccessFailure:
                return failed(name, format, "the output stream cannot be opened");
            case ErrorType::streamWritingFailure:
                return failed(name, format, "the output stream cannot be written");
            case ErrorType::fileAccessFailure:
                return failed(name, format, juce::String("the file FILEPATH cannot be accessed").replace("FILEPATH", file.getFullPathName()));
        }
        return failed(name, format, "of an unknown reason");
    }

    juce::Result aborted(juce::String const& name, juce::String const& format)
    {
        return juce::Result::fail(juce::translate("The export of the track TKNAME as FORMATNAME has been aborted.").replace("TKNAME", name).replace("FORMATNAME", format));
    }
} // namespace

juce::Result Track::Exporter::fromProcessorPreset(Accessor& accessor, juce::File const& file)
{
    auto xml = juce::XmlDocument::parse(file);
    if(xml == nullptr)
    {
        return juce::Result::fail(juce::translate("The processor preset file FLNAME cannot be parsed.").replace("FLNAME", file.getFullPathName()));
    }
    if(!xml->hasTagName("preset"))
    {
        return juce::Result::fail(juce::translate("The processor preset file FLNAME is not valid.").replace("FLNAME", file.getFullPathName()));
    }

    auto const key = XmlParser::fromXml(*xml.get(), "key", Plugin::Key());
    if(key != accessor.getAttr<AttrType::key>())
    {
        return juce::Result::fail(juce::translate("The plugin key of the processor preset file FLNAME doesn't correspond to the track.").replace("FLNAME", file.getFullPathName()));
    }
    accessor.setAttr<AttrType::state>(XmlParser::fromXml(*xml.get(), "state", accessor.getAttr<AttrType::state>()), NotificationType::synchronous);
    return juce::Result::ok();
}

juce::Result Track::Exporter::toProcessorPreset(Accessor const& accessor, juce::File const& file)
{
    auto const name = accessor.getAttr<AttrType::name>();

    auto const title = juce::translate("Export as processor preset failed!");
    auto xml = std::make_unique<juce::XmlElement>("preset");

    XmlParser::toXml(*xml.get(), "key", accessor.getAttr<AttrType::key>());
    XmlParser::toXml(*xml.get(), "state", accessor.getAttr<AttrType::state>());

    if(!xml->writeTo(file))
    {
        return juce::Result::fail(juce::translate("The track ANLNAME cannot be exported as a processor preset because the file FLNAME cannot be written.").replace("ANLNAME", name).replace("FLNAME", file.getFullPathName()));
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::fromGraphicPreset(Accessor& accessor, juce::File const& file)
{
    auto xml = juce::XmlDocument::parse(file);
    if(xml == nullptr)
    {
        return juce::Result::fail(juce::translate("The graphic preset file FLNAME cannot be parsed.").replace("FLNAME", file.getFullPathName()));
    }
    if(!xml->hasTagName("graphicPreset"))
    {
        return juce::Result::fail(juce::translate("The graphic preset file FLNAME is not valid.").replace("FLNAME", file.getFullPathName()));
    }

    auto const key = XmlParser::fromXml(*xml.get(), "key", Plugin::Key());
    if(key != accessor.getAttr<AttrType::key>())
    {
        return juce::Result::fail(juce::translate("The plugin key of the graphic preset file FLNAME doesn't correspond to the track.").replace("FLNAME", file.getFullPathName()));
    }

    auto const settings = XmlParser::fromXml(*xml.get(), "graphicsSettings", accessor.getAttr<AttrType::graphicsSettings>());
    accessor.setAttr<AttrType::graphicsSettings>(settings, NotificationType::synchronous);

    return juce::Result::ok();
}

juce::Result Track::Exporter::toGraphicPreset(Accessor const& accessor, juce::File const& file)
{
    auto const name = accessor.getAttr<AttrType::name>();

    auto xml = std::make_unique<juce::XmlElement>("graphicPreset");

    XmlParser::toXml(*xml.get(), "key", accessor.getAttr<AttrType::key>());
    XmlParser::toXml(*xml.get(), "graphicsSettings", accessor.getAttr<AttrType::graphicsSettings>());

    if(!xml->writeTo(file))
    {
        return juce::Result::fail(juce::translate("The track ANLNAME cannot be exported as a graphic preset because the file FLNAME cannot be written.").replace("ANLNAME", name).replace("FLNAME", file.getFullPathName()));
    }
    return juce::Result::ok();
}

juce::Image Track::Exporter::toImage(Accessor const& accessor, Zoom::Accessor const& timeZoomAccessor, std::set<size_t> const& channels, int width, int height, int scaledWidth, int scaledHeight, Zoom::Grid::Justification outsideGridJustification)
{
    juce::Image image(juce::Image::PixelFormat::ARGB, scaledWidth, scaledHeight, true);
    juce::Graphics g(image);
    g.setImageResamplingQuality(juce::Graphics::ResamplingQuality::highResamplingQuality);
    auto const scaleWidth = static_cast<float>(scaledWidth) / static_cast<float>(width);
    auto const scaleHeight = static_cast<float>(scaledHeight) / static_cast<float>(height);
    g.addTransform(juce::AffineTransform::scale(scaleWidth, scaleHeight));
    auto const bounds = juce::Rectangle<int>(0, 0, width, height);
    // The background is only painted behind the plot, the outside grid remains transparent
    g.setColour(accessor.getAttr<AttrType::graphicsSettings>().colours.background);
    g.fillRect(Renderer::getOutsideGridBorder(outsideGridJustification).subtractedFrom(bounds));
    auto const& laf = juce::Desktop::getInstance().getDefaultLookAndFeel();

    auto const channelLayout = accessor.getAttr<AttrType::channelsLayout>();
    auto channelVisibility = channels.empty() ? channelLayout : std::vector<bool>(channelLayout.size(), false);
    for(auto const& channel : channels)
    {
        if(channel < channelVisibility.size())
        {
            channelVisibility[channel] = true;
        }
    }

    auto const colour = laf.findColour(Decorator::ColourIds::normalBorderColourId);
    Renderer::paint(accessor, timeZoomAccessor, g, bounds, channelVisibility, colour, outsideGridJustification);
    return image;
}

juce::Result Track::Exporter::toImage(Accessor const& accessor, Zoom::Accessor const& timeZoomAccessor, std::set<size_t> const& channels, juce::File const& file, int width, int height, int scaledWidth, int scaledHeight, Zoom::Grid::Justification outsideGridJustification, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "image";

    if(width <= 0 || height <= 0)
    {
        return failed(name, format, "the size is invalid");
    }

    juce::TemporaryFile temp(file);
    auto* imageFormat = juce::ImageFileFormat::findImageFormatForFileExtension(temp.getFile());
    auto const xDensity = std::round(static_cast<double>(scaledWidth) / static_cast<double>(width) * 72.0);
    auto const yDensity = std::round(static_cast<double>(scaledHeight) / static_cast<double>(height) * 72.0);
    if(auto* pngFormat = dynamic_cast<juce::PNGImageFormat*>(imageFormat))
    {
        pngFormat->setDensity(static_cast<juce::uint32>(xDensity), static_cast<juce::uint32>(yDensity));
    }
    else if(auto* jpegFormat = dynamic_cast<juce::JPEGImageFormat*>(imageFormat))
    {
        jpegFormat->setDensity(static_cast<juce::uint16>(xDensity), static_cast<juce::uint16>(yDensity));
    }
    else
    {
        return failed(name, format, "the format is not supported");
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto image = toImage(accessor, timeZoomAccessor, channels, width, height, scaledWidth, scaledHeight, outsideGridJustification);
    if(image.isValid() && dynamic_cast<juce::JPEGImageFormat*>(imageFormat) != nullptr)
    {
        // The JPEG format doesn't support transparency so the image is drawn over the background of the section
        juce::Image opaqueImage(juce::Image::PixelFormat::RGB, image.getWidth(), image.getHeight(), false);
        {
            juce::Graphics g(opaqueImage);
            g.fillAll(juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(Section::ColourIds::backgroundColourId));
            g.drawImageAt(image, 0, 0);
        }
        image = opaqueImage;
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    if(image.isValid())
    {
        juce::FileOutputStream stream(temp.getFile());
        if(!stream.openedOk())
        {
            return failed(name, format, ErrorType::streamAccessFailure);
        }

        if(!imageFormat->writeImageToStream(image, stream))
        {
            return failed(name, format, ErrorType::streamWritingFailure);
        }
    }
    else
    {
        return failed(name, format, "the image cannot be created");
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toCsv(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, std::ostream& stream, CsvHeaderType headerType, char separator, bool useEndTime, bool applyExtraThresholds, std::string lineBreakSeparator, bool disableLabelEscaping, bool prependLineIndex, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "CSV";

    if(!static_cast<bool>(stream))
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }

    auto const& results = accessor.getAttr<AttrType::results>();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const& extraThresholds = accessor.getAttr<AttrType::extraThresholds>();

    auto state = false;
    auto lineIndex = 0;
    auto const addLine = [&]()
    {
        if(lineIndex > 0)
        {
            state = false;
            stream << lineBreakSeparator;
        }
        if(prependLineIndex)
        {
            stream << (lineIndex + 1) << ", ";
        }
        ++lineIndex;
    };

    auto const addColumn = [&](auto const& text)
    {
        if(state)
        {
            stream << separator;
        }
        stream << text;
        state = true;
        return true;
    };

    auto const escapeString = [&](juce::String const& s)
    {
        return disableLabelEscaping ? s.toStdString() : s.replace("\"", "\\\"").replace("\'", "\\\'").replace("\t", "\\t").replace("\r", "\\r").replace("\n", "\\n").quoted().toStdString();
    };

    auto const description = accessor.getAttr<AttrType::description>();
    auto const addHeader = [&](size_t numValues, std::string const& defaultName)
    {
        switch(headerType)
        {
            case CsvHeaderType::none:
                break;
            case CsvHeaderType::generic:
            {
                addLine();
                addColumn("TIME");
                if(useEndTime)
                {
                    addColumn("END");
                }
                else
                {
                    addColumn("DURATION");
                }
                if(numValues == 1_z)
                {
                    addColumn(defaultName);
                }
                else
                {
                    for(size_t j = 0; j < numValues; ++j)
                    {
                        addColumn(defaultName + std::to_string(j));
                    }
                }
                auto const& extraOutputs = description.extraOutputs;
                for(size_t j = 0; j < extraOutputs.size(); ++j)
                {
                    addColumn("EXTRA" + std::to_string(j));
                }
                break;
            }
            case CsvHeaderType::specific:
            {
                auto const getStringOr = [](std::string const& value, std::string const& fallback)
                {
                    return value.empty() ? fallback : value;
                };

                addLine();
                addColumn("TIME");
                if(useEndTime)
                {
                    addColumn("END");
                }
                else
                {
                    addColumn("DURATION");
                }
                auto const outputName = getStringOr(escapeString(description.output.name), defaultName);
                if(numValues == 1_z)
                {
                    addColumn(outputName);
                }
                else
                {
                    for(size_t j = 0; j < numValues; ++j)
                    {
                        addColumn(outputName + std::to_string(j));
                    }
                }
                auto const& extraOutputs = description.extraOutputs;
                for(size_t j = 0; j < extraOutputs.size(); ++j)
                {
                    addColumn(getStringOr(escapeString(extraOutputs.at(j).name), "EXTRA" + std::to_string(j)));
                }
                break;
            }
        }
    };

    auto const addRow = [&](auto const iterator, auto const& extraColumns)
    {
        addLine();
        auto const time = std::get<0_z>(*iterator);
        auto const duration = std::get<1_z>(*iterator);
        MiscWeakAssert(time >= timeRange.getStart());
        MiscWeakAssert(duration >= 0.0);
        addColumn(time);
        addColumn(std::max(useEndTime ? time + duration : duration, 0.0));
        for(auto const& extraColumn : extraColumns)
        {
            addColumn(extraColumn);
        }
    };

    auto const escapeFloat = [](auto const& s)
    {
        // Don't use the stream directly to avoid locale issues, especially with the decimal separator.
        // Instead, use a separate stringstream that we can control the locale of if needed.
        // But ignore the formatting of the stream (e.g. precision) // ss.copyfmt(stream); ss.imbue(stream.getloc());
        std::ostringstream ss;
        ss << s;
        return ss.str();
    };

    auto const markers = results.getMarkers();
    auto const points = results.getPoints();
    auto const columns = results.getColumns();

    auto const addChannels = [&](auto const data, auto const fn)
    {
        auto first = true;
        for(auto i = 0_z; i < data->size(); ++i)
        {
            if(channels.empty() || channels.count(i) > 0)
            {
                if(shouldAbort)
                {
                    return;
                }
                if(!std::exchange(first, false))
                {
                    addLine();
                }
                fn(data->at(i));
            }
        }
    };

    std::vector<std::string> binColumns;
    if(markers != nullptr)
    {
        auto const addChannel = [&](std::vector<Results::Marker> const& channelMarkers)
        {
            addHeader(1_z, "LABEL");
            auto const& extraOutputs = description.extraOutputs;
            auto it = std::lower_bound(channelMarkers.cbegin(), channelMarkers.cend(), timeRange.getStart(), Result::lower_cmp<Results::Marker>);
            while(it != channelMarkers.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
            {
                if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                {
                    binColumns.clear();
                    binColumns.push_back(escapeString(std::get<2_z>(*it)));
                    for(size_t j = 0; j < std::get<3_z>(*it).size() && j < extraOutputs.size(); ++j)
                    {
                        binColumns.push_back(escapeFloat(std::get<3_z>(*it).at(j)));
                    }
                    addRow(it, binColumns);
                }
                ++it;
            }
        };
        addChannels(markers, addChannel);
    }
    else if(points != nullptr)
    {
        auto const addChannel = [&](std::vector<Results::Point> const& channelPoints)
        {
            addHeader(1_z, "VALUE");
            auto const& extraOutputs = description.extraOutputs;
            auto it = std::lower_bound(channelPoints.cbegin(), channelPoints.cend(), timeRange.getStart(), Result::lower_cmp<Results::Point>);
            while(it != channelPoints.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
            {
                if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                {
                    binColumns.clear();
                    binColumns.push_back(std::get<2_z>(*it).has_value() ? escapeFloat(std::get<2_z>(*it).value()) : std::string{});
                    for(size_t j = 0; j < std::get<3_z>(*it).size() && j < extraOutputs.size(); ++j)
                    {
                        binColumns.push_back(escapeFloat(std::get<3_z>(*it).at(j)));
                    }
                    addRow(it, binColumns);
                }
                ++it;
            }
        };
        addChannels(points, addChannel);
    }
    else if(columns != nullptr)
    {
        auto const addChannel = [&](std::vector<Results::Column> const& channelColumns)
        {
            auto const numBins = std::accumulate(channelColumns.cbegin(), channelColumns.cend(), 0_z, [](auto const s, auto const& channelColumn)
                                                 {
                                                     return std::max(s, std::get<2>(channelColumn).size());
                                                 });
            addHeader(numBins, "BIN");
            auto const& extraOutputs = description.extraOutputs;
            auto it = std::lower_bound(channelColumns.cbegin(), channelColumns.cend(), timeRange.getStart(), Result::lower_cmp<Results::Column>);
            while(it != channelColumns.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
            {
                if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                {
                    binColumns.clear();
                    for(auto const& value : std::get<2_z>(*it))
                    {
                        binColumns.push_back(escapeFloat(value));
                    }
                    for(size_t j = 0; j < std::get<3_z>(*it).size() && j < extraOutputs.size(); ++j)
                    {
                        binColumns.push_back(escapeFloat(std::get<3_z>(*it).at(j)));
                    }
                    addRow(it, binColumns);
                }
                ++it;
            }
        };
        addChannels(columns, addChannel);
    }

    if(lineIndex > 0)
    {
        state = false;
        stream << lineBreakSeparator;
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    if(!stream.good())
    {
        return failed(name, format, ErrorType::streamWritingFailure);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    return juce::Result::ok();
}

juce::Result Track::Exporter::toCsv(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::File const& file, CsvHeaderType headerType, char separator, bool useEndTime, bool applyExtraThresholds, std::string lineBreakSeparator, bool disableLabelEscaping, bool prependLineIndex, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "CSV";

    juce::TemporaryFile temp(file);
    std::ofstream stream(Utils::toFileSystemPath(temp.getFile()));
    if(!stream.is_open())
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }
    stream << std::fixed;
    stream << std::setprecision(10);
    auto const result = toCsv(accessor, timeRange, channels, stream, headerType, separator, useEndTime, applyExtraThresholds, lineBreakSeparator, disableLabelEscaping, prependLineIndex, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    // This is important on Windows otherwise the temporary file cannot be copied
    stream.close();
    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toCsv(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::String& string, CsvHeaderType headerType, char separator, bool useEndTime, bool applyExtraThresholds, std::string lineBreakSeparator, bool disableLabelEscaping, bool prependLineIndex, std::atomic<bool> const& shouldAbort)
{
    std::ostringstream stream;
    stream << std::fixed;
    stream << std::setprecision(10);
    auto const result = toCsv(accessor, timeRange, channels, stream, headerType, separator, useEndTime, applyExtraThresholds, lineBreakSeparator, disableLabelEscaping, prependLineIndex, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    string = stream.str();
    return juce::Result::ok();
}

juce::Result Track::Exporter::toJson(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, std::ostream& stream, bool includeDescription, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "JSON";

    if(!static_cast<bool>(stream))
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }

    auto const& results = accessor.getAttr<AttrType::results>();
    auto const description = includeDescription ? accessor.toJson() : nlohmann::json::object();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const& extraThresholds = accessor.getAttr<AttrType::extraThresholds>();

    auto container = nlohmann::json::object();
    auto& json = container["results"];
    if(includeDescription)
    {
        container["track"] = std::move(description);
    }

    auto const markers = results.getMarkers();
    auto const points = results.getPoints();
    auto const columns = results.getColumns();
    if(markers != nullptr)
    {
        for(auto channelIndex = 0_z; channelIndex < markers->size(); ++channelIndex)
        {
            if(channels.empty() || channels.count(channelIndex) > 0_z)
            {
                auto const& channelResults = markers->at(channelIndex);
                if(shouldAbort)
                {
                    return aborted(name, format);
                }

                nlohmann::json cjson;
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Marker>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                    {
                        nlohmann::json vjson;
                        vjson["time"] = std::get<0_z>(*it);
                        vjson["duration"] = std::get<1_z>(*it);
                        vjson["label"] = std::get<2_z>(*it);
                        if(!std::get<3_z>(*it).empty())
                        {
                            vjson["extra"] = std::get<3_z>(*it);
                        }
                        cjson.emplace_back(std::move(vjson));
                    }
                    ++it;
                }
                json.emplace_back(std::move(cjson));
            }
        }
    }
    else if(points != nullptr)
    {
        for(auto channelIndex = 0_z; channelIndex < points->size(); ++channelIndex)
        {
            if(channels.empty() || channels.count(channelIndex) > 0_z)
            {
                auto const& channelResults = points->at(channelIndex);
                if(shouldAbort)
                {
                    return aborted(name, format);
                }

                nlohmann::json cjson;
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Point>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                    {
                        nlohmann::json vjson;
                        vjson["time"] = std::get<0_z>(*it);
                        vjson["duration"] = std::get<1_z>(*it);
                        if(std::get<2_z>(*it).has_value())
                        {
                            vjson["value"] = std::get<2_z>(*it).value();
                        }
                        else
                        {
                            vjson["value"] = {};
                        }
                        if(!std::get<3_z>(*it).empty())
                        {
                            vjson["extra"] = std::get<3_z>(*it);
                        }
                        cjson.emplace_back(std::move(vjson));
                    }
                    ++it;
                }
                json.emplace_back(std::move(cjson));
            }
        }
    }
    else if(columns != nullptr)
    {
        for(auto channelIndex = 0_z; channelIndex < columns->size(); ++channelIndex)
        {
            if(channels.empty() || channels.count(channelIndex) > 0_z)
            {
                auto const& channelResults = columns->at(channelIndex);
                nlohmann::json cjson;
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Column>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    if(shouldAbort)
                    {
                        return aborted(name, format);
                    }
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                    {
                        nlohmann::json vjson;
                        vjson["time"] = std::get<0_z>(*it);
                        vjson["duration"] = std::get<1_z>(*it);
                        vjson["values"] = std::get<2_z>(*it);
                        if(!std::get<3_z>(*it).empty())
                        {
                            vjson["extra"] = std::get<3_z>(*it);
                        }
                        cjson.emplace_back(std::move(vjson));
                    }
                    ++it;
                }
                json.emplace_back(std::move(cjson));
            }
        }
    }

    stream << container << std::endl;
    if(!stream.good())
    {
        return failed(name, format, ErrorType::streamWritingFailure);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    return juce::Result::ok();
}

juce::Result Track::Exporter::toJson(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::File const& file, bool includeDescription, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "JSON";

    juce::TemporaryFile temp(file);
    std::ofstream stream(Utils::toFileSystemPath(temp.getFile()));
    if(!stream.is_open())
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }
    auto const result = toJson(accessor, timeRange, channels, stream, includeDescription, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    // This is important on Windows otherwise the temporary file cannot be copied
    stream.close();
    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toJson(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::String& string, bool includeDescription, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    std::ostringstream stream;
    auto const result = toJson(accessor, timeRange, channels, stream, includeDescription, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    string = stream.str();
    return juce::Result::ok();
}

juce::Result Track::Exporter::toCue(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, std::ostream& stream, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "CUE";

    if(!static_cast<bool>(stream))
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }

    auto const& results = accessor.getAttr<AttrType::results>();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const markers = results.getMarkers();
    if(markers == nullptr)
    {
        return failed(name, format, "the result data are not of marker type");
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const to2Digits = [](int value)
    {
        value = std::max(std::min(value, 99), 0);
        auto const v10 = static_cast<int>(value / 10);
        return std::to_string(v10) + std::to_string(value - (v10 * 10));
    };

    auto const timeToString = [&](double time)
    {
        auto const minutes = std::floor(time / 60.0);
        auto const seconds = std::floor(time - (minutes * 60.0));
        auto const frames = std::round((time - (minutes * 60.0) - seconds) * 75.0);
        return to2Digits(static_cast<int>(minutes)) + ":" + to2Digits(static_cast<int>(seconds)) + ":" + to2Digits(static_cast<int>(frames));
    };

    auto const& extraThresholds = accessor.getAttr<AttrType::extraThresholds>();
    for(auto channelIndex = 0_z; channelIndex < markers->size(); ++channelIndex)
    {
        if(channels.empty() || channels.count(channelIndex) > 0)
        {
            if(shouldAbort)
            {
                return aborted(name, format);
            }

            auto const& channelResults = markers->at(channelIndex);
            stream << "TITLE CHANNEL_" << to2Digits(static_cast<int>(channelIndex)) << "\n";
            auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Marker>);
            auto frameIndex = std::distance(channelResults.cbegin(), it);
            while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
            {
                if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    stream << "  "
                           << "TRACK " << to2Digits(static_cast<int>(frameIndex)) << " AUDIO \n";
                    stream << "    "
                           << "TITLE \"" << juce::String(std::get<2_z>(*it)).replace("\r", "\\r").replace("\n", "\\n") << "\"\n";
                    stream << "    "
                           << "INDEX 01 " << timeToString(std::get<0_z>(*it)) << "\n";
                }
                ++it;
                ++frameIndex;
            }
        }
    }

    if(!stream.good())
    {
        return failed(name, format, ErrorType::streamWritingFailure);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    return juce::Result::ok();
}

juce::Result Track::Exporter::toCue(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::File const& file, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "CUE";

    juce::TemporaryFile temp(file);
    std::ofstream stream(Utils::toFileSystemPath(temp.getFile()));
    if(!stream.is_open())
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }
    auto const result = toCue(accessor, timeRange, channels, stream, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    // This is important on Windows otherwise the temporary file cannot be copied
    stream.close();
    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toCue(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::String& string, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    std::ostringstream stream;
    auto const result = toCue(accessor, timeRange, channels, stream, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    string = stream.str();
    return juce::Result::ok();
}

juce::Result Track::Exporter::toReaper(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, std::ostream& stream, bool isMarker, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "Reaper";

    if(!static_cast<bool>(stream))
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }

    auto const& results = accessor.getAttr<AttrType::results>();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const markers = results.getMarkers();
    if(markers == nullptr)
    {
        return failed(name, format, "the result data are not of marker type");
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const escapeString = [](juce::String const& s)
    {
        return s.replace("\"", "\\\"").replace("\'", "\\\'").replace("\t", "\\t").replace("\r", "\\r").replace("\n", "\\n").quoted().toStdString();
    };

    auto const& extraThresholds = accessor.getAttr<AttrType::extraThresholds>();

    stream << std::fixed;
    stream << std::setprecision(10);
    stream << "#,Name,Start,End,Length" << '\n';

    for(size_t i = 0; i < markers->size(); ++i)
    {
        if(channels.empty() || channels.count(i) > 0)
        {
            if(shouldAbort)
            {
                return aborted(name, format);
            }
            auto const& channelMarkers = markers->at(i);
            auto it = std::lower_bound(channelMarkers.cbegin(), channelMarkers.cend(), timeRange.getStart(), Result::lower_cmp<Results::Marker>);
            auto index = std::distance(channelMarkers.cbegin(), it);
            while(it != channelMarkers.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
            {
                if(!applyExtraThresholds || Result::passThresholds(*it, extraThresholds))
                {
                    if(isMarker)
                    {
                        stream << 'M' << index << ',' << escapeString(std::get<2_z>(*it)) << ',' << std::get<0_z>(*it) << ",,\n";
                    }
                    else
                    {
                        stream << 'R' << index << ',' << escapeString(std::get<2_z>(*it)) << ',' << std::get<0_z>(*it) << ',' << std::get<0_z>(*it) + std::get<1_z>(*it) << ',' << std::get<1_z>(*it) << '\n';
                    }
                }
                ++it;
                ++index;
            }
            stream << '\n';
        }
    }

    if(!stream.good())
    {
        return failed(name, format, ErrorType::streamWritingFailure);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    return juce::Result::ok();
}

juce::Result Track::Exporter::toReaper(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::File const& file, bool isMarker, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "Reaper";

    juce::TemporaryFile temp(file);
    std::ofstream stream(Utils::toFileSystemPath(temp.getFile()));
    if(!stream.is_open())
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }
    auto const result = toReaper(accessor, timeRange, channels, stream, isMarker, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    // This is important on Windows otherwise the temporary file cannot be copied
    stream.close();
    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toReaper(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::String& string, bool isMarker, bool applyExtraThresholds, std::atomic<bool> const& shouldAbort)
{
    std::ostringstream stream;
    auto const result = toReaper(accessor, timeRange, channels, stream, isMarker, applyExtraThresholds, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    string = stream.str();
    return juce::Result::ok();
}

juce::Result Track::Exporter::toBinary(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, std::ostream& stream, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "DAT";

    if(!static_cast<bool>(stream))
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }

    auto const& results = accessor.getAttr<AttrType::results>();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    auto const markers = results.getMarkers();
    auto const points = results.getPoints();
    auto const columns = results.getColumns();
    if(markers != nullptr)
    {
        stream.write("PTLM01", 6 * sizeof(char));
        for(size_t i = 0; i < markers->size(); ++i)
        {
            if(channels.empty() || channels.count(i) > 0)
            {
                if(shouldAbort)
                {
                    return aborted(name, format);
                }

                auto const& channelResults = markers->at(i);
                auto const numChannels = static_cast<uint64_t>(channelResults.size());
                stream.write(reinterpret_cast<char const*>(&numChannels), sizeof(numChannels));
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Marker>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    stream.write(reinterpret_cast<char const*>(&std::get<0_z>(*it)), sizeof(std::get<0_z>(*it)));
                    stream.write(reinterpret_cast<char const*>(&std::get<1_z>(*it)), sizeof(std::get<1_z>(*it)));
                    auto const length = static_cast<uint64_t>(std::get<2_z>(*it).size());
                    stream.write(reinterpret_cast<char const*>(&length), sizeof(length));
                    stream.write(std::get<2_z>(*it).c_str(), static_cast<long>(sizeof(char) * std::get<2_z>(*it).size()));
                    auto const numExtra = static_cast<uint64_t>(std::get<3_z>(*it).size());
                    stream.write(reinterpret_cast<char const*>(&numExtra), sizeof(numExtra));
                    stream.write(reinterpret_cast<char const*>(std::get<3_z>(*it).data()), static_cast<long>(sizeof(*std::get<3_z>(*it).data()) * numExtra));
                    ++it;
                }
            }
        }
    }
    else if(points != nullptr)
    {
        stream.write("PTLP01", 6 * sizeof(char));
        for(size_t i = 0; i < points->size(); ++i)
        {
            if(channels.empty() || channels.count(i) > 0)
            {
                if(shouldAbort)
                {
                    return aborted(name, format);
                }

                auto const& channelResults = points->at(i);
                auto const numChannels = static_cast<uint64_t>(channelResults.size());
                stream.write(reinterpret_cast<char const*>(&numChannels), sizeof(numChannels));
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Point>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    stream.write(reinterpret_cast<char const*>(&std::get<0_z>(*it)), sizeof(std::get<0_z>(*it)));
                    stream.write(reinterpret_cast<char const*>(&std::get<1_z>(*it)), sizeof(std::get<1_z>(*it)));
                    auto const hasValue = std::get<2_z>(*it).has_value();
                    stream.write(reinterpret_cast<char const*>(&hasValue), sizeof(hasValue));
                    if(hasValue)
                    {
                        auto const& value = std::get<2_z>(*it).value();
                        stream.write(reinterpret_cast<char const*>(&value), sizeof(value));
                    }
                    auto const numExtra = static_cast<uint64_t>(std::get<3_z>(*it).size());
                    stream.write(reinterpret_cast<char const*>(&numExtra), sizeof(numExtra));
                    stream.write(reinterpret_cast<char const*>(std::get<3_z>(*it).data()), static_cast<long>(sizeof(*std::get<3_z>(*it).data()) * numExtra));
                    ++it;
                }
            }
        }
    }
    else if(columns != nullptr)
    {
        stream.write("PTLC01", 6 * sizeof(char));
        for(size_t i = 0; i < columns->size(); ++i)
        {
            if(channels.empty() || channels.count(i) > 0)
            {
                if(shouldAbort)
                {
                    return aborted(name, format);
                }

                auto const& channelResults = columns->at(i);
                auto const numChannels = static_cast<uint64_t>(channelResults.size());
                stream.write(reinterpret_cast<char const*>(&numChannels), sizeof(numChannels));
                auto it = std::lower_bound(channelResults.cbegin(), channelResults.cend(), timeRange.getStart(), Result::lower_cmp<Results::Column>);
                while(it != channelResults.cend() && std::get<0_z>(*it) <= timeRange.getEnd())
                {
                    MiscWeakAssert(std::get<0_z>(*it) >= timeRange.getStart());
                    stream.write(reinterpret_cast<char const*>(&std::get<0_z>(*it)), sizeof(std::get<0_z>(*it)));
                    stream.write(reinterpret_cast<char const*>(&std::get<1_z>(*it)), sizeof(std::get<1_z>(*it)));
                    auto const numBins = static_cast<uint64_t>(std::get<2_z>(*it).size());
                    stream.write(reinterpret_cast<char const*>(&numBins), sizeof(numBins));
                    stream.write(reinterpret_cast<char const*>(std::get<2_z>(*it).data()), static_cast<long>(sizeof(*std::get<2_z>(*it).data()) * numBins));
                    auto const numExtra = static_cast<uint64_t>(std::get<3_z>(*it).size());
                    stream.write(reinterpret_cast<char const*>(&numExtra), sizeof(numExtra));
                    stream.write(reinterpret_cast<char const*>(std::get<3_z>(*it).data()), static_cast<long>(sizeof(*std::get<3_z>(*it).data()) * numExtra));
                    ++it;
                }
            }
        }
    }

    if(!stream.good())
    {
        return failed(name, format, ErrorType::streamWritingFailure);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    return juce::Result::ok();
}

juce::Result Track::Exporter::toBinary(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::File const& file, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "DAT";

    juce::TemporaryFile temp(file);
    std::ofstream stream(Utils::toFileSystemPath(temp.getFile()));
    if(!stream.is_open())
    {
        return failed(name, format, ErrorType::streamAccessFailure);
    }
    auto const result = toBinary(accessor, timeRange, channels, stream, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    // This is important on Windows otherwise the temporary file cannot be copied
    stream.close();
    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::Result Track::Exporter::toBinary(Accessor const& accessor, Zoom::Range timeRange, std::set<size_t> const& channels, juce::String& string, std::atomic<bool> const& shouldAbort)
{
    std::ostringstream stream;
    auto const result = toBinary(accessor, timeRange, channels, stream, shouldAbort);
    if(result.failed())
    {
        return result;
    }
    string = stream.str();
    return juce::Result::ok();
}

juce::Result Track::Exporter::toSdif(Accessor const& accessor, Zoom::Range timeRange, juce::File const& file, uint32_t frameId, uint32_t matrixId, std::optional<juce::String> columnName, std::atomic<bool> const& shouldAbort)
{
    auto const name = accessor.getAttr<AttrType::name>();
    auto constexpr format = "SDIF";

    auto const& results = accessor.getAttr<AttrType::results>();

    if(timeRange.isEmpty())
    {
        timeRange = {-1.0, std::numeric_limits<double>::max()};
    }

    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return failed(name, format, ErrorType::dataLocked);
    }

    if(results.isEmpty())
    {
        return failed(name, format, ErrorType::dataInvalid);
    }

    if(shouldAbort)
    {
        return aborted(name, format);
    }

    juce::TemporaryFile temp(file);

    if(auto const markers = results.getMarkers())
    {
        auto const result = SdifConverter::write(temp.getFile(), timeRange, frameId, matrixId, columnName, *markers.get(), [&]()
                                                 {
                                                     return shouldAbort == false;
                                                 });
        if(result.failed())
        {
            return result;
        }
    }
    else if(auto const points = results.getPoints())
    {
        auto const result = SdifConverter::write(temp.getFile(), timeRange, frameId, matrixId, columnName, *points.get(), [&]()
                                                 {
                                                     return shouldAbort == false;
                                                 });
        if(result.failed())
        {
            return result;
        }
    }
    else if(auto const columns = results.getColumns())
    {
        auto const result = SdifConverter::write(temp.getFile(), timeRange, frameId, matrixId, columnName, *columns.get(), [&]()
                                                 {
                                                     return shouldAbort == false;
                                                 });
        if(result.failed())
        {
            return result;
        }
    }

    if(!temp.overwriteTargetFileWithTemporary())
    {
        return failed(name, format, ErrorType::fileAccessFailure, file);
    }
    return juce::Result::ok();
}

juce::File Track::Exporter::getConsolidatedFile(Accessor const& accessor, juce::File const& directory)
{
    auto const fileName = accessor.getAttr<AttrType::identifier>() + "-" + accessor.getAttr<AttrType::file>().commit;
    return directory.getChildFile(fileName + ".dat");
}

juce::Result Track::Exporter::consolidateInDirectory(Accessor const& accessor, juce::File const& directory)
{
    auto const directoryResult = directory.createDirectory();
    if(directoryResult.failed())
    {
        return directoryResult;
    }

    auto const currentFile = accessor.getAttr<AttrType::file>().file;
    auto const newFile = getConsolidatedFile(accessor, directory);
    if(currentFile == newFile)
    {
        return juce::Result::ok();
    }
    else if(currentFile.getFileName() == newFile.getFileName())
    {
        if(currentFile.copyFileTo(newFile))
        {
            return juce::Result::ok();
        }
        return juce::Result::fail(juce::translate("Cannot copy from SRCFILE to DSTFILE!").replace(currentFile.getFullPathName(), newFile.getFullPathName()));
    }
    else
    {
        std::atomic<bool> shouldAbort = false;
        return toBinary(accessor, {}, {}, newFile, shouldAbort);
    }
}

ANALYSE_FILE_END
