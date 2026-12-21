#pragma once
#include "RecipeManager.h"
#include "DataFormat.h"

// 一个工位至多容纳一张卡。移动整张卡，不能只移动灯的状态。
struct Card {
    int seq=0;
    QString uid, started, badStep;
};

struct Station {
    QString code, entered;
    Card card;
    int elapsed=0, count=0, errors=0;
    bool ready=false;
    int totalMs=0;
    bool busy() const { return card.seq!=0; }
    int mean() const { return count ? totalMs/count : 0; }
    void enter(const Card &c, const QString &now);
};

struct Frame {
    QVector<TraceRecord> operations;
    QVector<QStringList> details;
    TraceRecord finished; // 每拍至多出一张卡
};

class Pipeline {
public:
    Recipe recipe;
    QString batch, device;
    QVector<Station> line;
    int issued=0, ok=0, ng=0, interrupted=0, elapsed=0;
    int done() const { return ok+ng; }
    int wip() const { return issued-done()-interrupted; }
    void init(const Recipe &r,const QString &id,const QString &machine);
    void transfer(bool allowFeed);
    Frame work();
    bool settled() const;
    QVector<QStringList> clear(const QString &reason);
    QString slowest() const;
    QByteArray snapshot() const;
    bool restore(const QByteArray &bytes);
private:
    TraceRecord record(const Station &s, const QString &now) const;
};
