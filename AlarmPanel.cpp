#include "AlarmPanel.h"
#include "ProductionController.h"
#include <QtWidgets>

AlarmPanel::AlarmPanel(ProductionController *c):controller(c)
{
    auto layout=new QVBoxLayout(this);
    auto row=new QHBoxLayout;
    auto user=new QLineEdit("OP01");
    user->setMaxLength(40);
    auto ack=new QPushButton(tr("Acknowledge selected"));
    ack->setObjectName("primary");
    auto status=new QLabel(tr("Unacknowledged equipment errors block reset."));
    row->addWidget(status,1);
    row->addWidget(new QLabel(tr("Operator")));
    row->addWidget(user);
    row->addWidget(ack);
    layout->addLayout(row);
    table=new QTableWidget(0,9);
    table->setHorizontalHeaderLabels({tr("ID"),tr("Level"),tr("Code"),tr("Description"),tr("Raised"),
                                     tr("Status"),tr("Operator"),tr("Acknowledged at"),tr("Batch")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setDefaultSectionSize(108);
    table->setColumnWidth(0,56); table->setColumnWidth(1,80); table->setColumnWidth(3,445);
    table->setColumnWidth(4,175); table->setColumnWidth(7,175); table->setColumnWidth(8,240);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(table);
    connect(c,&ProductionController::alarmsChanged,this,&AlarmPanel::refresh);
    connect(ack,&QPushButton::clicked,this,[=]{
        int i=table->currentRow();
        if (i<0 || !c->acknowledge(table->item(i,0)->text().toInt(),user->text()))
            status->setText(tr("Select a pending alarm and enter your name. Check write access."));
        else status->setText(tr("Acknowledgement saved."));
    });
    refresh();
}

void AlarmPanel::refresh()
{
    const auto &rows=controller->alarms().alarms();
    table->setRowCount(rows.size());
    for (int i=0;i<rows.size();++i) {
        const auto &a=rows[i];
        QStringList fields={QString::number(a.id),a.level==AlarmLevel::Error?"ERROR":"WARN",a.code,
            a.description,a.raised.toString("yyyy-MM-dd HH:mm:ss"),a.acked?tr("Confirmed"):tr("Pending"),
            a.ackBy,a.ackTime.toString("yyyy-MM-dd HH:mm:ss"),a.batch};
        for (int j=0;j<fields.size();++j) {
            auto cell=new QTableWidgetItem(fields[j]);
            cell->setToolTip(fields[j]);
            cell->setBackground(QColor(a.acked?"#eff2f6":"#fff3cd"));
            if (j==1) cell->setForeground(QColor(a.level==AlarmLevel::Error?"#c42c41":"#995408"));
            table->setItem(i,j,cell);
        }
    }
    if (!rows.isEmpty()) table->selectRow(rows.size()-1);
}
