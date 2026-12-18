#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Enums/HavokVersion.h"
#include "Enums/PlatformType.h"

#include "Havok/hkPackfile.h"
#include "Havok/hkbBehaviorGraphData.h"

#include "Serialize/DeltaSerializer.h"
#include "Serialize/NemxDeserializer.h"
#include "Serialize/NemxSerializer.h"
#include "Serialize/PackfileDeserializer.h"
#include "Serialize/PackfileSerializer.h"
#include "Serialize/XmlDeserializer.h"
#include "Serialize/XmlSerializer.h"

#include "Utilities/HistogramDiff.h"
#include "Utilities/OnScopeEnds.h"

namespace
{
    int g_failures = 0;

    void Check(bool cond, const char* expr, int line)
    {
        if (!cond)
        {
            std::cerr << "[FAIL] Line " << line << ": " << expr << std::endl;
            ++g_failures;
        }
    }

#define CHECK(expr) Check((expr), #expr, __LINE__)

    std::vector<std::string> ApplyHunks(const std::vector<std::string>& orig,
                                        const std::vector<nemesis::DiffHunk<std::string>>& hunks)
    {
        std::vector<std::string> out;
        size_t cursor = 0;

        for (const auto& h : hunks)
        {
            while (cursor < h.OrigStart)
            {
                out.push_back(orig[cursor++]);
            }

            for (const auto& item : h.ModItems)
            {
                out.push_back(item);
            }

            cursor = h.OrigStart + h.OrigCount;
        }

        while (cursor < orig.size())
        {
            out.push_back(orig[cursor++]);
        }

        return out;
    }

    const std::string kBaseBehaviorXml = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0085" class="hkbBehaviorGraphStringData" signature="0xc713064e">
			<hkparam name="eventNames" numelements="2">
				<hkcstring>attackStart</hkcstring>
				<hkcstring>attackStop</hkcstring>
			</hkparam>
			<hkparam name="attributeNames" numelements="0">
			</hkparam>
			<hkparam name="variableNames" numelements="1">
				<hkcstring>iState</hkcstring>
			</hkparam>
			<hkparam name="characterPropertyNames" numelements="1">
				<hkcstring>bAllowTwist</hkcstring>
			</hkparam>
		</hkobject>

		<hkobject name="#0086" class="hkbVariableValueSet" signature="0x27812d8d">
			<hkparam name="wordVariableValues" numelements="1">
				<hkobject>
					<hkparam name="value">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="quadVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variantVariableValues" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0087" class="hkbBehaviorGraphData" signature="0x95aca5d">
			<hkparam name="attributeDefaults" numelements="0">
			</hkparam>
			<hkparam name="variableInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="characterPropertyInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_BOOL</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="eventInfos" numelements="2">
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="wordMinVariableValues" numelements="0">
			</hkparam>
			<hkparam name="wordMaxVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variableInitialValues">#0086</hkparam>
			<hkparam name="stringData">#0085</hkparam>
		</hkobject>

		<hkobject name="#0088" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="2">
				<hkobject>
					<hkparam name="memberPath">selectedGeneratorIndex</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_VARIABLE</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">1</hkparam>
		</hkobject>

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0088</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">RootSelector</hkparam>
			<hkparam name="generators" numelements="0">
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0090" class="hkbBehaviorGraph" signature="0xb1218f86">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">TestBehavior.hkb</hkparam>
			<hkparam name="variableMode">VARIABLE_MODE_DISCARD_WHEN_INACTIVE</hkparam>
			<hkparam name="rootGenerator">#0089</hkparam>
			<hkparam name="data">#0087</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">hkbBehaviorGraph</hkparam>
					<hkparam name="className">hkbBehaviorGraph</hkparam>
					<hkparam name="variant">#0090</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

    const std::string kModBehaviorXml = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0085" class="hkbBehaviorGraphStringData" signature="0xc713064e">
			<hkparam name="eventNames" numelements="3">
				<hkcstring>attackStart</hkcstring>
				<hkcstring>attackStop</hkcstring>
				<hkcstring>CustomModEvent</hkcstring>
			</hkparam>
			<hkparam name="attributeNames" numelements="0">
			</hkparam>
			<hkparam name="variableNames" numelements="2">
				<hkcstring>iState</hkcstring>
				<hkcstring>iModVar</hkcstring>
			</hkparam>
			<hkparam name="characterPropertyNames" numelements="2">
				<hkcstring>bAllowTwist</hkcstring>
				<hkcstring>bModProp</hkcstring>
			</hkparam>
		</hkobject>

		<hkobject name="#0086" class="hkbVariableValueSet" signature="0x27812d8d">
			<hkparam name="wordVariableValues" numelements="2">
				<hkobject>
					<hkparam name="value">0</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="value">1</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="quadVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variantVariableValues" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0087" class="hkbBehaviorGraphData" signature="0x95aca5d">
			<hkparam name="attributeDefaults" numelements="0">
			</hkparam>
			<hkparam name="variableInfos" numelements="2">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="characterPropertyInfos" numelements="2">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_BOOL</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_BOOL</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="eventInfos" numelements="3">
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="wordMinVariableValues" numelements="0">
			</hkparam>
			<hkparam name="wordMaxVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variableInitialValues">#0086</hkparam>
			<hkparam name="stringData">#0085</hkparam>
		</hkobject>

		<hkobject name="#0088" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="2">
				<hkobject>
					<hkparam name="memberPath">selectedGeneratorIndex</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_VARIABLE</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">1</hkparam>
		</hkobject>

		<hkobject name="#0091" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="2">
				<hkobject>
					<hkparam name="memberPath">selectedGeneratorIndex</hkparam>
					<hkparam name="variableIndex">1</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_VARIABLE</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">1</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">1</hkparam>
		</hkobject>

		<hkobject name="#0092" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0091</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">ModChildSelector</hkparam>
			<hkparam name="generators" numelements="0">
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0088</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">RootSelector</hkparam>
			<hkparam name="generators" numelements="1">
				#0092
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0090" class="hkbBehaviorGraph" signature="0xb1218f86">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">TestBehavior.hkb</hkparam>
			<hkparam name="variableMode">VARIABLE_MODE_DISCARD_WHEN_INACTIVE</hkparam>
			<hkparam name="rootGenerator">#0089</hkparam>
			<hkparam name="data">#0087</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">hkbBehaviorGraph</hkparam>
					<hkparam name="className">hkbBehaviorGraph</hkparam>
					<hkparam name="variant">#0090</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

    nemesis::hkPackfile LoadFromXml(const std::string& xml)
    {
        nemesis::XmlDeserializer des;
        des.LoadXml(xml);
        return des.Deserialize();
    }

