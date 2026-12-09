#include <chrono>
#include <format>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "Logger.h"
#include "NemesisInfo.h"

#include "Utilities/Algorithm.h"
#include "Utilities/Exception.h"

std::mutex Logger::LoggerMutex;
std::filesystem::path Logger::LoggerPath = std::filesystem::current_path() / "log.txt";

void Logger::SetPath(const std::filesystem::path& path)
{
    std::filesystem::create_directories(path.parent_path());
    LoggerPath = path;
}

void Logger::Log(const std::string& msg, bool console_out)
{
    std::stringstream ss;
    ss << "[" << std::format("{:%Y-%m-%d %T}", std::chrono::system_clock::now()).substr(0, 23) << "] " << msg;

    std::scoped_lock<std::mutex> lock(LoggerMutex);

    if (console_out)
    {
        if (NemesisInfo::IsJsonOutput())
        {
            const bool is_err      = msg.rfind("[ERROR]", 0) == 0;
            nlohmann::json payload = {{"type", is_err ? "error" : "log"}, {"message", msg}};
            std::cout << payload.dump() << std::endl;
        }
        else
        {
            std::cout << msg << std::endl;
        }
    }

    std::ofstream writer(LoggerPath, std::ios::app);

    if (writer.is_open())
    {
        writer << ss.str() + "\n";
        return;
    }

    auto log_path_s = nemesis::to_utf8_string(LoggerPath);
    throw nemesis::Exception(
        "engine.error_open_log_file", "Failed to open log file (File: " + log_path_s + ")", {log_path_s});
}

void Logger::Log(const std::wstring& msg, bool console_out)
{
    Logger::Log(nemesis::transform_to(msg), console_out);
}

void Logger::LogKey(const std::string& key,
                    const std::string& fallback_msg,
                    const std::vector<std::string>& args,
                    bool console_out)
{
    std::stringstream ss;
    ss << "[" << std::format("{:%Y-%m-%d %T}", std::chrono::system_clock::now()).substr(0, 23) << "] "
       << fallback_msg;

    std::scoped_lock<std::mutex> lock(LoggerMutex);

    if (console_out)
    {
        if (NemesisInfo::IsJsonOutput())
        {
            const bool is_err      = fallback_msg.rfind("[ERROR]", 0) == 0;
            nlohmann::json payload = {
                {"type", is_err ? "error" : "log"}, {"key", key}, {"args", args}, {"message", fallback_msg}};
            std::cout << payload.dump() << std::endl;
        }
        else
        {
            std::cout << fallback_msg << std::endl;
        }
    }

    std::ofstream writer(LoggerPath, std::ios::app);

    if (writer.is_open())
    {
        writer << ss.str() + "\n";
        return;
    }

    auto log_path_s = nemesis::to_utf8_string(LoggerPath);
    throw nemesis::Exception(
        "engine.error_open_log_file", "Failed to open log file (File: " + log_path_s + ")", {log_path_s});
}

void Logger::EmitJson(const nlohmann::json& payload)
{
    std::scoped_lock<std::mutex> lock(LoggerMutex);
    std::cout << payload.dump() << std::endl;
}

void Logger::ClearLog()
{
    std::scoped_lock<std::mutex> lock(LoggerMutex);
    std::filesystem::remove(std::filesystem::weakly_canonical(LoggerPath));
    std::filesystem::remove(LoggerPath);
}
