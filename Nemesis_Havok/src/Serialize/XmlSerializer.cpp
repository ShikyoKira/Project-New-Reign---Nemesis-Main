#include "Serialize/XmlSerializer.h"

#include "Havok/hkbBehaviorGraphData.h"
#include "Havok/hkbBehaviorGraphStringData.h"
#include "Havok/hkClassTypeInfo.h"
#include "Havok/hkPackfile.h"

#include "Utilities/Algorithm.h"

std::string nemesis::XmlSerializer::ToString(const nemesis::hkVector4& vec4, bool skip_last)
{
    if (skip_last)
    {
        std::array<std::string, 3> values{
            ToString(vec4.GetX(), 6), ToString(vec4.GetY(), 6), ToString(vec4.GetZ(), 6)};
        return "(" + StringJoin(" ", values) + ")";
    }

    std::array<std::string, 4> values{ToString(vec4.GetX(), 6),
                                      ToString(vec4.GetY(), 6),
                                      ToString(vec4.GetZ(), 6),
                                      ToString(vec4.GetW(), 6)};
    return "(" + StringJoin(" ", values) + ")";
}

std::string nemesis::XmlSerializer::ToString(const nemesis::hkQuaternion& quaternion)
{
    std::array<std::string, 4> values{ToString(quaternion.GetX(), 6),
                                      ToString(quaternion.GetY(), 6),
                                      ToString(quaternion.GetZ(), 6),
                                      ToString(quaternion.GetR(), 6)};
    return "(" + StringJoin(" ", values) + ")";
}

std::string nemesis::XmlSerializer::ToString(const nemesis::hkMatrix3& matrix3)
{
    return ToString(matrix3.GetCol0(), true) + ToString(matrix3.GetCol1(), true)
           + ToString(matrix3.GetCol2(), true);
}

std::string nemesis::XmlSerializer::ToString(const nemesis::hkMatrix4& matrix4)
{
    return ToString(matrix4.GetCol0()) + ToString(matrix4.GetCol1()) + ToString(matrix4.GetCol2())
           + ToString(matrix4.GetCol3());
}

std::string nemesis::XmlSerializer::ToString(const nemesis::hkTransform& transform)
{
    auto& rotation = transform.GetRotation();
    return ToString(rotation.GetCol0(), true) + ToString(rotation.GetCol1(), true)
           + ToString(rotation.GetCol2(), true) + ToString(transform.GetTranslation(), true);
}

std::string nemesis::XmlSerializer::EncodeXmlValue(const std::string& val)
{
    if (val == "\u2400") return "&#9216;";

    bool needs_encode = false;

    for (char ch : val)
    {
        if (ch == '&' || ch == '<' || ch == '>' || ch == '"' || ch == '\'' || static_cast<unsigned char>(ch) > 127)
        {
            needs_encode = true;
            break;
        }
    }

    if (!needs_encode) return val;

    std::string out;
    out.reserve(val.size() + 16);

    for (char ch : val)
    {
        switch (ch)
        {
            case '&':
                out.append("&amp;");
                continue;
            case '<':
                out.append("&lt;");
                continue;
            case '>':
                out.append("&gt;");
                continue;
            case '"':
                out.append("&quot;");
                continue;
            case '\'':
                out.append("&apos;");
                continue;
            default:
                break;
        }

        if (static_cast<unsigned char>(ch) <= 127)
        {
            out.push_back(ch);
            continue;
        }

        out.append("&#");
        out.append(std::to_string(static_cast<int>(ch)));
        out.push_back(';');
    }

    return out;
}

std::string nemesis::XmlSerializer::FormatId(unsigned int id)
{
    char digits[16];
    auto [ptr, ec] = std::to_chars(digits, digits + sizeof(digits), id);
    size_t len     = static_cast<size_t>(ptr - digits);

    std::string out;
    out.reserve(1 + (len < 4 ? 4 : len));
    out.push_back('#');

    if (len < 4)
    {
        out.append(4 - len, '0');
    }

    out.append(digits, len);
    return out;
}

