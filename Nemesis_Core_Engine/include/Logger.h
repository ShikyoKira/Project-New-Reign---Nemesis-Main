#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

struct Logger
{
    static std::mutex LoggerMutex;
    static std::filesystem::path LoggerPath;

    static void SetPath(const std::filesystem::path& path);
    static void Log(const std::string& msg, bool console_out = false);
    static void Log(const std::wstring& msg, bool console_out = false);
    static void LogKey(const std::string& key,
                       const std::string& fallback_msg,
                       const std::vector<std::string>& args = {},
                       bool console_out                     = true);
    static void EmitJson(const nlohmann::json& payload);
    static void ClearLog();
};
