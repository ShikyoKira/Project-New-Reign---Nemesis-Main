#include <algorithm>
#include <cctype>
#include <cstring>

#include "Serialize/XmlDeserializer.h"

#include "Havok/hkPackfile.h"
#include "Havok/hkbBehaviorGraph.h"
#include "Havok/hkbBehaviorGraphStringData.h"

#include "Utilities/Algorithm.h"

nemesis::XmlDeserializer::StreamBlock::StreamBlock(const std::string& text)
    : Text(text)
    , Stream(text)
{
}

nemesis::XmlDeserializer::StreamBlock::StreamBlock(const std::string& text, const std::string& stream_text)
    : Text(text)
    , Stream(stream_text)
{
}

std::string nemesis::XmlDeserializer::GetXmlInnerText(bool decode_xml)
{
    std::string content;

    while (!IsEof())
    {
        char ch = GetChar();

        if (ch == '\n')
        {
            CurrentLine++;
        }

        if (ch == '<')
        {
            char nx = PeekChar();

            if (nx == '!')
            {
                GetChar();

                if (IsEof() || GetChar() != '-' || IsEof() || GetChar() != '-')
                {
                    throw std::runtime_error("Malformed xml comment");
                }

                std::string comment = "<!--";
                char prev = '\0', curr = '\0';
                bool valid_comment = false;

                while (!IsEof())
                {
                    curr = GetChar();

                    if (curr == '\n')
                    {
                        CurrentLine++;
                    }

                    comment.push_back(curr);

                    if (prev == '-' && curr == '-' && !IsEof() && PeekChar() == '>')
                    {
                        valid_comment = true;
                        comment.push_back(GetChar());
                        break;
                    }

                    prev = curr;
                }

                if (!valid_comment) throw std::runtime_error("Malformed xml comment");

                content.append(comment);
                continue;
            }

            UngetChar();
            break;
        }

        content.push_back(ch);
    }

    if (!decode_xml || content.find('&') == std::string::npos) return content;

    return DecodeXmlValue(content);
}

nemesis::VectorizedMap<std::string, std::string>
nemesis::XmlDeserializer::GetXmlAttributes(const std::string& attr_segment)
{
    nemesis::VectorizedMap<std::string, std::string> attrs;
    size_t pos = 0;

    while (pos < attr_segment.length())
    {
        pos = attr_segment.find_first_not_of(" \t\n\r\f\v", pos);

        if (pos == NOT_FOUND) break;

        size_t name_start = pos;
        size_t name_end   = attr_segment.find('=', name_start);

        if (name_end == NOT_FOUND)
        {
            throw std::runtime_error("Malformed xml attribute: attribute has no value");
        }

        std::string name   = TrimXmlString(attr_segment.substr(name_start, name_end - name_start));
        size_t value_start = attr_segment.find('"', name_end + 1);

        if (value_start == NOT_FOUND)
        {
            throw std::runtime_error("Malformed xml attribute: missing opening quote for value");
        }

        size_t value_end = attr_segment.find('"', value_start + 1);

        if (value_end == NOT_FOUND)
        {
            throw std::runtime_error("Malformed xml attribute: missing closing quote");
        }

        std::string value = attr_segment.substr(value_start + 1, value_end - (value_start + 1));
        attrs.emplace_back(name, value);
        pos = value_end + 1;
    }

    return attrs;
}

std::string nemesis::XmlDeserializer::TrimXmlString(const std::string& xml_str)
{
    auto wsfront
        = std::find_if(xml_str.begin(),
                       xml_str.end(),
                       [](unsigned char ch) { return !std::isspace(static_cast<unsigned char>(ch)); });
    auto wsback = std::find_if(xml_str.rbegin(),
                               xml_str.rend(),
                               [](unsigned char ch) { return !std::isspace(static_cast<unsigned char>(ch)); })
                      .base();

    if (wsback <= wsfront) return "";

    return std::string(wsfront, wsback);
}

std::string nemesis::XmlDeserializer::DecodeXmlValue(const std::string& val)
{
    static const UMap<std::string, std::string> xml_entities = {
        {"&amp;", "&"},
        {"&lt;", "<"},
        {"&gt;", ">"},
        {"&quot;", "\""},
        {"&apos;", "'"},
    };

    std::string decoded_text = val;
    std::string decoded_text_2;

    for (auto& entity : xml_entities)
    {
        size_t pos = decoded_text.find(entity.first);

        while (pos != NOT_FOUND)
        {
            decoded_text.replace(pos, entity.first.size(), entity.second);
            pos = decoded_text.find(entity.first);
        }
    }

    for (size_t i = 0; i < decoded_text.length(); i++)
    {
        if (decoded_text[i] == '&' && decoded_text[i + 1] == '#')
        {
            size_t semi     = decoded_text.find(';', i);
            std::string num = decoded_text.substr(i + 2, semi - i - 2);

            if (num == "9216")
            {
                AppendString(decoded_text_2, u'\u2400');
                i = semi;
                continue;
            }

            char32_t ch = 0;

            if (num[0] == 'x' || num[0] == 'X')
            {
                ch = static_cast<char32_t>(std::stoul(num.substr(1), nullptr, 16));
            }
            else
            {
                ch = static_cast<char32_t>(std::stoul(num, nullptr, 10));
            }

            AppendString(decoded_text_2, ch);
            i = semi;
        }
        else
        {
            AppendString(decoded_text_2, decoded_text[i]);
        }
    }

    return decoded_text_2;
}

