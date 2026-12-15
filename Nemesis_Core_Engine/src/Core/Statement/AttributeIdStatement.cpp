#include "Core/Statement/AttributeIdStatement.h"

#include "Core/CompileState.h"

#include "Core/LineModifier/LineModifier.h"

#include "Utilities/Algorithm.h"

std::string nemesis::AttributeIdStatement::GetTypeName() const
{
    return "AttributeID";
}

nemesis::AttributeIdStatement::AttributeIdStatement(const std::string& expression,
                                                    size_t linenum,
                                                    const std::filesystem::path& filepath,
                                                    const nemesis::SemanticManager& manager)
    : nemesis::BaseIdStatement(expression, linenum, filepath, manager)
{
}

std::string nemesis::AttributeIdStatement::GetValue(nemesis::CompileState& state) const
{
    std::string component = GetComponentValue(state);
    std::string out;

    if (state.TryGetAttributeID(component, out)) return "$@AttributeID[" + component + "]$";

    std::string err = "Invalid Value: Attribute id not found (Name: " + component
                      + ", Line: " + std::to_string(LineNum)
                      + ", File: " + nemesis::to_utf8_string(FilePath) + ") ";

    if (state.ShouldDeferMissingIdErrors())
    {
        state.AddDeferredIdError("Attribute", component, FilePath, err);
        return "$@AttributeID[" + component + "]$";
    }

    throw nemesis::StatementException(err);
}
