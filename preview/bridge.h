// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-ins for what the head unit's host gives the page: network, files, the USB stick, the phone
// relay and the saved state. They talk to the page only through its root properties and signals,
// as the real host does.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;
class QQuickItem;
class QQuickWindow;

struct Options {
    QString root;           // the repository
    QString usbDir;         // the simulated stick
    QString stateFile;
    QString shotsDir;
    bool usbInserted = true;
    bool video = true;
};

class Bridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool usbInserted READ usbInserted NOTIFY usbInsertedChanged)
public:
    Bridge(const Options &options, QObject *parent = nullptr);
    void setWindow(QQuickWindow *window) { m_window = window; }
    bool usbInserted() const { return m_options.usbInserted; }

    Q_INVOKABLE void attach(QQuickItem *app);
    Q_INVOKABLE void setUsbInserted(bool inserted);
    Q_INVOKABLE QString shot(const QString &name);
    Q_INVOKABLE void log(const QString &line);

signals:
    void usbInsertedChanged();

private slots:
    void fetch(int id, const QString &url);
    void readFile(int id, const QString &path);
    void scanUsb();
    void startRelay(const QString &relayBase, const QString &pageUrl);
    void cancelRelay();
    void sendLogs();
    void cancelSendLogs();
    void save(const QString &json);
    void videoPlace(int x, int y, int w, int h, int picture);
    void appLog(const QString &line);

private:
    void reply(int id, int status, const QString &url, const QString &text, const QString &error = QString());
    void setRelay(const QString &state, const QString &extra = QString());
    void setLogSend(const QString &json);
    void relayReceived(QNetworkReply *reply);
    void relayWait();

    Options m_options;
    QPointer<QQuickItem> m_app;
    QQuickWindow *m_window = nullptr;
    QNetworkAccessManager *m_net;
    QPointer<QNetworkReply> m_relayReply;
    QPointer<QNetworkReply> m_logReply;
    QByteArray m_relayKey;
    QString m_relayName, m_relayBase, m_relayLink;
    int m_shots = 0;
    int m_relayRetries = 0;
};
