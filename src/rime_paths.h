#pragma once

#include <QString>

struct RimePaths {
    QString library;
    QString shared;
    QString user;

    static RimePaths discover(const QString& dll = {}, const QString& data = {},
                              const QString& userDir = {});
    static QString weaselRoot();
    static QString userDirectory(const QString& explicitDir, const QString& configured,
                                 const QString& roaming);
};
