#include "DataFormat.h"
#include <QSaveFile>
#include "AlarmManager.h"

#include <QFile>
#include <QTextStream>
#include <QLatin1String>

AlarmManager::AlarmManager() : m_nextId(1) {}

int AlarmManager::raise(AlarmLevel level, AlarmKind kind,
                        const QString &code, const QString &description)
{
    Alarm a;
    a.id = m_nextId++;
    a.batch = m_batch;
    a.level = level;
    a.kind = kind;
    a.code = code;
    a.description = description;
    a.raised = QDateTime::currentDateTime();
    m_alarms.append(a);
    return a.id;
}

bool AlarmManager::acknowledge(int id, const QString &operatorName)
{
    if (operatorName.trimmed().isEmpty()) return false;
    for (Alarm &a : m_alarms) {
        if (a.id == id && !a.acked) {
            a.acked = true;
            a.ackBy = operatorName.trimmed();
            a.ackTime = QDateTime::currentDateTime();
            return true;
        }
    }
    return false;
}

// ============================================================================
bool AlarmManager::hasUnacknowledgedError() const
{
    for (const Alarm &a : m_alarms)
        if (a.level==AlarmLevel::Error && !a.acked) return true;
    return false;
}

QVector<int> AlarmManager::unacknowledgedErrorIds() const
{
    QVector<int> ids;
    for (const Alarm &a : m_alarms)
        if (a.level==AlarmLevel::Error && !a.acked) ids.append(a.id);
    return ids;
}

const QVector<Alarm> &AlarmManager::alarms() const { return m_alarms; }
void AlarmManager::clear() { m_alarms.clear(); m_nextId = 1; }

QString AlarmManager::levelName(AlarmLevel l) const
{
    return l == AlarmLevel::Error ? QObject::tr("ERROR") : QObject::tr("WARN");
}

QString AlarmManager::kindName(AlarmKind k) const
{
    return k == AlarmKind::Device ? QObject::tr("Device Fault") : QObject::tr("Process Alarm");
}

bool AlarmManager::saveCsv(const QString &filePath, QString *error) const
{
    QSaveFile f(filePath);
    if (f.open(QIODevice::WriteOnly)) {
        QByteArray data=QByteArray::fromHex("efbbbf")+"ID,Level,Kind,Code,Description,Raised,AckBy,AckTime,Acked,Batch\n";
        for (const Alarm &a : m_alarms) {
            data+=TraceStore::csvJoin({QString::number(a.id),a.level==AlarmLevel::Error?"ERROR":"WARN",
                a.kind==AlarmKind::Device?"DEVICE":"PROCESS",a.code,a.description,
                a.raised.toString("yyyy-MM-dd hh:mm:ss"),a.ackBy,a.ackTime.toString("yyyy-MM-dd hh:mm:ss"),
                a.acked?"1":"0",a.batch}).toUtf8()+"\n";
        }
        if (f.write(data)==data.size() && f.commit()) return true;
    }
    if (error) *error=f.errorString();
    return false;
}

int AlarmManager::loadCsv(const QString &filePath, QString *error)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QObject::tr("Cannot read alarm file: %1").arg(filePath);
        return 0;
    }
    QTextStream in(&f); in.setCodec("UTF-8");
    int count = 0; bool first = true;
    while (!in.atEnd()) {
        QString line = in.readLine();
        if (first) { first = false; continue; }
        if (line.trimmed().isEmpty()) continue;
        const QStringList c = TraceStore::csvSplit(line);
        if (c.size() < 9) continue;
        Alarm a;
        a.batch = c.value(9);
        a.id = c.at(0).toInt();
        a.level = (c.at(1) == QLatin1String("ERROR")) ? AlarmLevel::Error : AlarmLevel::Warn;
        a.kind = (c.at(2) == QLatin1String("DEVICE")) ? AlarmKind::Device : AlarmKind::Process;
        a.code = c.at(3); a.description = c.at(4);
        a.raised = QDateTime::fromString(c.at(5), QLatin1String("yyyy-MM-dd hh:mm:ss"));
        a.ackBy = c.at(6);
        a.ackTime = QDateTime::fromString(c.at(7), QLatin1String("yyyy-MM-dd hh:mm:ss"));
        a.acked = (c.at(8) == QLatin1String("1"));
        m_alarms.append(a);
        if (a.id >= m_nextId) m_nextId = a.id + 1;
        ++count;
    }
    return count;
}