std::string nemesis::XmlSerializer::GetId(const nemesis::HavokObject* hkx_ptr)
{
    if (hkx_ptr == nullptr) return "null";

    if (CustomIdResolver)
    {
        std::string custom_id = CustomIdResolver(hkx_ptr);

        if (!custom_id.empty())
        {
            ObjectIdMap.emplace(hkx_ptr, custom_id);
            return custom_id;
        }
    }

    auto itr = ObjectIdMap.find(hkx_ptr);

    if (itr != ObjectIdMap.end()) return itr->second;

    auto pit = PendingIdIndexMap.find(hkx_ptr);

    if (pit == PendingIdIndexMap.end())
    {
        size_t idx = PendingIdObjects.size();
        PendingIdObjects.push_back(hkx_ptr);
        pit = PendingIdIndexMap.emplace(hkx_ptr, idx).first;
    }

    return "\x01" + std::to_string(pit->second) + "\x01";
}

void nemesis::XmlSerializer::FinalizePostOrderIds(const nemesis::hkRootLevelContainer& root)
{
    // Assign root first (matching hkxcmd's toplevelobject), then remaining nodes in post-order (NodeQueue order)
    if (ObjectIdMap.find(&root) == ObjectIdMap.end())
    {
        ObjectIdMap.emplace(&root, FormatId(IdCounter++));
    }

    NodeQueue.for_each(
        [this](const nemesis::HavokObject* obj_ptr, std::function<void()>)
        {
            if (obj_ptr && ObjectIdMap.find(obj_ptr) == ObjectIdMap.end())
            {
                ObjectIdMap.emplace(obj_ptr, FormatId(IdCounter++));
            }
        });

    for (const nemesis::HavokObject* obj_ptr : PendingIdObjects)
    {
        if (obj_ptr && ObjectIdMap.find(obj_ptr) == ObjectIdMap.end())
        {
            ObjectIdMap.emplace(obj_ptr, FormatId(IdCounter++));
        }
    }
}

std::string nemesis::XmlSerializer::ResolvePlaceholders(const std::string& text) const
{
    if (text.find('\x01') == NOT_FOUND) return text;

    std::string out;
    size_t pos = 0;
    out.reserve(text.size());

    while (pos < text.size())
    {
        size_t start = text.find('\x01', pos);

        if (start == NOT_FOUND)
        {
            out.append(text, pos, text.size() - pos);
            break;
        }

        out.append(text, pos, start - pos);
        size_t end = text.find('\x01', start + 1);

        if (end == NOT_FOUND)
        {
            out.append(text, start, text.size() - start);
            break;
        }

        size_t idx = std::stoul(text.substr(start + 1, end - start - 1));

        if (idx < PendingIdObjects.size())
        {
            auto id_it = ObjectIdMap.find(PendingIdObjects[idx]);
            out += (id_it != ObjectIdMap.end()) ? id_it->second : "null";
        }
        else
        {
            out += "null";
        }

        pos = end + 1;
    }

    return out;
}

void nemesis::XmlSerializer::WriteXmlDeclaration()
{
    Output->append("<?xml version=\"1.0\" encoding=\"ascii\"?>\n");
}

