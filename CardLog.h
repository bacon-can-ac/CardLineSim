#pragma once
#include "Pipeline.h"

class CardLog {
    Q_DECLARE_TR_FUNCTIONS(CardLog)
public:
    explicit CardLog(const QString &root);
    QString path(const QString &name) const { return base+"/"+name; }
    bool writeFrame(const Frame &frame);
    bool discard(const QVector<QStringList> &rows);
    bool audit(const QString &batch,const QString &operation);
    bool checkpoint(const Pipeline &p,bool draining,bool finished);
    bool pending() const;
    bool restore(Pipeline &p,bool &draining);
    bool exportBatch(const Pipeline &p,const QString &directory);
    QString error;
private:
    QString base;
    struct Chunk { QString name; QStringList header; QVector<QStringList> rows; };
    bool append(const QVector<Chunk> &chunks);
    bool verify(const Pipeline &p,const QVector<TraceRecord> &cards,const QVector<TraceRecord> &steps);
};
