#include "storage/Secret.h"

#include <QByteArray>

#include <windows.h>
// windows.h has to come first
#include <bcrypt.h>
#include <dpapi.h>

namespace {

DATA_BLOB blobOf(QByteArray &data)
{
    return {DWORD(data.size()), reinterpret_cast<BYTE *>(data.data())};
}

QByteArray take(DATA_BLOB &blob)
{
    const QByteArray data(reinterpret_cast<const char *>(blob.pbData), qsizetype(blob.cbData));
    SecureZeroMemory(blob.pbData, blob.cbData);
    LocalFree(blob.pbData);
    return data;
}

constexpr int saltSize = 16;
constexpr int nonceSize = 12;
constexpr int tagSize = 16;
constexpr ULONGLONG rounds = 600'000;

uchar *bytesOf(QByteArray &data) { return reinterpret_cast<uchar *>(data.data()); }

// The data is changed in place. False: not possible, or the tag does not match.
bool crypt(QByteArray &data, const QString &passphrase, QByteArray salt, QByteArray nonce,
           QByteArray &tag, bool encrypt)
{
    BCRYPT_ALG_HANDLE hash = nullptr;
    BCRYPT_ALG_HANDLE cipher = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    QByteArray phrase = passphrase.normalized(QString::NormalizationForm_C).toUtf8();
    uchar secret[32];
    auto mode = reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM));
    bool ok = BCryptOpenAlgorithmProvider(&hash, BCRYPT_SHA256_ALGORITHM, nullptr,
                                          BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0
        && BCryptDeriveKeyPBKDF2(hash, bytesOf(phrase), ULONG(phrase.size()), bytesOf(salt),
                                 ULONG(salt.size()), rounds, secret, sizeof(secret), 0) == 0
        && BCryptOpenAlgorithmProvider(&cipher, BCRYPT_AES_ALGORITHM, nullptr, 0) == 0
        && BCryptSetProperty(cipher, BCRYPT_CHAINING_MODE, mode, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) == 0
        && BCryptGenerateSymmetricKey(cipher, &key, nullptr, 0, secret, sizeof(secret), 0) == 0;
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = bytesOf(nonce);
        info.cbNonce = ULONG(nonce.size());
        info.pbTag = bytesOf(tag);
        info.cbTag = ULONG(tag.size());
        ULONG written = 0;
        const auto size = ULONG(data.size());
        ok = (encrypt ? BCryptEncrypt(key, bytesOf(data), size, &info, nullptr, 0, bytesOf(data), size,
                                      &written, 0)
                      : BCryptDecrypt(key, bytesOf(data), size, &info, nullptr, 0, bytesOf(data), size,
                                      &written, 0)) == 0
            && written == size;
    }
    SecureZeroMemory(secret, sizeof(secret));
    if (key)
        BCryptDestroyKey(key);
    if (cipher)
        BCryptCloseAlgorithmProvider(cipher, 0);
    if (hash)
        BCryptCloseAlgorithmProvider(hash, 0);
    return ok;
}

} // namespace

std::optional<QByteArray> Secret::seal(const QByteArray &plain, const QString &passphrase)
{
    QByteArray start(saltSize + nonceSize, Qt::Uninitialized);
    if (BCryptGenRandom(nullptr, bytesOf(start), ULONG(start.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return std::nullopt;
    QByteArray data = plain;
    QByteArray tag(tagSize, '\0');
    if (!crypt(data, passphrase, start.first(saltSize), start.last(nonceSize), tag, true))
        return std::nullopt;
    return (start + tag + data).toBase64();
}

std::optional<QByteArray> Secret::unseal(const QByteArray &sealed, const QString &passphrase)
{
    const QByteArray all = QByteArray::fromBase64(sealed);
    constexpr int before = saltSize + nonceSize + tagSize;
    if (all.size() <= before)
        return std::nullopt;
    QByteArray data = all.sliced(before);
    QByteArray tag = all.sliced(saltSize + nonceSize, tagSize);
    if (!crypt(data, passphrase, all.first(saltSize), all.sliced(saltSize, nonceSize), tag, false))
        return std::nullopt;
    return data;
}

std::optional<QString> Secret::encrypt(const QString &plain)
{
    QByteArray bytes = plain.toUtf8();
    DATA_BLOB in = blobOf(bytes);
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"HikView-PC", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out))
        return std::nullopt;
    return QString::fromLatin1(take(out).toBase64());
}

std::optional<QString> Secret::decrypt(const QString &encrypted)
{
    QByteArray bytes = QByteArray::fromBase64(encrypted.toLatin1());
    if (bytes.isEmpty())
        return std::nullopt;
    DATA_BLOB in = blobOf(bytes);
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                            &out))
        return std::nullopt;
    return QString::fromUtf8(take(out));
}
