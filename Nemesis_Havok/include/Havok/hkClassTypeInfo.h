#pragma once

#include "Enums/HavokVersion.h"

namespace nemesis
{
    struct hkPackfile;

    struct hkClassTypeInfo
    {
        // Computes the starting root object ID matching Havok's hkXmlPackfileWriter:
        // 1 + number of transitive __types__ metadata objects referenced by the packfile.
        static unsigned int ComputeRootObjectId(const nemesis::hkPackfile& packfile,
                                                nemesis::HavokVersion version);
    };
}
