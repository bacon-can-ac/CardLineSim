#pragma once
#include <QtCore>

struct Recipe {
    QString id, type;
    QStringList steps;
    int cycle = 200, target = 50, ngRate = 5;
    bool valid() const;
    void write(QSettings &s) const;
    static Recipe read(QSettings &s);
};

class RecipeManager {
    Q_DECLARE_TR_FUNCTIONS(RecipeManager)
public:
    explicit RecipeManager(const QString &directory);
    QStringList ids() const { return order; }
    Recipe get(const QString &id) const { return items.value(id); }
    bool save(const Recipe &r);
    QString describe(const QString &code) const;
    static QStringList stations();
    static QStringList devices();
    static QStringList types();
    static QString typeName(const QString &type);
    static int ticks(const QString &step);
    static QString defect(const QString &step);
    QStringList warnings;
private:
    QString dir;
    QMap<QString,Recipe> items;
    QStringList order;
};
