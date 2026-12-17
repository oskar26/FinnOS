// MIT integration bridge to the separately packaged GPL FinnShare application.
// It only starts the FinnShare CLI/desktop program and talks to systemd --user;
// no FinnShare source code or GPL library is linked into FinnOS.

#ifndef FINN_COMMON_FINNSHARE_INTEGRATION_HPP
#define FINN_COMMON_FINNSHARE_INTEGRATION_HPP

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

namespace finn::finnshare {

QString cliPath();
QString desktopPath();
QString uiPath();
bool installed();
bool unitInstalled();
QString configPath();

using ProcessDone = std::function<void(bool ok, int exitCode, const QByteArray& out,
                                       const QByteArray& err)>;

void runProgram(const QString& program, const QStringList& args, QObject* context,
                ProcessDone done, int timeoutMs = 15000);
void runCli(const QStringList& args, QObject* context, ProcessDone done,
            int timeoutMs = 15000);
void runSystemctl(const QStringList& args, QObject* context, ProcessDone done,
                  int timeoutMs = 8000);
QJsonObject parseJsonObject(const QByteArray& data);

// Local daemon API over the user-private Unix socket (no token needed there).
QString apiSocketPath();
void apiRequest(const QString& method, const QString& path, const QJsonObject& body,
                QObject* context, ProcessDone done, int timeoutMs = 8000);
void apiGet(const QString& path, QObject* context, ProcessDone done, int timeoutMs = 8000);
void apiPatch(const QString& path, const QJsonObject& body, QObject* context,
              ProcessDone done, int timeoutMs = 8000);
void apiDelete(const QString& path, QObject* context, ProcessDone done, int timeoutMs = 8000);

}  // namespace finn::finnshare

#endif  // FINN_COMMON_FINNSHARE_INTEGRATION_HPP
