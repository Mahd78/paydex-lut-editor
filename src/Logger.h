#pragma once
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

class Logger
{
public:
    enum class Level { INFO, WARNING, ERROR };
    static Logger& getInstance();
    void initialize(const std::string& logFilePath = "lut_editor.log");
    void log(Level level, const std::string& message);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);

    template<typename T>
    Logger& operator<<(const T& value)
    {
        std::lock_guard<std::mutex> lock(m_streamMutex);
        m_buffer << value;
        return *this;
    }

    Logger& operator<<(std::ostream& (*manip)(std::ostream&))
    {
        if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl))
        {
            std::string msg;
            {
                std::lock_guard<std::mutex> lock(m_streamMutex);
                msg = m_buffer.str();
                m_buffer.str("");
                m_buffer.clear();
            }
            info(msg);
        }
        return *this;
    }

private:
    Logger() = default;
    ~Logger();
    std::string getCurrentTimestamp();
    std::string levelToString(Level level);

    std::ofstream m_logFile;
    std::mutex m_mutex;
    std::mutex m_streamMutex;
    std::ostringstream m_buffer;
    bool m_initialized = false;
};

#define LOG_INFO(msg) Logger::getInstance().info(msg)
#define LOG_WARNING(msg) Logger::getInstance().warning(msg)
#define LOG_ERROR(msg) Logger::getInstance().error(msg)
#define LOG_STREAM Logger::getInstance()
