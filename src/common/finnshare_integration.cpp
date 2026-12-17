#include "common/finnshare_integration.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <memory>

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

}  // namespace

QString cliPath() {
    return executable(QStringLiteral("finnshare"));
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

}  // namespace finn::finnshare
