#include <cassert>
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
#include "Serialize/PackfileDeserializer.h"
#include "Serialize/PackfileSerializer.h"
#include "Serialize/XmlDeserializer.h"
#include "Serialize/XmlSerializer.h"

#include "Utilities/HistogramDiff.h"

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
}

int main()
{
    try
    {
        TestHistogramDiff();
        TestXmlAndBinaryRoundTrip();
        TestDeltaSerializerAndSymbolicIds();
        TestXmlSerializerCycleSafety();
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
