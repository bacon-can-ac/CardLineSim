#include "ProductionController.h"

ProductionController::ProductionController(const QString &root,QObject *parent)
    : QObject(parent), recipes(root+"/config"), journal(root)
{
    connect(&timer,&QTimer::timeout,this,&ProductionController::tick);
    timer.setTimerType(Qt::PreciseTimer);
    jogTimer.setSingleShot(true);
    connect(&jogTimer,&QTimer::timeout,this,[this]{jogStep=-1; emit updated();});
    if (QFile::exists(journal.path("alarms.csv"))) {
        QString problem;
        alarm.loadCsv(journal.path("alarms.csv"),&problem);
        if (!problem.isEmpty()) recipes.warnings<<problem;
        if (alarm.hasUnacknowledgedError()) transitionTo(Fault);
    }
}

QString ProductionController::stateText() const
{
    switch (current) {
    case Idle: return tr("Idle");
    case Preparing: return tr("Preparing");
    case Running: return tr("Running");
    case Pausing: return tr("Pausing");
    case Paused: return tr("Paused");
    case Draining: return tr("Draining");
    case Stopped: return tr("Stopped");
    case Fault: return tr("Fault");
    case Estop: return tr("E-Stop");
    case Finished: return tr("Completed");
    }
    return {};
}

bool ProductionController::transitionTo(State to)
{
    if (to==current) return false;
    bool legal=to==Estop || to==Fault;
    switch (current) {
    case Idle: legal|=to==Preparing; break;
    case Preparing: legal|=to==Running || to==Paused; break;
    case Running: legal|=to==Pausing || to==Draining || to==Stopped || to==Finished; break;
    case Pausing: legal|=to==Paused || to==Stopped || to==Finished; break;
    case Paused: legal|=to==Running || to==Draining || to==Stopped || to==Idle; break;
    case Draining: legal|=to==Stopped || to==Finished; break;
    case Fault: case Estop: case Stopped: case Finished: legal|=to==Idle; break;
    }
    if (!legal) return false;
    current=to;
    if (!active()) timer.stop();
    if (to==Fault || to==Estop) { jogTimer.stop(); jogStep=-1; }
    emit stateChanged();
    return true;
}

void ProductionController::notify(const QString &text,const QString &color)
{
    emit message(text,color);
}

void ProductionController::audit(const QString &text)
{
    if (!journal.audit(p.batch,text)) notify(journal.error,"#c62828");
    notify(text);
}

bool ProductionController::start(const Recipe &r,const QString &device)
{
    if (!editable() || manualMode || pending() || !r.valid() || !RecipeManager::devices().contains(device)
        || alarm.hasUnacknowledgedError()) return false;
    if (current!=Idle) transitionTo(Idle);
    const auto id=QDateTime::currentDateTime().toString("yyMMdd-HHmmsszzz")+"-"+QUuid::createUuid().toString(QUuid::Id128).left(6);
    p.init(r,id,device);
    alarm.setBatch(id);
    drainOnly=false;
    timer.setInterval(r.cycle);
    transitionTo(Preparing);
    p.transfer(true);
    if (!journal.checkpoint(p,false,false)) { fileFault(journal.error); return false; }
    transitionTo(Running);
    timer.start();
    audit(tr("Batch %1 started on %2 / %3 / %4 cards.").arg(id,device,r.id).arg(r.target));
    emit updated();
    return true;
}

void ProductionController::tick()
{
    if (!active()) return;
    // 先用副本推进，整拍落盘成功后再更新屏幕和计数。
    Pipeline next=p;
    const auto frame=next.work();
    if (!journal.writeFrame(frame)) { fileFault(journal.error); return; }
    p=next;
    for (const auto &op:frame.operations) emit operationRecorded(op);
    const auto &card=frame.finished;
    if (!card.uid.isEmpty()) {
        emit completedCard(card);
        if (card.result==RESULT_NG) {
            const auto detail=card.uid+"  "+recipes.describe(card.defectCode);
            alarm.raise(AlarmLevel::Warn,AlarmKind::Process,card.defectCode,detail);
            emit alarmsChanged();
            notify("NG   "+card.defectCode+"   "+detail,"#c62828");
            if (!persistAlarms()) { fileFault(tr("Cannot save alarms.")); return; }
        } else notify("OK   "+card.uid,"#087858");
    }
    if (!active()) return;
    if (current!=Pausing) p.transfer(current==Running);
    if (!p.wip() && (p.done()==p.recipe.target || current==Draining)) {
        end(p.done()==p.recipe.target ? Finished : Stopped,"DRAIN");
        return;
    }
    if (current==Pausing && p.settled()) {
        transitionTo(Paused);
        audit(tr("Paused. Cards held in position."));
    }
    save();
    emit updated();
}

void ProductionController::save()
{
    if (!journal.checkpoint(p,drainOnly,false)) fileFault(journal.error);
}

void ProductionController::pause()
{
    if (current==Running) transitionTo(Pausing);
}

