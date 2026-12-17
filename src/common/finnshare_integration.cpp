#include "common/finnshare_integration.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <memory>
#include <unistd.h>

namespace finn::finnshare {
namespace {

QString executable(const QString& name) {
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty()) return found;
    const QStringList fallbacks = {
        QStringLiteral("/usr/local/bin/") + name,
        QStringLiteral("/usr/bin/") + name,
    };
    for (const QString& path : fallbacks) {
        if (QFileInfo(path).isExecutable()) return path;
    }
    return {};
}

QJsonObject docObject(const QByteArray& data, int code) {
    Q_UNUSED(code);
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    return doc.isObject() ? doc.object() : QJsonObject();
}

}  // namespace

QString cliPath() {
    return executable(QStringLiteral("finnshare"));
}

QString uiPath() {
    // Native FinnShare dialog (GPL package). Never falls back to the old GTK
    // tray app for the normal FinnOS sharing flow.
    const QString found = QStandardPaths::findExecutable(QStringLiteral("finn-share-ui"));
    return found.isEmpty() ? QString() : found;
}

QString desktopPath() {
    return executable(QStringLiteral("finnshare-desktop"));
}

bool installed() {
    return !cliPath().isEmpty();
}

bool unitInstalled() {
    const QString home = QDir::homePath();
    const QString configHome = qEnvironmentVariable("XDG_CONFIG_HOME",
                                                    home + QStringLiteral("/.config"));
    const QStringList candidates = {
        QStringLiteral("/usr/lib/systemd/user/finnshared.service"),
        QStringLiteral("/usr/local/lib/systemd/user/finnshared.service"),
        QStringLiteral("/etc/systemd/user/finnshared.service"),
        configHome + QStringLiteral("/systemd/user/finnshared.service"),
        home + QStringLiteral("/.config/systemd/user/finnshared.service"),
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) return true;
    }
    return false;
}

QString configPath() {
    for (const char* key : {"FINNSHARE_CONFIG", "MULTIDROP_CONFIG"}) {
        const QString value = qEnvironmentVariable(key).trimmed();
        if (!value.isEmpty()) return value;
    }
    const QString base = qEnvironmentVariable("XDG_CONFIG_HOME",
                                              QDir::homePath() + QStringLiteral("/.config"));
    return base + QStringLiteral("/finnshare/config.toml");
}

void runProgram(const QString& program, const QStringList& args, QObject* context,
                ProcessDone done, int timeoutMs) {
    if (!context) return;
    if (program.isEmpty()) {
        const QString error = QStringLiteral("program is not installed");
        QTimer::singleShot(0, context, [done, error]() {
            if (done) done(false, 127, {}, error.toUtf8());
        });
        return;
    }
    auto* proc = new QProcess(context);
    auto finished = std::make_shared<bool>(false);
    auto finish = [proc, finished, done](bool ok, int code, const QByteArray& out,
                                         const QByteArray& err) {
        if (*finished) return;
        *finished = true;
        if (done) done(ok, code, out, err);
        proc->deleteLater();
    };
    QObject::connect(proc, &QProcess::errorOccurred, proc,
                     [proc, finish](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart) return;
                         finish(false, -1, {}, proc->errorString().toUtf8());
                     });
    QObject::connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), proc,
                     [proc, finish](int code, QProcess::ExitStatus status) {
                         const QByteArray out = proc->readAllStandardOutput();
                         const QByteArray err = proc->readAllStandardError();
                         finish(status == QProcess::NormalExit && code == 0, code, out, err);
                     });
    QTimer::singleShot(timeoutMs, proc, [proc, finish]() {
        if (proc->state() == QProcess::NotRunning) return;
        const QByteArray out = proc->readAllStandardOutput();
        const QByteArray err = proc->readAllStandardError() + QByteArrayLiteral("timed out");
        proc->kill();
        finish(false, -1, out, err);
    });
    proc->start(program, args);
}

void runCli(const QStringList& args, QObject* context, ProcessDone done, int timeoutMs) {
    runProgram(cliPath(), args, context, std::move(done), timeoutMs);
}

void runSystemctl(const QStringList& args, QObject* context, ProcessDone done, int timeoutMs) {
    const QString systemctl = executable(QStringLiteral("systemctl"));
    QStringList full;
    full << QStringLiteral("--user") << args;
    runProgram(systemctl, full, context, std::move(done), timeoutMs);
}

QJsonObject parseJsonObject(const QByteArray& data) {
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    return doc.isObject() ? doc.object() : QJsonObject();
}

QString apiSocketPath() {
    const QString explicitSocket = qEnvironmentVariable("FINNSHARE_SOCKET").trimmed();
    if (!explicitSocket.isEmpty()) return explicitSocket;
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR").trimmed();
    const QString base = runtime.isEmpty()
        ? QStringLiteral("/run/user/%1").arg(::getuid())
        : runtime;
    return base + QStringLiteral("/finnshare/finnshared.sock");
}

