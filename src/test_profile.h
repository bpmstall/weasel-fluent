#pragma once
#include <QDir>
#include <QUuid>

// Keep verification and benchmarks out of the real Rime workspace. Inherit
// the temporary parent's ACL so a restricted Windows process can reopen it.
class TestProfile final {
public:
    TestProfile() : dir(QDir::temp().filePath("weasel-test-" +
                              QUuid::createUuid().toString(QUuid::WithoutBraces))),
                    valid(QDir().mkdir(dir.path())) {}
    TestProfile(const TestProfile&) = delete;
    TestProfile& operator=(const TestProfile&) = delete;
    ~TestProfile() { if (valid) dir.removeRecursively(); }
    bool isValid() const { return valid; }
    QString path() const { return dir.path(); }
    QString filePath(const QString& name) const { return dir.filePath(name); }
private:
    QDir dir;
    bool valid;
};