UPtr<nemesis::XmlDeserializer::XmlElementData> nemesis::XmlDeserializer::CreateXmlTag()
{
    auto ele_data = std::make_unique<nemesis::XmlDeserializer::XmlElementData>();
    std::string content;
    bool has_opening = false;

    while (!IsEof())
    {
        char ch = GetChar();
        char nx = PeekChar();

        if (ch == '\n')
        {
            CurrentLine++;
        }

        if (ch == '<' && nx == '!')
        {
            GetChar();

            if (IsEof() || GetChar() != '-' || IsEof() || GetChar() != '-')
            {
                throw std::runtime_error("Malformed xml comment (Line: " + std::to_string(CurrentLine) + ")");
            }

            char prev = '\0', curr = '\0';
            bool valid_comment = false;

            while (!IsEof())
            {
                curr = GetChar();

                if (curr == '\n')
                {
                    CurrentLine++;
                }

                if (prev == '-' && curr == '-' && !IsEof() && PeekChar() == '>')
                {
                    valid_comment = true;
                    GetChar();
                    break;
                }

                prev = curr;
            }

            if (!valid_comment)
            {
                throw std::runtime_error("Malformed xml comment (Line: " + std::to_string(CurrentLine) + ")");
            }

            continue;
        }

        content.push_back(ch);

        if (ch == '>')
        {
            content = TrimXmlString(content);
            break;
        }

        if (ch == '<')
        {
            if (has_opening)
            {
                throw std::runtime_error("Invalid xml element found (Line: " + std::to_string(CurrentLine)
                                         + ")");
            }

            has_opening = true;
        }
    }

    if (content.size() < 3 || content.front() != '<' || content.back() != '>')
    {
        throw std::runtime_error("Invalid xml element found (Line: " + std::to_string(CurrentLine) + ")");
    }

    if (content[1] == '/')
    {
        ele_data->Closing = true;
    }

    ele_data->SelfClosing = *(content.end() - 2) == '/';
    auto attr_end         = content.end() - (ele_data->SelfClosing ? 2 : 1);
    auto tag_start        = content.begin() + (content[1] == '/' ? 2 : 1);
    auto tag_end          = std::find_if(tag_start,
                                         attr_end,
                                         [](unsigned char ch) { return std::isspace(ch); });
    ele_data->TagName     = std::string(tag_start, tag_end);

    if (ele_data->Closing)
    {
        if (!ele_data->SelfClosing) return ele_data;

        throw std::runtime_error(
            "Malformed xml element: double closing tags found (Line: " + std::to_string(CurrentLine) + ")");
    }

    ele_data->Attributes
        = tag_end == attr_end
              ? nemesis::VectorizedMap<std::string, std::string>()
              : GetXmlAttributes(std::string(tag_end, attr_end));
    return ele_data;
}

