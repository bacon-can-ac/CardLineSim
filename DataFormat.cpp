#include "DataFormat.h"

#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QLatin1String>

// Stable process codes
const char *ProcessCode::MagWrite  = "MAG_WRITE";
const char *ProcessCode::IcRw      = "IC_RW";
const char *ProcessCode::LaserMark = "LASER_MARK";

QStringList ProcessCode::all()
{
    return QStringList() << QLatin1String(MagWrite)
                         << QLatin1String(IcRw)
                         << QLatin1String(LaserMark);
}

QString ProcessCode::label(const QString &code)
{
    if (code=="FEED") return QObject::tr("Feed");
    if (code=="CLEAN") return QObject::tr("Clean");
    if (code=="PRINT") return QObject::tr("Print");
    if (code=="EMBOSS") return QObject::tr("Emboss");
    if (code=="TIP") return QObject::tr("Tip");
    if (code=="QA") return QObject::tr("QA");
    if (code == QLatin1String(MagWrite))  return QObject::tr("Magnetic Write");
    if (code == QLatin1String(IcRw))      return QObject::tr("IC Read/Write");
    if (code == QLatin1String(LaserMark)) return QObject::tr("Laser Marking");
    if (code.contains('+')) {
        QStringList parts;
        for (const QString &part:code.split('+')) parts << label(part);
        return parts.join(" + ");
    }
    return code;
}

QStringList TraceHeader::rawTitles()
{
    return QStringList()
        << QLatin1String("Timestamp") << QLatin1String("Batch ID")
        << QLatin1String("UID") << QLatin1String("Device ID")
        << QLatin1String("Recipe") << QLatin1String("Process")
        << QLatin1String("Operator") << QLatin1String("Result")
        << QLatin1String("Defect Code") << QLatin1String("Cycle Time (ms)")
        << QLatin1String("Remark");
}

QStringList TraceHeader::titles()
{
    return QStringList()
        << QObject::tr("Timestamp") << QObject::tr("Batch ID")
        << QObject::tr("UID") << QObject::tr("Device ID")
        << QObject::tr("Recipe") << QObject::tr("Process")
        << QObject::tr("Operator") << QObject::tr("Result")
        << QObject::tr("Defect Code") << QObject::tr("Cycle Time (ms)")
        << QObject::tr("Remark");
}

// ---- record (given) ------------------------------------------------------
QStringList TraceRecord::toRow() const
{
    return QStringList() << timestamp << batchId << uid << deviceId << recipe
                         << process << operatorName << result << defectCode
                         << cycleTimeMs << remark;
}

TraceRecord TraceRecord::fromRow(const QStringList &f)
{
    TraceRecord r;
    r.timestamp   = f.value(TraceCol::Time);
    r.batchId     = f.value(TraceCol::Batch);
    r.uid         = f.value(TraceCol::Uid);
    r.deviceId    = f.value(TraceCol::Device);
    r.recipe      = f.value(TraceCol::Recipe);
    r.process     = f.value(TraceCol::Process);
    r.operatorName= f.value(TraceCol::Operator);
    r.result      = f.value(TraceCol::Result);
    r.defectCode  = f.value(TraceCol::Defect);
    r.cycleTimeMs = f.value(TraceCol::CycleMs);
    r.remark      = f.value(TraceCol::Remark);
    return r;
}

QString TraceStore::csvJoin(const QStringList &fields)
{
    QStringList escaped;
    for (QString field : fields) {
        if (field.contains(',') || field.contains('"'))
            field = '"' + field.replace("\"","\"\"") + '"';
        escaped << field;
    }
    return escaped.join(',');
}

// One physical line per record. Reject unfinished or misplaced quotes.
QStringList TraceStore::csvSplit(const QString &line)
{
    QStringList out;
    QString field;
    bool quoted = false, closed = false;
    for (int i=0; i<line.size(); ++i) {
        const QChar ch = line[i];
        if (quoted) {
            if (ch != '"') field += ch;
            else if (i+1 < line.size() && line[i+1]=='"') { field += ch; ++i; }
            else { quoted = false; closed = true; }
        } else if (ch==',') {
            out << field;
            field.clear();
            closed = false;
        } else if (closed) return {};
        else if (ch=='"') {
            if (!field.isEmpty()) return {};
            quoted = true;
        } else field += ch;
    }
    if (quoted) return {};
    out << field;
    return out;
}

bool TraceStore::appendRecord(const QString &path, const TraceRecord &rec, QString *error)
{
    const QString problem = validateRow(rec.toRow());
    if (error) *error = problem;
    if (!problem.isEmpty()) return false;
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        QByteArray bytes;
        if (!file.size()) bytes = QByteArray::fromHex("efbbbf")+csvJoin(TraceHeader::rawTitles()).toUtf8()+"\r\n";
        bytes += csvJoin(rec.toRow()).toUtf8()+"\r\n";
        if (file.write(bytes)==bytes.size() && file.flush()) return true;
    }
    if (error) *error = file.errorString();
    return false;
}

QVector<TraceRecord> TraceStore::readAll(const QString &path, int *skipped, QString *error)
{
    if (error) error->clear();
    if (skipped) *skipped = 0;
    QVector<TraceRecord> records;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return records;
    }
    bool first=true;
    while (!file.atEnd()) {
        QByteArray bytes=file.readLine();
        if (first && bytes.startsWith("\xef\xbb\xbf")) bytes.remove(0,3);
        while (bytes.endsWith('\n') || bytes.endsWith('\r')) bytes.chop(1);
        if (bytes.trimmed().isEmpty()) continue;
        const QString line=QString::fromUtf8(bytes);
        const auto fields=csvSplit(line);
        if (first) {
            first=false;
            if (line==csvJoin(TraceHeader::rawTitles())) continue;
        }
        if (line.toUtf8()!=bytes || !validateRow(fields).isEmpty()) {
            if (skipped) ++*skipped;
            continue;
        }
        records.append(TraceRecord::fromRow(fields));
    }
    if (file.error()!=QFile::NoError && error) *error=file.errorString();
    return records;
}

QString TraceStore::validateRow(const QStringList &f)
{
    using namespace TraceCol;
    if (f.size()!=Count) return QObject::tr("Expected %1 columns but found %2.").arg(Count).arg(f.size());
    if (f[Result]!=RESULT_NG && f[Result]!=RESULT_OK) return QObject::tr("Result must be OK or NG.");
    if (f[Result]==RESULT_NG && f[Defect].trimmed().isEmpty())
        return QObject::tr("An NG record must carry a defect code.");
    if (f[Result]==RESULT_OK && !f[Defect].isEmpty())
        return QObject::tr("An OK record must not carry a defect code.");
    bool ok=false;
    const int cycle=f[CycleMs].toInt(&ok);
    if (!ok || cycle<0) return QObject::tr("Cycle time must be a non-negative integer.");
    for (int i=0;i<Count;++i)
        if ((i<Result && f[i].trimmed().isEmpty()) || f[i].contains('\r') || f[i].contains('\n'))
            return QObject::tr("Invalid field %1.").arg(i+1);
    return {};
}

QString TraceStore::makeUid(const QString &batchId, int seq)
{
    return QStringLiteral("%1-%2").arg(batchId).arg(seq,6,10,QChar('0'));
}
