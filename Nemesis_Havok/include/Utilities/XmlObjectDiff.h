#pragma once

#include <string>

#include "Utilities/Types.h"
#include "Utilities/HistogramDiff.h"

namespace nemesis
{
    struct XmlObjectDiff
    {
        static Vec<nemesis::DiffHunk<std::string>> ComputeHunks(const VecStr& orig_lines,
                                                                const VecStr& mod_lines);
    };
}