UPtr<nemesis::XmlDeserializer::XmlElementData> nemesis::XmlDeserializer::CreateXmlTag(const std::string& name)
{
    auto ele_data = CreateXmlTag();

    if (ele_data->TagName == name) return ele_data;

    throw std::runtime_error("Xml tag validation failed (Expected tag: " + name + ", Detected tag: "
                             + ele_data->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
}

nemesis::XmlDeserializer::XmlElementData& nemesis::XmlDeserializer::OpenXmlTag(const std::string& name)
{
    return OpenXmlTag(name, std::initializer_list<std::string>{});
}

nemesis::XmlDeserializer::XmlElementData&
nemesis::XmlDeserializer::OpenXmlTag(const std::string& name, std::initializer_list<std::string> attrs)
{
    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    auto format_tag = [](const XmlElementData& ele) -> std::string
    {
        std::string tag = ele.Closing ? ("</" + ele.TagName + ">") : ("<" + ele.TagName);
        if (!ele.Closing)
        {
            std::string attr_name;
            if (ele.Attributes.try_at("name", attr_name) && !attr_name.empty())
            {
                tag += " name=\"" + attr_name + "\"";
            }
            tag += ele.SelfClosing ? " />" : ">";
        }
        return tag;
    };

    if (CurrentElement->TagName != name)
    {
        throw std::runtime_error("Xml tag validation failed (Expected tag: " + name + ", Detected tag: "
                                 + format_tag(*CurrentElement) + ", Line: " + std::to_string(CurrentLine)
                                 + ")");
    }

    if (CurrentElement->Closing)
    {
        throw std::runtime_error("Invalid xml structure: unexpected closing tag (Tag: "
                                 + CurrentElement->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    for (auto& each : attrs)
    {
        std::string attr_val;

        if (CurrentElement->Attributes.try_at(each, attr_val)) continue;

        throw std::runtime_error("Xml attribute validation failed: missing \"" + each
                                 + "\" attribute (Line: " + std::to_string(CurrentLine) + ")");
    }

    return *CurrentElement;
}

nemesis::XmlDeserializer::XmlElementData&
nemesis::XmlDeserializer::OpenXmlTag(const std::string& name,
                                     std::initializer_list<Pair<std::string, std::string>> attrs)
{
    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    auto format_tag = [](const XmlElementData& ele) -> std::string
    {
        std::string tag = ele.Closing ? ("</" + ele.TagName + ">") : ("<" + ele.TagName);
        if (!ele.Closing)
        {
            std::string attr_name;
            if (ele.Attributes.try_at("name", attr_name) && !attr_name.empty())
            {
                tag += " name=\"" + attr_name + "\"";
            }
            tag += ele.SelfClosing ? " />" : ">";
        }
        return tag;
    };

    if (CurrentElement->TagName != name)
    {
        throw std::runtime_error("Xml tag validation failed (Expected tag: " + name + ", Detected tag: "
                                 + format_tag(*CurrentElement) + ", Line: " + std::to_string(CurrentLine)
                                 + ")");
    }

    if (CurrentElement->Closing)
    {
        throw std::runtime_error("Invalid xml structure: unexpected closing tag (Tag: "
                                 + CurrentElement->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    for (auto& each : attrs)
    {
        std::string attr_val;

        if (CurrentElement->Attributes.try_at(each.first, attr_val) && each.second == attr_val) continue;

        throw std::runtime_error(
            "Xml attribute validation failed: missing or mismatch attribute (Expected attribute: "
            + each.first + "/" + each.second + ", Detected attribute: " + each.first + "/" + attr_val
            + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    return *CurrentElement;
}

nemesis::XmlDeserializer::XmlElementData& nemesis::XmlDeserializer::CloseXmlTag(const std::string& name)
{
    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    auto format_tag = [](const XmlElementData& ele) -> std::string
    {
        std::string tag = ele.Closing ? ("</" + ele.TagName + ">") : ("<" + ele.TagName);
        if (!ele.Closing)
        {
            std::string attr_name;
            if (ele.Attributes.try_at("name", attr_name) && !attr_name.empty())
            {
                tag += " name=\"" + attr_name + "\"";
            }
            tag += ele.SelfClosing ? " />" : ">";
        }
        return tag;
    };

    if (CurrentElement->TagName != name)
    {
        throw std::runtime_error("Xml tag validation failed (Expected tag: " + name + ", Detected tag: "
                                 + format_tag(*CurrentElement) + ", Line: " + std::to_string(CurrentLine)
                                 + ")");
    }

    if (CurrentElement->Closing) return *CurrentElement;

    throw std::runtime_error("Invalid xml structure: unexpected opening tag (Tag: " + CurrentElement->TagName
                             + ", Line: " + std::to_string(CurrentLine) + ")");
}

void nemesis::XmlDeserializer::ReadXmlDeclaration()
{
    std::string content;
    bool has_opening = false;

    while (!IsEof())
    {
        char ch = GetChar();
        char nx = PeekChar();

        if (ch == '\n')
        {
            CurrentLine++;
        }

        if (ch == '<' && nx == '!')
        {
            GetChar();

            if (IsEof() || GetChar() != '-' || IsEof() || GetChar() != '-')
            {
                throw std::runtime_error("Malformed xml comment (Line: " + std::to_string(CurrentLine) + ")");
            }

            char prev = '\0', curr = '\0';
            bool valid_comment = false;

            while (!IsEof())
            {
                curr = GetChar();

                if (curr == '\n')
                {
                    CurrentLine++;
                }

                if (prev == '-' && curr == '-' && !IsEof() && PeekChar() == '>')
                {
                    valid_comment = true;
                    GetChar();
                    break;
                }

                prev = curr;
            }

            if (!valid_comment)
            {
                throw std::runtime_error("Malformed xml comment (Line: " + std::to_string(CurrentLine) + ")");
            }

            continue;
        }

        content.push_back(ch);

        if (ch == '>')
        {
            content = TrimXmlString(content);
            break;
        }

        if (ch == '<')
        {
            if (has_opening)
            {
                throw std::runtime_error("Invalid xml declaration (Line: " + std::to_string(CurrentLine)
                                         + ")");
            }

            has_opening = true;
        }
    }

    std::transform(
        content.begin(), content.end(), content.begin(), [](unsigned char ch) { return std::tolower(ch); });

    if (content.empty() || content.front() != '<' || content.find("<?xml ") != 0
        || content.rfind("?>") != content.size() - 2)
    {
        throw std::runtime_error("Invalid xml declaration (Line: " + std::to_string(CurrentLine) + ")");
    }

    auto attrs = GetXmlAttributes(content.substr(6, content.size() - 6 - 2));

    if (attrs["version"] != "1.0")
    {
        throw std::runtime_error("Unsupported xml version: only 1.0 is supported");
    }

    const std::string& encoding = attrs["encoding"];

    if (encoding.empty() || encoding == "ascii" || encoding == "utf-8" || encoding == "utf8") return;

    throw std::runtime_error("Unsupported xml encoding: only ascii and utf-8 are supported");
}

bool nemesis::XmlDeserializer::HasReachableStringData() const
{
    for (const auto& bhv_graph : BehaviorGraphList)
    {
        auto* data = bhv_graph.second->GetData();

        if (data && data->GetStringData()) return true;
    }

    return false;
}

void nemesis::XmlDeserializer::ValidateStringData()
{
    for (auto& bhv_graph : BehaviorGraphList)
    {
        auto* data = bhv_graph.second->GetData();

        if (!data) continue;

        auto* string_data = data->GetStringData();

        if (!string_data) continue;

        auto itr = ReferenceValidation.find(bhv_graph.first);

        if (itr == ReferenceValidation.end()) continue;

        if (!ValidatedReference.insert(bhv_graph.first).second) continue;

        itr->second(*string_data);
    }
}

void nemesis::XmlDeserializer::ParseHkxObjectMap()
{
    BehaviorGraphList.clear();
    GlobalQueue.clear();
    HkxObjectMap.clear();
    ReferenceValidation.clear();
    ValidatedReference.clear();

    size_t saved_pos  = XmlPos;
    size_t saved_line = CurrentLine;
    auto ele_uptr     = CreateXmlTag();
    auto ele_ptr      = ele_uptr.get();
    std::string node_name, cls_name, sig;

    while (ele_ptr->TagName == "hkobject")
    {
        if (ele_ptr->Closing)
        {
            throw std::runtime_error("Invalid xml structure: unexpected closing tag (Tag: " + ele_ptr->TagName
                                     + ", Line: " + std::to_string(CurrentLine) + ")");
        }

        if (!ele_ptr->Attributes.try_at("name", node_name))
        {
            throw std::runtime_error("Malformed hkx node: hkobject name cannot be found (Line: "
                                     + std::to_string(CurrentLine) + ")");
        }

        if (!ele_ptr->Attributes.try_at("class", cls_name))
        {
            throw std::runtime_error("Malformed hkx node: hkobject class cannot be found (Line: "
                                     + std::to_string(CurrentLine) + ")");
        }

        if (!ele_ptr->Attributes.try_at("signature", sig))
        {
            throw std::runtime_error("Malformed hkx node: hkobject signature cannot be found (Line: "
                                     + std::to_string(CurrentLine) + ")");
        }

        LocalReferences = std::make_shared<VecStr>();
        LocalValidation
            = std::make_unique<Vec<std::function<void(const nemesis::hkbBehaviorGraphStringData&)>>>();

        const bool obj_self_closing = ele_ptr->SelfClosing;
        CurrentNodeId               = node_name;
        CurrentNodeClass            = cls_name;
        nemesis::OnScopeEnds clear_node_ctx(
            [this]()
            {
                CurrentNodeId.clear();
                CurrentNodeClass.clear();
            });

        if (TopLevelObject == node_name)
        {
            if (!obj_self_closing)
            {
                Root->DeserializeFrom(*this);
            }

            HkxObjectMap.insert({node_name, Root});

            if (PackfilePtr)
            {
                PackfilePtr->SetXmlNodeId(Root, node_name);
            }
        }
        else
        {
            auto hk_ptr     = PackfilePtr->CreateObject(cls_name);
            auto* bhv_graph = dynamic_cast<nemesis::hkbBehaviorGraph*>(hk_ptr);

            if (bhv_graph)
            {
                BehaviorGraphList.push_back({node_name, bhv_graph});
            }

            if (!obj_self_closing)
            {
                hk_ptr->DeserializeFrom(*this);
            }

            HkxObjectMap.insert({node_name, hk_ptr});

            if (PackfilePtr)
            {
                PackfilePtr->SetXmlNodeId(hk_ptr, node_name);
            }
        }

        ReferenceValidation.insert({node_name,
                                    [local_refs   = std::move(LocalReferences),
                                     local_valids = std::move(LocalValidation),
                                     node_name,
                                     cls_name,
                                     this](const nemesis::hkbBehaviorGraphStringData& string_data)
                                    {
                                        std::string prev_id  = CurrentNodeId;
                                        std::string prev_cls = CurrentNodeClass;
                                        CurrentNodeId        = node_name;
                                        CurrentNodeClass     = cls_name;
                                        nemesis::OnScopeEnds restore_ctx(
                                            [prev_id = std::move(prev_id), prev_cls = std::move(prev_cls), this]()
                                            {
                                                CurrentNodeId    = prev_id;
                                                CurrentNodeClass = prev_cls;
                                            });

                                        for (auto& validation : *local_valids)
                                        {
                                            validation(string_data);
                                        }

                                        for (auto& ref : *local_refs)
                                        {
                                            auto itr = ReferenceValidation.find(ref);

                                            if (itr == ReferenceValidation.end()) continue;

                                            if (!ValidatedReference.insert(ref).second) continue;

                                            itr->second(string_data);
                                        }
                                    }});

        if (!obj_self_closing)
        {
            CloseXmlTag("hkobject");
            CurrentElement = nullptr;
        }

        saved_pos  = XmlPos;
        saved_line = CurrentLine;
        ele_uptr   = CreateXmlTag();
        ele_ptr    = ele_uptr.get();
    }

    if (ele_ptr->Closing)
    {
        XmlPos      = saved_pos;
        CurrentLine = saved_line;
    }
}

void nemesis::XmlDeserializer::RunGlobalQueue()
{
    for (auto& queue : GlobalQueue)
    {
        queue();
    }
}

bool nemesis::XmlDeserializer::CanAssert() const noexcept
{
    return false;
}

void nemesis::XmlDeserializer::LoadFile(const std::filesystem::path& filepath)
{
    CurrentFilePath = filepath;
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);

    if (!file.is_open())
    {
        std::error_code ec(errno, std::system_category());
        throw std::runtime_error("Failed to open file: \"" + nemesis::to_utf8_string(filepath)
                                 + "\"\nMessage: " + ec.message());
    }

    auto size = file.tellg();
    XmlBuffer.resize(size > 0 ? static_cast<size_t>(size) : 0);

    if (!XmlBuffer.empty())
    {
        file.seekg(0, std::ios::beg);
        file.read(XmlBuffer.data(), static_cast<std::streamsize>(XmlBuffer.size()));
    }

    XmlPos = (XmlBuffer.size() >= 3 && static_cast<unsigned char>(XmlBuffer[0]) == 0xEF
              && static_cast<unsigned char>(XmlBuffer[1]) == 0xBB
              && static_cast<unsigned char>(XmlBuffer[2]) == 0xBF)
                 ? 3
                 : 0;
    HasXml = true;
}

void nemesis::XmlDeserializer::LoadXml(const std::string& xml)
{
    CurrentFilePath.clear();
    XmlBuffer = xml;
    XmlPos    = (XmlBuffer.size() >= 3 && static_cast<unsigned char>(XmlBuffer[0]) == 0xEF
              && static_cast<unsigned char>(XmlBuffer[1]) == 0xBB
              && static_cast<unsigned char>(XmlBuffer[2]) == 0xBF)
                    ? 3
                    : 0;
    HasXml    = true;
}

void nemesis::XmlDeserializer::LoadXml(std::string&& xml)
{
    CurrentFilePath.clear();
    XmlBuffer = std::move(xml);
    XmlPos    = (XmlBuffer.size() >= 3 && static_cast<unsigned char>(XmlBuffer[0]) == 0xEF
              && static_cast<unsigned char>(XmlBuffer[1]) == 0xBB
              && static_cast<unsigned char>(XmlBuffer[2]) == 0xBF)
                    ? 3
                    : 0;
    HasXml    = true;
}

std::string nemesis::XmlDeserializer::FormatErrorContext(const std::string& msg) const
{
    VecStr parts;

    if (!CurrentNodeId.empty() && msg.find("Node: ") == NOT_FOUND)
    {
        std::string node_info = "Node: " + CurrentNodeId;

        if (!CurrentNodeClass.empty())
        {
            node_info += " (" + CurrentNodeClass + ")";
        }

        parts.push_back(std::move(node_info));
    }

    if (msg.find("Line: ") == NOT_FOUND)
    {
        parts.push_back("Line: " + std::to_string(CurrentLine));
    }

    if (!CurrentFilePath.empty() && msg.find("File: ") == NOT_FOUND)
    {
        parts.push_back("File: " + nemesis::to_utf8_string(CurrentFilePath));
    }

    if (parts.empty()) return msg;

    std::string out = msg + " [";

    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0) out += ", ";
        out += parts[i];
    }

    out += "]";
    return out;
}

nemesis::hkPackfile nemesis::XmlDeserializer::Deserialize()
{
    if (!HasXml) throw std::runtime_error("Empty stream. No xml is loaded");

    CurrentLine            = 1;
    ReadingVariableBinding = false;
    CurrentNodeId.clear();
    CurrentNodeClass.clear();
    nemesis::hkPackfile packfile;
    PackfilePtr = &packfile;

    try
    {
        ReadXmlDeclaration();
        OpenXmlTag("hkpackfile", {"classversion", "contentsversion", "toplevelobject"});
        packfile.DeserializeFrom(*this);
        CurrentElement = nullptr;
        CloseXmlTag("hkpackfile");
        CurrentElement = nullptr;
        XmlBuffer.clear();
        XmlBuffer.shrink_to_fit();
        XmlPos = 0;
        HasXml = false;
        return packfile;
    }
    catch (const std::exception& ex)
    {
        throw std::runtime_error(FormatErrorContext(ex.what()));
    }
}

void nemesis::XmlDeserializer::ReadFileHeader(nemesis::hkPackfileHeader& header)
{
    bool self_open = CurrentElement == nullptr || CurrentElement->TagName != "hkpackfile";

    if (self_open)
    {
        OpenXmlTag("hkpackfile", {"classversion", "contentsversion", "toplevelobject"});
    }

    auto open_ele              = std::move(CurrentElement);
    const std::string& cls_ver = open_ele->Attributes["classversion"];

    if (cls_ver != "5" && cls_ver != "6" && cls_ver != "7" && cls_ver != "8" && cls_ver != "9"
        && cls_ver != "10" && cls_ver != "11")
    {
        throw std::runtime_error("Unsupported class version: " + cls_ver);
    }

    ContentsVersionString = open_ele->Attributes["contentsversion"];
    ContentsVersion       = nemesis::GetEnumVersion(ContentsVersionString);
    TopLevelObject        = open_ele->Attributes["toplevelobject"];

    header.Reset(nemesis::PlatformType::WIN32, ContentsVersion);

    if (!self_open) return;

    CloseXmlTag("hkpackfile");
    CurrentElement = nullptr;
}

void nemesis::XmlDeserializer::Deserialize(nemesis::hkPackfileSection& section_data)
{
    nemesis::hkDataSection* data_section = dynamic_cast<nemesis::hkDataSection*>(&section_data);

    if (data_section == nullptr) return;

    OpenXmlTag("hksection", std::initializer_list<Pair<std::string, std::string>>{{"name", "__data__"}});
    CurrentElement = nullptr;

    data_section->DeserializeFrom(*this);

    CloseXmlTag("hksection");
    CurrentElement = nullptr;
}

void nemesis::XmlDeserializer::Deserialize(nemesis::hkRootLevelContainer& root)
{
    Root = &root;
    ParseHkxObjectMap();

    Root = nullptr;
    RunGlobalQueue();
    ValidateStringData();
}

std::streampos nemesis::XmlDeserializer::GetCurrentPosition() const
{
    return 0;
}

void nemesis::XmlDeserializer::GoToPosition(std::streampos address) {}

void nemesis::XmlDeserializer::Pad(unsigned int size) {}

void nemesis::XmlDeserializer::Skip(unsigned int step) {}

bool& nemesis::XmlDeserializer::ReadValue(const std::string& name, bool& val)
{
    val = false;

    if (name.empty())
    {
        if (!CurrentBlock) return val;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val;

    return val;
}

char& nemesis::XmlDeserializer::ReadValue(const std::string& name, char& ch)
{
    int i = 0;

    if (name.empty())
    {
        if (!CurrentBlock) return ch = static_cast<char>(i);

        return ch = static_cast<char>(ReadValue(*CurrentBlock, i));
    }

    if (!TryReadHkxParam(name, i)) return ch = '\0';

    return ch = static_cast<char>(i);
}

unsigned char& nemesis::XmlDeserializer::ReadValue(const std::string& name, unsigned char& ch)
{
    int i = 0;

    if (name.empty())
    {
        auto str  = ReadString(*CurrentBlock);
        return ch = str.empty() ? '\0' : stoi(str);
    }

    if (!TryReadHkxParam(name, i)) return ch = '\0';

    return ch = static_cast<unsigned char>(i);
}

short& nemesis::XmlDeserializer::ReadValue(const std::string& name, short& byte)
{
    if (name.empty()) return ReadValue(*CurrentBlock, byte);

    if (!TryReadHkxParam(name, byte)) return byte = 0;

    return byte;
}

unsigned short& nemesis::XmlDeserializer::ReadValue(const std::string& name, unsigned short& byte)
{
    if (name.empty()) return ReadValue(*CurrentBlock, byte);

    if (!TryReadHkxParam(name, byte)) return byte = 0;

    return byte;
}

int& nemesis::XmlDeserializer::ReadValue(const std::string& name, int& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val))
    {
        return val
               = (ReadingVariableBinding && (name == "rootVariableIndex" || name == "variableIndex")) ? -1 : 0;
    }

    return val;
}

unsigned int& nemesis::XmlDeserializer::ReadValue(const std::string& name, unsigned int& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

long& nemesis::XmlDeserializer::ReadValue(const std::string& name, long& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

unsigned long& nemesis::XmlDeserializer::ReadValue(const std::string& name, unsigned long& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

long long& nemesis::XmlDeserializer::ReadValue(const std::string& name, long long& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

unsigned long long& nemesis::XmlDeserializer::ReadValue(const std::string& name, unsigned long long& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val = 0;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

Float16& nemesis::XmlDeserializer::ReadValue(const std::string& name, Float16& val)
{
    float f = 0.0;

    if (name.empty())
    {
        if (!CurrentBlock) return val = 0.0;

        return val = ReadValue(*CurrentBlock, f);
    }

    if (!TryReadHkxParam(name, f)) return val = 0.0;

    return val = f;
}

float& nemesis::XmlDeserializer::ReadValue(const std::string& name, float& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

double& nemesis::XmlDeserializer::ReadValue(const std::string& name, double& val)
{
    if (name.empty())
    {
        if (!CurrentBlock) return val;

        return ReadValue(*CurrentBlock, val);
    }

    if (!TryReadHkxParam(name, val)) return val = 0;

    return val;
}

std::string& nemesis::XmlDeserializer::ReadValue(const std::string& name, std::string& ref_str)
{
    return ref_str = std::string(ReadString(name).data());
}

std::string& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                 std::string& ref_str,
                                                 unsigned int size,
                                                 char pad)
{
    return ref_str = std::string(ReadString(name, size, pad).data());
}

nemesis::hkEventId& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkEventId& event_id)
{
    int val;
    ReadValue(name, val);
    LocalValidation->emplace_back(
        [val](const nemesis::hkbBehaviorGraphStringData& string_data)
        {
            int size = string_data.GetEventNames().GetSize();

            if (-1 <= val && val < size) return;

            throw std::runtime_error("Event id out of bounds (" + std::to_string(val) + ")");
        });
    return event_id = val;
}

nemesis::hkAttributeId& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                            nemesis::hkAttributeId& attr_id)
{
    int val;
    ReadValue(name, val);
    LocalValidation->emplace_back(
        [val](const nemesis::hkbBehaviorGraphStringData& string_data)
        {
            int size = string_data.GetAttributeNames().GetSize();

            if (-1 <= val && val < size) return;

            throw std::runtime_error("Attribute id out of bounds (" + std::to_string(val) + ")");
        });
    return attr_id = val;
}

nemesis::hkVariableId& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                           nemesis::hkVariableId& var_id)
{
    int val;
    ReadValue(name, val);
    LocalValidation->emplace_back(
        [val](const nemesis::hkbBehaviorGraphStringData& string_data)
        {
            int size = string_data.GetVariableNames().GetSize();

            if (-1 <= val && val < size) return;

            throw std::runtime_error("Variable id out of bounds (" + std::to_string(val) + ")");
        });
    return var_id = val;
}

nemesis::hkCharacterPropertyId& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                                    nemesis::hkCharacterPropertyId& prop_id)
{
    int val;
    ReadValue(name, val);
    LocalValidation->emplace_back(
        [val](const nemesis::hkbBehaviorGraphStringData& string_data)
        {
            int size = string_data.GetCharacterPropertyNames().GetSize();

            if (-1 <= val && val < size) return;

            throw std::runtime_error("Character property id out of bounds (" + std::to_string(val) + ")");
        });
    return prop_id = val;
}

nemesis::hkCString& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkCString& cstring)
{
    return ReadValue(name, cstring, 16);
}

nemesis::hkCString& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                        nemesis::hkCString& cstring,
                                                        unsigned int padding_size)
{
    std::string val;

    if (!name.empty())
    {
        if (!TryReadHkxParam(name, val, false))
        {
            cstring.Clear();
            return cstring;
        }

        cstring.SetValue(DecodeXmlValue(val));
        return cstring;
    }

    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    if (CurrentElement->TagName != "hkcstring")
    {
        throw std::runtime_error("Xml tag validation failed (Expected tag: " + name + ", Detected tag: "
                                 + CurrentElement->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    if (CurrentElement->SelfClosing)
    {
        val.clear();
        CurrentElement = nullptr;
        cstring.SetValue(val);
        return cstring;
    }

    val = GetXmlInnerText();

    if (!CurrentElement->Closing)
    {
        CurrentElement = nullptr;
        CloseXmlTag("hkcstring");
    }

    CurrentElement = nullptr;
    cstring.SetValue(val);
    return cstring;
}

nemesis::hkStringPtr& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                          nemesis::hkStringPtr& string_ptr)
{
    return ReadValue(name, string_ptr, 16);
}

nemesis::hkStringPtr& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                          nemesis::hkStringPtr& string_ptr,
                                                          unsigned int padding_size)
{
    std::string val;

    if (!TryReadHkxParam(name, val)) return string_ptr;

    string_ptr.SetValue(val);
    return string_ptr;
}

nemesis::hkEnumBase& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkEnumBase& val)
{
    std::string str;

    if (!TryReadHkxParam(name, str) || TrimXmlString(str).empty())
    {
        val.reset_to_zero();
        return val;
    }

    try
    {
        val = str;
    }
    catch (const std::exception& ex)
    {
        throw std::runtime_error(std::string(ex.what()) + " (Param: " + name
                                 + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    return val;
}

nemesis::hkVector4& nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                                        nemesis::hkVector4& vec4,
                                                        bool skip_last)
{
    float x = 0.0, y = 0.0, z = 0.0, w = 0.0;

    if (skip_last)
    {
        stream_block.Stream >> x >> y >> z;
    }
    else
    {
        stream_block.Stream >> x >> y >> z >> w;
    }

    vec4.SetX(x);
    vec4.SetY(y);
    vec4.SetZ(z);
    vec4.SetW(w);

    if (!stream_block.Stream.fail()) return vec4;

    throw std::runtime_error("Malformed hkVector4: unable to parse string value (Value: " + stream_block.Text
                             + ", Line: " + std::to_string(CurrentLine) + ")");
}

nemesis::hkVector4& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkVector4& vec4)
{
    return ReadContainer(name, vec4);
}

nemesis::hkVector8& nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                                        nemesis::hkVector8& vec8)
{
    ReadValue(stream_block, vec8.GetLin(), false);
    ReadValue(stream_block, vec8.GetAng());
    return vec8;
}

