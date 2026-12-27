#include "rime_paths.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QVersionNumber>
#include <windows.h>

namespace {
QString registryPath(const QString& hive, const QString& key) {
    for (auto view : {QSettings::Registry64Format, QSettings::Registry32Format}) {
        QSettings settings(hive + QStringLiteral("\\Software\\Rime\\Weasel"), view);
        const auto value = settings.value(key).toString().trimmed();
        if (value.isEmpty()) continue;
        std::wstring expanded(32768, 0);
        const DWORD length = ExpandEnvironmentStringsW(value.toStdWString().c_str(),
                                                       expanded.data(), DWORD(expanded.size()));
        if (length && length <= expanded.size())
            return QDir::fromNativeSeparators(QString::fromWCharArray(expanded.data()));
        return value;
    }
    return {};
}
}

QString RimePaths::weaselRoot() {
    const auto root = registryPath(QStringLiteral("HKEY_LOCAL_MACHINE"), QStringLiteral("WeaselRoot"));
    if (QDir::isAbsolutePath(root) && QFileInfo(root + "/WeaselServer.exe").isFile())
        return QDir::cleanPath(root);

    // Some older installers left no WeaselRoot. Compare versions numerically.
    const auto base = qEnvironmentVariable("ProgramFiles");
    if (base.isEmpty()) return {};
    QDir rime(base + "/Rime");
    QVersionNumber newest;
    QString result;
    for (const auto& dir : rime.entryInfoList({"weasel-*"}, QDir::Dirs)) {
        const auto version = QVersionNumber::fromString(dir.fileName().mid(7));
        if (version > newest && QFileInfo(dir.filePath() + "/WeaselServer.exe").isFile()) {
            newest = version;
            result = dir.filePath();
        }
    }
    return result;
}

QString RimePaths::userDirectory(const QString& explicitDir, const QString& configured,
                                 const QString& roaming) {
    // Never silently replace an unavailable custom location with a different user's data.
    QString path = explicitDir.isEmpty() ? configured : explicitDir;
    if (path.isEmpty() && !roaming.isEmpty()) path = roaming + "/Rime";
    path = QDir::fromNativeSeparators(path);
    return QDir::isAbsolutePath(path) ? QDir::cleanPath(path) : QString();
}

RimePaths RimePaths::discover(const QString& dll, const QString& data, const QString& userDir) {
    const auto app = QCoreApplication::applicationDirPath();
    const auto root = weaselRoot();
    RimePaths paths{dll, data, userDirectory(userDir,
        registryPath(QStringLiteral("HKEY_CURRENT_USER"), QStringLiteral("RimeUserDir")),
        qEnvironmentVariable("APPDATA"))};
    if (dll.isEmpty()) {
        paths.library = app + "/rime.dll";
        if (!QFileInfo(paths.library).isFile() && !root.isEmpty()) paths.library = root + "/rime.dll";
    }
    if (data.isEmpty()) {
        paths.shared = app + "/data";
        if (!root.isEmpty() && QFileInfo(root + "/data/default.yaml").isFile())
            paths.shared = root + "/data";
    }
    return paths;
}
