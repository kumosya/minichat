#include "models/model_types.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>

#include <iomanip>
#include <sstream>
#include <stdexcept>

/* 将密码字符串计算为 MD5 摘要，返回固定长度的十六进制文字。
 * 先取得 Windows 加密提供者，创建摘要句柄，把输入字节交给 CryptHashData。
 * CryptGetHashParam 取回 16 字节结果，每字节按两位十六进制输出，形成 32 位字符串。
 * 每次调用结束后释放摘要和提供者句柄；注册、登录及改密使用同一函数保证计算方式一致。
 */
std::string PasswordHashZjx::md5(const std::string& value) {
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        throw std::runtime_error("Cannot initialize Windows cryptography provider");
    }
    if (!CryptCreateHash(provider, CALG_MD5, 0, 0, &hash)) {
        CryptReleaseContext(provider, 0);
        throw std::runtime_error("Cannot create MD5 hash");
    }
    const auto* bytes = reinterpret_cast<const BYTE*>(value.data());
    if (!CryptHashData(hash, bytes, static_cast<DWORD>(value.size()), 0)) {
        CryptDestroyHash(hash);
        CryptReleaseContext(provider, 0);
        throw std::runtime_error("Cannot hash password");
    }
    BYTE digest[16]{};
    DWORD digestSize = sizeof(digest);
    if (!CryptGetHashParam(hash, HP_HASHVAL, digest, &digestSize, 0)) {
        CryptDestroyHash(hash);
        CryptReleaseContext(provider, 0);
        throw std::runtime_error("Cannot read MD5 hash");
    }
    CryptDestroyHash(hash);
    CryptReleaseContext(provider, 0);

    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (BYTE byte : digest) output << std::setw(2) << static_cast<int>(byte);
    return output.str();
}

bool PasswordHashZjx::matches(const std::string& value, const std::string& digest) {
    return md5(value) == digest;
}
