#ifndef TRACEQUERYWIDGET_H
#define TRACEQUERYWIDGET_H

#include <QWidget>
#include <QVector>
#include "DataFormat.h"

class QTableWidget;
class QLineEdit;
class QLabel;
class QPushButton;

// Tab 2: Trace query -- load trace_log.csv, query by UID / batch, NG highlight.
class TraceQueryWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TraceQueryWidget(QWidget *parent = nullptr);

    void setSearch(const QString &key);
    void setTraceFile(const QString &path);
    int rowCount() const;
    QVector<TraceRecord> records() const;

public slots:
    void loadTraceLog();       // load from file
    void appendRecord(const TraceRecord &rec); // real-time append
    void refreshStats();

private slots:
    void onQuery();
    void onShowAll();

private:
    void fillTable(const QVector<TraceRecord> &rows);
    void appendTableRow(const TraceRecord &rec);
    void showStatus(const QString &msg);

    QString m_traceFile;
    QVector<TraceRecord> m_all;
    QTableWidget *m_table;
    QLineEdit *m_queryEdit;
    QLabel *m_stats;
    QLabel *m_status;
};

#endif // TRACEQUERYWIDGET_H
