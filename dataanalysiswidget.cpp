#include "dataanalysiswidget.h"
#include <QtWidgets>

DataAnalysisWidget::DataAnalysisWidget(QWidget *parent) : QWidget(parent)
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(18,16,18,18);
    layout->setSpacing(14);
    auto stats = new QHBoxLayout;
    const QStringList titles{tr("Records"),tr("Passed (OK)"),tr("Failed (NG)"),tr("Yield")};
    const QStringList colors{"#192e45","#077653","#bc3043","#1557b4"};
    for (int i=0; i<4; ++i) {
        auto box = new QGroupBox(titles[i]);
        metrics[i] = new QLabel;
        metrics[i]->setObjectName("metric");
        metrics[i]->setStyleSheet("color:"+colors[i]);
        (new QVBoxLayout(box))->addWidget(metrics[i]);
        stats->addWidget(box);
    }
    layout->addLayout(stats);
    auto filters = new QHBoxLayout;
    auto combo = [filters](const QString &name) {
        filters->addWidget(new QLabel(name));
        auto box = new QComboBox;
        box->addItem(tr("All"));
        filters->addWidget(box,1);
        return box;
    };
    results = combo(tr("Result"));
    results->addItems({"OK","NG"});
    processes = combo(tr("Process"));
    devices = combo(tr("Device"));
    auto apply = new QPushButton(tr("Filter"));
    apply->setObjectName("primary");
    auto reset = new QPushButton(tr("Reset"));
    filters->addWidget(apply);
    filters->addWidget(reset);
    layout->addLayout(filters);
    auto ops = new QHBoxLayout;
    auto generate = new QPushButton(tr("Generate sample data"));
    auto importBtn = new QPushButton(tr("Import CSV"));
    auto exportBtn = new QPushButton(tr("Export results"));
    live = new QPushButton(tr("Live updates: off"));
    live->setCheckable(true);
    ops->addWidget(generate);
    ops->addWidget(importBtn);
    ops->addWidget(exportBtn);
    ops->addStretch();
    ops->addWidget(live);
    layout->addLayout(ops);

    table = new QTableWidget(0,Records::Width);
    table->setObjectName("records");
    table->setHorizontalHeaderLabels(Records::headers());
    auto head = table->horizontalHeader();
    head->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    head->setSectionResizeMode(QHeaderView::Stretch);
    head->setSectionResizeMode(0,QHeaderView::Fixed);
    head->resizeSection(0,205);
    head->setMinimumSectionSize(125);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(34);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setShowGrid(true);
    layout->addWidget(table,1);

    timer = new QTimer(this);
    timer->setInterval(1000);
    connect(generate,&QPushButton::clicked,this,&DataAnalysisWidget::onGenerate);
    connect(importBtn,&QPushButton::clicked,this,&DataAnalysisWidget::onImport);
    connect(exportBtn,&QPushButton::clicked,this,&DataAnalysisWidget::onExport);
    connect(apply,&QPushButton::clicked,this,&DataAnalysisWidget::onFilter);
    connect(reset,&QPushButton::clicked,this,&DataAnalysisWidget::onResetFilter);
    connect(live,&QPushButton::toggled,this,&DataAnalysisWidget::onToggleRealtime);
    connect(timer,&QTimer::timeout,this,&DataAnalysisWidget::appendRealtimeRow);
    replaceRows({});
}

void DataAnalysisWidget::replaceRows(const Rows &rows)
{
    live->setChecked(false);
    allRows = rows;
    devices->clear();
    processes->clear();
    devices->addItems({tr("All"),"XW1600-01","XWP8600-01"});
    processes->addItem(tr("All"));
    processes->addItems(Records::processes());
    // 保留文件中额外的设备和工序，让自定义数据同样可筛选。
    for (const auto &row : allRows) {
        if (devices->findText(row[Records::Device])<0) devices->addItem(row[Records::Device]);
        if (processes->findText(row[Records::Process])<0) processes->addItem(row[Records::Process]);
    }
    onResetFilter();
}