nemesis::hkVector8& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkVector8& vec8)
{
    return ReadContainer(name, vec8);
}

nemesis::hkQuaternion&
nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                    nemesis::hkQuaternion& quaternion)
{
    float x = 0.0, y = 0.0, z = 0.0, r = 0.0;
    stream_block.Stream >> x >> y >> z >> r;

    quaternion.SetX(x);
    quaternion.SetY(y);
    quaternion.SetZ(z);
    quaternion.SetR(r);

    if (!stream_block.Stream.fail()) return quaternion;

    throw std::runtime_error("Malformed hkQuaternion: unable to parse string value (Value: "
                             + stream_block.Text + ", Line: " + std::to_string(CurrentLine) + ")");
}

nemesis::hkQuaternion& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                           nemesis::hkQuaternion& quaternion)
{
    return ReadContainer(name, quaternion);
}

nemesis::hkQsTransform&
nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                    nemesis::hkQsTransform& qs_transform)
{
    ReadValue(stream_block, qs_transform.GetTranslation(), true);
    ReadValue(stream_block, qs_transform.GetRotation());
    ReadValue(stream_block, qs_transform.GetScale(), true);
    return qs_transform;
}

nemesis::hkQsTransform& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                            nemesis::hkQsTransform& qs_transform)
{
    return ReadContainer(name, qs_transform);
}

