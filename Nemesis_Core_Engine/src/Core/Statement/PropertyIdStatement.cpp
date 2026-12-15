#include "Core/Statement/PropertyIdStatement.h"

#include "Core/CompileState.h"

#include "Core/LineModifier/LineModifier.h"

std::string nemesis::PropertyIdStatement::GetTypeName() const
{
    return "PropertyID";
}

nemesis::PropertyIdStatement::PropertyIdStatement(const std::string& expression,
                                                  size_t linenum,
                                                  const std::filesystem::path& filepath,
                                                  const nemesis::SemanticManager& manager)
    : nemesis::BaseIdStatement(expression, linenum, filepath, manager)
{
}

std::string nemesis::PropertyIdStatement::GetValue(nemesis::CompileState& state) const
{
    std::string component = GetComponentValue(state);
    std::string out;

    if (state.TryGetPropertyID(component, out)) return "$@PropertyID[" + component + "]$";

    std::string err = "Invalid Value: Property id not found (Name: " + component
                      + ", Line: " + std::to_string(LineNum)
                      + ", File: " + nemesis::to_utf8_string(FilePath) + ") ";

    if (state.ShouldDeferMissingIdErrors())
    {
        state.AddDeferredIdError("Property", component, FilePath, err);
        return "$@PropertyID[" + component + "]$";
    }

    throw nemesis::StatementException(err);
}
