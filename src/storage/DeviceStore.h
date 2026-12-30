#pragma once

#include "core/Device.h"

#include <QList>

#include <optional>

// The devices the user has added, kept in a JSON file.
class DeviceStore
{
public:
    struct Entry
    {
        Device device;
        QString user;
        std::optional<QString> password; // empty if the user chose not to save it
        QList<Channel> channels;         // as of the last login
    };

    enum class LoadResult {
        Ok,
        Damaged,            // file was unreadable and has been set aside as a backup
        PasswordsUnreadable // file comes from another Windows user or computer
    };

    explicit DeviceStore(const QString &path = defaultPath());

    static QString defaultPath();
    QString path() const { return m_path; }

    LoadResult load();
    const QList<Entry> &entries() const { return m_entries; }

    // They write the file at once and return false if that was not possible.
    bool save(const Entry &entry) { return replace(entry.device, entry); }
    // For a device that had another address or serial number before.
    bool replace(const Device &before, const Entry &entry);
    bool remove(const Device &device);

private:
    bool write();

    QString m_path;
    QList<Entry> m_entries;
};