nemesis::hkUFloat8& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkUFloat8& ufloat8)
{
    unsigned char byte = 0;
    ReadValue(name, byte);
    ufloat8 = byte;
    return ufloat8;
}

nemesis::hkLong& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkLong& _long)
{
    int64_t val = 0;
    ReadValue(name, val);
    _long = val;
    return _long;
}

nemesis::hkUlong& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkUlong& ulong)
{
    uint64_t val = 0;
    ReadValue(name, val);
    ulong = val;
    return ulong;
}

nemesis::hkHalf& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkHalf& half)
{
    float val = 0.0;
    ReadValue(name, val);
    half = val;
    return half;
}

nemesis::hkTransform& nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                                          nemesis::hkTransform& transform)
{
    auto& rotation = transform.GetRotation();
    ReadValue(stream_block, rotation.GetCol0(), true);
    ReadValue(stream_block, rotation.GetCol1(), true);
    ReadValue(stream_block, rotation.GetCol2(), true);
    ReadValue(stream_block, transform.GetTranslation(), true);
    transform.GetTranslation().SetW(1);
    return transform;
}

nemesis::hkTransform& nemesis::XmlDeserializer::ReadValue(const std::string& name,
                                                          nemesis::hkTransform& transform)
{
    return ReadContainer(name, transform);
}

