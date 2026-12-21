#include "Pipeline.h"

static QString stamp() { return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"); }

void Station::enter(const Card &c,const QString &now)
{
    card=c;
    entered=now;
    elapsed=0;
    ready=false;
}

void Pipeline::init(const Recipe &r,const QString &id,const QString &machine)
{
    *this=Pipeline();
    recipe=r;
    batch=id;
    device=machine;
    for (const auto &code:r.steps) {
        Station s;
        s.code=code;
        line.append(s);
    }
}

void Pipeline::transfer(bool allowFeed)
{
    const QString now=stamp();
    // 从下游向上游搬运。当前拍刚进站的卡不会再次被移动。
    for (int i=line.size()-2;i>=0;--i) {
        auto &src=line[i];
        auto &dst=line[i+1];
        if (src.ready && !dst.busy()) {
            dst.enter(src.card,now);
            src.enter(Card(),{});
        }
    }
    if (!allowFeed || issued>=recipe.target || line.first().busy()) return;
    Card card;
    card.seq=++issued;
    card.uid=TraceStore::makeUid(batch,issued);
    card.started=now;
    // 按整卡抽一次不良，再分配到实际启用的源工位，避免工序越多报废率越高。
    auto rng=QRandomGenerator::global();
    if (rng->bounded(100)<recipe.ngRate)
        card.badStep=recipe.steps.at(rng->bounded(recipe.steps.size()));
    line.first().enter(card,now);
}

TraceRecord Pipeline::record(const Station &s,const QString &now) const
{
    TraceRecord r;
    r.uid=s.card.uid; r.batchId=batch; r.timestamp=now.left(19);
    r.deviceId=device; r.recipe=recipe.id; r.operatorName="OP01";
    r.process=s.code;
    const bool reject=s.code=="QA" && !s.card.badStep.isEmpty();
    r.result=reject ? RESULT_NG : RESULT_OK;
    if (reject) r.defectCode=RecipeManager::defect(s.card.badStep);
    r.cycleTimeMs=QString::number(s.elapsed);
    r.remark=reject ? "Source="+s.card.badStep : "";
    if (!reject && s.card.badStep==s.code) r.remark="Check at QA: "+RecipeManager::defect(s.code);
    return r;
}

Frame Pipeline::work()
{
    Frame frame;
    elapsed+=recipe.cycle;
    const QString now=stamp();
    for (Station &s:line) {
        if (!s.busy() || s.ready) continue;
        s.elapsed+=recipe.cycle;
        if (s.elapsed<RecipeManager::ticks(s.code)*recipe.cycle) continue;
        // 只在加工结束的瞬间计数。阻塞等待不重复写日志，也不累计加工耗时。
        s.ready=true;
        s.totalMs+=s.elapsed;
        ++s.count;
        const bool source=s.card.badStep==s.code;
        if (source) ++s.errors;
        const TraceRecord row=record(s,now);
        frame.operations.append(row);
        QString code=source ? RecipeManager::defect(s.code) : row.defectCode;
        frame.details.append(QStringList{row.uid,batch,recipe.id,s.entered,now,s.code,
            row.cycleTimeMs,source ? "NG" : row.result,code,
            code.isEmpty() ? QString() : "Defect at "+s.card.badStep,device});
        if (s.code!="QA") continue;
        if (row.result==RESULT_NG) ++ng; else ++ok;
        frame.finished=row;
        frame.finished.process=recipe.steps.join('+');
        frame.finished.cycleTimeMs=QString::number(recipe.cycle);
        frame.finished.remark="Type="+recipe.type+";Start="+s.card.started+";End="+now+";"+row.remark;
        s.enter(Card(),{});
    }
    return frame;
}

bool Pipeline::settled() const
{
    for (const auto &s:line) if (s.busy() && !s.ready) return false;
    return true;
}

QVector<QStringList> Pipeline::clear(const QString &reason)
{
    QVector<QStringList> rows;
    const QString now=stamp();
    for (auto &s:line) if (s.busy()) {
        rows.append(QStringList{s.card.uid,batch,recipe.id,s.card.started,now,s.code,
                    QString::number(s.elapsed),reason,device});
        s.enter(Card(),{});
        ++interrupted;
    }
    return rows;
}

QString Pipeline::slowest() const
{
    int longest=0;
    QString code;
    for (const auto &s:line) if (s.mean()>longest) {
        code=s.code;
        longest=s.mean();
    }
    return code;
}

// 快照保留每一个槽位、等待标识和预抽取的缺陷。恢复时不得重新抽签。
QByteArray Pipeline::snapshot() const
{
    QJsonArray stations;
    for (const auto &s:line)
        stations.append(QJsonArray{s.card.seq,s.card.started,s.card.badStep,s.entered,
                                  s.elapsed,s.ready,s.count,s.errors,s.totalMs});
    return QJsonDocument(QJsonArray{issued,ok,ng,elapsed,stations}).toJson(QJsonDocument::Compact);
}

bool Pipeline::restore(const QByteArray &bytes)
{
    const auto a=QJsonDocument::fromJson(bytes).array();
    if (a.size()!=5 || a[4].toArray().size()!=line.size()) return false;
    issued=a[0].toInt(); ok=a[1].toInt(); ng=a[2].toInt(); elapsed=a[3].toInt();
    if (ok<0 || ng<0 || ok>200 || ng>200 || issued<1 || issued>recipe.target
        || done()>=recipe.target || elapsed<0 || elapsed>2000000 || elapsed%recipe.cycle) return false;
    int next=issued;
    for (int i=0;i<line.size();++i) {
        const auto v=a[4].toArray().at(i).toArray();
        if (v.size()!=9) return false;
        auto &s=line[i];
        s.card.seq=v[0].toInt(); s.card.started=v[1].toString(); s.card.badStep=v[2].toString();
        s.entered=v[3].toString(); s.elapsed=v[4].toInt(); s.ready=v[5].toBool();
        s.count=v[6].toInt(); s.errors=v[7].toInt(); s.totalMs=v[8].toInt();
        const int duration=recipe.cycle*RecipeManager::ticks(s.code);
        if (s.elapsed<0 || s.elapsed>duration || s.elapsed%recipe.cycle || s.ready!=(s.elapsed==duration)
            || s.errors<0 || s.errors>s.count || s.count<0 || s.count>issued
            || s.count!=next-int(s.busy() && !s.ready) || s.totalMs!=duration*s.count) return false;
        if (s.busy()) {
            if (s.card.seq!=next-- || s.card.started.isEmpty() || s.entered.isEmpty()
                || (!s.card.badStep.isEmpty() && !recipe.steps.contains(s.card.badStep))) return false;
            s.card.uid=TraceStore::makeUid(batch,s.card.seq);
        } else if (s.elapsed) return false;
    }
    return next==done() && line.last().count==done() && snapshot()==bytes;
}
