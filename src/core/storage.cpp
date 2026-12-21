#include "storage.h"
#include "group_policy.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {
std::vector<std::string> split(const std::string& line, char delimiter) {
    std::vector<std::string> values;
    std::stringstream stream(line);
    std::string value;
    while (std::getline(stream, value, delimiter)) values.push_back(value);
    if (!line.empty() && line.back() == delimiter) values.emplace_back();
    return values;
}

/* 文本记录按分隔符拆字段，因此正文里的特殊字符需要先编码。
 * 换行、制表符、百分号、分号和等号写成 % 加两位十六进制数，例如换行写为 %0A。
 * 普通 UTF-8 字节按原值保留；读取时由 unescape 将编码还原为原始文字。
 */
std::string escape(const std::string& value) {
    std::ostringstream output;
    const char* hex = "0123456789ABCDEF";
    for (unsigned char ch : value) {
        if (ch == '%' || ch == '\t' || ch == '\r' || ch == '\n' || ch == ';' || ch == '=') {
            output << '%' << hex[ch >> 4] << hex[ch & 15];
        } else {
            output << static_cast<char>(ch);
        }
    }
    return output.str();
}

int hexValue(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

/* 与 escape 配套，逐字节扫描文件中的字段内容。
 * 遇到 % 后面的两个十六进制字符时，将它们合成为一个原始字节，并跳过这两个字符。
 * 其他内容直接追加到结果中，最终得到业务层原本保存的 UTF-8 字符串。
 */
std::string unescape(const std::string& value) {
    std::string output;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const int high = hexValue(value[i + 1]);
            const int low = hexValue(value[i + 2]);
            if (high >= 0 && low >= 0) {
                output.push_back(static_cast<char>((high << 4) | low));
                i += 2;
                continue;
            }
        }
        output.push_back(value[i]);
    }
    return output;
}

std::string serviceMap(const std::map<ServiceType, std::string>& services) {
    std::ostringstream output;
    bool first = true;
    for (const auto& item : services) {
        if (!first) output << ';';
        first = false;
        output << ServiceDirectoryZjx::name(item.first) << '=' << escape(item.second);
    }
    return output.str();
}

std::map<ServiceType, std::string> parseServiceMap(const std::string& value) {
    std::map<ServiceType, std::string> services;
    for (const auto& item : split(value, ';')) {
        const auto pos = item.find('=');
        if (pos == std::string::npos) continue;
        ServiceType service;
        if (ServiceDirectoryZjx::parse(item.substr(0, pos), service)) {
            services[service] = unescape(item.substr(pos + 1));
        }
    }
    return services;
}

/* 保存单个数据文件的公共步骤，path 是目标文件，writer 负责输出具体字段。
 * 模板参数允许用户、好友、群等保存函数传入各自的写入逻辑，文件操作仍在这里统一处理。
 * 先写同目录按进程区分的 .tmp 文件，刷新并检查流状态，关闭后再用 MoveFileExW 替换目标。
 * 写入或替换失败时清理临时文件并抛出异常；这套流程保障范围是一个文件的更新。
 */
template <typename Writer>
void writeFile(const std::filesystem::path& path, Writer writer) {
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("Cannot write data file: " + path.string());
    // writer 通常是保存函数传入的 lambda，在这里把对应的记录写入临时文件流。
    writer(output);
    // 主动刷新流，并检查磁盘空间等问题是否导致写入失败。
    output.flush();
    if (!output) {
        output.close();
        std::filesystem::remove(temporary);
        throw std::runtime_error("Cannot flush data file: " + path.string());
    }
    output.close();
    if (!MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary);
        throw std::runtime_error("Cannot replace data file: " + path.string());
    }
}
}

StorageZjx::StorageZjx(std::filesystem::path root) : root_(std::move(root)) {}

