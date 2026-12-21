#pragma once
#include "CardLog.h"
#include "AlarmManager.h"

class ProductionController : public QObject {
    Q_OBJECT
public:
    enum State { Idle, Preparing, Running, Pausing, Paused, Draining, Stopped, Fault, Estop, Finished };
    Q_ENUM(State)
    explicit ProductionController(const QString &root,QObject *parent=nullptr);
    State state() const { return current; }
    bool active() const { return current==Running || current==Pausing || current==Draining; }
    bool editable() const { return current==Idle || current==Finished || current==Stopped; }
    const Pipeline &data() const { return p; }
    const AlarmManager &alarms() const { return alarm; }
    bool manual() const { return manualMode; }
    int jogIndex() const { return jogStep; }
    QString faultStation() const { return failedStation; }
    bool pending() const { return journal.pending(); }
    bool start(const Recipe &r,const QString &device);
    bool recover(bool accept);
    bool acknowledge(int id,const QString &name);
    bool setManual(bool enabled);
    bool jog(int step);
    void audit(const QString &text);
    bool exportBatch();
    QString stateText() const;
    RecipeManager recipes;
public slots:
    void pause();
    void resume();
    void stop();
    void drain();
    void estop();
    void reset();
    void injectFault(int index);
signals:
    void stateChanged();
    void updated();
    void alarmsChanged();
    void completedCard(const TraceRecord &row);
    void operationRecorded(const TraceRecord &row);
    void message(const QString &text,const QString &color);
private slots:
    void tick();
private:
    Pipeline p;
    State current=Idle;
    CardLog journal;
    AlarmManager alarm;
    QTimer timer, jogTimer;
    bool manualMode=false, drainOnly=false;
    int jogStep=-1;
    QString failedStation;
    bool transitionTo(State to);
    void end(State to,const QString &reason);
    void save();
    void fileFault(const QString &reason);
    void notify(const QString &text,const QString &color="#465e78");
    void raiseError(const QString &code,const QString &message);
    bool persistAlarms();
};
