#ifndef ALARMMANAGER_H
#define ALARMMANAGER_H

// ============================================================================
// AlarmManager.h  --  Alarm & Acknowledge (CONTROL / COMPLIANCE layer)
// ----------------------------------------------------------------------------
// Two distinct event classes (a core exam point):
//   * Process Alarm  : a single-card NG, does NOT stop the batch.
//   * Device Fault   : comm loss / laser error, STOPS the batch -> Fault state.
// Unacknowledged ERROR alarms block device reset -- a real safety design.
// ============================================================================

#include <QString>
#include <QVector>
#include <QDateTime>

enum class AlarmLevel { Warn, Error };
enum class AlarmKind  { Process, Device };

struct Alarm
{
    QString batch;
    int id = 0;
    AlarmLevel level = AlarmLevel::Warn;
    AlarmKind kind = AlarmKind::Process;
    QString code;
    QString description;
    QDateTime raised;
    QString ackBy;
    QDateTime ackTime;
    bool acked = false;
};

class AlarmManager
{
public:
    AlarmManager();
    void setBatch(const QString &id) { m_batch=id; }

    int raise(AlarmLevel level, AlarmKind kind, const QString &code,
              const QString &description);
    bool acknowledge(int id, const QString &operatorName);
    bool hasUnacknowledgedError() const;
    QVector<int> unacknowledgedErrorIds() const;

    const QVector<Alarm> &alarms() const;
    void clear();
    QString levelName(AlarmLevel l) const;   // translated
    QString kindName(AlarmKind k) const;     // translated

    // CSV persist: code,level,kind,desc,raised,ackBy,ackTime,acked
    bool saveCsv(const QString &filePath, QString *error = nullptr) const;
    int  loadCsv(const QString &filePath, QString *error = nullptr);

private:
    QVector<Alarm> m_alarms;
    QString m_batch;
    int m_nextId = 1;
};

#endif // ALARMMANAGER_H