nemesis::hkMatrix3& nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                                        nemesis::hkMatrix3& matrix3)
{
    ReadValue(stream_block, matrix3.GetCol0(), true);
    ReadValue(stream_block, matrix3.GetCol1(), true);
    ReadValue(stream_block, matrix3.GetCol2(), true);
    return matrix3;
}

nemesis::hkMatrix3& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkMatrix3& matrix3)
{
    return ReadContainer(name, matrix3);
}

nemesis::hkMatrix4& nemesis::XmlDeserializer::ReadValue(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                                        nemesis::hkMatrix4& matrix4)
{
    ReadValue(stream_block, matrix4.GetCol0());
    ReadValue(stream_block, matrix4.GetCol1());
    ReadValue(stream_block, matrix4.GetCol2());
    ReadValue(stream_block, matrix4.GetCol3());
    return matrix4;
}

nemesis::hkMatrix4& nemesis::XmlDeserializer::ReadValue(const std::string& name, nemesis::hkMatrix4& matrix4)
{
    return ReadContainer(name, matrix4);
}

void**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, void* list[], size_t size, size_t type_size)
{
    std::string str;

    if (name.empty() || !TryReadHkxParam(name, str))
    {
        for (size_t i = 0; i < size; ++i)
        {
            char empty = 0;
            std::memcpy(reinterpret_cast<char*>(list[i]), &empty, type_size);
        }

        return list;
    }

    nemesis::XmlDeserializer::StreamBlock stream_block(str, str);

    for (size_t i = 0; i < size; ++i)
    {
        stream_block.Stream.read(reinterpret_cast<char*>(list[i]), type_size);
    }

    return list;
}

bool** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, bool* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

char** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, char* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

unsigned char**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, unsigned char* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

short** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, short* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

unsigned short**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, unsigned short* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

int** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, int* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

unsigned int**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, unsigned int* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

long**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, long* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

unsigned long**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, unsigned long* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

long long**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, long long* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

unsigned long long**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, unsigned long long* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

Float16** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, Float16* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

float** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, float* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

double** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, double* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkCString**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkCString* (&list)[], size_t size)
{
    return list;
}

nemesis::hkStringPtr** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name,
                                                                nemesis::hkStringPtr* (&list)[],
                                                                size_t size)
{
    return list;
}

