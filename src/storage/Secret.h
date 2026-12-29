#pragma once

#include <QString>

#include <optional>

// Encrypts text with Windows DPAPI. Only the same Windows user on the same computer can
// decrypt it, so a copied configuration file does not reveal any passwords.
namespace Secret {

std::optional<QString> encrypt(const QString &plain); // Base64
std::optional<QString> decrypt(const QString &encrypted);

} // namespace Secret