// 创建各类数据目录；首次运行时，为每种服务建立 1001 到 1006 号群。
void StorageZjx::initialize() const {
    for (const char* folder : {"friends", "blacklist", "chat_sessions", "groups", "requests",
                               "online", "messages/private", "messages/groups", "deleted_messages",
                               "avatars", "following", "social_read"}) {
        std::filesystem::create_directories(root_ / folder);
    }
    if (!std::filesystem::exists(root_ / "users.txt")) {
        std::ofstream(root_ / "users.txt", std::ios::binary);
    }
    if (!std::filesystem::exists(root_ / "group_catalog.txt")) {
        std::vector<GroupInfoZjx> groups;
        for (const auto service : ServiceDirectoryZjx::availableServices()) {
            for (int number = 1001; number <= 1006; ++number) {
                GroupInfoZjx group;
                group.setId(std::to_string(number));
                group.setService(service);
                group.setName(ServiceDirectoryZjx::name(service) + " Group " + group.id());
                groups.push_back(group);
            }
        }
        saveGroupCatalog(groups);
    }
}

/* 从 users.txt 逐行恢复 UserZjx，字段间以制表符分隔。
 * 先根据字段数量区分已有格式，再还原主 ID、个人资料、时间戳和服务账号映射。
 * 新增的头像和群邀请偏好具有默认值，因此旧记录也能继续加载。
 * 某行字段或数值异常时跳过该行，其他有效用户仍可读入。
 */
std::vector<UserZjx> StorageZjx::loadUsers() const {
    std::vector<UserZjx> users;
    std::ifstream input(root_ / "users.txt", std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() != 7 && fields.size() != 8 && fields.size() != 9) continue;
        try {
            const bool hasAvatar = fields.size() >= 8;
            users.emplace_back(unescape(fields[0]), unescape(fields[1]), std::stoll(fields[2]),
                std::stoll(fields[3]), unescape(fields[4]), fields[5],
                hasAvatar ? unescape(fields[6]) : "default:1",
                fields.size() == 9 && fields[8] == "1", parseServiceMap(fields[hasAvatar ? 7 : 6]));
        } catch (...) {
            // 跳过损坏行，避免单条异常记录导致整个应用无法启动。
        }
    }
    return users;
}

// 把内存中的用户列表按统一字段顺序写回 users.txt。
void StorageZjx::saveUsers(const std::vector<UserZjx>& users) const {
    writeFile(root_ / "users.txt", [&](std::ostream& output) {
        for (const auto& user : users) {
            output << escape(user.id()) << '\t' << escape(user.nickname()) << '\t'
                   << user.birthTimestamp() << '\t' << user.registeredTimestamp() << '\t'
                   << escape(user.location()) << '\t' << user.passwordMd5() << '\t'
                   << escape(user.avatarPath()) << '\t'
                   << serviceMap(user.serviceIds()) << '\t'
                   << (user.requiresGroupInviteValidation() ? 1 : 0) << '\n';
        }
    });
}

std::string StorageZjx::storeAvatar(const std::string& userId,
                                 const std::filesystem::path& sourcePath) const {
    if (!std::filesystem::is_regular_file(sourcePath)) {
        throw std::runtime_error("Avatar file does not exist");
    }
    std::string extension = sourcePath.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" &&
        extension != ".bmp" && extension != ".gif") {
        throw std::runtime_error("Unsupported avatar format");
    }
    const auto destination = root_ / "avatars" / (userId + extension);
    std::error_code pathError;
    if (std::filesystem::equivalent(sourcePath, destination, pathError) && !pathError) {
        return destination.u8string();
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(root_ / "avatars", error)) {
        if (entry.is_regular_file() && entry.path().stem() == userId &&
            entry.path() != destination) {
            std::filesystem::remove(entry.path(), error);
        }
    }
    std::filesystem::copy_file(sourcePath, destination,
                               std::filesystem::copy_options::overwrite_existing);
    return destination.u8string();
}

void StorageZjx::deleteUserFiles(const std::string& userId) const {
    std::error_code error;
    for (const auto& folder : {"friends", "blacklist", "chat_sessions", "groups",
                               "requests", "deleted_messages", "following", "social_read"}) {
        std::filesystem::remove(userFile(userId, folder), error);
    }
    for (const auto& entry : std::filesystem::directory_iterator(root_ / "avatars", error)) {
        if (entry.is_regular_file() && entry.path().stem() == userId) {
            std::filesystem::remove(entry.path(), error);
        }
    }
    const auto onlineDirectory = root_ / "online" / userId;
    if (std::filesystem::exists(onlineDirectory, error)) {
        std::filesystem::remove_all(onlineDirectory, error);
    }
}

