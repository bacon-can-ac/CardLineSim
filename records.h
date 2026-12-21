#pragma once
#include <QCoreApplication>
#include <QDateTime>
#include <QStringList>
#include <QVector>

using Rows = QVector<QStringList>;
class Records {
    Q_DECLARE_TR_FUNCTIONS(Records)
public:
    enum Column { Time, Device, Card, Process, Result, Error, Width };
    static QStringList headers();
    static QStringList cards();
    static QStringList processes();
    static QStringList generate(const QDateTime &time);
    static QString load(const QString &path, Rows &rows);
    static QString save(const QString &path, const Rows &rows);
};
