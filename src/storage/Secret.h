#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

// Encrypts text with Windows DPAPI. Only the same Windows user on the same computer can
// decrypt it, so a copied configuration file does not reveal any passwords.
namespace Secret {

std::optional<QString> encrypt(const QString &plain); // Base64
std::optional<QString> decrypt(const QString &encrypted);

// With a passphrase instead, readable on every computer: AES-256-GCM with a key from PBKDF2.
// Takes a moment on purpose, so that trying out passphrases is slow.
std::optional<QByteArray> seal(const QByteArray &plain, const QString &passphrase); // Base64
std::optional<QByteArray> unseal(const QByteArray &sealed, const QString &passphrase); // empty: wrong one

} // namespace Secret
