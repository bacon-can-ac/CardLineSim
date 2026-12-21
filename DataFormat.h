#ifndef DATAFORMAT_H
#define DATAFORMAT_H

// ============================================================================
// DataFormat.h  --  Shared traceability data contract (CORE LAYER)
// ----------------------------------------------------------------------------
// Every module speaks this one 11-column format.  Production writes it,
// analysis reads it, MES exports it.  Using named column indices everywhere
// avoids the classic "row.at(4)" magic-number bug.
//
// Data files are LANGUAGE-NEUTRAL: headers and codes are fixed English
// constants (rawTitles / process codes).  UI translation happens only at the
// presentation layer via tr() and the fault dictionary.
// ============================================================================

#include <QString>
#include <QStringList>
#include <QVector>
#include <QObject>

namespace TraceCol {
enum Index {
    Time = 0,
    Batch = 1,
    Uid = 2,
    Device = 3,
    Recipe = 4,
    Process = 5,
    Operator = 6,
    Result = 7,
    Defect = 8,
    CycleMs = 9,
    Remark = 10,
    Count = 11
};
} // namespace TraceCol

// Stable process codes stored in CSV (never translated).
namespace ProcessCode {
extern const char *MagWrite;   // "MAG_WRITE"
extern const char *IcRw;       // "IC_RW"
extern const char *LaserMark;  // "LASER_MARK"
QStringList all();
QString label(const QString &code); // translated, for UI only
} // namespace ProcessCode

// Stable result tokens.
#define RESULT_OK  "OK"
#define RESULT_NG  "NG"

namespace TraceHeader {
// Fixed English header written to CSV -- data contract, never translated.
QStringList rawTitles();
// Translated header for table display only.
QStringList titles();
} // namespace TraceHeader

// One 11-field trace row.
struct TraceRecord
{
    QString timestamp;
    QString batchId;
    QString uid;
    QString deviceId;
    QString recipe;
    QString process;
    QString operatorName;
    QString result;
    QString defectCode;
    QString cycleTimeMs;
    QString remark;

    // Returns RAW fields (no CSV escaping). toRow/fromRow are exact inverses.
    QStringList toRow() const;
    static TraceRecord fromRow(const QStringList &fields);
};

namespace TraceStore {
QString csvJoin(const QStringList &fields);
QStringList csvSplit(const QString &line);
// Append one record to a CSV file, creating a UTF-8 BOM + English header.
bool appendRecord(const QString &filePath, const TraceRecord &rec, QString *error = nullptr);
// Read all valid records; malformed rows are skipped and counted in skipped.
QVector<TraceRecord> readAll(const QString &filePath, int *skipped = nullptr, QString *error = nullptr);
// Validate an 11-field row. Returns an empty string when valid.
QString validateRow(const QStringList &fields);
// Build a UID: "<batch>-<6-digit seq>".
QString makeUid(const QString &batchId, int seq);
} // namespace TraceStore

#endif // DATAFORMAT_H
