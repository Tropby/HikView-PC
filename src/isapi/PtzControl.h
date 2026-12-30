#pragma once

#include "core/Device.h"
#include "isapi/IsapiRequest.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>

// Finds out whether a camera can be turned or zoomed, and does it. Also calls up its presets, the
// positions stored in the camera, but never changes them.
//
// A camera keeps moving until it is told to stop. So this makes sure that it is, see release().
class PtzControl : public QObject
{
    Q_OBJECT

public:
    enum class Error { None, Unreachable, LoginRejected, NotAllowed, Refused };
    Q_ENUM(Error)

    struct Support
    {
        bool panTilt = false;
        bool zoom = false;
        bool any() const { return panTilt || zoom; }
    };
    struct Speed // each from -100 to 100; positive is right, up, closer and focus farther
    {
        int pan = 0;
        int tilt = 0;
        int zoom = 0;
        int focus = 0;
        bool moves() const { return pan || tilt || zoom; }
        bool operator==(const Speed &) const = default;
    };

    struct Preset
    {
        int id = 0;
        QString name = {}; // may be empty
        // Probably never set: the device reports every number as set, and this one still has the
        // name it came with.
        bool doubtful = false;
        bool operator==(const Preset &) const = default;
    };

    PtzControl(const Device &device, const Credentials &credentials, int channel,
               QObject *parent = nullptr);

    void probe();
    Support support() const { return m_support; }
    void move(const Speed &speed);
    // Asks for the presets, once it is known that the camera can move.
    void loadPresets();
    void callPreset(int id);
    bool isBusy() const { return m_reply || m_retry.isActive() || m_sent != m_wanted || m_preset; }
    // Stops the camera, if necessary, and deletes this object afterwards.
    void release();

signals:
    void probed(PtzControl::Error error); // support() is known now
    void failed(PtzControl::Error error); // the camera did not obey
    void presetsLoaded(const QList<PtzControl::Preset> &presets);
    void idle();                          // nothing is left to send

private:
    void get(const QString &path, void (PtzControl::*handler)(int status, const QByteArray &body));
    void readStream(int status, const QByteArray &body);
    void readChannels(int status, const QByteArray &body);
    void readCapabilities(int status, const QByteArray &body);
    void askCapabilities(bool proxy);
    void finishProbe();
    void sendNext();
    bool sendPreset();
    void sent(const Speed &speed, bool focus);
    QList<IsapiRequest::FocusPath> focusPaths() const;
    void askPresets(bool proxy);
    int presetChannel() const { return m_proxy == m_presetProxy ? m_ptzChannel : m_channel; }
    static void markDoubtful(QList<Preset> &presets);
    static Error errorOf(int status, const QByteArray &body);

    Device m_device;
    Credentials m_credentials;
    int m_channel;
    int m_ptzChannel;
    bool m_proxy = false;
    Support m_support;
    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    Speed m_wanted;
    Speed m_sent;
    QNetworkReply *m_presetList = nullptr; // on its own, so that it does not delay movements
    bool m_presetProxy = false;
    int m_preset = 0; // to be called
    int m_focusPath = 0; // which of focusPaths()
    int m_failures = 0;
    QTimer m_retry;
    bool m_released = false;
    bool m_loginWorks = false;
    bool m_unsure = false; // some question was left unanswered
};
