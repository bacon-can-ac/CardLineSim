#include "tracequerywidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QFile>
#include <QMessageBox>
#include <QFileInfo>
#include <QColor>
#include <QObject>

TraceQueryWidget::TraceQueryWidget(QWidget *parent) : QWidget(parent)
{
    m_queryEdit = new QLineEdit(this);
    m_queryEdit->setPlaceholderText(tr("Enter card UID or batch ID prefix..."));
    QPushButton *queryBtn = new QPushButton(tr("Query"), this);
    QPushButton *allBtn = new QPushButton(tr("Show All"), this);
    QPushButton *loadBtn = new QPushButton(tr("Load Trace Log"), this);
    connect(queryBtn, &QPushButton::clicked, this, &TraceQueryWidget::onQuery);
    connect(allBtn, &QPushButton::clicked, this, &TraceQueryWidget::onShowAll);
    connect(loadBtn, &QPushButton::clicked, this, &TraceQueryWidget::loadTraceLog);
    connect(m_queryEdit, &QLineEdit::returnPressed, this, &TraceQueryWidget::onQuery);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(TraceCol::Count);
    m_table->setHorizontalHeaderLabels(TraceHeader::titles());
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setWordWrap(false);
    m_table->verticalHeader()->setVisible(false);
    // Keep the on-disk order while putting UID, process and verdict side by side.
    auto *header=m_table->horizontalHeader();
    int visual=0;
    for (auto c:{TraceCol::Uid, TraceCol::Process, TraceCol::Result, TraceCol::Defect, TraceCol::Time})
        header->moveSection(header->visualIndex(c),visual++);
    m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setColumnWidth(TraceCol::Uid,fontMetrics().horizontalAdvance("261218-123456789-abcdef-000001")+36);
    m_table->setColumnWidth(TraceCol::Batch,fontMetrics().horizontalAdvance("261218-123456789-abcdef")+32);
    m_table->setColumnWidth(TraceCol::Time,fontMetrics().horizontalAdvance("2026-12-18 10:00:00")+28);
    m_table->setColumnWidth(TraceCol::Result,90);
    m_table->setColumnWidth(TraceCol::Process,280);
    m_table->setColumnWidth(TraceCol::Defect,135);

    m_stats = new QLabel(tr("Total 0 | OK 0 | NG 0 | Yield 0.0%"), this);
    m_status = new QLabel(tr("Ready."), this);

    QHBoxLayout *top = new QHBoxLayout();
    top->addWidget(new QLabel(tr("Search:"), this));
    top->addWidget(m_queryEdit, 1);
    top->addWidget(queryBtn);
    top->addWidget(allBtn);
    top->addWidget(loadBtn);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(top);
    root->addWidget(m_stats);
    root->addWidget(m_table, 1);
    root->addWidget(m_status);
}

void TraceQueryWidget::setTraceFile(const QString &path) { m_traceFile = path; }
int TraceQueryWidget::rowCount() const { return m_all.size(); }
QVector<TraceRecord> TraceQueryWidget::records() const { return m_all; }

void TraceQueryWidget::loadTraceLog()
{
    if (!QFile::exists(m_traceFile)) {
        showStatus(tr("Trace log not found: %1").arg(m_traceFile));
        return;
    }
    int skipped = 0;
    QString error;
    m_all = TraceStore::readAll(m_traceFile, &skipped, &error);
    onQuery();
    if (!error.isEmpty()) { showStatus(error); return; }
    if (m_table->rowCount()==0 && !m_queryEdit->text().trimmed().isEmpty()) return;
    showStatus(tr("Loaded %1 records%2.")
               .arg(m_table->rowCount())
               .arg(skipped > 0 ? tr(" (%1 malformed rows skipped)").arg(skipped) : QLatin1String("")));
}

void TraceQueryWidget::appendRecord(const TraceRecord &rec)
{
    m_all.append(rec);
    const auto key=m_queryEdit->text().trimmed();
    if (!key.isEmpty() && !rec.uid.contains(key,Qt::CaseInsensitive) &&
        !rec.batchId.contains(key,Qt::CaseInsensitive)) return;
    appendTableRow(rec);
    refreshStats();
    showStatus(tr("Loaded %1 records%2.").arg(m_table->rowCount()).arg(""));
}

void TraceQueryWidget::refreshStats()
{
    int ok = 0, ng = 0;
    const int total=m_table->rowCount();
    for (int i=0;i<total;++i) {
        if (m_table->item(i,TraceCol::Result)->text()==RESULT_OK) ++ok;
        else ++ng;
    }
    const double yieldRate = total > 0 ? 100.0 * ok / total : 0.0;
    m_stats->setText(tr("Total %1 | OK %2 | NG %3 | Yield %4%")
                     .arg(total).arg(ok).arg(ng).arg(yieldRate, 0, 'f', 1));
}

void TraceQueryWidget::fillTable(const QVector<TraceRecord> &rows)
{
    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const QStringList f = rows.at(i).toRow();
        // display process with translated label, others raw
        for (int c = 0; c < TraceCol::Count && c < f.size(); ++c) {
            QString val = f.at(c);
            if (c == TraceCol::Process) val = ProcessCode::label(val);
            QTableWidgetItem *cell = new QTableWidgetItem(val);
            cell->setToolTip(val);
            if (rows.at(i).result == QLatin1String(RESULT_NG))
                cell->setBackground(QColor("#ffcdd2"));
            m_table->setItem(i, c, cell);
        }
    }
}

void TraceQueryWidget::appendTableRow(const TraceRecord &rec)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    const QStringList f = rec.toRow();
    for (int c = 0; c < TraceCol::Count && c < f.size(); ++c) {
        QString val = f.at(c);
        if (c == TraceCol::Process) val = ProcessCode::label(val);
        QTableWidgetItem *cell = new QTableWidgetItem(val);
        cell->setToolTip(val);
        if (rec.result == QLatin1String(RESULT_NG))
            cell->setBackground(QColor("#ffcdd2"));
        m_table->setItem(row, c, cell);
    }
    m_table->scrollToBottom();
}

void TraceQueryWidget::setSearch(const QString &key)
{
    m_queryEdit->setText(key);
    onQuery();
}

void TraceQueryWidget::onQuery()
{
    const QString key = m_queryEdit->text().trimmed();
    if (key.isEmpty()) { fillTable(m_all); refreshStats(); showStatus(tr("Showing all records.")); return; }
    QVector<TraceRecord> result;
    for (const TraceRecord &r : m_all) {
        if (r.uid.contains(key, Qt::CaseInsensitive) ||
            r.batchId.contains(key, Qt::CaseInsensitive))
            result.append(r);
    }
    fillTable(result);
    refreshStats();
    if (result.isEmpty())
        showStatus(tr("No trace records match \"%1\".").arg(key));
    else
        showStatus(tr("Found %1 records matching \"%2\".").arg(result.size()).arg(key));
}

void TraceQueryWidget::onShowAll()
{
    m_queryEdit->clear();
    fillTable(m_all);
    refreshStats();
    showStatus(tr("Showing all records."));
}

void TraceQueryWidget::showStatus(const QString &msg) { m_status->setText(msg); }