void DataAnalysisWidget::onGenerate()
{
    Rows sample;
    auto t = QDateTime::currentDateTime().addSecs(-600);
    for (int i=0; i<100; ++i) sample.append(Records::generate(t.addSecs(i*6)));
    const QString path=QCoreApplication::applicationDirPath()+"/data.csv";
    const QString error=Records::save(path,sample);
    if (!error.isEmpty()) { QMessageBox::warning(this,tr("Export results"),error); return; }
    replaceRows(sample);
    QMessageBox::information(this,tr("Done"),tr("Generated 100 records."));
}

void DataAnalysisWidget::onImport()
{
    auto path = QFileDialog::getOpenFileName(this,tr("Import CSV"),{},tr("CSV files (*.csv)"));
    if (path.isEmpty()) return;
    Rows rows;
    QString error = Records::load(path,rows);
    if (!error.isEmpty()) {
        QMessageBox::warning(this,tr("Import failed"),error);
        return;
    }
    replaceRows(rows);
    QMessageBox::information(this,tr("Done"),tr("Imported %1 records.").arg(rows.size()));
}

void DataAnalysisWidget::onExport()
{
    if (visible.isEmpty()) {
        QMessageBox::information(this,tr("Export results"),tr("No records to export."));
        return;
    }
    const Rows snapshot = visible;
    auto path = QFileDialog::getSaveFileName(this,tr("Export results"),"result.csv",tr("CSV files (*.csv)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(".csv",Qt::CaseInsensitive)) {
        QMessageBox::warning(this,tr("Export results"),tr("Use a .csv file name."));
        return;
    }
    QString error = Records::save(path,snapshot);
    if (!error.isEmpty()) QMessageBox::warning(this,tr("Export failed"),error);
    else QMessageBox::information(this,tr("Done"),tr("Exported %1 records.").arg(snapshot.size()));
}

bool DataAnalysisWidget::matches(const QStringList &row) const
{
    return (result.isEmpty() || row[Records::Result]==result)
        && (process.isEmpty() || row[Records::Process]==process)
        && (device.isEmpty() || row[Records::Device]==device);
}

void DataAnalysisWidget::onFilter()
{
    // 仅点击筛选时更新生效条件，未提交的下拉框修改不会影响实时追加。
    result = results->currentIndex() ? results->currentText() : QString();
    process = processes->currentIndex() ? processes->currentText() : QString();
    device = devices->currentIndex() ? devices->currentText() : QString();
    visible.clear();
    failures = 0;
    table->setUpdatesEnabled(false);
    table->setRowCount(0);
    for (const auto &row : allRows)
        if (matches(row)) displayRow(row);
    table->setUpdatesEnabled(true);
    table->scrollToTop();
    updateStats();
}

void DataAnalysisWidget::onResetFilter()
{
    for (auto combo : {results,processes,devices}) combo->setCurrentIndex(0);
    onFilter();
}

void DataAnalysisWidget::onToggleRealtime(bool enabled)
{
    if (enabled) timer->start();
    else timer->stop();
    live->setText(enabled ? tr("Live updates: on") : tr("Live updates: off"));
}

void DataAnalysisWidget::appendRealtimeRow()
{
    const auto row = Records::generate(QDateTime::currentDateTime());
    allRows.append(row);
    if (!matches(row)) return;
    displayRow(row);
    updateStats();
    table->scrollToBottom();
}

void DataAnalysisWidget::displayRow(const QStringList &row)
{
    visible.append(row);
    int index = table->rowCount();
    table->insertRow(index);
    bool ng = row[Records::Result]=="NG";
    if (ng) ++failures;
    for (int c=0; c<Records::Width; ++c) {
        auto cell = new QTableWidgetItem(row[c]);
        cell->setToolTip(row[c]);
        if (ng) {
            cell->setBackground(QColor("#ffebeb"));
            if (c==Records::Error) { auto font=cell->font(); font.setBold(true); cell->setFont(font); }
            if (c>=Records::Result) cell->setForeground(QColor("#c62828"));
        } else if (c==Records::Result) cell->setForeground(QColor("#087653"));
        table->setItem(index,c,cell);
    }
}

void DataAnalysisWidget::updateStats()
{
    int total = visible.size();
    int passed = total - failures;
    double rate = total ? passed * 100.0 / total : 0.0;
    metrics[0]->setText(QString::number(total));
    metrics[1]->setText(QString::number(passed));
    metrics[2]->setText(QString::number(failures));
    metrics[3]->setText(QString::number(rate,'f',1)+"%");
}

