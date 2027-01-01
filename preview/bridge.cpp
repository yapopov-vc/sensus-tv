// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrl>
#include <cstdio>

#include <openssl/evp.h>

static const qint64 kMaxBytes = 20 * 1024 * 1024;
static const char *kUserAgent = "SensusTV-preview/0.1";
static const int kRelayRetries = 30;

Bridge::Bridge(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_net(new QNetworkAccessManager(this))
{
}

void Bridge::attach(QQuickItem *app)
{
    m_app = app;
    connect(app, SIGNAL(wantsFetch(int,QString)), this, SLOT(fetch(int,QString)));
    connect(app, SIGNAL(wantsFile(int,QString)), this, SLOT(readFile(int,QString)));
    connect(app, SIGNAL(wantsUsbScan()), this, SLOT(scanUsb()));
    connect(app, SIGNAL(wantsRelay(QString,QString)), this, SLOT(startRelay(QString,QString)));
    connect(app, SIGNAL(cancelRelay()), this, SLOT(cancelRelay()));
    connect(app, SIGNAL(wantsSendLogs()), this, SLOT(sendLogs()));
    connect(app, SIGNAL(cancelSendLogs()), this, SLOT(cancelSendLogs()));
    connect(app, SIGNAL(saved(QString)), this, SLOT(save(QString)));
    connect(app, SIGNAL(videoPlace(int,int,int,int,int)), this, SLOT(videoPlace(int,int,int,int,int)));
    connect(app, SIGNAL(logLine(QString)), this, SLOT(appLog(QString)));

    app->setProperty("carSource", QStringLiteral("предпросмотр: F6 / F7"));
    app->setProperty("unitInfo", QStringLiteral("ПК, Qt ") + QString::fromLatin1(qVersion()));
    if (m_options.video)
        app->setProperty("videoBackend", QUrl::fromLocalFile(m_options.root + "/preview/qml/PreviewVideo.qml").toString());

    // The order matters: the saved state first, then the catalog, which starts the page.
    QFile state(m_options.stateFile);
    if (state.open(QIODevice::ReadOnly))
        app->setProperty("stored", QString::fromUtf8(state.readAll()));
    QFile catalog(m_options.root + "/sources/sources.json");
    if (catalog.open(QIODevice::ReadOnly))
        app->setProperty("catalogText", QString::fromUtf8(catalog.readAll()));
    scanUsb();
    log(QStringLiteral("[view] attached; state %1").arg(m_options.stateFile));
}

void Bridge::log(const QString &line)
{
    std::fprintf(stdout, "%s %s\n", qPrintable(QDateTime::currentDateTime().toString("HH:mm:ss")), qPrintable(line));
    std::fflush(stdout);
}

void Bridge::appLog(const QString &line)
{
    log(line);
}

void Bridge::reply(int id, int status, const QString &url, const QString &text, const QString &error)
{
    if (!m_app)
        return;
    QJsonObject o{{"id", id}, {"status", status}, {"url", url}, {"text", text}, {"error", error}};
    m_app->setProperty("fetched", QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void Bridge::fetch(int id, const QString &url)
{
    QUrl u(url);
    if (u.isLocalFile()) {
        readFile(id, u.toLocalFile());
        return;
    }
    if (u.scheme() != "https" && u.scheme() != "http") {
        reply(id, 0, url, QString(), QStringLiteral("unsupported address"));
        return;
    }
    log(QStringLiteral("[net] GET %1 (permit %2://%3:%4/)").arg(url, u.scheme(), u.host()).arg(u.port(u.scheme() == "https" ? 443 : 80)));
    QNetworkRequest request(u);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    QNetworkReply *r = m_net->get(request);
    connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 received, qint64) {
        if (received > kMaxBytes)
            r->abort();
    });
    connect(r, &QNetworkReply::finished, this, [this, r, id, url]() {
        r->deleteLater();
        int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString error = r->error() == QNetworkReply::NoError ? QString() : r->errorString();
        log(QStringLiteral("[net] %1 %2").arg(status).arg(url));
        reply(id, status, r->url().toString(), QString::fromUtf8(r->readAll()), error);
    });
}

void Bridge::readFile(int id, const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        reply(id, 404, QUrl::fromLocalFile(path).toString(), QString(), f.errorString());
        return;
    }
    if (f.size() > kMaxBytes) {
        reply(id, 413, QUrl::fromLocalFile(path).toString(), QString(), QStringLiteral("larger than 20 MB"));
        return;
    }
    log(QStringLiteral("[usb] read %1").arg(path));
    reply(id, 200, QUrl::fromLocalFile(path).toString(), QString::fromUtf8(f.readAll()));
}

void Bridge::setUsbInserted(bool inserted)
{
    m_options.usbInserted = inserted;
    emit usbInsertedChanged();
    log(inserted ? "[usb] stick inserted" : "[usb] stick removed");
    scanUsb();
}

