#include <QtTest>
#include "RecipeManager.h"
#include "DataFormat.h"
#include "CardLog.h"
#include "ProductionController.h"
using C=ProductionController;
static void beat(C &c,int n=1) {
    while (n-->0 && c.active()) QMetaObject::invokeMethod(&c,"tick",Qt::DirectConnection);
}

class CheckLine : public QObject {
    Q_OBJECT
private slots:
    void allRoutes() {
        const auto codes=RecipeManager::stations();
        for (int mask=0;mask<128;++mask) {
            Recipe r;
            r.id="STRESS"; r.type="MAG"; r.target=200; r.cycle=500; r.ngRate=5;
            r.steps<<"FEED";
            for (int j=0;j<7;++j) if (mask&(1<<j)) r.steps<<codes[j+1];
            r.steps<<"QA";
            QVERIFY(r.valid());
            Pipeline p;
            p.init(r,QString("B%1").arg(mask),"XW1600-01");
            p.transfer(true);
            int completed=0;
            for (int t=0;t<700 && p.wip();++t) {
                auto frame=p.work();
                if (!frame.finished.uid.isEmpty())
                    QCOMPARE(frame.finished.uid,TraceStore::makeUid(p.batch,++completed));
                p.transfer(true);
                if (t==83) {
                    Pipeline copy; copy.init(r,p.batch,p.device);
                    QVERIFY(copy.restore(p.snapshot()));
                }
            }
            QCOMPARE(completed,200);
            for (const auto &s:p.line) QCOMPARE(s.count,200);
            QCOMPARE(p.wip(),0);
        }
    }
    void damagedCheckpoint() {
        QTemporaryDir dir;
        {
            C c(dir.path());
            QVERIFY(c.start(c.recipes.get("MAG"),"XW1600-01"));
            beat(c,8);
        }
        QFile f(dir.filePath("trace_log.csv"));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("bad row\n"); f.close();
        C c(dir.path());
        QVERIFY(!c.recover(true));
        QVERIFY(!c.start(c.recipes.get("BANK"),"XW1600-01"));
        QCOMPARE(c.data().issued,0);
        QVERIFY(c.recover(false));
        QVERIFY(!c.pending());
    }
    void malformedCsv() {
        QTemporaryDir dir;
        TraceRecord row=TraceRecord::fromRow({"2026-12-21 09:00:00","B1","B1-000001","XW1600-01",
            "MAG","QA","OP01","NG","XW004006","200","comma, with \"quotes\""});
        const auto file=dir.filePath("test.csv");
        QVERIFY(TraceStore::appendRecord(file,row));
        QFile f(file); QVERIFY(f.open(QIODevice::Append)); f.write("not,a,record\n"); f.close();
        int skipped;
        auto rows=TraceStore::readAll(file,&skipped);
        QCOMPARE(rows.size(),1); QCOMPARE(skipped,1); QCOMPARE(rows.first().remark,row.remark);
        row.defectCode.clear(); QVERIFY(!TraceStore::appendRecord(file,row));
        row.result="OK"; row.cycleTimeMs="-1"; QVERIFY(!TraceStore::appendRecord(file,row));
    }
    void states() {
        QTemporaryDir dir;
        C c(dir.path());
        Recipe r=c.recipes.get("BANK"); r.target=16; r.ngRate=0;
        QString d="XW1600-01";
        QVERIFY(c.setManual(true)); QVERIFY(c.jog(1));
        QVERIFY(!c.start(r,d)); QCOMPARE(c.data().done(),0);
        QVERIFY(c.setManual(false));
        QVERIFY(c.start(r,d)); QVERIFY(!c.start(r,d)); QVERIFY(!c.setManual(true));
        beat(c,9); const auto before=c.data();
        c.pause(); beat(c,4); QCOMPARE(c.state(),C::Paused);
        QVERIFY(c.data().settled()); QCOMPARE(c.data().issued,before.issued);
        for (int i=0;i<before.line.size()-1;++i) QCOMPARE(c.data().line[i].card.uid,before.line[i].card.uid);
        c.resume(); beat(c,3); int issued=c.data().issued;
        c.drain(); beat(c,100);
        QCOMPARE(c.state(),C::Stopped); QCOMPARE(c.data().done(),issued); QCOMPARE(c.data().issued,issued);
        QVERIFY(c.start(r,d)); beat(c,5); c.stop(); int progress=c.data().done();
        beat(c,10); QCOMPARE(c.data().done(),progress); QCOMPARE(c.data().interrupted,c.data().issued-progress);
        c.reset(); QCOMPARE(c.data().issued,0);
        QVERIFY(c.start(r,d)); beat(c,4); c.estop();
        QCOMPARE(c.data().wip(),0); QVERIFY(!c.start(r,d)); c.resume(); QCOMPARE(c.state(),C::Estop);
        QVERIFY(QFile::exists(dir.filePath("interrupted.csv")));
        c.reset(); QVERIFY(c.start(r,d)); beat(c,4); c.injectFault(2); c.reset();
        QCOMPARE(c.state(),C::Fault); QVERIFY(!c.acknowledge(1,"  "));
        QVERIFY(c.acknowledge(1,"OP02")); c.reset(); QCOMPARE(c.state(),C::Idle);
    }
    void checkpointAndCsv() {
        QTemporaryDir dir; QByteArray frame; QString id;
        {
            C c(dir.path());
            Recipe r=c.recipes.get("MAG"); r.ngRate=100; r.target=10;
            QVERIFY(c.start(r,"XW1600-01")); beat(c,10);
            frame=c.data().snapshot(); id=c.data().batch;
        }
        C c(dir.path()); QVERIFY(c.pending()); QVERIFY(c.recover(true));
        QCOMPARE(c.data().snapshot(),frame);
        c.resume(); beat(c,60); QCOMPARE(c.state(),C::Finished); QVERIFY(!c.pending());
        QCOMPARE(c.data().ng,10); QCOMPARE(c.alarms().alarms().size(),10);
        QCOMPARE(TraceStore::readAll(dir.filePath("batch_log.csv")).size(),10);
        QCOMPARE(TraceStore::readAll(dir.filePath("trace_log.csv")).size(),50);
        QVERIFY(c.exportBatch());
        QFile f(dir.filePath("trace_log.csv")); QVERIFY(f.open(QIODevice::ReadOnly));
        auto lines=f.readAll().split('\n'); f.close(); lines.removeAt(15);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write(lines.join('\n')); f.close();
        QVERIFY(!c.exportBatch());
        c.reset(); QCOMPARE(c.state(),C::Idle);
    }
    void badDisk() {
        QTemporaryDir dir; C c(dir.path());
        QDir().mkdir(dir.filePath("trace_log.csv"));
        QVERIFY(c.start(c.recipes.get("MAG"),"XW1600-01")); beat(c);
        QCOMPARE(c.state(),C::Fault); QCOMPARE(c.data().done(),0); QCOMPARE(c.data().wip(),0);
    }
    void simulation() {
        QTemporaryDir dir;
        CardLog log(dir.path());
        RecipeManager m(log.path("config"));
        for (const auto &name:m.ids()) {
            Recipe r=m.get(name);
            r.ngRate=name=="BANK"?100:0;
            Pipeline p;
            p.init(r,name,"XW1600-01");
            p.transfer(true);
            int peak=0;
            for (int t=0;t<800 && p.wip();++t) {
                QVERIFY2(log.writeFrame(p.work()),qPrintable(log.error));
                p.transfer(true);
                peak=qMax(peak,p.wip());
                QSet<QString> ids;
                for (const auto &s:p.line) if (s.busy()) ids.insert(s.card.uid);
                QCOMPARE(ids.size(),p.wip());
                if (t==9) {
                    QVERIFY(log.checkpoint(p,false,false));
                    Pipeline copy; bool drain;
                    QVERIFY2(log.restore(copy,drain),qPrintable(log.error));
                    QCOMPARE(copy.snapshot(),p.snapshot());
                }
            }
            QVERIFY(peak>1);
            QCOMPARE(p.done(),r.target);
            QCOMPARE(p.ng,r.ngRate ? r.target : 0);
            int errors=0;
            for (const auto &s:p.line) {
                QCOMPARE(s.count,r.target);
                QCOMPARE(s.totalMs,r.target*r.cycle*RecipeManager::ticks(s.code));
                errors+=s.errors;
            }
            QCOMPARE(errors,p.ng);
            QVERIFY2(log.exportBatch(p,log.path("export")),qPrintable(log.error));
        }
    }
    void recipes() {
        QTemporaryDir dir;
        RecipeManager m(dir.path());
        QCOMPARE(m.ids().size(),5);
        QCOMPARE(m.get("REC-SIM-01").cycle,500);
        QVERIFY(!m.get("REC-SIM-01").steps.contains("LASER_MARK"));
        Recipe r=m.get("BANK");
        QCOMPARE(r.steps.size(),7);
        r.id="TEST"; r.ngRate=100;
        QVERIFY(m.save(r));
        QVERIFY(!m.save(r));
        QCOMPARE(RecipeManager(dir.path()).get("TEST").ngRate,100);
        r.steps.removeFirst();
        QVERIFY(!r.valid());
        QVERIFY(!TraceStore::validateRow({"BAD"}).isEmpty());
        QCOMPARE(TraceStore::makeUid("B1",7),QString("B1-000007"));
    }
};
QTEST_GUILESS_MAIN(CheckLine)
#include "core.moc"