std::filesystem::path StorageZjx::userFile(const std::string& userId,
                                           const std::string& folder) const {
    return root_ / folder / (userId + ".txt");
}

std::vector<FriendInfoZjx> StorageZjx::loadFriends(const std::string& userId) const {
    std::vector<FriendInfoZjx> friends;
    std::ifstream input(userFile(userId, "friends"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        ServiceType service;
        if (fields.size() == 3 && ServiceDirectoryZjx::parse(fields[0], service)) {
            friends.emplace_back(service, unescape(fields[1]), unescape(fields[2]));
        }
    }
    return friends;
}

void StorageZjx::saveFriends(const std::string& userId,
                             const std::vector<FriendInfoZjx>& friends) const {
    writeFile(userFile(userId, "friends"), [&](std::ostream& output) {
        for (const auto& item : friends) {
            output << ServiceDirectoryZjx::name(item.service()) << '\t' << escape(item.friendUserId())
                   << '\t' << escape(item.remark()) << '\n';
        }
    });
}

std::vector<std::string> StorageZjx::loadBlacklist(const std::string& userId) const {
    std::vector<std::string> result;
    std::ifstream input(userFile(userId, "blacklist"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty()) result.push_back(unescape(line));
    }
    return result;
}

void StorageZjx::saveBlacklist(const std::string& userId,
                            const std::vector<std::string>& userIds) const {
    writeFile(userFile(userId, "blacklist"), [&](std::ostream& output) {
        for (const auto& id : userIds) output << escape(id) << '\n';
    });
}

std::vector<FriendRequestZjx> StorageZjx::loadFriendRequests(const std::string& userId) const {
    std::vector<FriendRequestZjx> requests;
    std::ifstream input(userFile(userId, "requests"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() != 4 && fields.size() != 7) continue;
        try {
            std::size_t offset = 0;
            VerificationType type = VerificationType::Friend;
            if (fields.size() == 7) {
                if (!VerificationTypeCatalogZjx::parse(fields[0], type)) continue;
                offset = 1;
            }
            ServiceType service;
            if (!ServiceDirectoryZjx::parse(fields[offset], service)) continue;
            FriendRequestZjx request(type, service, unescape(fields[offset + 1]),
                unescape(fields[offset + 2]), std::stoll(fields[offset + 3]),
                fields.size() == 7 ? unescape(fields[5]) : std::string{},
                fields.size() == 7 ? unescape(fields[6]) : std::string{});
            requests.push_back(std::move(request));
        } catch (...) {
            // 跳过损坏的好友申请记录。
        }
    }
    return requests;
}

void StorageZjx::saveFriendRequests(const std::string& userId,
                                 const std::vector<FriendRequestZjx>& requests) const {
    writeFile(userFile(userId, "requests"), [&](std::ostream& output) {
        for (const auto& request : requests) {
            output << VerificationTypeCatalogZjx::name(request.type()) << '\t'
                   << ServiceDirectoryZjx::name(request.service()) << '\t' << escape(request.fromUserId()) << '\t'
                   << escape(request.remark()) << '\t' << request.createdTimestamp() << '\t'
                   << escape(request.groupId()) << '\t' << escape(request.targetUserId()) << '\n';
        }
    });
}

/* 维护当前程序实例的在线标记，online 决定写入还是移除。
 * 每个用户有一个目录，每个进程以 PID.online 命名文件，内容保存 PID 和通知端口。
 * 因此同一用户的多个实例可以各自登记，退出时只清理当前进程对应的记录。
 * 目录清空后顺便回收空目录，其他实例的在线标记继续保留。
 */
void StorageZjx::setOnline(const std::string& userId, bool online, unsigned short port) const {
    const auto directory = root_ / "online" / userId;
    const auto marker = directory / (std::to_string(GetCurrentProcessId()) + ".online");
    std::error_code error;
    if (online) {
        std::filesystem::create_directories(directory);
        std::ofstream(marker, std::ios::binary) << GetCurrentProcessId() << '\t' << port;
    } else {
        std::filesystem::remove(marker, error);
        if (std::filesystem::exists(directory, error) &&
            std::filesystem::is_empty(directory, error)) {
            std::filesystem::remove(directory, error);
        }
    }
}

/* 根据用户主 ID 查找一个仍在运行的实例，返回该实例的 TCP 通知端口。
 * 遍历 .online 文件，先从文件名取得进程号，再打开进程句柄并查询运行状态。
 * 仍在运行时读取文件中的端口；过期或损坏的标记在遍历中清理。
 * 返回 0 表示当前查询尚无可用通知端口，调用方可继续保留已经写入的离线数据。
 */
unsigned short StorageZjx::onlinePort(const std::string& userId) const {
    const auto directory = root_ / "online" / userId;
    std::error_code error;
    if (!std::filesystem::exists(directory, error)) return 0;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".online") continue;
        try {
            const DWORD processId = static_cast<DWORD>(std::stoul(entry.path().stem().string()));
            HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, processId);
            const bool running = process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
            if (process) CloseHandle(process);
            if (!running) {
                std::filesystem::remove(entry.path(), error);
                continue;
            }
            std::ifstream input(entry.path(), std::ios::binary);
            std::string pidText;
            unsigned int port = 0;
            if (input >> pidText >> port && port <= 65535) return static_cast<unsigned short>(port);
        } catch (...) {
            std::filesystem::remove(entry.path(), error);
        }
    }
    return 0;
}

