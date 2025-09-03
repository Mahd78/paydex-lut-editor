#pragma once

#include <string>
#include <fstream>
#include <iostream>
#include <sstream>
#include <mutex>
#include <chrono>
#include <iomanip>

class Logger
{
public:
    enum class Level
    {
        INFO,
        WARNING,
        ERROR
    };

    static Logger& getInstance();
    
    void initialize(const std::string& logFilePath = "lut_editor.log");
    void log(Level level, const std::string& message);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);
    
    // Stream operators for easy logging
    template<typename T>
    Logger& operator<<(const T& value)
    {
        m_buffer << value;
        return *this;
    }
    
    // Special handling for std::endl
    Logger& operator<<(std::ostream& (*manip)(std::ostream&))
    {
        if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl))
        {
            info(m_buffer.str());
            m_buffer.str("");
            m_buffer.clear();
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
    std::ostringstream m_buffer;
    bool m_initialized = false;
};

// Convenience macros
#define LOG_INFO(msg) Logger::getInstance().info(msg)
#define LOG_WARNING(msg) Logger::getInstance().warning(msg)
#define LOG_ERROR(msg) Logger::getInstance().error(msg)

// Stream-style logging
#define LOG_STREAM Logger::getInstance()