void nemesis::XmlSerializer::WriteHkxParam(const std::string& name, const std::string& val, bool encode_xml)
{
    if (name.empty())
    {
        Output->append(Indent, '\t');
        Output->append(encode_xml ? EncodeXmlValue(val) : val);
        Output->push_back('\n');
        return;
    }

    WriteXmlElement("hkparam",
                    std::array<Pair<std::string, std::string>, 1>{std::make_pair("name", name)},
                    val,
                    encode_xml);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredXml(const std::string& name)
{
    Output->append(Indent, '\t');
    Output->append("<!-- ");
    Output->append(name);
    Output->append(" SERIALIZE_IGNORED -->\n");
}

void nemesis::XmlSerializer::WriteXmlElement(const std::string& name)
{
    Output->append(Indent, '\t');
    Output->push_back('<');
    Output->append(name);
    Output->append("/>\n");
}

void nemesis::XmlSerializer::WriteXmlElement(const std::string& name, const std::string& val)
{
    Output->append(Indent, '\t');
    Output->push_back('<');
    Output->append(name);
    Output->push_back('>');
    Output->append(EncodeXmlValue(val));
    Output->append("</");
    Output->append(name);
    Output->append(">\n");
}

void nemesis::XmlSerializer::OpenXmlTag(const std::string& name)
{
    Output->append(Indent++, '\t');
    Output->push_back('<');
    Output->append(name);
    Output->append(">\n");
}

void nemesis::XmlSerializer::CloseXmlTag(const std::string& name)
{
    Output->append(--Indent, '\t');
    Output->append("</");
    Output->append(name);
    Output->append(">\n");
}

void nemesis::XmlSerializer::RunNodeQueue()
{
    NodeQueue.for_each([](const nemesis::HavokObject*, std::function<void()> func) { func(); });
}

void nemesis::XmlSerializer::RunLocalQueue()
{
    for (size_t i = 0; i < LocalQueue->size(); i++)
    {
        (*LocalQueue)[i]();
    }

    LocalQueue->clear();
}

nemesis::XmlSerializer::XmlSerializer(nemesis::HavokVersion version)
    : Header(nemesis::PlatformType::WIN32, version)
{
    ContentsVersion       = version;
    PointerSize           = Header.GetPointerSize();
    Endian                = Header.GetEndian();
    PaddingOption         = Header.GetPaddingOption();
    ContentsVersionString = Header.GetContentsVersionString();
}

void nemesis::XmlSerializer::WriteFileHeader()
{
}

void nemesis::XmlSerializer::Serialize(const nemesis::hkPackfile& packfile)
{
    Indent            = 0;
    IdCounter         = nemesis::hkClassTypeInfo::ComputeRootObjectId(packfile, ContentsVersion);
    CurrentStringData = nullptr;
    ObjectIdMap.clear();
    VisitedObjects.clear();
    PendingIdObjects.clear();
    PendingIdIndexMap.clear();
    LocalQueue->clear();
    NodeQueue.clear();
    XmlBuffer.clear();
    XmlBuffer.reserve(std::max<size_t>(65536, packfile.GetObjects().size() * 1024));

    Output = &XmlBuffer;
    WriteXmlDeclaration();

    std::string top_level_id = FormatId(IdCounter);

    if (CustomIdResolver)
    {
        std::string custom_root_id = CustomIdResolver(&packfile.GetDataSection().GetRoot());

        if (!custom_root_id.empty())
        {
            top_level_id = std::move(custom_root_id);
        }
    }

    OpenXmlTag("hkpackfile",
               std::array<Pair<std::string, std::string>, 3>{
                   std::make_pair("classversion", std::to_string(Header.GetFileVersion())),
                   {"contentsversion", Header.GetContentsVersionString()},
                   {"toplevelobject", top_level_id}});
    Output->push_back('\n');

    packfile.SerializeTo(*this);

    Output->push_back('\n');
    CloseXmlTag("hkpackfile");
}

void nemesis::XmlSerializer::Serialize(const nemesis::hkPackfileSection& section_data)
{
    const nemesis::hkDataSection* data_section = dynamic_cast<const nemesis::hkDataSection*>(&section_data);

    if (data_section == nullptr) return;

    OpenXmlTag("hksection",
               std::array<Pair<std::string, std::string>, 1>{
                   std::make_pair("name", data_section->GetHeader().GetSectionTag())});
    Output->push_back('\n');
    data_section->SerializeTo(*this);
    CloseXmlTag("hksection");
}

void nemesis::XmlSerializer::Serialize(const nemesis::hkRootLevelContainer& root)
{
    VisitedObjects.insert(&root);
    std::string node_buf;
    node_buf.reserve(512);
    auto* old_output = Output;
    Output           = &node_buf;
    auto* cls_ptr    = root.GetClass(ContentsVersion);

    OpenXmlTag(
        "hkobject",
        std::array<Pair<std::string, std::string>, 3>{std::make_pair("name", GetId(&root)),
                                                      {"class", cls_ptr->GetName()},
                                                      {"signature", NumberToHex(cls_ptr->GetSignature())}});
    root.SerializeTo(*this);
    CloseXmlTag("hkobject");
    Output->push_back('\n');

    RunLocalQueue();

    NodeQueue.emplace_back(&root,
                           [str = std::move(node_buf), &root, this]
                           {
                               std::string resolved = ResolvePlaceholders(str);

                               if (NodeXmlCapture)
                               {
                                   NodeXmlCapture->emplace_back(&root, resolved);
                               }

                               XmlBuffer.append(resolved);
                           });
    FinalizePostOrderIds(root);
    RunNodeQueue();

    Output = old_output;
}

Vec<Pair<const nemesis::HavokObject*, std::string>> nemesis::XmlSerializer::SerializeToNodeMap(
    const nemesis::hkPackfile& packfile,
    const std::function<std::string(const nemesis::HavokObject*)>& id_resolver,
    const nemesis::hkbBehaviorGraphStringData* vanilla_string_data)
{
    Vec<Pair<const nemesis::HavokObject*, std::string>> captured;
    CustomIdResolver  = id_resolver;
    NodeXmlCapture    = &captured;
    VanillaStringData = vanilla_string_data;

    nemesis::OnScopeEnds cleanup(
        [this]()
        {
            CustomIdResolver  = nullptr;
            NodeXmlCapture    = nullptr;
            VanillaStringData = nullptr;
        });

    Serialize(packfile);
    return captured;
}

const UMap<const nemesis::HavokObject*, std::string>&
nemesis::XmlSerializer::GetObjectIdMap() const noexcept
{
    return ObjectIdMap;
}

void nemesis::XmlSerializer::Save(const std::filesystem::path& filepath)
{
    if (filepath.has_parent_path())
    {
        std::filesystem::create_directories(filepath.parent_path());
    }

    std::ofstream file_stream(filepath);

    if (!file_stream)
    {
        std::error_code ec(errno, std::system_category());
        throw std::runtime_error("Failed to open file: \"" + nemesis::to_utf8_string(filepath)
                                 + "\"\nMessage: " + ec.message());
    }

    file_stream.write(XmlBuffer.data(), static_cast<std::streamsize>(XmlBuffer.size()));
    file_stream.close();
}

std::string nemesis::XmlSerializer::RawData() const
{
    return XmlBuffer;
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, bool val)
{
    static std::string true_val("true");
    static std::string false_val("false");
    WriteHkxParam(name, val ? true_val : false_val, false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, char val)
{
    WriteHkxParam(name, std::to_string(static_cast<int>(val)), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, unsigned char val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, short val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, unsigned short val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, int val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, unsigned int val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, long val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, unsigned long val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, long long val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, unsigned long long val)
{
    WriteHkxParam(name, std::to_string(val), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, Float16 val)
{
    float f = val;
    WriteHkxParam(name, ToString(f, 6), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, float val)
{
    WriteHkxParam(name, ToString(val, 6), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, double val)
{
    WriteHkxParam(name, ToString(val, 6), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const std::string& val, bool terminate)
{
    WriteHkxParam(name, val);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name,
                                        const std::string& val,
                                        std::size_t size,
                                        char padding)
{
    WriteHkxParam(name, val);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkEventId& event_id)
{
    int id = event_id;

    if (!CurrentStringData)
    {
        WriteValue(name, id);
        return;
    }

    int size = CurrentStringData->GetEventNames().GetSize();

    if (id < -1 || size <= id)
    {
        throw std::runtime_error("Event id out of bounds (" + std::to_string(id) + ")");
    }

    if (VanillaStringData && id >= 0)
    {
        const std::string& ev_name = CurrentStringData->GetEventNames()[id].GetValue();
        int vanilla_size           = VanillaStringData->GetEventNames().GetSize();

        if (id >= vanilla_size || VanillaStringData->GetEventNames()[id].GetValue() != ev_name)
        {
            WriteHkxParam(name, "$@EventID[" + ev_name + "]$", false);
            return;
        }
    }

    WriteValue(name, id);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkAttributeId& attr_id)
{
    int id = attr_id;

    if (!CurrentStringData)
    {
        WriteValue(name, id);
        return;
    }

    int size = CurrentStringData->GetAttributeNames().GetSize();

    if (id < -1 || size <= id)
    {
        throw std::runtime_error("Attribute id out of bounds (" + std::to_string(id) + ")");
    }

    if (VanillaStringData && id >= 0)
    {
        const std::string& attr_name = CurrentStringData->GetAttributeNames()[id].GetValue();
        int vanilla_size             = VanillaStringData->GetAttributeNames().GetSize();

        if (id >= vanilla_size || VanillaStringData->GetAttributeNames()[id].GetValue() != attr_name)
        {
            WriteHkxParam(name, "$@AttributeID[" + attr_name + "]$", false);
            return;
        }
    }

    WriteValue(name, id);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkVariableId& var_id)
{
    int id = var_id;

    if (!CurrentStringData)
    {
        WriteValue(name, id);
        return;
    }

    int size = CurrentStringData->GetVariableNames().GetSize();

    if (id < -1 || size <= id)
    {
        throw std::runtime_error("Variable id out of bounds (" + std::to_string(id) + ")");
    }

    if (VanillaStringData && id >= 0)
    {
        const std::string& var_name = CurrentStringData->GetVariableNames()[id].GetValue();
        int vanilla_size            = VanillaStringData->GetVariableNames().GetSize();

        if (id >= vanilla_size || VanillaStringData->GetVariableNames()[id].GetValue() != var_name)
        {
            WriteHkxParam(name, "$@VariableID[" + var_name + "]$", false);
            return;
        }
    }

    WriteValue(name, id);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name,
                                        const nemesis::hkCharacterPropertyId& prop_id)
{
    int id = prop_id;

    if (!CurrentStringData)
    {
        WriteValue(name, id);
        return;
    }

    int size = CurrentStringData->GetCharacterPropertyNames().GetSize();

    if (id < -1 || size <= id)
    {
        throw std::runtime_error("Character property id out of bounds (" + std::to_string(id) + ")");
    }

    if (VanillaStringData && id >= 0)
    {
        const std::string& prop_name = CurrentStringData->GetCharacterPropertyNames()[id].GetValue();
        int vanilla_size             = VanillaStringData->GetCharacterPropertyNames().GetSize();

        if (id >= vanilla_size || VanillaStringData->GetCharacterPropertyNames()[id].GetValue() != prop_name)
        {
            WriteHkxParam(name, "$@PropertyID[" + prop_name + "]$", false);
            return;
        }
    }

    WriteValue(name, id);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkCString& cstring)
{
    if (name.empty())
    {
        WriteXmlElement("hkcstring", cstring.GetValue());
        return;
    }

    if (cstring.IsNull())
    {
        WriteHkxParam(name, "\u2400");
        return;
    }

    WriteHkxParam(name, cstring.GetValue());
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkStringPtr& string_ptr)
{
    if (string_ptr.IsNull())
    {
        WriteHkxParam(name, "\u2400");
        return;
    }

    WriteHkxParam(name, string_ptr.GetValue());
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkEnumBase& val)
{
    WriteHkxParam(name, val.str(), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkVector4& vec4)
{
    WriteHkxParam(name, ToString(vec4), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkVector8& vec8)
{
    WriteHkxParam(name, ToString(vec8.GetLin()) + ToString(vec8.GetAng()), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkQuaternion& quaternion)
{
    WriteHkxParam(name, ToString(quaternion), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkQsTransform& qs_transform)
{
    WriteHkxParam(name,
                  ToString(qs_transform.GetTranslation(), true) + ToString(qs_transform.GetRotation())
                      + ToString(qs_transform.GetScale(), true),
                  false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkUFloat8& ufloat8)
{
    WriteHkxParam(name, std::to_string(ufloat8.AsByte()), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkLong& _long)
{
    WriteHkxParam(name, std::to_string(_long.AsInt64()), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkUlong& ulong)
{
    WriteHkxParam(name, std::to_string(ulong.AsUint64()), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkHalf& half)
{
    WriteHkxParam(name, std::to_string(half.AsFloat()), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkTransform& transform)
{
    WriteHkxParam(name, ToString(transform), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkMatrix3& matrix3)
{
    WriteHkxParam(name, ToString(matrix3), false);
}

void nemesis::XmlSerializer::WriteValue(const std::string& name, const nemesis::hkMatrix4& matrix4)
{
    WriteHkxParam(name, ToString(matrix4), false);
}

void nemesis::XmlSerializer::WriteObject(const std::string& name, const nemesis::hkSmallArrayBase& array)
{
    WriteArrayObject(name, array);
}

void nemesis::XmlSerializer::WriteObject(const std::string& name, const nemesis::hkArrayBase& array)
{
    WriteArrayObject(name, array);
}

void nemesis::XmlSerializer::WriteObject(const std::string& name, const nemesis::hkRefVariant& ref_obj)
{
    if (ref_obj.IsNull())
    {
        WriteHkxParam(name, "null", false);
        return;
    }

    auto& hkx_obj = ref_obj.GetReference();
    WriteHkxParam(name, GetId(&hkx_obj), false);

    LocalQueue->emplace_front(
        [&ref_obj, &hkx_obj, this]()
        {
            if (!VisitedObjects.insert(&hkx_obj).second) return;

            std::string node_buf;
            node_buf.reserve(512);
            RunScopedContainer(LocalQueue,
                               [&ref_obj, &node_buf, this]()
                               {
                                   {
                                       std::string* old_output = Output;
                                       nemesis::OnScopeEnds restore([old_output, this]() { Output = old_output; });
                                       Output = &node_buf;

                                       auto& hkx_obj = ref_obj.GetReference();
                                       auto* bhv_graph_data
                                           = dynamic_cast<const nemesis::hkbBehaviorGraphData*>(&hkx_obj);

                                       if (bhv_graph_data)
                                       {
                                           CurrentStringData = bhv_graph_data->GetStringData();
                                       }

                                       auto* cls_ptr = hkx_obj.GetClass(ContentsVersion);

                                       OpenXmlTag("hkobject",
                                                  std::array<Pair<std::string, std::string>, 3>{
                                                      std::make_pair("name", GetId(&hkx_obj)),
                                                      {"class", cls_ptr->GetName()},
                                                      {"signature", NumberToHex(cls_ptr->GetSignature())}});
                                       ref_obj.SerializeTo(*this);
                                       CloseXmlTag("hkobject");
                                       Output->push_back('\n');
                                   }
                                   RunLocalQueue();
                               });
            NodeQueue.emplace_back(&hkx_obj,
                                   [str = std::move(node_buf), &hkx_obj, this]
                                   {
                                       std::string resolved = ResolvePlaceholders(str);

                                       if (NodeXmlCapture)
                                       {
                                           NodeXmlCapture->emplace_back(&hkx_obj, resolved);
                                       }

                                       XmlBuffer.append(resolved);
                                   });
        });
}

void nemesis::XmlSerializer::WriteObject(const std::string& name, const nemesis::HavokObject& havok_obj)
{
    if (!name.empty())
    {
        OpenXmlTag("hkparam", std::array<Pair<std::string, std::string>, 1>{std::make_pair("name", name)});
    }

    OpenXmlTag("hkobject");
    havok_obj.SerializeTo(*this);
    CloseXmlTag("hkobject");

    if (!name.empty())
    {
        CloseXmlTag("hkparam");
    }
}

void nemesis::XmlSerializer::WriteObject(const std::string& name,
                                         const nemesis::HavokObject* const* ptr_obj_ptr)
{
    if (!ptr_obj_ptr || !(*ptr_obj_ptr))
    {
        WriteHkxParam(name, "null", false);
        return;
    }

    auto* hkx_ptr = *ptr_obj_ptr;
    WriteHkxParam(name, GetId(hkx_ptr), false);

    LocalQueue->emplace_front(
        [hkx_ptr, this]()
        {
            if (!VisitedObjects.insert(hkx_ptr).second) return;

            std::string node_buf;
            node_buf.reserve(512);
            RunScopedContainer(LocalQueue,
                               [hkx_ptr, &node_buf, this]()
                               {
                                   {
                                       std::string* old_output = Output;
                                       nemesis::OnScopeEnds restore([old_output, this]() { Output = old_output; });
                                       Output = &node_buf;

                                       auto* bhv_graph_data
                                           = dynamic_cast<const nemesis::hkbBehaviorGraphData*>(hkx_ptr);

                                       if (bhv_graph_data)
                                       {
                                           CurrentStringData = bhv_graph_data->GetStringData();
                                       }

                                       auto* cls_ptr = hkx_ptr->GetClass(ContentsVersion);

                                       OpenXmlTag("hkobject",
                                                  std::array<Pair<std::string, std::string>, 3>{
                                                      std::make_pair("name", GetId(hkx_ptr)),
                                                      {"class", cls_ptr->GetName()},
                                                      {"signature", NumberToHex(cls_ptr->GetSignature())}});
                                       hkx_ptr->SerializeTo(*this);
                                       CloseXmlTag("hkobject");
                                       Output->push_back('\n');
                                   }
                                   RunLocalQueue();
                               });
            NodeQueue.emplace_back(hkx_ptr,
                                   [str = std::move(node_buf), hkx_ptr, this]
                                   {
                                       std::string resolved = ResolvePlaceholders(str);

                                       if (NodeXmlCapture)
                                       {
                                           NodeXmlCapture->emplace_back(hkx_ptr, resolved);
                                       }

                                       XmlBuffer.append(resolved);
                                   });
        });
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, bool val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, char val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, unsigned char val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, short val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, unsigned short val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, int val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, unsigned int val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, long val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, unsigned long val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, long long val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, unsigned long long val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, Float16 val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, float val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, double val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkEventId& event_id)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkAttributeId& attr_id)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkVariableId& var_id)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkCharacterPropertyId& prop_id)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkCString& cstring)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkStringPtr& string_ptr)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkStringPtr& string_ptr,
                                                        unsigned int padding_size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkEnumBase& val)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkVector4& vec4)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkVector8& vec8)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkQuaternion& quaternion)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkQsTransform& qs_transform)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkTransform& transform)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkUFloat8& ufloat8)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, const nemesis::hkLong& _long)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name,
                                                        const nemesis::hkUlong& ulong)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredValue(const std::string& name, const nemesis::hkHalf& half)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name,
                                                         const nemesis::hkSmallArrayBase& array)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name,
                                                         const nemesis::hkArrayBase& array)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name,
                                                         const nemesis::hkRefVariant& ref_obj)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name,
                                                         const nemesis::HavokObject& havok_obj)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name,
                                                         const nemesis::HavokObject* const* ptr_obj_ptr)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredObject(const std::string& name, void* obj_ptr)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const void* (&list)[],
                                             size_t size,
                                             size_t type_size)
{
    std::string raw;
    raw.reserve(size * type_size);

    for (size_t i = 0; i < size; ++i)
    {
        raw.append(reinterpret_cast<const char*>(list[i]), type_size);
    }

    WriteHkxParam(name, raw);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const bool* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const char* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const unsigned char* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const short* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const unsigned short* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const int* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const unsigned int* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const long* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const unsigned long* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const long long* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const unsigned long long* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const Float16* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const float* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name, const double* (&list)[], size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkCString* (&list)[],
                                             size_t size)
{
    throw std::runtime_error("WriteArrayValue with a list of hkCString is unsupported");
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkStringPtr* (&list)[],
                                             size_t size)
{
    throw std::runtime_error("WriteArrayValue with a list of hkStringPtr is unsupported");
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkEnumBase* (&list)[],
                                             size_t size)
{
    throw std::runtime_error("WriteArrayValue with a list of hkEnumBase is unsupported");
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkVector4* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkVector8* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkQuaternion* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkQsTransform* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkUFloat8* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkLong* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkUlong* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkHalf* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkTransform* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkMatrix3* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayValue(const std::string& name,
                                             const nemesis::hkMatrix4* (&list)[],
                                             size_t size)
{
    WriteArrayValueImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayObject(const std::string& name,
                                              const nemesis::HavokObject* (&list)[],
                                              size_t size)
{
    WriteArrayObjectImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteArrayRefObject(const std::string& name,
                                                 const nemesis::hkRefVariant* (&list)[],
                                                 size_t size)
{
    WriteArrayObjectImplt(name, list, size);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const void* (&list)[],
                                                             size_t size,
                                                             size_t type_size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkCString* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkStringPtr* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkEnumBase* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkVector4* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkVector8* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkQuaternion* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkQsTransform* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkUFloat8* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkLong* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkUlong* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkHalf* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkTransform* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkMatrix3* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoredArrayValue(const std::string& name,
                                                             const nemesis::hkMatrix4* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}

void nemesis::XmlSerializer::WriteSerializeIgnoreArrayObject(const std::string& name,
                                                             const nemesis::HavokObject* (&list)[],
                                                             size_t size)
{
    WriteSerializeIgnoredXml(name);
}