/* 为一对用户确定唯一的私聊记录文件，service 用于区分不同产品。
 * minmax 将两个主 ID 按固定顺序排列，所以 A 找 B 和 B 找 A 得到相同的文件名。
 * 例如双方为 10001、10002 时，文件名统一为 10001__10002.txt。
 * 个人清除和逐条删除另存个人状态，共享正文使用这里返回的同一路径。
 */
std::filesystem::path StorageZjx::privateChatFile(ServiceType service,
                                               const std::string& firstUserId,
                                               const std::string& secondUserId) const {
    const auto ordered = std::minmax(firstUserId, secondUserId);
    const auto directory = root_ / "messages" / "private" / ServiceDirectoryZjx::name(service);
    std::filesystem::create_directories(directory);
    return directory / (ordered.first + "__" + ordered.second + ".txt");
}

std::filesystem::path StorageZjx::groupChatFile(ServiceType service,
                                             const std::string& groupId) const {
    const auto directory = root_ / "messages" / "groups" / ServiceDirectoryZjx::name(service);
    std::filesystem::create_directories(directory);
    return directory / (groupId + ".txt");
}

namespace {
std::vector<ChatMessageZjx> loadMessages(const std::filesystem::path& path) {
    std::vector<ChatMessageZjx> messages;
    std::ifstream input(path, std::ios::binary);
    std::string line;
    std::size_t legacyIndex = 0;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() < 3) continue;
        try {
            ChatMessageZjx message;
            message.setTimestamp(std::stoll(fields[0]));
            message.setSenderUserId(unescape(fields[1]));
            message.setContent(unescape(fields[2]));
            if (fields.size() >= 4) message.setKind(unescape(fields[3]));
            if (fields.size() >= 5) message.setDelivered(fields[4] != "0");
            if (fields.size() >= 6) message.setId(unescape(fields[5]));
            if (message.id().empty()) {
                message.setId("legacy-" + std::to_string(message.timestamp()) + "-" +
                              std::to_string(legacyIndex));
            }
            messages.push_back(std::move(message));
            ++legacyIndex;
        } catch (...) {
            // 跳过损坏的消息记录。
        }
    }
    return messages;
}

void appendMessage(const std::filesystem::path& path, const ChatMessageZjx& message) {
    std::ofstream output(path, std::ios::binary | std::ios::app);
    if (!output) throw std::runtime_error("Cannot append message file: " + path.string());
    output << message.timestamp() << '\t' << escape(message.senderUserId()) << '\t'
           << escape(message.content()) << '\t' << escape(message.kind()) << '\t'
           << (message.delivered() ? "1" : "0") << '\t' << escape(message.id()) << '\n';
    output.flush();
    if (!output) throw std::runtime_error("Cannot flush message file: " + path.string());
}
}

