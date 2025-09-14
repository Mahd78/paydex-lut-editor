#include "UpdateChecker.h"
#include "Logger.h"
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>


UpdateChecker::UpdateChecker(const std::string& owner, const std::string& repo, const std::string& currentVersion)
    : owner_(owner), repo_(repo), currentVersion_(currentVersion), updateAvailable_(false)
{
}

UpdateChecker::~UpdateChecker()
{
    if (workerThread_.joinable())
    {
        workerThread_.join();
    }
}

void UpdateChecker::checkForUpdates()
{
    workerThread_ = std::thread(&UpdateChecker::performCheck, this);
}

bool UpdateChecker::isUpdateAvailable() const
{
    return updateAvailable_;
}

std::string UpdateChecker::getLatestVersion() const
{
    return latestVersion_;
}

std::string UpdateChecker::getReleaseUrl() const
{
    return releaseUrl_;
}

void UpdateChecker::performCheck()
{
    try
    {
        cpr::Response r = cpr::Get(cpr::Url{"https://api.github.com/repos/" + owner_ + "/" + repo_ + "/releases/latest"});
        if (r.status_code == 200)
        {
            nlohmann::json release = nlohmann::json::parse(r.text);
            latestVersion_ = release["tag_name"];
            releaseUrl_ = release["html_url"];

            if (latestVersion_ != currentVersion_)
            {
                updateAvailable_ = true;
                LOG_INFO("New version available: " + latestVersion_);
            }
            else
            {
                LOG_INFO("Application is up to date.");
            }
        }
        else
        {
            LOG_ERROR("Failed to check for updates: " + std::to_string(r.status_code));
        }
    }
    catch (const std::exception& e)
    {
        LOG_ERROR(std::string("Exception while checking for updates: ") + e.what());
    }
}