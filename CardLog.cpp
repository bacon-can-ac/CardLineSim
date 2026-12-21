#include "CardLog.h"

CardLog::CardLog(const QString &root):base(root) { QDir().mkpath(path("config")); }

// 同一拍的多份日志先检查表头再成组追加，普通写入失败时回退到原长度。
bool CardLog::append(const QVector<Chunk> &chunks)
{
    error.clear();
    QVector<QPair<QString,qint64>> written;
    for (const auto &chunk:chunks) {
        if (chunk.rows.isEmpty()) continue;
        QFile f(path(chunk.name));
        QByteArray header=QByteArray::fromHex("efbbbf")+TraceStore::csvJoin(chunk.header).toUtf8();
        if (!f.open(QIODevice::ReadWrite)) { error=chunk.name+" / "+f.errorString(); break; }
        qint64 size=f.size();
        if (size && (f.readLine().trimmed()!=header || !f.seek(size-1) || f.read(1)!="\n")) {
            error=tr("Invalid header or incomplete last line in %1.").arg(chunk.name); break;
        }
        QByteArray data=size ? QByteArray() : header+"\r\n";
        for (const auto &row:chunk.rows) data+=TraceStore::csvJoin(row).toUtf8()+"\r\n";
        written.append(qMakePair(f.fileName(),size));
        if (!f.seek(size) || f.write(data)!=data.size() || !f.flush()) {
            error=chunk.name+" / "+f.errorString(); break;
        }
    }
    if (error.isEmpty()) return true;
    for (const auto &item:written)
        if (!QFile::resize(item.first,item.second)) error+=" / "+tr("Check file: %1").arg(item.first);
    return false;
}

bool CardLog::writeFrame(const Frame &frame)
{
    if (frame.operations.isEmpty()) return true;
    Chunk trace{"trace_log.csv",TraceHeader::rawTitles(),{}};
    for (const auto &op:frame.operations) {
        error=TraceStore::validateRow(op.toRow());
        if (!error.isEmpty()) return false;
        trace.rows.append(op.toRow());
    }
    Chunk batch{"batch_log.csv",TraceHeader::rawTitles(),{}};
    if (!frame.finished.uid.isEmpty()) batch.rows.append(frame.finished.toRow());
    Chunk details{"station_log.csv",{"CardID","BatchID","Recipe","StartTime","EndTime","Station",
        "Duration","Result","ErrorCode","ErrorMessage","DeviceID"},frame.details};
    return append({trace,details,batch});
}

bool CardLog::discard(const QVector<QStringList> &rows)
{
    return append({{"interrupted.csv",{"CardID","BatchID","Recipe","StartTime","EndTime",
        "Station","ElapsedMs","Reason","DeviceID"},rows}});
}