std::vector<ChatMessageZjx> StorageZjx::loadPrivateMessages(ServiceType service,
                                                       const std::string& firstUserId,
                                                       const std::string& secondUserId) const {
    return loadMessages(privateChatFile(service, firstUserId, secondUserId));
}

void StorageZjx::appendPrivateMessage(ServiceType service, const std::string& firstUserId,
                                   const std::string& secondUserId,
                                   const ChatMessageZjx& message) const {
    appendMessage(privateChatFile(service, firstUserId, secondUserId), message);
}

void StorageZjx::clearPrivateMessages(ServiceType service, const std::string& firstUserId,
                                   const std::string& secondUserId) const {
    std::error_code error;
    std::filesystem::remove(privateChatFile(service, firstUserId, secondUserId), error);
}

std::vector<ChatSessionZjx> StorageZjx::loadChatSessions(const std::string& userId) const {
    std::vector<ChatSessionZjx> sessions;
    std::ifstream input(userFile(userId, "chat_sessions"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        ServiceType service;
        if (fields.size() < 6 || !ServiceDirectoryZjx::parse(fields[0], service)) continue;
        try {
            // 早期记录只有六列，最后一列直接保存隐藏状态。
            const bool hasClearTime = fields.size() >= 7;
            sessions.emplace_back(service, fields[1] == "group", unescape(fields[2]),
                std::stoll(fields[3]), std::stoll(fields[4]),
                hasClearTime ? std::stoll(fields[5]) : 0, fields[hasClearTime ? 6 : 5] == "1");
        } catch (...) {
            // 跳过损坏的会话记录。
        }
    }
    return sessions;
}

void StorageZjx::saveChatSessions(const std::string& userId,
                               const std::vector<ChatSessionZjx>& sessions) const {
    writeFile(userFile(userId, "chat_sessions"), [&](std::ostream& output) {
        for (const auto& session : sessions) {
            output << ServiceDirectoryZjx::name(session.service()) << '\t'
                   << (session.isGroup() ? "group" : "private") << '\t'
                   << escape(session.targetId()) << '\t' << session.lastActivity() << '\t'
                   << session.lastSeen() << '\t' << session.clearedBefore() << '\t'
                   << (session.isHidden() ? "1" : "0") << '\n';
        }
    });
}

std::vector<ChatMessageZjx> StorageZjx::loadGroupMessages(ServiceType service,
                                                     const std::string& groupId) const {
    return loadMessages(groupChatFile(service, groupId));
}

void StorageZjx::appendGroupMessage(ServiceType service, const std::string& groupId,
                                 const ChatMessageZjx& message) const {
    appendMessage(groupChatFile(service, groupId), message);
}

// 群切换服务或群号时，把原聊天文件迁移到新的存储位置。
void StorageZjx::moveGroupMessages(ServiceType sourceService, const std::string& sourceGroupId,
                                   ServiceType targetService,
                                   const std::string& targetGroupId) const {
    const auto source = groupChatFile(sourceService, sourceGroupId);
    const auto target = groupChatFile(targetService, targetGroupId);
    if (source == target) return;
    std::error_code error;
    if (!std::filesystem::exists(source, error)) return;
    std::filesystem::create_directories(target.parent_path());
    std::filesystem::rename(source, target, error);
    if (!error) return;
    error.clear();
    std::filesystem::copy_file(source, target,
                               std::filesystem::copy_options::overwrite_existing, error);
    if (error) throw std::runtime_error("Cannot migrate group chat history");
    std::filesystem::remove(source, error);
}

void StorageZjx::clearGroupMessages(ServiceType service, const std::string& groupId) const {
    std::error_code error;
    std::filesystem::remove(groupChatFile(service, groupId), error);
}

std::vector<std::string> StorageZjx::loadDeletedMessages(const std::string& userId) const {
    std::vector<std::string> result;
    std::ifstream input(userFile(userId, "deleted_messages"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty()) result.push_back(unescape(line));
    }
    return result;
}

void StorageZjx::saveDeletedMessages(const std::string& userId,
                                  const std::vector<std::string>& messageKeys) const {
    writeFile(userFile(userId, "deleted_messages"), [&](std::ostream& output) {
        for (const auto& key : messageKeys) output << escape(key) << '\n';
    });
}

bool StorageZjx::isOnline(const std::string& userId) const {
    const auto directory = root_ / "online" / userId;
    std::error_code error;
    if (!std::filesystem::exists(directory, error)) return false;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".online") continue;
        try {
            const DWORD processId = static_cast<DWORD>(std::stoul(entry.path().stem().string()));
            HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, processId);
            if (process) {
                const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
                CloseHandle(process);
                if (running) return true;
            }
            std::filesystem::remove(entry.path(), error);
        } catch (...) {
            std::filesystem::remove(entry.path(), error);
        }
    }
    return false;
}

