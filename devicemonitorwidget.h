#pragma once
#include "ProductionController.h"
#include <QtWidgets>
class StationWidget;

class DeviceMonitorWidget : public QWidget {
    Q_OBJECT
public:
    explicit DeviceMonitorWidget(ProductionController *control);
    void restoreForm();
    QString currentRecipe() const;
signals:
    void headerChanged();
private:
    ProductionController *c;
    QTableWidget *devices;
    QComboBox *recipe,*card,*mode,*operation;
    QSpinBox *count,*cycle,*rate;
    QVector<QCheckBox*> checks;
    QVector<StationWidget*> stations;
    QVector<QLabel*> metrics,lights;
    QLabel *summary,*batch,*slow,*okBox,*ngBox;
    QProgressBar *progress;
    QTextEdit *log;
    QPushButton *start,*pause,*resume,*stop,*drain,*reset,*estop,*inject,*save,*jog,*exportCsv;
    Recipe form() const;
    bool updating=false;
    void apply(const Recipe &r);
    void updateActions();
    void refresh();
    void appendLog(const QString &text,const QString &color="#49617b");
    QWidget *counters();
    QWidget *conveyor();
    QWidget *settings();
    QWidget *events();
    QWidget *deviceList();
    QLayout *controls();
};
