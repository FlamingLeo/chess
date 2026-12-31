#pragma once

#include <QCoreApplication>
#include <QStandardPaths>
#include <QString>

// The folder of the user's imported pieces, boards or sounds (`kind`), beside the game history
inline QString importFolder(const QString &kind)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + '/' + QCoreApplication::applicationName() + '/' + kind;
}