std::vector<GroupInfoZjx> StorageZjx::loadGroupCatalog() const {
    std::vector<GroupInfoZjx> groups;
    std::ifstream input(root_ / "group_catalog.txt", std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        GroupInfoZjx group;
        ServiceType service;
        if (fields.size() >= 5 && ServiceDirectoryZjx::parse(fields[0], service)) {
            group.setService(service);
            group.setId(unescape(fields[1]));
            group.setName(unescape(fields[2]));
            // 第四列保留旧文件的策略名，实际采用的规则统一由服务类型决定。
            group.setOwnerUserId(unescape(fields[4]));
            if (fields.size() >= 6) {
                group.setParentGroupId(unescape(fields[5]));
            } else {
                const auto marker = group.id().find("-D");
                if (marker != std::string::npos) group.setParentGroupId(group.id().substr(0, marker));
            }
            if (fields.size() >= 7) group.setJoinMode(fields[6]);
            if (fields.size() >= 8) group.setInviteMode(fields[7]);
            if (fields.size() >= 9) group.setJoinQuestion(unescape(fields[8]));
            if (fields.size() >= 10) group.setJoinAnswer(unescape(fields[9]));
            if (group.inviteMode() == "question_verify" || group.inviteMode() == "question" ||
                group.inviteMode() == "question_and_verify") {
                group.setJoinMode(group.inviteMode());
                group.setInviteMode("free");
            }
            groups.push_back(std::move(group));
        }
    }
    return groups;
}

void StorageZjx::saveGroupCatalog(const std::vector<GroupInfoZjx>& groups) const {
    writeFile(root_ / "group_catalog.txt", [&](std::ostream& output) {
        for (const auto& group : groups) {
            output << ServiceDirectoryZjx::name(group.service()) << '\t' << escape(group.id()) << '\t'
                   << escape(group.name()) << '\t' << groupPolicy(group.service()).name() << '\t'
                   << escape(group.ownerUserId()) << '\t' << escape(group.parentGroupId()) << '\t'
                   << group.joinMode() << '\t' << group.inviteMode() << '\t'
                   << escape(group.joinQuestion()) << '\t' << escape(group.joinAnswer()) << '\n';
        }
    });
}

std::vector<GroupMembershipZjx> StorageZjx::loadMemberships(const std::string& userId) const {
    std::vector<GroupMembershipZjx> memberships;
    std::ifstream input(userFile(userId, "groups"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        ServiceType service;
        GroupRole role;
        if (fields.size() >= 3 && ServiceDirectoryZjx::parse(fields[0], service) &&
            GroupRoleCatalogZjx::parse(fields[2], role)) {
            std::int64_t joined = 0;
            if (fields.size() >= 4) {
                try {
                    joined = std::stoll(fields[3]);
                } catch (...) {
                    // 缺少有效入群时间时，沿用旧记录的默认值。
                }
            }
            memberships.emplace_back(service, unescape(fields[1]), role, joined);
        }
    }
    return memberships;
}

void StorageZjx::saveMemberships(
    const std::string& userId, const std::vector<GroupMembershipZjx>& memberships) const {
    writeFile(userFile(userId, "groups"), [&](std::ostream& output) {
        for (const auto& item : memberships) {
            output << ServiceDirectoryZjx::name(item.service()) << '\t' << escape(item.groupId()) << '\t'
                   << GroupRoleCatalogZjx::name(item.role()) << '\t' << item.joinedTimestamp() << '\n';
        }
    });
}

std::vector<SocialPostZjx> StorageZjx::loadSocialPosts() const {
    std::vector<SocialPostZjx> posts;
    std::ifstream input(root_ / "social_posts.txt", std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() != 8) continue;
        ServiceType service;
        PostVisibility visibility;
        if (!ServiceDirectoryZjx::parse(fields[1], service) ||
            !PostVisibilityPolicyZjx::parse(fields[6], visibility)) continue;
        try {
            posts.emplace_back(unescape(fields[0]), service, unescape(fields[2]),
                std::stoll(fields[3]), unescape(fields[4]), unescape(fields[5]),
                visibility, unescape(fields[7]));
        } catch (...) {
            // 跳过损坏的动态记录。
        }
    }
    return posts;
}

