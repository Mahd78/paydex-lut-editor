#pragma once

#include <string>
#include <thread>
#include <atomic>

class UpdateChecker
{
public:
    UpdateChecker(const std::string& owner, const std::string& repo, const std::string& currentVersion);
    ~UpdateChecker();

    void checkForUpdates();
    bool isUpdateAvailable() const;
    std::string getLatestVersion() const;
    std::string getReleaseUrl() const;

private:
    void performCheck();

    std::string owner_;
    std::string repo_;
    std::string currentVersion_;

    std::atomic<bool> updateAvailable_;
    std::string latestVersion_;
    std::string releaseUrl_;

    std::thread workerThread_;
};