void Bridge::scanUsb()
{
    if (!m_app)
        return;
    QJsonArray files;
    bool present = m_options.usbInserted && QDir(m_options.usbDir).exists();
    if (present) {
        const QStringList patterns{"*.m3u", "*.m3u8", "*.xml", "sources.json"};
        for (const QString &folder : {QString(), QStringLiteral("SensusTV")}) {
            QDir dir(folder.isEmpty() ? m_options.usbDir : m_options.usbDir + "/" + folder);
            for (const QFileInfo &fi : dir.entryInfoList(patterns, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
                files.append(QJsonObject{{"path", fi.absoluteFilePath()}, {"name", fi.fileName()},
                                         {"folder", folder.isEmpty() ? QStringLiteral("USB:\\") : "USB:\\" + folder},
                                         {"size", double(fi.size())}});
            }
        }
    }
    QJsonObject o{{"present", present}, {"files", files}};
    m_app->setProperty("usb", QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

static QString base64url(const QByteArray &b)
{
    return QString::fromLatin1(b.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void Bridge::setRelay(const QString &state, const QString &extra)
{
    if (!m_app)
        return;
    QJsonObject o{{"state", state}, {"link", m_relayLink}, {"base", m_relayBase}};
    if (state == "received")
        o["payload"] = extra;
    else if (!extra.isEmpty())
        o["error"] = extra;
    m_app->setProperty("relay", QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void Bridge::startRelay(const QString &relayBase, const QString &pageUrl)
{
    cancelRelay();
    static const char alphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
    QString name;
    for (int i = 0; i < 20; i++)
        name += QChar(alphabet[QRandomGenerator::system()->bounded(int(sizeof(alphabet) - 1))]);
    QByteArray key(32, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(key.data()), key.size() / 4);
    m_relayName = "sensus-tv-" + name;
    m_relayKey = key;
    m_relayBase = relayBase;
    m_relayLink = pageUrl + "#" + m_relayName + "." + base64url(key);
    if (relayBase != QLatin1String("https://ppng.io"))
        m_relayLink += "." + base64url(relayBase.toUtf8());
    m_relayRetries = 0;
    setRelay("waiting");
    relayWait();
}

// Waits on the relay channel; the phone may come minutes later, and relays drop idle connections.
void Bridge::relayWait()
{
    QUrl u(m_relayBase + "/" + m_relayName);
    log(QStringLiteral("[relay] waiting at %1 (permit %2://%3:443/)").arg(u.toString(), u.scheme(), u.host()));
    QNetworkRequest request(u);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    m_relayReply = m_net->get(request);
    QNetworkReply *r = m_relayReply;
    connect(r, &QNetworkReply::finished, this, [this, r]() { relayReceived(r); });
}

void Bridge::cancelRelay()
{
    m_relayName.clear();
    if (m_relayReply) {
        QNetworkReply *r = m_relayReply;
        m_relayReply = nullptr;
        r->abort();
        r->deleteLater();
        log("[relay] cancelled");
    }
}

// The phone sends 12 bytes of IV, then the AES-256-GCM ciphertext with its 16-byte tag.
static bool decrypt(const QByteArray &key, const QByteArray &data, QByteArray *plain)
{
    if (data.size() < 12 + 16)
        return false;
    const QByteArray iv = data.left(12);
    const QByteArray tag = data.right(16);
    const QByteArray ct = data.mid(12, data.size() - 12 - 16);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    plain->resize(ct.size());
    int len = 0, total = 0;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1
        && EVP_DecryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                              reinterpret_cast<const unsigned char *>(iv.constData())) == 1
        && EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(plain->data()), &len,
                             reinterpret_cast<const unsigned char *>(ct.constData()), ct.size()) == 1;
    total = len;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, const_cast<char *>(tag.constData())) == 1
        && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(plain->data()) + total, &len) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (ok)
        plain->resize(total + len);
    return ok;
}

void Bridge::relayReceived(QNetworkReply *r)
{
    r->deleteLater();
    if (r != m_relayReply)
        return;
    m_relayReply = nullptr;
    if (r->error() != QNetworkReply::NoError) {
        log("[relay] error " + r->errorString());
        if (++m_relayRetries <= kRelayRetries) {
            const QString name = m_relayName;
            QTimer::singleShot(2000, this, [this, name]() {
                if (m_relayName == name && !m_relayReply)
                    relayWait();
            });
            return;
        }
        setRelay("error", r->errorString());
        return;
    }
    QByteArray plain;
    if (!decrypt(m_relayKey, r->readAll(), &plain)) {
        log("[relay] could not decrypt");
        setRelay("error", QStringLiteral("данные не расшифровываются"));
        return;
    }
    log(QStringLiteral("[relay] received %1 bytes").arg(plain.size()));
    setRelay("received", QString::fromUtf8(plain));
}

void Bridge::setLogSend(const QString &json)
{
    if (m_app)
        m_app->setProperty("logSend", json);
}

void Bridge::cancelSendLogs()
{
    if (m_logReply) {
        QNetworkReply *r = m_logReply;
        m_logReply = nullptr;
        r->abort();
        r->deleteLater();
    }
}

void Bridge::sendLogs()
{
    cancelSendLogs();
    const QString receiver = qEnvironmentVariable("SENSUS_LOG_RECEIVER");
    const QString dir = qEnvironmentVariable("SENSUS_LOG_DIR");
    auto readOne = [](const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return QByteArray();
        return f.readAll();
    };
    QByteArray now = dir.isEmpty() ? QByteArray() : readOne(dir + "/view.log");
    QByteArray before = dir.isEmpty() ? QByteArray() : readOne(dir + "/view.1.log");
    if (now.isEmpty() && before.isEmpty()) {
        setLogSend(QStringLiteral("{\"state\":\"error\",\"error\":\"файлов view.log и view.1.log нет\",\"code\":\"\",\"page\":\"\",\"now\":0,\"before\":0}"));
        return;
    }
    if (receiver.isEmpty()) {
        setLogSend(QStringLiteral("{\"state\":\"error\",\"error\":\"адрес приёмника ещё не задан\",\"code\":\"\",\"page\":\"\",\"now\":%1,\"before\":%2}")
                       .arg(now.size()).arg(before.size()));
        return;
    }
    auto put32 = [](QByteArray *out, quint32 n) {
        out->append(char((n >> 24) & 255));
        out->append(char((n >> 16) & 255));
        out->append(char((n >> 8) & 255));
        out->append(char(n & 255));
    };
    QByteArray body;
    body.append("STV1", 4);
    put32(&body, quint32(now.size()));
    body.append(now);
    put32(&body, quint32(before.size()));
    body.append(before);
    setLogSend(QStringLiteral("{\"state\":\"sending\",\"code\":\"\",\"page\":\"\",\"error\":\"\",\"now\":%1,\"before\":%2}")
                   .arg(now.size()).arg(before.size()));
    QNetworkRequest request{QUrl(receiver + "/api/logs")};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    QNetworkReply *r = m_net->post(request, body);
    m_logReply = r;
    const int nowN = now.size(), beforeN = before.size();
    connect(r, &QNetworkReply::finished, this, [this, r, receiver, nowN, beforeN]() {
        if (m_logReply != r)
            return;
        m_logReply = nullptr;
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            QJsonObject bad{{"state", "error"}, {"error", r->errorString()}, {"code", ""}, {"page", receiver}, {"now", nowN}, {"before", beforeN}};
            setLogSend(QString::fromUtf8(QJsonDocument(bad).toJson(QJsonDocument::Compact)));
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        const QString code = o.value("code").toString();
        if (code.isEmpty()) {
            setLogSend(QStringLiteral("{\"state\":\"error\",\"error\":\"приёмник не вернул код\",\"code\":\"\",\"page\":\"\",\"now\":0,\"before\":0}"));
            return;
        }
        QJsonObject out{{"state", "sent"}, {"code", code}, {"page", receiver}, {"error", ""}, {"now", nowN}, {"before", beforeN}};
        setLogSend(QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact)));
        log(QStringLiteral("[logs] preview sent, code %1").arg(code));
    });
}

void Bridge::save(const QString &json)
{
    QFileInfo fi(m_options.stateFile);
    QDir().mkpath(fi.absolutePath());
    QFile f(m_options.stateFile);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(json.toUtf8());
}

void Bridge::videoPlace(int x, int y, int w, int h, int picture)
{
    log(QStringLiteral("[video] place %1,%2 %3x%4 picture %5").arg(x).arg(y).arg(w).arg(h).arg(picture ? "on" : "off"));
}

QString Bridge::shot(const QString &name)
{
    if (!m_window || m_options.shotsDir.isEmpty())
        return QString();
    QDir().mkpath(m_options.shotsDir);
    m_shots++;
    QString path = QStringLiteral("%1/%2-%3.png").arg(m_options.shotsDir).arg(m_shots, 2, 10, QChar('0')).arg(name);
    QImage image = m_window->grabWindow();
    if (!image.isNull() && image.save(path)) {
        log("[shot] " + path);
        return path;
    }
    // The software scene graph (CI) cannot grab the window synchronously.
    QSharedPointer<QQuickItemGrabResult> grab = m_window->contentItem()->grabToImage();
    if (!grab) {
        log("[shot] failed " + path);
        return QString();
    }
    connect(grab.data(), &QQuickItemGrabResult::ready, this, [this, grab, path]() {
        log(grab->saveToFile(path) ? "[shot] " + path : "[shot] failed " + path);
    });
    return path;
}