nemesis::hkEnumBase**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkEnumBase* (&list)[], size_t size)
{
    return list;
}

nemesis::hkVector4**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkVector4* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkVector8**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkVector8* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkQuaternion** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name,
                                                                 nemesis::hkQuaternion* (&list)[],
                                                                 size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkQsTransform** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name,
                                                                  nemesis::hkQsTransform* (&list)[],
                                                                  size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkUFloat8**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkUFloat8* (&list)[], size_t size)
{
    return ReadArrayValueImplt(name, list, size);
}

nemesis::hkLong**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkLong* (&list)[], size_t size)
{
    return ReadArrayValueImplt(name, list, size);
}

nemesis::hkUlong**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkUlong* (&list)[], size_t size)
{
    return ReadArrayValueImplt(name, list, size);
}

nemesis::hkHalf**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkHalf* (&list)[], size_t size)
{
    return ReadArrayValueImplt(name, list, size);
}

nemesis::hkTransform** nemesis::XmlDeserializer::ReadArrayValue(const std::string& name,
                                                                nemesis::hkTransform* (&list)[],
                                                                size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkMatrix3**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkMatrix3* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::hkMatrix4**
nemesis::XmlDeserializer::ReadArrayValue(const std::string& name, nemesis::hkMatrix4* (&list)[], size_t size)
{
    return ReadArrayContainerImplt(name, list, size);
}

nemesis::HavokObject** nemesis::XmlDeserializer::ReadArrayObject(const std::string& name,
                                                                 nemesis::HavokObject* (&list)[],
                                                                 size_t size)
{
    for (size_t i = 0; i < size; ++i)
    {
        ReadObject(name, *list[i]);
    }

    return list;
}

nemesis::hkRefVariant** nemesis::XmlDeserializer::ReadArrayRefObject(const std::string& name,
                                                                     nemesis::hkRefVariant* (&list)[],
                                                                     size_t size)
{
    std::string str;

    if (!TryReadHkxParam(name, str)) return list;

    nemesis::XmlDeserializer::StreamBlock stream_block(str, str);

    for (size_t i = 0; i < size; ++i)
    {
        ReadRefObject(stream_block, *list[i]);
    }

    if (!stream_block.Stream.eof())
    {
        throw std::runtime_error("Malformed fixed size array: unable to parse string value (Size: "
                                 + std::to_string(size) + ", Value : " + stream_block.Text
                                 + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    return list;
}

nemesis::hkSmallArrayBase& nemesis::XmlDeserializer::ReadArrayObject(const std::string& name,
                                                                     nemesis::hkSmallArrayBase& array)
{
    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    if (CurrentElement->TagName != "hkparam") return array;

    std::string val;

    if (!CurrentElement->Attributes.try_at("name", val) || val != name) return array;

    if (CurrentElement->Closing)
    {
        throw std::runtime_error("Invalid xml structure: unexpected closing tag (Tag: "
                                 + CurrentElement->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    if (!CurrentElement->Attributes.try_at("numelements", val))
    {
        if (CurrentElement->SelfClosing)
        {
            CurrentElement = nullptr;
            array.SetSize(0);
        }

        return array;
    }

    const bool self_closing = CurrentElement->SelfClosing;
    CurrentElement          = nullptr;
    unsigned short size     = std::stoul(val);
    array.SetSize(size);

    if (self_closing) return array;

    if (array.IsVariant() && !array.IsCString())
    {
        auto block_ptr = CurrentBlock.release();
        nemesis::OnScopeEnds on_ends([block_ptr, this]() { CurrentBlock.reset(block_ptr); });

        std::string str     = GetXmlInnerText();
        std::string new_str = TrimXmlString(str);
        
        for (auto& ch : new_str)
        {
            switch (ch)
            {
                case '(':
                case ')':
                {
                    ch = ' ';
                    break;
                }
            }
        }

        CurrentBlock = std::make_unique<nemesis::XmlDeserializer::StreamBlock>(str, new_str);
        array.DeserializeFrom(*this);
    }
    else
    {
        array.DeserializeFrom(*this);
    }

    CloseXmlTag("hkparam");
    CurrentElement = nullptr;
    return array;
}

nemesis::hkArrayBase& nemesis::XmlDeserializer::ReadArrayObject(const std::string& name,
                                                                nemesis::hkArrayBase& array)
{
    if (!CurrentElement)
    {
        CurrentElement = CreateXmlTag();
    }

    if (CurrentElement->TagName != "hkparam") return array;

    std::string val;

    if (!CurrentElement->Attributes.try_at("name", val) || val != name) return array;

    if (CurrentElement->Closing)
    {
        throw std::runtime_error("Invalid xml structure: unexpected closing tag (Tag: "
                                 + CurrentElement->TagName + ", Line: " + std::to_string(CurrentLine) + ")");
    }

    if (!CurrentElement->Attributes.try_at("numelements", val))
    {
        if (CurrentElement->SelfClosing)
        {
            CurrentElement = nullptr;
            array.SetSize(0);
        }

        return array;
    }

    const bool self_closing = CurrentElement->SelfClosing;
    CurrentElement          = nullptr;
    unsigned int size       = std::stoul(val);
    array.SetSize(size);

    if (self_closing) return array;

    if (array.IsVariant() && !array.IsCString())
    {
        auto block_ptr = CurrentBlock.release();
        nemesis::OnScopeEnds on_ends([block_ptr, this]() { CurrentBlock.reset(block_ptr); });

        std::string str     = GetXmlInnerText();
        std::string new_str = TrimXmlString(str);

        for (auto& ch : new_str)
        {
            switch (ch)
            {
                case '(':
                case ')':
                {
                    ch = ' ';
                    break;
                }
            }
        }

        CurrentBlock = std::make_unique<nemesis::XmlDeserializer::StreamBlock>(str, new_str);
        array.DeserializeFrom(*this);
    }
    else
    {
        array.DeserializeFrom(*this);
    }

    CloseXmlTag("hkparam");
    CurrentElement = nullptr;
    return array;
}

nemesis::hkRefVariant&
nemesis::XmlDeserializer::ReadRefObject(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                        nemesis::hkRefVariant& ref_obj)
{
    std::string str;
    stream_block.Stream >> str;

    if (!stream_block.Stream.fail())
    {
        if (str == "null") return ref_obj;

        GlobalQueue.emplace_back(
            [&ref_obj, str, local_refs = LocalReferences, this]()
            {
                auto itr = HkxObjectMap.find(str);

                if (itr == HkxObjectMap.end()) return;

                ref_obj.ReferenceTo(itr->second);
                local_refs->emplace_back(str);
            });
    }

    return ref_obj;
}

nemesis::hkRefVariant& nemesis::XmlDeserializer::ReadRefObject(const std::string& name,
                                                               nemesis::hkRefVariant& ref_obj)
{
    if (name.empty()) return ReadRefObject(*CurrentBlock, ref_obj);

    std::string str;

    if (!TryReadHkxParam(name, str)) return ref_obj;

    if (str == "null") return ref_obj;

    GlobalQueue.emplace_back(
        [&ref_obj, str, local_refs = LocalReferences, this]()
        {
            auto itr = HkxObjectMap.find(str);

            if (itr == HkxObjectMap.end()) return;

            ref_obj.ReferenceTo(itr->second);
            local_refs->emplace_back(str);
        });
    return ref_obj;
}

nemesis::HavokObject**
nemesis::XmlDeserializer::ReadRefObject(nemesis::XmlDeserializer::StreamBlock& stream_block,
                                        nemesis::HavokObject** ptr_ptr_obj)
{
    std::string str;
    stream_block.Stream >> str;

    if (!stream_block.Stream.fail())
    {
        if (str == "null") return ptr_ptr_obj;

        GlobalQueue.emplace_back(
            [ptr_ptr_obj, str, local_refs = LocalReferences, this]()
            {
                auto itr = HkxObjectMap.find(str);

                if (itr == HkxObjectMap.end()) return;

                *ptr_ptr_obj = itr->second;
                local_refs->emplace_back(str);
            });
    }

    return ptr_ptr_obj;
}

nemesis::HavokObject** nemesis::XmlDeserializer::ReadRefObject(const std::string& name,
                                                               nemesis::HavokObject** ptr_ptr_obj)
{
    if (name.empty()) return ReadRefObject(*CurrentBlock, ptr_ptr_obj);

    std::string str;

    if (!TryReadHkxParam(name, str)) return ptr_ptr_obj;

    if (str == "null") return ptr_ptr_obj;

    GlobalQueue.emplace_back(
        [ptr_ptr_obj, str, local_refs = LocalReferences, this]()
        {
            auto itr = HkxObjectMap.find(str);

            if (itr == HkxObjectMap.end()) return;

            *ptr_ptr_obj = itr->second;
            local_refs->emplace_back(str);
        });
    return ptr_ptr_obj;
}

nemesis::hkClass& nemesis::XmlDeserializer::ReadClass(nemesis::hkClass& cls)
{
    cls.DeserializeFrom(*this);
    return cls;
}

nemesis::HavokObject& nemesis::XmlDeserializer::ReadObject(const std::string& name,
                                                           nemesis::HavokObject& hk_obj)
{
    if (!name.empty())
    {
        if (!CurrentElement)
        {
            CurrentElement = CreateXmlTag();
        }

        if (CurrentElement->TagName != "hkparam") return hk_obj;

        if (CurrentElement->Attributes["name"] != name) return hk_obj;

        const bool param_self_closing = CurrentElement->SelfClosing;
        CurrentElement                = nullptr;

        if (param_self_closing) return hk_obj;

        CurrentElement = CreateXmlTag();

        if (CurrentElement->Closing && CurrentElement->TagName == "hkparam")
        {
            CurrentElement = nullptr;
            return hk_obj;
        }
    }

    OpenXmlTag("hkobject");
    const bool obj_self_closing = CurrentElement->SelfClosing;
    CurrentElement              = nullptr;

    if (obj_self_closing)
    {
        if (!name.empty())
        {
            CloseXmlTag("hkparam");
            CurrentElement = nullptr;
        }

        return hk_obj;
    }

    auto* var_bsb = dynamic_cast<nemesis::hkbVariableBindingSetBinding*>(&hk_obj);

    if (var_bsb)
    {
        bool prev_reading      = ReadingVariableBinding;
        ReadingVariableBinding = true;
        nemesis::OnScopeEnds restore_reading([prev_reading, this]()
                                             { ReadingVariableBinding = prev_reading; });
        hk_obj.DeserializeFrom(*this);
    }
    else
    {
        hk_obj.DeserializeFrom(*this);
    }

    if (var_bsb)
    {
        int root_val = var_bsb->GetRootVariableIndex();
        int val = var_bsb->GetVariableIndex();

        if (var_bsb->GetBindingType() == 1)
        {
            LocalValidation->emplace_back(
                [root_val, val](const nemesis::hkbBehaviorGraphStringData& string_data)
                {
                    int size = string_data.GetCharacterPropertyNames().GetSize();

                    if (-1 > root_val || root_val >= size)
                    {
                        throw std::runtime_error("Character property id out of bounds ("
                                                 + std::to_string(root_val)
                                                 + ")");
                    }

                    if (-1 <= val && val < size) return;

                    throw std::runtime_error("Character property id out of bounds (" + std::to_string(val)
                                             + ")");
                });
        }
        else
        {
            LocalValidation->emplace_back(
                [root_val, val](const nemesis::hkbBehaviorGraphStringData& string_data)
                {
                    int size = string_data.GetVariableNames().GetSize();

                    if (-1 > root_val || root_val >= size)
                    {
                        throw std::runtime_error("Variable id out of bounds ("
                                                 + std::to_string(root_val) + ")");
                    }

                    if (-1 <= val && val < size) return;

                    throw std::runtime_error("Variable id out of bounds (" + std::to_string(val) + ")");
                });
        }
    }

    CloseXmlTag("hkobject");
    CurrentElement = nullptr;

    if (!name.empty())
    {
        CloseXmlTag("hkparam");
        CurrentElement = nullptr;
    }

    return hk_obj;
}

std::string nemesis::XmlDeserializer::ReadString(nemesis::XmlDeserializer::StreamBlock& stream_block)
{
    std::string str;
    stream_block.Stream >> str;

    if (!stream_block.Stream.fail()) return str;

    throw std::runtime_error("Parsing error: unable to retrieve string value (Value: " + stream_block.Text
                             + ", Line: " + std::to_string(CurrentLine) + ")");
}

std::string nemesis::XmlDeserializer::ReadString(const std::string& name)
{
    if (name.empty()) return ReadString(*CurrentBlock);

    std::string val;

    if (!TryReadHkxParam(name, val)) return val;

    return val;
}

std::string nemesis::XmlDeserializer::ReadString(const std::string& name, unsigned int size, char pad)
{
    return ReadString(name);
}

nemesis::hkCString nemesis::XmlDeserializer::ReadCString(const std::string& name)
{
    nemesis::hkCString cstring;
    ReadValue(name, cstring);
    return cstring;
}

nemesis::hkStringPtr nemesis::XmlDeserializer::ReadStringPointer(const std::string& name)
{
    nemesis::hkStringPtr string_ptr;
    ReadValue(name, string_ptr);
    return string_ptr;
}