bool CardLog::audit(const QString &batch,const QString &operation)
{
    return append({{"audit.csv",{"Time","Operator","BatchID","Action"},
        {{QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"),"OP01",batch,operation}}}});
}

bool CardLog::checkpoint(const Pipeline &p,bool draining,bool finished)
{
    QSettings s(path("config/checkpoint.ini"),QSettings::IniFormat);
    s.clear();
    s.setValue("Finished",finished);
    s.setValue("Batch",p.batch);
    if (!finished) {
        s.setValue("Device",p.device);
        s.setValue("Draining",draining);
        s.setValue("Frame",p.snapshot());
        s.setValue("ID",p.recipe.id);
        p.recipe.write(s);
    }
    s.sync();
    if (s.status()==QSettings::NoError) return true;
    error=tr("Cannot save checkpoint. Check write access.");
    return false;
}

bool CardLog::pending() const
{
    QSettings s(path("config/checkpoint.ini"),QSettings::IniFormat);
    return !s.value("Finished",true).toBool();
}

static QVector<TraceRecord> readBatch(const QString &file,const QString &batch)
{
    QVector<TraceRecord> rows;
    for (const auto &row:TraceStore::readAll(file)) if (row.batchId==batch) rows.append(row);
    return rows;
}

bool CardLog::verify(const Pipeline &p,const QVector<TraceRecord> &cards,const QVector<TraceRecord> &steps)
{
    if (cards.size()!=p.done()) return false;
    QVector<int> counts(p.line.size());
    int ng=0;
    for (const auto &row:steps) {
        int i=p.recipe.steps.indexOf(row.process);
        if (i<0 || row.deviceId!=p.device || row.recipe!=p.recipe.id ||
            row.uid!=TraceStore::makeUid(p.batch,++counts[i]) || (i && counts[i]>counts[i-1])
            || row.cycleTimeMs.toInt()!=RecipeManager::ticks(row.process)*p.recipe.cycle) return false;
        if (row.process=="QA") {
            if (counts[i]>cards.size()) return false;
            auto &card=cards.at(counts[i]-1);
            if (row.uid!=card.uid || row.result!=card.result || row.defectCode!=card.defectCode
                || card.deviceId!=p.device || card.recipe!=p.recipe.id
                || card.process!=p.recipe.steps.join('+') || card.cycleTimeMs.toInt()!=p.recipe.cycle
                || card.timestamp!=row.timestamp) return false;
            if (row.result==RESULT_NG) ++ng;
        }
    }
    for (int i=0;i<counts.size();++i) if (counts[i]!=p.line[i].count) return false;
    return ng==p.ng;
}

bool CardLog::restore(Pipeline &p,bool &draining)
{
    if (!pending()) return false;
    QSettings s(path("config/checkpoint.ini"),QSettings::IniFormat);
    const auto r=Recipe::read(s);
    QString id=s.value("Batch").toString(),device=s.value("Device").toString();
    Pipeline copy;
    copy.init(r,id,device);
    if (!r.valid() || !RecipeManager::devices().contains(device) ||
        !QRegularExpression("^[A-Za-z0-9-]{1,64}$").match(id).hasMatch()
        || !copy.restore(s.value("Frame").toByteArray())
        || !verify(copy,readBatch(path("batch_log.csv"),id),readBatch(path("trace_log.csv"),id))) {
        error=tr("Checkpoint and CSV disagree. Recovery blocked to prevent duplicate cards.");
        return false;
    }
    p=copy;
    draining=s.value("Draining").toBool();
    return true;
}

// 导出对已完成的卡逐张核验，缺少工序或序号跳号时不生成新文件。
bool CardLog::exportBatch(const Pipeline &p,const QString &directory)
{
    const QString batch=p.batch;
    const auto rows=readBatch(path("batch_log.csv"),batch);
    if (rows.isEmpty()) { error=tr("No completed cards."); return false; }
    const auto steps=readBatch(path("trace_log.csv"),batch);
    if (!verify(p,rows,steps)) {
        QHash<QString,QStringList> byUid;
        for (const auto &op:steps) byUid[op.uid]<<op.process;
        for (int i=0;i<p.done();++i) {
            const auto uid=TraceStore::makeUid(batch,i+1);
            if (rows.value(i).uid!=uid || byUid.value(uid).join('+')!=p.recipe.steps.join('+')) {
                error=tr("Incomplete or inconsistent history: %1").arg(uid); return false;
            }
        }
        error=tr("Incomplete or inconsistent history: %1").arg(batch); return false;
    }
    QByteArray out=QByteArray::fromHex("efbbbf")+TraceStore::csvJoin(TraceHeader::rawTitles()).toUtf8()+"\r\n";
    QByteArray legacy=QByteArray::fromHex("efbbbf")+"Time,Device,Card type,Process,Result,Error code\r\n";
    for (const auto &r:rows) {
        out+=TraceStore::csvJoin(r.toRow()).toUtf8()+"\r\n";
        legacy+=TraceStore::csvJoin({r.timestamp,r.deviceId,p.recipe.type,r.process,r.result,r.defectCode}).toUtf8()+"\r\n";
    }
    QDir().mkpath(directory);
    QSaveFile f(directory+"/"+batch+".csv");
    QSaveFile six(directory+"/"+batch+"_6col.csv");
    if (!f.open(QIODevice::WriteOnly) || f.write(out)!=out.size()) { error=f.errorString(); return false; }
    if (!six.open(QIODevice::WriteOnly) || six.write(legacy)!=legacy.size() || !six.commit()) {
        error=six.errorString(); return false;
    }
    if (!f.commit()) { error=f.errorString(); return false; }
    return true;
}
