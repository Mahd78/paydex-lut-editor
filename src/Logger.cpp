#include "Logger.h"
#include <ctime>

Logger& Logger::getInstance()
{
    static Logger instance;
    return instance;
}

void Logger::initialize(const std::string& logFilePath)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    if (m_initialized)
    {
        return;
    }
    
    m_logFile.open(logFilePath, std::ios::out | std::ios::app);
    if (m_logFile.is_open())
    {
        m_initialized = true;
        // Write directly to avoid recursive mutex lock
        m_logFile << "[" << getCurrentTimestamp() << "] "
                  << "[INFO] "
                  << "Logger initialized - LUT Editor started" << std::endl;
        m_logFile.flush();
    }
}

Logger::~Logger()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_logFile.is_open())
    {
        m_logFile << "[" << getCurrentTimestamp() << "] "
                  << "[INFO] "
                  << "Logger shutting down - LUT Editor closed" << std::endl;
        m_logFile.flush();
        m_logFile.close();
    }
}

void Logger::log(Level level, const std::string& message)
{
    if (!m_initialized)
    {
        return;
    }
    
    std::lock_guard<std::mutex> lock(m_mutex);
    
    if (m_logFile.is_open())
    {
        m_logFile << "[" << getCurrentTimestamp() << "] "
                  << "[" << levelToString(level) << "] "
                  << message << std::endl;
        m_logFile.flush(); // Ensure immediate write to file
    }
}

void Logger::info(const std::string& message)
{
    log(Level::INFO, message);
}

void Logger::warning(const std::string& message)
{
    log(Level::WARNING, message);
}

void Logger::error(const std::string& message)
{
    log(Level::ERROR, message);
}

std::string Logger::getCurrentTimestamp()
{
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
    oss << "." << std::setfill('0') << std::setw(3) << ms.count();
    
    return oss.str();
}

std::string Logger::levelToString(Level level)
{
    switch (level)
    {
        case Level::INFO:    return "INFO";
        case Level::WARNING: return "WARN";
        case Level::ERROR:   return "ERROR";
        default:             return "UNKNOWN";
    }
}
