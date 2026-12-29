#include "storage/Secret.h"

#include <QByteArray>

#include <windows.h>
// windows.h has to come first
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

} // namespace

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