    nemesis::hkPackfile LoadFromNemx(const std::string& nemx)
    {
        nemesis::NemxDeserializer des;
        des.LoadXml(nemx);
        return des.Deserialize();
    }

    template <typename Func>
    bool ThrowsRuntimeError(Func&& fn)
    {
        try
        {
            fn();
        }
        catch (const std::exception&)
        {
            return true;
        }

        return false;
    }

    void TestHistogramDiff()
    {
        std::vector<std::string> a = {"a", "b", "c", "d"};
        CHECK(nemesis::HistogramDiff::ComputeHunks(a, a).empty());

        std::vector<std::string> b = {"a", "x", "b", "c", "y", "z"};
        auto hunks                 = nemesis::HistogramDiff::ComputeHunks(a, b);
        CHECK(!hunks.empty());
        CHECK(ApplyHunks(a, hunks) == b);

        // Repetitive lines (> MAX_CHAIN_LENGTH = 64) forcing MyersRange fallback with sliced trace
        std::vector<std::string> rep_a(120, "<hkobject>");
        std::vector<std::string> rep_b(120, "<hkobject>");
        rep_b[10] = "<hkparam>changed_1</hkparam>";
        rep_b.insert(rep_b.begin() + 60, "<hkparam>inserted_mid</hkparam>");
        rep_b.erase(rep_b.begin() + 95);

        auto rep_hunks = nemesis::HistogramDiff::ComputeHunks(rep_a, rep_b);
        CHECK(!rep_hunks.empty());
        CHECK(ApplyHunks(rep_a, rep_hunks) == rep_b);
    }

