#include <QtWidgets>
#include <QtTest>
#include "mainwindow.h"
#include "tracequerywidget.h"
#include "devicemonitorwidget.h"
#include "dataanalysiswidget.h"
#include "records.h"
#include "StationWidget.h"

class Verify : public QObject {
    Q_OBJECT
    MainWindow *window;
    DeviceMonitorWidget *monitor;
    DataAnalysisWidget *analysis;
    QTabWidget *tabs;
    QTemporaryDir dir;
    QTimer dialogs;
    QString fileName, message;

    void click(QWidget *page, const QString &name) {
        for (auto button : page->findChildren<QPushButton *>()) {
            if (button->text()==name) {
                message.clear();
                button->click();
                return;
            }
        }
        QFAIL("Button not found");
    }
    void capture(const QString &name) {
        QApplication::processEvents();
        QVERIFY(window->grab().save(name+".png"));
    }
private slots:
    void initTestCase() {
        QVERIFY(dir.isValid());
        window = new MainWindow;
        window->resize(1390,845);
        window->show();
        tabs=window->findChild<QTabWidget *>();
        monitor=window->findChild<DeviceMonitorWidget *>();
        analysis=window->findChild<DataAnalysisWidget *>();
        QCOMPARE(tabs->tabText(0),QStringLiteral("生产监控"));
        connect(&dialogs,&QTimer::timeout,this,[this](){
            auto modal=QApplication::activeModalWidget();
            if (auto box=qobject_cast<QMessageBox *>(modal)) {
                message=box->text();
                box->accept();
            } else if (auto file=qobject_cast<QFileDialog *>(modal)) {
                file->setDirectory(QFileInfo(fileName).absolutePath());
                auto edit=file->findChild<QLineEdit *>("fileNameEdit");
                if (!edit) {file->reject();return;}
                edit->setText(QFileInfo(fileName).fileName());
                static_cast<QDialog *>(file)->accept();
                if (file->isVisible()) file->reject();
            }
        });
        dialogs.start(50);
    }
    void device() {
        auto c=window->findChild<ProductionController*>();
        auto table=monitor->findChild<QTableWidget *>("devices");
        auto count=monitor->findChild<QSpinBox *>("target");
        auto rate=monitor->findChild<QSpinBox *>("ngRate");
        auto cycle=monitor->findChild<QSpinBox *>("cycle");
        auto recipe=monitor->findChild<QComboBox *>("recipe");
        auto progress=monitor->findChild<QProgressBar *>();
        auto log=monitor->findChild<QTextEdit *>();
        auto button=[&](const char *id){return monitor->findChild<QPushButton*>(id);};
        QCOMPARE(table->rowCount(),4);
        QCOMPARE(count->value(),50);
        QCOMPARE(cycle->value(),200);
        QCOMPARE(monitor->findChildren<StationWidget*>().size(),9);
        capture("idle");
        recipe->setCurrentIndex(recipe->findData("REC-SIM-01"));
        QCOMPARE(cycle->value(),500); QCOMPARE(rate->value(),3);
        QVERIFY(!monitor->findChild<QCheckBox*>("LASER_MARK")->isChecked());
        recipe->setCurrentIndex(recipe->findData("BANK"));
        table->setCurrentCell(2,0);
        QVERIFY(log->toPlainText().contains("XWP8600-01"));
        count->setValue(20);
        rate->setValue(0);
        QVERIFY(!monitor->findChild<QCheckBox*>("FEED")->isEnabled());
        button("primary")->click();
        QVERIFY(!table->isEnabled()); QVERIFY(!recipe->isEnabled());
        QVERIFY(!button("primary")->isEnabled());
        QTRY_VERIFY(c->data().wip()>=3);
        QTRY_VERIFY_WITH_TIMEOUT(progress->value()>0,8000);
        QTest::qWait(750);
        capture("monitor");
        button("pause")->click();
        QTRY_COMPARE(c->state(),ProductionController::Paused);
        auto held=c->data().snapshot(); QTest::qWait(550);
        QCOMPARE(held,c->data().snapshot());
        capture("paused");
        button("resume")->click();
        QCOMPARE(c->state(),ProductionController::Running);
        QTest::qWait(250);
        button("stop")->click();
        int stopped=progress->value(); QTest::qWait(450);
        QCOMPARE(progress->value(),stopped);
        QVERIFY(table->isEnabled());
        recipe->setCurrentIndex(0);
        count->setValue(4); rate->setValue(100);
        button("primary")->click();
        QTRY_COMPARE_WITH_TIMEOUT(progress->value(),100,9000);
        QCOMPARE(c->data().ng,4); QCOMPARE(c->data().ok,0);
        QVERIFY(log->toHtml().contains("#c62828"));
        capture("rejects");
        click(monitor,"导出本批 CSV");
        QVERIFY(QFile::exists("export/"+c->data().batch+".csv"));
        Rows six;
        QVERIFY(Records::load("export/"+c->data().batch+"_6col.csv",six).isEmpty());
        QCOMPARE(six.size(),4);
        for (auto row:six) QCOMPARE(row[Records::Result],QString("NG"));
        tabs->setCurrentIndex(1);
        auto batch=tabs->currentWidget()->findChild<QTableWidget*>();
        QCOMPARE(batch->rowCount(),4); QCOMPARE(batch->columnCount(),11);
        QCOMPARE(batch->item(3,TraceCol::Uid)->text(),c->data().batch+"-000004");
        capture("batch");
        tabs->setCurrentIndex(2);
        QCOMPARE(tabs->currentWidget()->findChild<QTableWidget*>()->rowCount(),20);
        capture("steps");
        tabs->setCurrentIndex(0); button("primary")->click();
        QTest::qWait(450); button("estop")->click();
        QVERIFY(!button("resume")->isEnabled()); QVERIFY(!button("primary")->isEnabled());
        QCOMPARE(c->data().wip(),0);
        button("reset")->click(); QCOMPARE(progress->value(),0);
        button("primary")->click(); button("simulate")->click();
        button("reset")->click(); QCOMPARE(c->state(),ProductionController::Fault);
        tabs->setCurrentIndex(3);
        capture("alarm");
        click(tabs->currentWidget(),"确认选中");
        tabs->setCurrentIndex(0); button("reset")->click();
        QCOMPARE(c->state(),ProductionController::Idle);
        window->resize(1200,710); capture("compact");
        window->resize(1390,845);
    }
    void csv() {
        Rows rows;
        QVERIFY(Records::load("sample.csv",rows).isEmpty());
        QCOMPARE(rows.size(),10);
        rows[1][1]="A,\"B\"";
        QString path=dir.filePath("test.csv");
        QVERIFY(Records::save(path,rows).isEmpty());
        Rows parsed;
        QVERIFY(Records::load(path,parsed).isEmpty());
        QCOMPARE(parsed.size(),rows.size());
        for (int i=0;i<rows.size();++i)
            for(int j=0;j<6;++j) QCOMPARE(parsed[i][j],rows[i][j]);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.read(3),QByteArray::fromHex("efbbbf"));
        file.close();
        for (auto bad : {"a,b,c,d","a,b,c,d,INVALID,","a,b,c,d,OK,\"bad"}) {
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("Time,Device,Card type,Process,Result,Error code\n");
            file.write(bad);
            file.close();
            QVERIFY(!Records::load(path,parsed).isEmpty());
            QCOMPARE(parsed.size(),rows.size());
            for (int i=0;i<rows.size();++i)
                for(int j=0;j<6;++j) QCOMPARE(parsed[i][j],rows[i][j]);
        }
    }
    void data() {
        tabs->setCurrentIndex(4);
        auto table=analysis->findChild<QTableWidget *>();
        auto metrics=analysis->findChildren<QLabel *>("metric");
        auto combos=analysis->findChildren<QComboBox *>();
        QCOMPARE(table->rowCount(),0);
        click(analysis,"导出结果");
        QVERIFY(message.contains("没有"));
        click(analysis,"生成模拟数据");
        QCOMPARE(table->rowCount(),100);
        Rows saved;
        QVERIFY(Records::load(QCoreApplication::applicationDirPath()+"/data.csv",saved).isEmpty());
        QCOMPARE(saved.size(),100);
        QCOMPARE(metrics[1]->text().toInt()+metrics[2]->text().toInt(),100);
        fileName=QDir::current().absoluteFilePath("sample.csv");
        click(analysis,"导入 CSV");
        QCOMPARE(table->rowCount(),10);
        QCOMPARE(metrics[3]->text(),QString("70.0%"));
        QCOMPARE(table->item(1,0)->background().color(),QColor("#ffebeb"));
        QCOMPARE(table->item(1,5)->foreground().color(),QColor("#c62828"));
        capture("analysis");
        auto rect = table->visualItemRect(table->item(1,0));
        auto pixels = table->viewport()->grab().toImage();
        QCOMPARE(pixels.pixelColor(rect.right()-8,rect.center().y()),QColor("#ffebeb"));
        combos[0]->setCurrentText("NG");
        combos[1]->setCurrentText("写磁");
        combos[2]->setCurrentText("XW1600-01");
        click(analysis,"筛选");
        QCOMPARE(table->rowCount(),1);
        QCOMPARE(metrics[3]->text(),QString("0.0%"));
        capture("filter");
        fileName=dir.filePath("filtered.csv");
        click(analysis,"导出结果");
        Rows exported;
        QVERIFY(Records::load(fileName,exported).isEmpty());
        QCOMPARE(exported.size(),1);
        QCOMPARE(exported.first()[4],QString("NG"));
        QVERIFY(Records::save("filtered.csv",exported).isEmpty());
        combos[1]->setCurrentText("激光打标");
        click(analysis,"筛选");
        QCOMPARE(table->rowCount(),0);
        QCOMPARE(metrics[3]->text(),QString("0.0%"));
        click(analysis,"重置");
        QCOMPARE(table->rowCount(),10);
        QCOMPARE(analysis->findChild<QTimer *>()->interval(),1000);
        click(analysis,"实时追加：关");
        QTRY_VERIFY(table->rowCount()>10);
        combos[0]->setCurrentText("NG");
        click(analysis,"筛选");
        QTest::qWait(1100);
        for(int r=0;r<table->rowCount();++r) QCOMPARE(table->item(r,4)->text(),QString("NG"));
        click(analysis,"实时追加：开");
        click(analysis,"重置");
        int n=table->rowCount();
        QVERIFY(n>=12);
        QTest::qWait(1100);
        QCOMPARE(table->rowCount(),n);
    }
    void cleanupTestCase() { delete window; }
};

int main(int argc,char **argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    QTranslator zh;
    if (!zh.load(":/i18n/CardLab_zh_CN.qm")) return 2;
    app.installTranslator(&zh);
    if (app.arguments().contains("-en")) {
        app.removeTranslator(&zh);
        MainWindow w; w.resize(1350,780); w.show(); app.processEvents();
        if (w.findChild<QTabWidget*>()->tabText(0)!="Production") return 3;
        return w.grab().save("english.png") ? 0 : 4;
    }
    Verify test;
    return QTest::qExec(&test,argc,argv);
}
#include "verify.moc"




