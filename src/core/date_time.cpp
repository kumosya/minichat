#include "models/model_types.h"

#include <ctime>
#include <iomanip>
#include <sstream>

/* 将用户选择的年月日转换成本地时间戳，结果通过 timestamp 引用参数返回。
 * tm_year 从 1900 起计数，tm_mon 从 0 起计数，因此先换算到 std::tm 使用的范围。
 * mktime 会调整超出月份实际天数的日期，转换后再比较年月日可以完成实际日期校验。
 * 日期使用当天中午保存，界面展示时主要使用年月日部分；返回 true 表示转换有效。
 */
bool DateTimeZjx::dateToTimestamp(int year, int month, int day, std::int64_t& timestamp) {
    if (year < 1900 || month < 1 || month > 12 || day < 1 || day > 31) return false;
    std::tm value{};
    value.tm_year = year - 1900;
    value.tm_mon = month - 1;
    value.tm_mday = day;
    value.tm_hour = 12;
    value.tm_isdst = -1;
    const std::time_t converted = std::mktime(&value);
    if (converted == static_cast<std::time_t>(-1)) return false;
    if (value.tm_year != year - 1900 || value.tm_mon != month - 1 || value.tm_mday != day) {
        return false;
    }
    timestamp = static_cast<std::int64_t>(converted);
    return true;
}

/* 将秒级时间戳转换为当前系统的本地日期，返回宽字符串供 Windows 控件显示。
 * localtime_s 生成 std::tm，put_time 按 %Y-%m-%d 输出年月日。
 * 时间转换失败时返回占位符，调用方继续使用同一套显示接口。
 */
std::wstring DateTimeZjx::formatDate(std::int64_t timestamp) {
    const std::time_t value = static_cast<std::time_t>(timestamp);
    std::tm local{};
    if (localtime_s(&local, &value) != 0) return L"-";
    std::wostringstream output;
    output << std::put_time(&local, L"%Y-%m-%d");
    return output.str();
}

/* 将秒级时间戳显示为本地“年-月-日 时:分:秒”。
 * 与仅显示日期的接口共用转换方式，在注册资料和聊天记录中保留时间细节。
 * 返回 std::wstring，能够直接传给 Windows 的宽字符文字设置接口。
 */
std::wstring DateTimeZjx::formatDateTime(std::int64_t timestamp) {
    const std::time_t value = static_cast<std::time_t>(timestamp);
    std::tm local{};
    if (localtime_s(&local, &value) != 0) return L"-";
    std::wostringstream output;
    output << std::put_time(&local, L"%Y-%m-%d %H:%M:%S");
    return output.str();
}
