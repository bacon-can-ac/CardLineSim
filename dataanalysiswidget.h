#pragma once
#include <QWidget>
#include "records.h"
class QTableWidget;
class QComboBox;
class QPushButton;
class QTimer;
class QLabel;

class DataAnalysisWidget : public QWidget {
    Q_OBJECT
public:
    explicit DataAnalysisWidget(QWidget *parent = nullptr);
private slots:
    void onGenerate();
    void onImport();
    void onExport();
    void onFilter();
    void onResetFilter();
    void onToggleRealtime(bool enabled);
    void appendRealtimeRow();
private:
    void replaceRows(const Rows &rows);
    bool matches(const QStringList &row) const;
    void displayRow(const QStringList &row);
    void updateStats();
    Rows allRows, visible;
    QString result, process, device;
    int failures = 0;
    QTableWidget *table;
    QComboBox *results, *processes, *devices;
    QPushButton *live;
    QTimer *timer;
    QLabel *metrics[4];
};
