#include "rime_engine.h"
#include "rime_paths.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <windows.h>
#include "test_profile.h"

// Runs against the packaged librime in a fresh profile. Never use the host user database.
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) {
        qCritical() << "Pass the extracted bundle directory.";
        return 2;
    }
    const QDir bundle(app.arguments().at(1));
    const auto dll = bundle.absoluteFilePath("rime.dll");
    const auto shared = bundle.absoluteFilePath("data");
    TestProfile fixture;
    const auto user = fixture.filePath(QStringLiteral("测试 用户/Rime"));
    RimeEngine engine;
#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "FAIL line" << __LINE__ << #condition << engine.errorString(); return 1; \
} } while (false)
    const UINT acp = GetACP();
    if (acp != CP_UTF8) {
        qCritical() << "FAIL line" << __LINE__ << "GetACP() == CP_UTF8"
                    << "ACP=" << acp << "OEMCP=" << GetOEMCP();
        return 1;
    }
    qInfo() << "PASS: process code page UTF-8 ACP=" << acp << "OEMCP=" << GetOEMCP();
    CHECK(fixture.isValid() && QDir().mkpath(user));
    CHECK(RimePaths::userDirectory({}, {}, "D:\\Other User\\Roaming") == "D:/Other User/Roaming/Rime");
    CHECK(RimePaths::userDirectory({}, user, "D:/Default") == user);
    CHECK(RimePaths::userDirectory(user, "D:/Custom", "D:/Default") == user);
    CHECK(RimePaths::userDirectory({}, "relative", "D:/Default").isEmpty());
    CHECK(RimePaths::userDirectory({}, {}, {}).isEmpty());
    CHECK(!engine.initialize(fixture.filePath("missing.dll"), shared, user));
    CHECK(!engine.isLoaded() && !engine.isDemoMode() && !engine.errorString().isEmpty());
    CHECK(!engine.processChar('n') && engine.getUiState().candidates.isEmpty());
    CHECK(!engine.initialize(dll, fixture.path(), user));
    CHECK(!engine.initialize(dll, shared, fixture.filePath("missing")));
    CHECK(!engine.selectSchema("luna_pinyin"));
    qInfo() << "PASS: path precedence and startup failures";

    QFile patch(QDir(user).filePath("default.custom.yaml"));
    CHECK(patch.open(QIODevice::WriteOnly));
    const QByteArray content = "patch:\n  schema_list:\n    - schema: cangjie5\n    - schema: luna_pinyin\n";
    CHECK(patch.write(content) == content.size());
    patch.close();
    QFile state(QDir(user).filePath("user.yaml"));
    CHECK(state.open(QIODevice::WriteOnly));
    CHECK(state.write("var:\n  previously_selected_schema: luna_pinyin\n") > 0);
    state.close();
    CHECK(engine.initialize(dll, shared, user));
    CHECK(engine.isLoaded() && !engine.isDemoMode());
    CHECK(engine.userDirectory() == user && engine.sharedDirectory() == shared);
    CHECK(engine.schemas().size() == 2);
    CHECK(engine.schemas().first().id == "cangjie5" && !engine.schemas().first().name.isEmpty());
    CHECK(engine.currentSchema() == "luna_pinyin");
    for (QChar c : QStringLiteral("nihao")) engine.processChar(c);
    CHECK(!engine.getUiState().candidates.isEmpty());
    engine.clear();
    CHECK(!engine.selectSchema("not_installed") && engine.currentSchema() == "luna_pinyin");
    int changes = 0;
    QObject::connect(&engine, &RimeEngine::schemaChanged, [&]() { ++changes; });
    CHECK(engine.selectSchema("cangjie5") && engine.currentSchema() == "cangjie5");
    CHECK(changes > 0);
    CHECK(engine.deploy() && engine.isLoaded() && engine.schemas().size() == 2);
    CHECK(engine.selectSchema("luna_pinyin"));
    CHECK(patch.open(QIODevice::ReadOnly) && patch.readAll() == content);
    qInfo() << "PASS: custom profile, previous schema, candidates, selection and redeploy";
    return 0;
}