void StorageZjx::saveSocialPosts(const std::vector<SocialPostZjx>& posts) const {
    writeFile(root_ / "social_posts.txt", [&](std::ostream& output) {
        for (const auto& post : posts) {
            output << escape(post.id()) << '\t' << ServiceDirectoryZjx::name(post.service()) << '\t'
                   << escape(post.authorUserId()) << '\t' << post.timestamp() << '\t'
                   << escape(post.content()) << '\t' << escape(post.imagePath()) << '\t'
                   << PostVisibilityPolicyZjx::name(post.visibility()) << '\t'
                   << escape(post.originalPostId()) << '\n';
        }
    });
}

std::vector<std::pair<std::string, std::string>> StorageZjx::loadSocialLikes() const {
    std::vector<std::pair<std::string, std::string>> likes;
    std::ifstream input(root_ / "social_likes.txt", std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() == 2) likes.push_back({unescape(fields[0]), unescape(fields[1])});
    }
    return likes;
}

void StorageZjx::saveSocialLikes(
    const std::vector<std::pair<std::string, std::string>>& likes) const {
    writeFile(root_ / "social_likes.txt", [&](std::ostream& output) {
        for (const auto& like : likes) {
            output << escape(like.first) << '\t' << escape(like.second) << '\n';
        }
    });
}

std::vector<SocialCommentZjx> StorageZjx::loadSocialComments() const {
    std::vector<SocialCommentZjx> comments;
    std::ifstream input(root_ / "social_comments.txt", std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() != 5) continue;
        try {
            comments.emplace_back(unescape(fields[0]), unescape(fields[1]), unescape(fields[2]),
                                  std::stoll(fields[3]), unescape(fields[4]));
        } catch (...) {
            // 跳过损坏的评论记录。
        }
    }
    return comments;
}

void StorageZjx::saveSocialComments(const std::vector<SocialCommentZjx>& comments) const {
    writeFile(root_ / "social_comments.txt", [&](std::ostream& output) {
        for (const auto& comment : comments) {
            output << escape(comment.id()) << '\t' << escape(comment.postId()) << '\t'
                   << escape(comment.authorUserId()) << '\t' << comment.timestamp() << '\t'
                   << escape(comment.content()) << '\n';
        }
    });
}

std::vector<std::string> StorageZjx::loadFollowing(const std::string& userId) const {
    std::vector<std::string> result;
    std::ifstream input(userFile(userId, "following"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty()) result.push_back(unescape(line));
    }
    return result;
}

void StorageZjx::saveFollowing(const std::string& userId,
                            const std::vector<std::string>& followedUserIds) const {
    writeFile(userFile(userId, "following"), [&](std::ostream& output) {
        for (const auto& id : followedUserIds) output << escape(id) << '\n';
    });
}

std::map<std::string, std::int64_t> StorageZjx::loadSocialReadState(
    const std::string& userId) const {
    std::map<std::string, std::int64_t> result;
    std::ifstream input(userFile(userId, "social_read"), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        const auto fields = split(line, '\t');
        if (fields.size() != 2) continue;
        try {
            result[unescape(fields[0])] = std::stoll(fields[1]);
        } catch (...) {
            // 跳过损坏的动态已读记录。
        }
    }
    return result;
}

void StorageZjx::saveSocialReadState(
    const std::string& userId,
    const std::map<std::string, std::int64_t>& state) const {
    writeFile(userFile(userId, "social_read"), [&](std::ostream& output) {
        for (const auto& item : state) {
            output << escape(item.first) << '\t' << item.second << '\n';
        }
    });
}