void ProductionController::resume()
{
    if (current!=Paused) return;
    p.transfer(!drainOnly);
    transitionTo(drainOnly ? Draining : Running);
    timer.start(p.recipe.cycle);
    audit(tr("Resumed."));
    save();
    emit updated();
}

void ProductionController::drain()
{
    if (current!=Running && current!=Paused) return;
    drainOnly=true;
    if (current==Paused) { resume(); return; }
    transitionTo(Draining);
    audit(tr("Feed disabled. Finishing cards already issued."));
    save();
}

void ProductionController::stop()
{
    if (active() || current==Paused) end(Stopped,"STOP");
}

void ProductionController::estop()
{
    if (current!=Estop) end(Estop,"ESTOP");
}

void ProductionController::end(State to,const QString &reason)
{
    timer.stop();
    auto rows=p.clear(reason);
    transitionTo(to);
    if (!journal.discard(rows)) notify(journal.error,"#c62828");
    if (!journal.checkpoint(p,false,true)) notify(journal.error,"#c62828");
    const QString text=tr("%1  /  OK %2   NG %3   Interrupted %4").arg(stateText()).arg(p.ok).arg(p.ng).arg(p.interrupted);
    notify(text,to==Finished ? "#087858" : "#c62828");
    if (!journal.audit(p.batch,reason+" "+text)) notify(journal.error,"#c62828");
    emit updated();
}

bool ProductionController::persistAlarms()
{
    QString error;
    if (alarm.saveCsv(journal.path("alarms.csv"),&error)) return true;
    notify(error,"#c62828");
    return false;
}

void ProductionController::raiseError(const QString &code,const QString &text)
{
    alarm.raise(AlarmLevel::Error,AlarmKind::Device,code,text);
    persistAlarms();
    emit alarmsChanged();
    notify(text,"#c62828");
    end(Fault,code);
}

void ProductionController::fileFault(const QString &reason)
{
    raiseError("FILE",reason+" / "+recipes.describe("FILE"));
}

void ProductionController::injectFault(int index)
{
    if (!active() || index<0 || index>=p.line.size()) return;
    auto &station=p.line[index];
    failedStation=station.code;
    ++station.errors;
    raiseError("DEVICE",ProcessCode::label(station.code)+" / "+recipes.describe("DEVICE"));
}

bool ProductionController::acknowledge(int id,const QString &name)
{
    if (name.contains('\n') || name.contains('\r')) return false;
    AlarmManager backup=alarm;
    if (!alarm.acknowledge(id,name)) return false;
    if (!persistAlarms()) { alarm=backup; return false; }
    audit(tr("Alarm %1 acknowledged by %2.").arg(id).arg(name.trimmed()));
    emit alarmsChanged();
    return true;
}

void ProductionController::reset()
{
    if (active() || current==Preparing) return;
    if (alarm.hasUnacknowledgedError()) {
        QStringList ids;
        for (int id:alarm.unacknowledgedErrorIds()) ids<<QString::number(id);
        notify(tr("Acknowledge ERROR first: %1").arg(ids.join(", ")),"#c62828");
        return;
    }
    if (current==Paused) end(Stopped,"RESET");
    if (pending() && !journal.checkpoint(p,false,true)) { notify(journal.error,"#c62828"); return; }
    audit(tr("Reset. Counters cleared."));
    jogTimer.stop(); jogStep=-1;
    p=Pipeline();
    failedStation.clear();
    alarm.setBatch({});
    transitionTo(Idle);
    emit updated();
}

bool ProductionController::recover(bool accept)
{
    if (current!=Idle || !pending()) return false;
    if (!journal.restore(p,drainOnly)) {
        notify(journal.error,"#c62828");
        if (!accept) return journal.checkpoint(p,false,true);
        return false;
    }
    alarm.setBatch(p.batch);
    transitionTo(Preparing);
    transitionTo(Paused);
    if (!accept) { end(Stopped,"ABANDON"); reset(); return true; }
    audit(tr("Batch recovered. Review it before resuming."));
    emit updated();
    return true;
}

bool ProductionController::setManual(bool enabled)
{
    if (!editable()) return false;
    manualMode=enabled;
    jogTimer.stop(); jogStep=-1;
    audit(enabled ? tr("Manual mode.") : tr("Automatic mode."));
    emit updated();
    return true;
}

bool ProductionController::jog(int index)
{
    if (!manualMode || !editable() || index<0 || index>=RecipeManager::stations().size() || jogTimer.isActive()) return false;
    jogStep=index;
    jogTimer.start(450);
    audit(tr("Manual jog: %1").arg(ProcessCode::label(RecipeManager::stations().at(index))));
    emit updated();
    return true;
}

bool ProductionController::exportBatch()
{
    const auto dir=journal.path("export");
    if (p.batch.isEmpty() || !journal.exportBatch(p,dir)) {
        notify(journal.error,"#c62828"); return false;
    }
    notify(tr("Saved: %1").arg(dir+"/"+p.batch+".csv"),"#087858");
    return true;
}
