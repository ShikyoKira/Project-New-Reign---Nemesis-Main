#pragma once

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace nemesis
{
    struct Exception : std::runtime_error
    {
        explicit Exception(const std::string& msg)
            : std::runtime_error(msg)
        {
        }

        Exception(std::string key, const std::string& msg, std::vector<std::string> args = {})
            : std::runtime_error(msg)
            , Key(std::move(key))
            , Args(std::move(args))
        {
        }

        bool HasKey() const noexcept
        {
            return !Key.empty();
        }

        const std::string& GetKey() const noexcept
        {
            return Key;
        }

        const std::vector<std::string>& GetArgs() const noexcept
        {
            return Args;
        }

    private:
        std::string Key;
        std::vector<std::string> Args;
    };
}