    void TestXmlAndBinaryRoundTrip()
    {
        auto pf = LoadFromXml(kBaseBehaviorXml);
        CHECK(!pf.GetXmlNodeIds().empty());

        // Verify two-line numelements="0" formatting and CustomIdResolver toplevelobject
        nemesis::XmlSerializer xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        const auto& xml_ids = pf.GetXmlNodeIds();
        xml_ser.SerializeToNodeMap(pf,
                                   [&xml_ids](const nemesis::HavokObject* ptr) -> std::string
                                   {
                                       auto it = xml_ids.find(ptr);
                                       return (it != xml_ids.end()) ? it->second : "";
                                   });
        std::string raw_xml = xml_ser.RawData();
        CHECK(raw_xml.find("toplevelobject=\"#0084\"") != std::string::npos);
        CHECK(raw_xml.find("numelements=\"0\">\n") != std::string::npos);
        CHECK(raw_xml.find("numelements=\"0\"></hkparam>") == std::string::npos);

        // Verify binary round-trip (WIN32 & AMD64)
        for (auto plat : {nemesis::PlatformType::WIN32, nemesis::PlatformType::AMD64})
        {
            nemesis::PackfileSerializer pf_ser(plat, nemesis::HavokVersion::HK_2010_2_0);
            pf_ser.Serialize(pf);
            std::string bin = pf_ser.RawData();
            Vec<unsigned char> bytes(bin.begin(), bin.end());

            nemesis::PackfileDeserializer pf_des;
            pf_des.LoadData(bytes);
            auto pf2 = pf_des.Deserialize();

            nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "rt");
            delta.Serialize(pf, pf2);
            CHECK(delta.GetPatches().empty());
        }
    }

    void TestDeltaSerializerAndSymbolicIds()
    {
        auto orig = LoadFromXml(kBaseBehaviorXml);
        auto mod  = LoadFromXml(kModBehaviorXml);

        // Identical files produce zero patches
        {
            nemesis::DeltaSerializer same_delta(nemesis::HavokVersion::HK_2010_2_0, "testmod");
            same_delta.Serialize(orig, orig);
            CHECK(same_delta.GetPatches().empty());
        }

        nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "testmod");
        delta.Serialize(orig, mod);
        const auto& patches = delta.GetPatches();
        CHECK(!patches.empty());

        bool saw_tilde_new_node   = false;
        bool saw_dollar_new_node  = false;
        bool saw_symbolic_var     = false;
        bool saw_symbolic_prop    = false;
        bool saw_numelements_diff = false;
        bool saw_root_selector    = false;

        for (const auto& p : patches)
        {
            if (p.IsNewNode)
            {
                if (p.NodeId.find("#testmod~") == 0) saw_tilde_new_node = true;
                if (p.NodeId.find("#testmod$") == 0) saw_dollar_new_node = true;
                if (p.Content.find("$@VariableID[iModVar]$") != std::string::npos) saw_symbolic_var = true;
                if (p.Content.find("$@PropertyID[bModProp]$") != std::string::npos) saw_symbolic_prop = true;
            }
            else
            {
                if (p.NodeId == "#0089") saw_root_selector = true;
                if (p.Content.find("numelements=") != std::string::npos) saw_numelements_diff = true;
            }
        }

        CHECK(saw_tilde_new_node);
        CHECK(!saw_dollar_new_node);
        CHECK(saw_symbolic_var);
        CHECK(saw_symbolic_prop);
        CHECK(!saw_numelements_diff);
        CHECK(saw_root_selector);
    }

    void TestXmlSerializerCycleSafety()
    {
        // Selector #0089 references itself (#0089 -> #0089 cycle)
        const std::string cyclic_xml = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">CyclicSelector</hkparam>
			<hkparam name="generators" numelements="1">
				#0089
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">CyclicSelector</hkparam>
					<hkparam name="className">hkbManualSelectorGenerator</hkparam>
					<hkparam name="variant">#0089</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

        auto pf = LoadFromXml(cyclic_xml);
        nemesis::XmlSerializer xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        xml_ser.Serialize(pf);
        std::string out = xml_ser.RawData();
        CHECK(out.find("CyclicSelector") != std::string::npos);
    }

    const std::string kBehaviorWithEventsXml = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0085" class="hkbBehaviorGraphStringData" signature="0xc713064e">
			<hkparam name="eventNames" numelements="2">
				<hkcstring>attackStart</hkcstring>
				<hkcstring>attackStop</hkcstring>
			</hkparam>
			<hkparam name="attributeNames" numelements="0">
			</hkparam>
			<hkparam name="variableNames" numelements="1">
				<hkcstring>iState</hkcstring>
			</hkparam>
			<hkparam name="characterPropertyNames" numelements="1">
				<hkcstring>bAllowTwist</hkcstring>
			</hkparam>
		</hkobject>

		<hkobject name="#0086" class="hkbVariableValueSet" signature="0x27812d8d">
			<hkparam name="wordVariableValues" numelements="1">
				<hkobject>
					<hkparam name="value">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="quadVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variantVariableValues" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0087" class="hkbBehaviorGraphData" signature="0x95aca5d">
			<hkparam name="attributeDefaults" numelements="0">
			</hkparam>
			<hkparam name="variableInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="characterPropertyInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_BOOL</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="eventInfos" numelements="2">
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="flags">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="wordMinVariableValues" numelements="0">
			</hkparam>
			<hkparam name="wordMaxVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variableInitialValues">#0086</hkparam>
			<hkparam name="stringData">#0085</hkparam>
		</hkobject>

		<hkobject name="#0088" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="2">
				<hkobject>
					<hkparam name="memberPath">selectedGeneratorIndex</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_VARIABLE</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">0</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">1</hkparam>
		</hkobject>

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0088</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">RootSelector</hkparam>
			<hkparam name="generators" numelements="0">
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0091" class="hkbEventDrivenModifier" signature="0x7ed3f44e">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">EventMod</hkparam>
			<hkparam name="enable">true</hkparam>
			<hkparam name="modifier">null</hkparam>
			<hkparam name="activateEventId">0</hkparam>
			<hkparam name="deactivateEventId">-1</hkparam>
			<hkparam name="activeByDefault">false</hkparam>
		</hkobject>

		<hkobject name="#0092" class="hkbModifierGenerator" signature="0x1f81fae6">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">RootModGen</hkparam>
			<hkparam name="modifier">#0091</hkparam>
			<hkparam name="generator">#0089</hkparam>
		</hkobject>

		<hkobject name="#0090" class="hkbBehaviorGraph" signature="0xb1218f86">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">TestBehavior.hkb</hkparam>
			<hkparam name="variableMode">VARIABLE_MODE_DISCARD_WHEN_INACTIVE</hkparam>
			<hkparam name="rootGenerator">#0092</hkparam>
			<hkparam name="data">#0087</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">hkbBehaviorGraph</hkparam>
					<hkparam name="className">hkbBehaviorGraph</hkparam>
					<hkparam name="variant">#0090</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

    void TestXmlVsNemxSerializer()
    {
        auto pf_events = LoadFromXml(kBehaviorWithEventsXml);
        auto pf_mod    = LoadFromXml(kModBehaviorXml);

        // XmlSerializer must be strictly integer-only (never emit $@ macros)
        nemesis::XmlSerializer xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        xml_ser.Serialize(pf_events);
        std::string xml_events_out = xml_ser.RawData();
        CHECK(xml_events_out.find("$@") == std::string::npos);
        CHECK(xml_events_out.find("<hkparam name=\"variableIndex\">0</hkparam>") != std::string::npos);
        CHECK(xml_events_out.find("<hkparam name=\"activateEventId\">0</hkparam>") != std::string::npos);
        CHECK(xml_events_out.find("<hkparam name=\"deactivateEventId\">-1</hkparam>") != std::string::npos);

        xml_ser.Serialize(pf_mod);
        CHECK(xml_ser.RawData().find("$@") == std::string::npos);

        // NemxSerializer defaults to macros for id >= 0, keeps -1 as -1,
        // omits SERIALIZE_IGNORED comments, and calculates hkxcmd-matching node IDs
        nemesis::NemxSerializer nemx_ser(nemesis::HavokVersion::HK_2010_2_0);
        nemx_ser.Serialize(pf_events);
        std::string nemx_out = nemx_ser.RawData();
        CHECK(nemx_out.find("SERIALIZE_IGNORED") == std::string::npos);
        CHECK(nemx_out.find("<hkparam name=\"variableIndex\">$@VariableID[iState]$</hkparam>")
              != std::string::npos);
        CHECK(nemx_out.find("<hkparam name=\"variableIndex\">$@PropertyID[bAllowTwist]$</hkparam>")
              != std::string::npos);
        CHECK(nemx_out.find("<hkparam name=\"activateEventId\">$@EventID[attackStart]$</hkparam>")
              != std::string::npos);
        CHECK(nemx_out.find("<hkparam name=\"deactivateEventId\">-1</hkparam>") != std::string::npos);

        // NemxSerializer can also emit raw integers when EmitMacros == false
        nemx_ser.SetEmitMacros(false);
        nemx_ser.Serialize(pf_events);
        CHECK(nemx_ser.RawData().find("$@") == std::string::npos);
        CHECK(nemx_ser.RawData().find("<hkparam name=\"activateEventId\">0</hkparam>") != std::string::npos);

        // Duplicate name in StringData must fall back to raw integer while unique names still emit macros
        std::string dup_xml = kBehaviorWithEventsXml;
        dup_xml.replace(dup_xml.find("<hkparam name=\"eventNames\" numelements=\"2\">"),
                        std::string("<hkparam name=\"eventNames\" numelements=\"2\">\n"
                                    "\t\t\t\t<hkcstring>attackStart</hkcstring>\n"
                                    "\t\t\t\t<hkcstring>attackStop</hkcstring>")
                            .size(),
                        "<hkparam name=\"eventNames\" numelements=\"3\">\n"
                        "\t\t\t\t<hkcstring>dupEvent</hkcstring>\n"
                        "\t\t\t\t<hkcstring>dupEvent</hkcstring>\n"
                        "\t\t\t\t<hkcstring>uniqueEvent</hkcstring>");
        dup_xml.replace(dup_xml.find("<hkparam name=\"eventInfos\" numelements=\"2\">"),
                        std::string("<hkparam name=\"eventInfos\" numelements=\"2\">").size(),
                        "<hkparam name=\"eventInfos\" numelements=\"3\">\n"
                        "\t\t\t\t<hkobject>\n"
                        "\t\t\t\t\t<hkparam name=\"flags\">0</hkparam>\n"
                        "\t\t\t\t</hkobject>");
        dup_xml.replace(dup_xml.find("<hkparam name=\"deactivateEventId\">-1</hkparam>"),
                        std::string("<hkparam name=\"deactivateEventId\">-1</hkparam>").size(),
                        "<hkparam name=\"deactivateEventId\">2</hkparam>");

        auto pf_dup = LoadFromXml(dup_xml);
        nemx_ser.SetEmitMacros(true);
        nemx_ser.Serialize(pf_dup);
        std::string dup_nemx = nemx_ser.RawData();
        CHECK(dup_nemx.find("<hkparam name=\"activateEventId\">0</hkparam>") != std::string::npos);
        CHECK(dup_nemx.find("<hkparam name=\"deactivateEventId\">$@EventID[uniqueEvent]$</hkparam>")
              != std::string::npos);
    }

    void TestNemxDeserializerRoundTripAndErrors()
    {
        auto orig_pf = LoadFromXml(kBehaviorWithEventsXml);
        nemesis::XmlSerializer orig_xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        orig_xml_ser.Serialize(orig_pf);
        std::string orig_xml_text = orig_xml_ser.RawData();

        // Serialize to NEMX -> reload with NemxDeserializer -> serialize back to XML -> compare
        nemesis::NemxSerializer nemx_ser(nemesis::HavokVersion::HK_2010_2_0);
        nemx_ser.Serialize(orig_pf);
        std::string nemx_text = nemx_ser.RawData();

        auto reloaded_from_nemx = LoadFromNemx(nemx_text);
        nemesis::XmlSerializer rt_xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        rt_xml_ser.Serialize(reloaded_from_nemx);
        CHECK(rt_xml_ser.RawData() == orig_xml_text);

        nemesis::DeltaSerializer delta_check(nemesis::HavokVersion::HK_2010_2_0, "rt");
        delta_check.Serialize(orig_pf, reloaded_from_nemx);
        CHECK(delta_check.GetPatches().empty());

        // NemxDeserializer must also support integer XML input
        auto loaded_from_int_xml = LoadFromNemx(kBehaviorWithEventsXml);
        rt_xml_ser.Serialize(loaded_from_int_xml);
        CHECK(rt_xml_ser.RawData() == orig_xml_text);

        // Strict XmlDeserializer must reject macro NEMX
        CHECK(ThrowsRuntimeError([&nemx_text]() { LoadFromXml(nemx_text); }));

        // Unknown macro must fail
        std::string unknown_var_nemx = nemx_text;
        unknown_var_nemx.replace(unknown_var_nemx.find("$@VariableID[iState]$"),
                                 std::string("$@VariableID[iState]$").size(),
                                 "$@VariableID[doesNotExist]$");
        CHECK(ThrowsRuntimeError([&unknown_var_nemx]() { LoadFromNemx(unknown_var_nemx); }));

        // Property macro on BINDING_TYPE_VARIABLE must fail
        std::string mismatch_prop_on_var = nemx_text;
        mismatch_prop_on_var.replace(mismatch_prop_on_var.find("$@VariableID[iState]$"),
                                     std::string("$@VariableID[iState]$").size(),
                                     "$@PropertyID[bAllowTwist]$");
        CHECK(ThrowsRuntimeError([&mismatch_prop_on_var]() { LoadFromNemx(mismatch_prop_on_var); }));

        // Variable macro on BINDING_TYPE_CHARACTER_PROPERTY must fail
        std::string mismatch_var_on_prop = nemx_text;
        mismatch_var_on_prop.replace(mismatch_var_on_prop.find("$@PropertyID[bAllowTwist]$"),
                                     std::string("$@PropertyID[bAllowTwist]$").size(),
                                     "$@VariableID[iState]$");
        CHECK(ThrowsRuntimeError([&mismatch_var_on_prop]() { LoadFromNemx(mismatch_var_on_prop); }));

        // Unrecognized macro kind must fail
        std::string bad_kind_nemx = nemx_text;
        bad_kind_nemx.replace(bad_kind_nemx.find("$@VariableID[iState]$"),
                              std::string("$@VariableID[iState]$").size(),
                              "$@UnknownID[iState]$");
        CHECK(ThrowsRuntimeError([&bad_kind_nemx]() { LoadFromNemx(bad_kind_nemx); }));

        // Unresolved macro without reachable hkbBehaviorGraphStringData must fail
        const std::string orphan_macro_nemx = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0091" class="hkbEventDrivenModifier" signature="0x7ed3f44e">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">OrphanEventMod</hkparam>
			<hkparam name="enable">true</hkparam>
			<hkparam name="modifier">null</hkparam>
			<hkparam name="activateEventId">$@EventID[attackStart]$</hkparam>
			<hkparam name="deactivateEventId">-1</hkparam>
			<hkparam name="activeByDefault">false</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">Orphan</hkparam>
					<hkparam name="className">hkbEventDrivenModifier</hkparam>
					<hkparam name="variant">#0091</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";
        CHECK(ThrowsRuntimeError([&orphan_macro_nemx]() { LoadFromNemx(orphan_macro_nemx); }));

        // hkPackfile::LoadFile must load both .xml (integer) and .nemx (macro)
        const std::filesystem::path temp_dir
            = std::filesystem::temp_directory_path() / "nemesis_havok_nemx_loadfile_test";
        std::filesystem::create_directories(temp_dir);
        nemesis::OnScopeEnds cleanup([&temp_dir]() { std::filesystem::remove_all(temp_dir); });

        const std::filesystem::path xml_path  = temp_dir / "test.xml";
        const std::filesystem::path nemx_path = temp_dir / "test.nemx";

        {
            std::ofstream out(xml_path, std::ios::binary);
            out << orig_xml_text;
        }
        {
            std::ofstream out(nemx_path, std::ios::binary);
            out << nemx_text;
        }

        auto pf_from_xml_file  = nemesis::hkPackfile::LoadFile(xml_path);
        auto pf_from_nemx_file = nemesis::hkPackfile::LoadFile(nemx_path);

        nemesis::DeltaSerializer file_delta(nemesis::HavokVersion::HK_2010_2_0, "lf");
        file_delta.Serialize(pf_from_xml_file, pf_from_nemx_file);
        CHECK(file_delta.GetPatches().empty());
    }

    void TestDeltaSerializerShiftedIndices()
    {
        auto orig = LoadFromXml(kBaseBehaviorXml);

        std::string shifted_xml = kBaseBehaviorXml;
        shifted_xml.replace(
            shifted_xml.find("<hkparam name=\"variableNames\" numelements=\"1\">\n"
                             "\t\t\t\t<hkcstring>iState</hkcstring>"),
            std::string("<hkparam name=\"variableNames\" numelements=\"1\">\n"
                        "\t\t\t\t<hkcstring>iState</hkcstring>")
                .size(),
            "<hkparam name=\"variableNames\" numelements=\"2\">\n"
            "\t\t\t\t<hkcstring>iInsertedFirst</hkcstring>\n"
            "\t\t\t\t<hkcstring>iState</hkcstring>");
        shifted_xml.replace(
            shifted_xml.find("<hkparam name=\"characterPropertyNames\" numelements=\"1\">\n"
                             "\t\t\t\t<hkcstring>bAllowTwist</hkcstring>"),
            std::string("<hkparam name=\"characterPropertyNames\" numelements=\"1\">\n"
                        "\t\t\t\t<hkcstring>bAllowTwist</hkcstring>")
                .size(),
            "<hkparam name=\"characterPropertyNames\" numelements=\"2\">\n"
            "\t\t\t\t<hkcstring>bInsertedFirst</hkcstring>\n"
            "\t\t\t\t<hkcstring>bAllowTwist</hkcstring>");
        shifted_xml.replace(
            shifted_xml.find("<hkparam name=\"wordVariableValues\" numelements=\"1\">\n"
                             "\t\t\t\t<hkobject>\n"
                             "\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n"
                             "\t\t\t\t</hkobject>"),
            std::string("<hkparam name=\"wordVariableValues\" numelements=\"1\">\n"
                        "\t\t\t\t<hkobject>\n"
                        "\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n"
                        "\t\t\t\t</hkobject>")
                .size(),
            "<hkparam name=\"wordVariableValues\" numelements=\"2\">\n"
            "\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n"
            "\t\t\t\t</hkobject>\n"
            "\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n"
            "\t\t\t\t</hkobject>");
        shifted_xml.replace(
            shifted_xml.find("<hkparam name=\"variableInfos\" numelements=\"1\">"),
            std::string("<hkparam name=\"variableInfos\" numelements=\"1\">").size(),
            "<hkparam name=\"variableInfos\" numelements=\"2\">\n"
            "\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t<hkparam name=\"role\">\n"
            "\t\t\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t\t\t<hkparam name=\"role\">ROLE_DEFAULT</hkparam>\n"
            "\t\t\t\t\t\t\t<hkparam name=\"flags\">0</hkparam>\n"
            "\t\t\t\t\t\t</hkobject>\n"
            "\t\t\t\t\t</hkparam>\n"
            "\t\t\t\t\t<hkparam name=\"type\">VARIABLE_TYPE_INT32</hkparam>\n"
            "\t\t\t\t</hkobject>");
        shifted_xml.replace(
            shifted_xml.find("<hkparam name=\"characterPropertyInfos\" numelements=\"1\">"),
            std::string("<hkparam name=\"characterPropertyInfos\" numelements=\"1\">").size(),
            "<hkparam name=\"characterPropertyInfos\" numelements=\"2\">\n"
            "\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t<hkparam name=\"role\">\n"
            "\t\t\t\t\t\t<hkobject>\n"
            "\t\t\t\t\t\t\t<hkparam name=\"role\">ROLE_DEFAULT</hkparam>\n"
            "\t\t\t\t\t\t\t<hkparam name=\"flags\">0</hkparam>\n"
            "\t\t\t\t\t\t</hkobject>\n"
            "\t\t\t\t\t</hkparam>\n"
            "\t\t\t\t\t<hkparam name=\"type\">VARIABLE_TYPE_BOOL</hkparam>\n"
            "\t\t\t\t</hkobject>");

        // Shift #0088's variableIndex entries from 0 -> 1 so they still point to iState & bAllowTwist
        size_t pos_var = shifted_xml.find("<hkparam name=\"variableIndex\">0</hkparam>");
        shifted_xml.replace(pos_var,
                            std::string("<hkparam name=\"variableIndex\">0</hkparam>").size(),
                            "<hkparam name=\"variableIndex\">1</hkparam>");
        size_t pos_prop = shifted_xml.find("<hkparam name=\"variableIndex\">0</hkparam>", pos_var + 1);
        shifted_xml.replace(pos_prop,
                            std::string("<hkparam name=\"variableIndex\">0</hkparam>").size(),
                            "<hkparam name=\"variableIndex\">1</hkparam>");

        auto shifted_mod = LoadFromXml(shifted_xml);
        nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "shiftmod");
        delta.Serialize(orig, shifted_mod);

        bool saw_binding_patch = false;

        for (const auto& p : delta.GetPatches())
        {
            if (p.NodeId == "#0088") saw_binding_patch = true;
        }

        CHECK(!saw_binding_patch);
    }

    void TestBehaviorGraphCycleValidation()
    {
        const std::string cyclic_nemx = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0085" class="hkbBehaviorGraphStringData" signature="0xc713064e">
			<hkparam name="eventNames" numelements="0">
			</hkparam>
			<hkparam name="attributeNames" numelements="0">
			</hkparam>
			<hkparam name="variableNames" numelements="1">
				<hkcstring>iState</hkcstring>
			</hkparam>
			<hkparam name="characterPropertyNames" numelements="1">
				<hkcstring>bAllowTwist</hkcstring>
			</hkparam>
		</hkobject>

		<hkobject name="#0086" class="hkbVariableValueSet" signature="0x27812d8d">
			<hkparam name="wordVariableValues" numelements="1">
				<hkobject>
					<hkparam name="value">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="quadVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variantVariableValues" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0087" class="hkbBehaviorGraphData" signature="0x95aca5d">
			<hkparam name="attributeDefaults" numelements="0">
			</hkparam>
			<hkparam name="variableInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="characterPropertyInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_BOOL</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="eventInfos" numelements="0">
			</hkparam>
			<hkparam name="wordMinVariableValues" numelements="0">
			</hkparam>
			<hkparam name="wordMaxVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variableInitialValues">#0086</hkparam>
			<hkparam name="stringData">#0085</hkparam>
		</hkobject>

		<hkobject name="#0088" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="2">
				<hkobject>
					<hkparam name="memberPath">selectedGeneratorIndex</hkparam>
					<hkparam name="variableIndex">$@VariableID[iState]$</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_VARIABLE</hkparam>
				</hkobject>
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">$@PropertyID[bAllowTwist]$</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">1</hkparam>
		</hkobject>

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0088</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">CyclicMacroSelector</hkparam>
			<hkparam name="generators" numelements="1">
				#0089
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0090" class="hkbBehaviorGraph" signature="0xb1218f86">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">CyclicMacroBehavior.hkb</hkparam>
			<hkparam name="variableMode">VARIABLE_MODE_DISCARD_WHEN_INACTIVE</hkparam>
			<hkparam name="rootGenerator">#0089</hkparam>
			<hkparam name="data">#0087</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">hkbBehaviorGraph</hkparam>
					<hkparam name="className">hkbBehaviorGraph</hkparam>
					<hkparam name="variant">#0090</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

        auto pf = LoadFromNemx(cyclic_nemx);
        nemesis::XmlSerializer xml_ser(nemesis::HavokVersion::HK_2010_2_0);
        xml_ser.Serialize(pf);
        std::string out = xml_ser.RawData();
        CHECK(out.find("CyclicMacroSelector") != std::string::npos);
        CHECK(out.find("<hkparam name=\"variableIndex\">0</hkparam>") != std::string::npos);
    }

    void TestOmittedRootVariableIndexWithEmptyTable()
    {
        const std::string empty_props_xml = R"(<?xml version="1.0" encoding="ascii"?>
<hkpackfile classversion="8" contentsversion="hk_2010.2.0-r1" toplevelobject="#0084">

	<hksection name="__data__">

		<hkobject name="#0085" class="hkbBehaviorGraphStringData" signature="0xc713064e">
			<hkparam name="eventNames" numelements="0">
			</hkparam>
			<hkparam name="attributeNames" numelements="0">
			</hkparam>
			<hkparam name="variableNames" numelements="1">
				<hkcstring>iState</hkcstring>
			</hkparam>
			<hkparam name="characterPropertyNames" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0086" class="hkbVariableValueSet" signature="0x27812d8d">
			<hkparam name="wordVariableValues" numelements="1">
				<hkobject>
					<hkparam name="value">0</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="quadVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variantVariableValues" numelements="0">
			</hkparam>
		</hkobject>

		<hkobject name="#0087" class="hkbBehaviorGraphData" signature="0x95aca5d">
			<hkparam name="attributeDefaults" numelements="0">
			</hkparam>
			<hkparam name="variableInfos" numelements="1">
				<hkobject>
					<hkparam name="role">
						<hkobject>
							<hkparam name="role">ROLE_DEFAULT</hkparam>
							<hkparam name="flags">0</hkparam>
						</hkobject>
					</hkparam>
					<hkparam name="type">VARIABLE_TYPE_INT32</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="characterPropertyInfos" numelements="0">
			</hkparam>
			<hkparam name="eventInfos" numelements="0">
			</hkparam>
			<hkparam name="wordMinVariableValues" numelements="0">
			</hkparam>
			<hkparam name="wordMaxVariableValues" numelements="0">
			</hkparam>
			<hkparam name="variableInitialValues">#0086</hkparam>
			<hkparam name="stringData">#0085</hkparam>
		</hkobject>

		<hkobject name="#0088" class="hkbVariableBindingSet" signature="0x338ad4ff">
			<hkparam name="bindings" numelements="1">
				<hkobject>
					<hkparam name="memberPath">enable</hkparam>
					<hkparam name="variableIndex">-1</hkparam>
					<hkparam name="bitIndex">-1</hkparam>
					<hkparam name="bindingType">BINDING_TYPE_CHARACTER_PROPERTY</hkparam>
				</hkobject>
			</hkparam>
			<hkparam name="indexOfBindingToEnable">0</hkparam>
		</hkobject>

		<hkobject name="#0089" class="hkbManualSelectorGenerator" signature="0xd932fab8">
			<hkparam name="variableBindingSet">#0088</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">EmptyPropsSelector</hkparam>
			<hkparam name="generators" numelements="0">
			</hkparam>
			<hkparam name="selectedGeneratorIndex">0</hkparam>
			<hkparam name="currentGeneratorIndex">0</hkparam>
		</hkobject>

		<hkobject name="#0090" class="hkbBehaviorGraph" signature="0xb1218f86">
			<hkparam name="variableBindingSet">null</hkparam>
			<hkparam name="userData">0</hkparam>
			<hkparam name="name">EmptyPropsBehavior.hkb</hkparam>
			<hkparam name="variableMode">VARIABLE_MODE_DISCARD_WHEN_INACTIVE</hkparam>
			<hkparam name="rootGenerator">#0089</hkparam>
			<hkparam name="data">#0087</hkparam>
		</hkobject>

		<hkobject name="#0084" class="hkRootLevelContainer" signature="0x2772c11e">
			<hkparam name="namedVariants" numelements="1">
				<hkobject>
					<hkparam name="name">hkbBehaviorGraph</hkparam>
					<hkparam name="className">hkbBehaviorGraph</hkparam>
					<hkparam name="variant">#0090</hkparam>
				</hkobject>
			</hkparam>
		</hkobject>

	</hksection>

</hkpackfile>
)";

        // Omitted rootVariableIndex defaults to -1 and must not fail when characterPropertyNames is empty
        auto pf_xml  = LoadFromXml(empty_props_xml);
        auto pf_nemx = LoadFromNemx(empty_props_xml);
        nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "ep");
        delta.Serialize(pf_xml, pf_nemx);
        CHECK(delta.GetPatches().empty());

        // Explicit out-of-bounds integer variableIndex=0 on empty characterPropertyNames must still fail
        std::string oob_xml = empty_props_xml;
        oob_xml.replace(oob_xml.find("<hkparam name=\"variableIndex\">-1</hkparam>"),
                        std::string("<hkparam name=\"variableIndex\">-1</hkparam>").size(),
                        "<hkparam name=\"variableIndex\">0</hkparam>");
        CHECK(ThrowsRuntimeError([&oob_xml]() { LoadFromXml(oob_xml); }));
        CHECK(ThrowsRuntimeError([&oob_xml]() { LoadFromNemx(oob_xml); }));
    }

    void TestHavokVersionHeaders()
    {
        // All non-LEGACY HavokVersion enum values must round-trip through GetStringVersion / GetEnumVersion
        const nemesis::HavokVersion all_versions[] = {
            nemesis::HavokVersion::HK_660,
            nemesis::HavokVersion::HK_700,
            nemesis::HavokVersion::HK_710,
            nemesis::HavokVersion::HK_2010_1_0,
            nemesis::HavokVersion::HK_2010_2_0,
            nemesis::HavokVersion::HK_2011_1_0,
            nemesis::HavokVersion::HK_2011_2_0,
            nemesis::HavokVersion::HK_2011_3_0,
            nemesis::HavokVersion::HK_2011_3_1,
            nemesis::HavokVersion::HK_2012_1_0,
            nemesis::HavokVersion::HK_2012_2_0,
            nemesis::HavokVersion::HK_2012_2_1,
            nemesis::HavokVersion::HK_2013_1_0,
            nemesis::HavokVersion::HK_2013_1_1,
            nemesis::HavokVersion::HK_2013_2_0,
            nemesis::HavokVersion::HK_2013_2_5,
            nemesis::HavokVersion::HK_2013_3_0,
            nemesis::HavokVersion::HK_2014_1_0,
        };

        for (nemesis::HavokVersion ver : all_versions)
        {
            std::string ver_str = nemesis::GetStringVersion(ver);
            CHECK(nemesis::GetEnumVersion(ver_str) == ver);
            CHECK(nemesis::GetFileVersion(ver) >= 7);
        }

        CHECK(nemesis::GetFileVersion(nemesis::HavokVersion::HK_660) == 7);
        CHECK(nemesis::GetFileVersion(nemesis::HavokVersion::HK_2010_2_0) == 8);
        CHECK(nemesis::GetFileVersion(nemesis::HavokVersion::HK_2012_2_0) == 9);
        CHECK(nemesis::GetFileVersion(nemesis::HavokVersion::HK_2014_1_0) == 11);

        // Verify hkPackfileHeader getters are not shifted
        nemesis::hkPackfileHeader hdr(nemesis::PlatformType::AMD64, nemesis::HavokVersion::HK_2014_1_0);
        CHECK(hdr.GetFileVersion() == 11);
        CHECK(hdr.GetContentsSectionIndex() == 2);
        CHECK(hdr.GetContentsSectionOffset() == 0);
        CHECK(hdr.GetContentsClassNameSectionIndex() == 0);
        CHECK(hdr.GetContentsClassNameSectionOffset() == 0x4B);
        CHECK(hdr.GetPredicateArraySizePlusPadding() == 16);

        // XML + binary round-trip on non-HK_2010_2_0 versions (classversion 9 and 11)
        auto pf = LoadFromXml(kBaseBehaviorXml);

        for (nemesis::HavokVersion ver : {nemesis::HavokVersion::HK_2012_2_0, nemesis::HavokVersion::HK_2014_1_0})
        {
            nemesis::XmlSerializer xml_ser(ver);
            xml_ser.Serialize(pf);
            std::string xml_out = xml_ser.RawData();
            CHECK(xml_out.find("classversion=\"" + std::to_string(nemesis::GetFileVersion(ver)) + "\"")
                  != std::string::npos);
            CHECK(xml_out.find("contentsversion=\"" + nemesis::GetStringVersion(ver) + "\"")
                  != std::string::npos);

            auto pf_from_xml = LoadFromXml(xml_out);
            CHECK(pf_from_xml.GetHeader().GetFileVersion() == nemesis::GetFileVersion(ver));
            CHECK(pf_from_xml.GetHeader().GetContentsVersionString() == nemesis::GetStringVersion(ver));

            nemesis::PackfileSerializer bin_ser(nemesis::PlatformType::AMD64, ver);
            bin_ser.Serialize(pf_from_xml);
            std::string bin_data = bin_ser.RawData();

            Vec<unsigned char> bytes(bin_data.begin(), bin_data.end());
            nemesis::PackfileDeserializer bin_deser;
            bin_deser.LoadData(bytes);
            auto pf_from_bin = bin_deser.Deserialize();
            CHECK(pf_from_bin.GetHeader().GetFileVersion() == nemesis::GetFileVersion(ver));
            CHECK(pf_from_bin.GetHeader().GetContentsVersionString() == nemesis::GetStringVersion(ver));
        }
    }
    void TestDeltaSerializerObjectAlignedDiff()
    {
        auto make_behavior_xml = [](const std::string& var_names,
                                    const std::string& var_vals,
                                    const std::string& var_infos,
                                    int count)
        {
            std::string xml = kBaseBehaviorXml;
            auto replace_first = [&](const std::string& from, const std::string& to)
            {
                size_t p = xml.find(from);
                CHECK(p != NOT_FOUND);
                if (p != NOT_FOUND) xml.replace(p, from.size(), to);
            };

            replace_first("<hkparam name=\"variableNames\" numelements=\"1\">\n"
                          "\t\t\t\t<hkcstring>iState</hkcstring>\n"
                          "\t\t\t</hkparam>",
                          "<hkparam name=\"variableNames\" numelements=\"" + std::to_string(count) + "\">\n"
                              + var_names + "\t\t\t</hkparam>");

            replace_first("<hkparam name=\"wordVariableValues\" numelements=\"1\">\n"
                          "\t\t\t\t<hkobject>\n"
                          "\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n"
                          "\t\t\t\t</hkobject>\n"
                          "\t\t\t</hkparam>",
                          "<hkparam name=\"wordVariableValues\" numelements=\"" + std::to_string(count) + "\">\n"
                              + var_vals + "\t\t\t</hkparam>");

            replace_first("<hkparam name=\"variableInfos\" numelements=\"1\">\n"
                          "\t\t\t\t<hkobject>\n"
                          "\t\t\t\t\t<hkparam name=\"role\">\n"
                          "\t\t\t\t\t\t<hkobject>\n"
                          "\t\t\t\t\t\t\t<hkparam name=\"role\">ROLE_DEFAULT</hkparam>\n"
                          "\t\t\t\t\t\t\t<hkparam name=\"flags\">0</hkparam>\n"
                          "\t\t\t\t\t\t</hkobject>\n"
                          "\t\t\t\t\t</hkparam>\n"
                          "\t\t\t\t\t<hkparam name=\"type\">VARIABLE_TYPE_INT32</hkparam>\n"
                          "\t\t\t\t</hkobject>\n"
                          "\t\t\t</hkparam>",
                          "<hkparam name=\"variableInfos\" numelements=\"" + std::to_string(count) + "\">\n"
                              + var_infos + "\t\t\t</hkparam>");

            return xml;
        };

        auto make_var_info = [](const std::string& flags, const std::string& type)
        {
            return "\t\t\t\t<hkobject>\n"
                   "\t\t\t\t\t<hkparam name=\"role\">\n"
                   "\t\t\t\t\t\t<hkobject>\n"
                   "\t\t\t\t\t\t\t<hkparam name=\"role\">ROLE_DEFAULT</hkparam>\n"
                   "\t\t\t\t\t\t\t<hkparam name=\"flags\">"
                   + flags
                   + "</hkparam>\n"
                     "\t\t\t\t\t\t</hkobject>\n"
                     "\t\t\t\t\t</hkparam>\n"
                     "\t\t\t\t\t<hkparam name=\"type\">"
                   + type
                   + "</hkparam>\n"
                     "\t\t\t\t</hkobject>\n";
        };

        auto make_val = []() -> std::string
        {
            return "\t\t\t\t<hkobject>\n\t\t\t\t\t<hkparam name=\"value\">0</hkparam>\n\t\t\t\t</hkobject>\n";
        };

        // Helper: verify every MOD_CODE block in a patch has balanced <hkobject> / </hkobject> tags
        auto check_balanced_patch_hunks = [](const std::string& patch)
        {
            std::istringstream iss(patch);
            std::string line;
            bool in_section = false;
            int obj_depth   = 0;

            while (std::getline(iss, line))
            {
                if (line.find("<!-- MOD_CODE_OPEN ") != NOT_FOUND)
                {
                    in_section = true;
                    obj_depth  = 0;
                    continue;
                }

                if (line.find("<!-- MOD_CODE_ORIGINAL -->") != NOT_FOUND)
                {
                    CHECK(obj_depth == 0);
                    obj_depth = 0;
                    continue;
                }

                if (line.find("<!-- MOD_CODE_CLOSE -->") != NOT_FOUND)
                {
                    CHECK(obj_depth == 0);
                    in_section = false;
                    obj_depth  = 0;
                    continue;
                }

                if (!in_section) continue;

                size_t p = line.find_first_not_of(" \t");
                if (p == NOT_FOUND) continue;

                if (line.compare(p, 10, "<hkobject>") == 0 || line.compare(p, 10, "<hkobject ") == 0)
                {
                    if (line.find("</hkobject>") == NOT_FOUND) ++obj_depth;
                }
                else if (line.compare(p, 11, "</hkobject>") == 0)
                {
                    --obj_depth;
                    CHECK(obj_depth >= 0);
                }
            }
        };

        auto orig_xml = make_behavior_xml(
            "\t\t\t\t<hkcstring>v0</hkcstring>\n\t\t\t\t<hkcstring>v1</hkcstring>\n\t\t\t\t<hkcstring>v2</hkcstring>\n",
            make_val() + make_val() + make_val(),
            make_var_info("0", "VARIABLE_TYPE_INT32") + make_var_info("FLAG_OUTPUT", "VARIABLE_TYPE_BOOL")
                + make_var_info("FLAG_HIDDEN", "VARIABLE_TYPE_REAL"),
            3);

        auto orig_pf = LoadFromXml(orig_xml);

        // Case 1: Delete middle <hkobject> cleanly (must not straddle adjacent objects)
        {
            auto mod_xml = make_behavior_xml(
                "\t\t\t\t<hkcstring>v0</hkcstring>\n\t\t\t\t<hkcstring>v2</hkcstring>\n",
                make_val() + make_val(),
                make_var_info("0", "VARIABLE_TYPE_INT32") + make_var_info("FLAG_HIDDEN", "VARIABLE_TYPE_REAL"),
                2);
            auto mod_pf = LoadFromXml(mod_xml);
            nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "delmod");
            delta.Serialize(orig_pf, mod_pf);

            bool found_data_patch = false;
            for (const auto& p : delta.GetPatches())
            {
                if (p.NodeId != "#0087") continue;
                found_data_patch = true;
                check_balanced_patch_hunks(p.Content);
                CHECK(p.Content.find("//* delete this line *//") != NOT_FOUND);
            }
            CHECK(found_data_patch);
        }

        // Case 2: Modify object 0 + delete object 1 (exact tkuc #0079 pattern)
        {
            auto mod_xml = make_behavior_xml(
                "\t\t\t\t<hkcstring>v0</hkcstring>\n\t\t\t\t<hkcstring>v2</hkcstring>\n",
                make_val() + make_val(),
                make_var_info("FLAG_RAGDOLL", "VARIABLE_TYPE_INT32")
                    + make_var_info("FLAG_HIDDEN", "VARIABLE_TYPE_REAL"),
                2);
            auto mod_pf = LoadFromXml(mod_xml);
            nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "tkuc");
            delta.Serialize(orig_pf, mod_pf);

            bool found_data_patch = false;
            for (const auto& p : delta.GetPatches())
            {
                if (p.NodeId != "#0087") continue;
                found_data_patch = true;
                check_balanced_patch_hunks(p.Content);
            }
            CHECK(found_data_patch);
        }

        // Case 3: Modify object 1 + insert new object right after it (exact aaaaa #0079 pattern)
        {
            auto mod_xml = make_behavior_xml(
                "\t\t\t\t<hkcstring>v0</hkcstring>\n\t\t\t\t<hkcstring>v1</hkcstring>\n"
                "\t\t\t\t<hkcstring>v1b</hkcstring>\n\t\t\t\t<hkcstring>v2</hkcstring>\n",
                make_val() + make_val() + make_val() + make_val(),
                make_var_info("0", "VARIABLE_TYPE_INT32") + make_var_info("FLAG_OUTPUT", "VARIABLE_TYPE_INT32")
                    + make_var_info("0", "VARIABLE_TYPE_INT32")
                    + make_var_info("FLAG_HIDDEN", "VARIABLE_TYPE_REAL"),
                4);
            auto mod_pf = LoadFromXml(mod_xml);
            nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "aaaaa");
            delta.Serialize(orig_pf, mod_pf);

            bool found_data_patch = false;
            for (const auto& p : delta.GetPatches())
            {
                if (p.NodeId != "#0087") continue;
                found_data_patch = true;
                check_balanced_patch_hunks(p.Content);
            }
            CHECK(found_data_patch);
        }
    }

    void TestDeltaSerializerSaveToFile()
    {
        auto base_pf = LoadFromXml(kBaseBehaviorXml);
        auto mod_pf  = LoadFromXml(kModBehaviorXml);

        nemesis::DeltaSerializer delta(nemesis::HavokVersion::HK_2010_2_0, "modx");
        delta.Serialize(base_pf, mod_pf);
        CHECK(delta.GetPatches().size() >= 2);

        std::filesystem::path temp_dir = std::filesystem::temp_directory_path() / "nemesis_havok_bundled_test";
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);
        std::filesystem::path bundled_file = temp_dir / "behaviors" / "test_behavior.nemx";

        delta.SaveToFile(bundled_file);
        CHECK(std::filesystem::exists(bundled_file));

        std::ifstream ifs(bundled_file);
        CHECK(ifs.is_open());
        std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();

        for (const auto& patch : delta.GetPatches())
        {
            CHECK(content.find("name=\"" + patch.NodeId + "\"") != NOT_FOUND);
        }

        std::filesystem::remove_all(temp_dir, ec);
    }
}

int main()
{
    try
    {
        TestHistogramDiff();
        TestXmlAndBinaryRoundTrip();
        TestDeltaSerializerAndSymbolicIds();
        TestXmlSerializerCycleSafety();
        TestXmlVsNemxSerializer();
        TestNemxDeserializerRoundTripAndErrors();
        TestDeltaSerializerShiftedIndices();
        TestBehaviorGraphCycleValidation();
        TestOmittedRootVariableIndexWithEmptyTable();
        TestHavokVersionHeaders();
        TestDeltaSerializerObjectAlignedDiff();
        TestDeltaSerializerSaveToFile();
    }
    catch (const std::exception& ex)
    {
        std::cerr << "[FAIL] Unhandled exception: " << ex.what() << std::endl;
        return 1;
    }

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test assertion(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All Nemesis_Havok tests passed." << std::endl;
    return 0;
}