void apiRequest(const QString& method, const QString& path, const QJsonObject& body,
                QObject* context, ProcessDone done, int timeoutMs) {
    if (!context) return;
    const QString socketPath = apiSocketPath();
    if (!QFileInfo::exists(socketPath)) {
        const QString error = QStringLiteral("finnshared is not running");
        QTimer::singleShot(0, context, [done, error]() {
            if (done) done(false, 127, {}, error.toUtf8());
        });
        return;
    }
    auto* sock = new QLocalSocket(context);
    auto finished = std::make_shared<bool>(false);
    auto buffer = std::make_shared<QByteArray>();
    auto finish = [sock, finished, buffer, done](bool ok, int code, const QByteArray& out,
                                                 const QByteArray& err) {
        if (*finished) return;
        *finished = true;
        if (done) done(ok, code, out, err);
        sock->abort();
        sock->deleteLater();
    };
    const QByteArray payload = body.isEmpty()
        ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact);
    QByteArray request;
    request += method.toUtf8() + " " + path.toUtf8() + " HTTP/1.1\r\n";
    request += "Host: localhost\r\n";
    request += "Connection: close\r\n";
    request += "Accept: application/json\r\n";
    if (!payload.isEmpty()) {
        request += "Content-Type: application/json\r\n";
        request += "Content-Length: " + QByteArray::number(payload.size()) + "\r\n";
    }
    request += "\r\n";
    request += payload;

    QObject::connect(sock, &QLocalSocket::connected, sock, [sock, request]() {
        sock->write(request);
        sock->flush();
    });
    auto parseAndFinish = [finish, buffer]() {
        const int headerEnd = buffer->indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            finish(false, 0, {}, buffer->left(200));
            return;
        }
        const QByteArray header = buffer->left(headerEnd);
        QByteArray bodyData = buffer->mid(headerEnd + 4);
        const QList<QByteArray> lines = header.split('\n');
        int code = 0;
        const QList<QByteArray> statusParts = lines.value(0).trimmed().split(' ');
        if (statusParts.size() >= 2) code = statusParts[1].toInt();
        bool chunked = false;
        int contentLength = -1;
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines[i].trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0) continue;
            const QByteArray key = line.left(colon).trimmed().toLower();
            const QByteArray value = line.mid(colon + 1).trimmed();
            if (key == "transfer-encoding" && value.toLower().contains("chunked")) chunked = true;
            if (key == "content-length") contentLength = value.toInt();
        }
        if (chunked) {
            QByteArray decoded;
            int pos = 0;
            while (pos < bodyData.size()) {
                const int eol = bodyData.indexOf("\r\n", pos);
                if (eol < 0) break;
                bool ok = false;
                const int size = bodyData.mid(pos, eol - pos).trimmed().toInt(&ok, 16);
                if (!ok) break;
                pos = eol + 2;
                if (size == 0) break;
                if (pos + size > bodyData.size()) return;   // incomplete chunk
                decoded += bodyData.mid(pos, size);
                pos += size + 2;
            }
            bodyData = decoded;
        } else if (contentLength >= 0 && bodyData.size() < contentLength) {
            return;                                         // wait for more bytes
        }
        if (code >= 200 && code < 300) {
            finish(true, code, bodyData, {});
        } else {
            const QJsonObject obj = docObject(bodyData, code);
            QByteArray message = obj.value(QStringLiteral("error")).toString().toUtf8();
            if (message.isEmpty()) message = bodyData.left(300);
            if (message.isEmpty()) message = "HTTP " + QByteArray::number(code);
            finish(false, code, bodyData, message);
        }
    };
    QObject::connect(sock, &QLocalSocket::readyRead, sock, [sock, buffer, finished, parseAndFinish]() {
        buffer->append(sock->readAll());
        if (*finished) return;
        parseAndFinish();
    });
    QObject::connect(sock, &QLocalSocket::disconnected, sock, [buffer, finished, parseAndFinish]() {
        if (*finished) return;
        parseAndFinish();
    });
    QObject::connect(sock, &QLocalSocket::errorOccurred, sock,
                     [finish, sock](QLocalSocket::LocalSocketError) {
                         finish(false, -1, {}, sock->errorString().toUtf8());
                     });
    QTimer::singleShot(timeoutMs, sock, [sock, finish]() {
        if (sock->state() == QLocalSocket::UnconnectedState) return;
        finish(false, -1, {}, QByteArrayLiteral("timed out"));
    });
    sock->connectToServer(socketPath);
}

void apiGet(const QString& path, QObject* context, ProcessDone done, int timeoutMs) {
    apiRequest(QStringLiteral("GET"), path, {}, context, std::move(done), timeoutMs);
}

void apiPatch(const QString& path, const QJsonObject& body, QObject* context,
              ProcessDone done, int timeoutMs) {
    apiRequest(QStringLiteral("PATCH"), path, body, context, std::move(done), timeoutMs);
}

void apiDelete(const QString& path, QObject* context, ProcessDone done, int timeoutMs) {
    apiRequest(QStringLiteral("DELETE"), path, {}, context, std::move(done), timeoutMs);
}

}  // namespace finn::finnshare
