#include "models/model_types.h"

#include <array>

namespace {
const std::array<std::pair<ServiceType, const char*>, 7> kServices{{
    {ServiceType::QQ, "QQ"},
    {ServiceType::WeChat, "WeChat"},
    {ServiceType::Weibo, "Weibo"},
    {ServiceType::WeShop, "WeShop"},
    {ServiceType::WeSing, "WeSing"},
    {ServiceType::WeWalk, "WeWalk"},
    {ServiceType::WeSmile, "WeSmile"},
}};
}

std::string ServiceDirectoryZjx::name(ServiceType service) {
    for (const auto& item : kServices) if (item.first == service) return item.second;
    return "QQ";
}

std::wstring ServiceDirectoryZjx::displayName(ServiceType service) {
    const auto serviceName = name(service);
    return std::wstring(serviceName.begin(), serviceName.end());
}

bool ServiceDirectoryZjx::parse(const std::string& value, ServiceType& service) {
    for (const auto& item : kServices) {
        if (value == item.second) {
            service = item.first;
            return true;
        }
    }
    return false;
}

std::vector<ServiceType> ServiceDirectoryZjx::availableServices() {
    std::vector<ServiceType> result;
    for (const auto& item : kServices) result.push_back(item.first);
    return result;
}
