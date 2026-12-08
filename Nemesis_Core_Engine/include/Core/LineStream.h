#pragma once

#include <filesystem>
#include <optional>

#include "Nemesis_Core_Engine/include/Utilities/Line.h"
#include "Nemesis_Core_Engine/include/Utilities/Types.h"
#include "Nemesis_Core_Engine/include/Utilities/StringMatchTrie.h"

namespace nemesis
{
    struct LineStream
    {
        enum TokenType
        {
            NONE,
            IF,
            ELSE_IF,
            ELSE,
            END_IF,
            MOD_OPEN,
            MOD_ORG,
            MOD_CLOSE,
            FOR_EACH,
            CLOSE,
            BREAK,
            GO_TO,
            GO_TO_END
        };

        struct Token
        {
            nemesis::Line Value;
            nemesis::LineStream::TokenType Type;

            Token(const std::string& value,
                  size_t linenum,
                  const std::filesystem::path& filepath,
                  nemesis::LineStream::TokenType type) noexcept;
            Token(const nemesis::Line& value, nemesis::LineStream::TokenType type) noexcept;
        };

    private:
        struct TokenParser
        {
        private:
            StringMatchTrie<Pair<std::string, nemesis::LineStream::TokenType>> StringMatcher;

        public:
            TokenParser();

            nemesis::LineStream::Token GenerateToken(const nemesis::Line& line);
        };

        VecNstr::const_iterator Start;
        VecNstr::const_iterator Iterator;
        VecNstr::const_iterator End;

        Vec<std::optional<nemesis::LineStream::Token>> Tokens;

        const nemesis::LineStream::Token* GenerateToken(VecNstr::const_iterator itr);

    public:
        LineStream(VecNstr::const_iterator start, VecNstr::const_iterator end) noexcept;

        nemesis::LineStream& operator++() noexcept;
        nemesis::LineStream& operator--() noexcept;
        nemesis::LineStream& operator+=(int offset) noexcept;
        nemesis::LineStream& operator-=(int offset) noexcept;
        const nemesis::Line& operator*() noexcept;

        const nemesis::LineStream::Token& GetToken();
        const nemesis::LineStream::Token* GetForwardToken(size_t step);
        const nemesis::LineStream::Token* GetBackwardToken(size_t step);
        int GetPosition() const noexcept;
        size_t GetSize() const noexcept;

        bool IsEoF() const noexcept;
    };
}
