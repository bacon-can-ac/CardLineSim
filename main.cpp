#include "mainwindow.h"
#include <QApplication>
#include <QVariant>
#include <QLockFile>
#include <QMessageBox>
#include <QTranslator>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QApplication app(argc, argv);
    app.setProperty("english",app.arguments().contains("-en"));
    QTranslator zh;
    if (!app.arguments().contains("-en") && zh.load(":/i18n/CardLab_zh_CN.qm"))
        app.installTranslator(&zh);
    QLockFile lock(app.applicationDirPath()+"/CardLineSim.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QMessageBox::warning(nullptr,"CardLine",QObject::tr("Check write access or close the other instance first."));
        return 1;
    }
    MainWindow window;
    window.show();
    return app.exec();
}
