#include "mainwindow.h"
#include "devicemonitorwidget.h"
#include "tracequerywidget.h"
#include "dataanalysiswidget.h"
#include "AlarmPanel.h"
#include <QtWidgets>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    QApplication::setStyle("Fusion");
    QApplication::setFont(QFont("Microsoft YaHei UI",10));
    QFile style(":/style.qss");
    if (style.open(QIODevice::ReadOnly)) qApp->setStyleSheet(QString::fromUtf8(style.readAll()));
    setWindowTitle(tr("CardLine  /  Smart card production simulator"));
    auto root=QCoreApplication::applicationDirPath();
    auto c=new ProductionController(root,this);
    auto monitor=new DeviceMonitorWidget(c);
    auto tabs=new QTabWidget;
    setCentralWidget(tabs);
    tabs->addTab(monitor,tr("Production"));
    auto cards=new TraceQueryWidget;
    auto steps=new TraceQueryWidget;
    cards->setTraceFile(root+"/batch_log.csv");
    steps->setTraceFile(root+"/trace_log.csv");
    tabs->addTab(cards,tr("Batch trace"));
    tabs->addTab(steps,tr("Station trace"));
    auto alarms=new AlarmPanel(c);
    tabs->addTab(alarms,tr("Alarms"));
    tabs->addTab(new DataAnalysisWidget,tr("Sample analysis"));
    if (tabs->tabText(0)=="Production")
        tabs->tabBar()->setStyleSheet("QTabBar::tab {min-width:126px;}");
    auto menu=menuBar()->addMenu(tr("View"));
    for (int i=0;i<tabs->count();++i) {
        auto action=menu->addAction(tabs->tabText(i));
        connect(action,&QAction::triggered,tabs,[tabs,i]{tabs->setCurrentIndex(i);});
    }
    auto bar=addToolBar(tr("Line status"));
    bar->setMovable(false);
    bar->setContextMenuPolicy(Qt::PreventContextMenu);
    auto heading=[bar](QString text,QString name) {
        auto w=new QLabel(text);
        w->setObjectName(name); bar->addWidget(w); return w;
    };
    heading(tr("CardLine   /   Smart card line"),"brand");
    auto status=heading("","signal");
    auto recipe=heading("","header");
    auto space=new QWidget;
    space->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred); bar->addWidget(space);
    auto elapsed=heading("","header");
    auto clock=heading("","header");
    auto timer=new QTimer(this);
    auto showTime=[=]{clock->setText(QDateTime::currentDateTime().toString("yyyy-MM-dd    HH:mm:ss"));};
    connect(timer,&QTimer::timeout,this,showTime);
    showTime(); timer->start(1000);
    auto update=[=]{
        using C=ProductionController;
        auto state=c->state();
        QString color=state==C::Fault || state==C::Estop ? "#ff8392" : state==C::Running ? "#68c3ff" :
            state==C::Finished ? "#66e3b5" : state==C::Idle ? "#c4d3e4" : "#ffcb64";
        status->setStyleSheet("color:"+color);
        status->setText(QStringLiteral("●   ")+c->stateText());
        recipe->setText(tr("Recipe   %1").arg(monitor->currentRecipe()));
        elapsed->setText(tr("Run time   %1").arg(QTime(0,0).addMSecs(c->data().elapsed).toString("HH:mm:ss")));
    };
    connect(monitor,&DeviceMonitorWidget::headerChanged,this,update);
    update();
    auto refresh=bar->addAction(tr("Batch CSV"));
    connect(refresh,&QAction::triggered,this,[=]{
        tabs->setCurrentWidget(cards);
        cards->loadTraceLog();
        cards->setSearch(c->data().batch);
    });
    auto emergency=bar->addAction(tr("E-Stop"));
    emergency->setShortcut(QKeySequence(Qt::Key_F12));
    connect(emergency,&QAction::triggered,c,&ProductionController::estop);
    auto hint=new QLabel(tr("OP01    /    %1").arg(root));
    hint->setObjectName("sub");
    statusBar()->addPermanentWidget(hint);
    auto pageChanged=[=](int i){
        statusBar()->showMessage(i==2?tr("Each row represents one operation. Use Batch trace for card totals."):tabs->tabText(i));
        if (i==1 || i==2) {
            auto w=i==1?cards:steps;
            w->setSearch(c->data().batch);
            w->loadTraceLog();
        }
    };
    connect(tabs,&QTabWidget::currentChanged,this,pageChanged);
    pageChanged(0);
    connect(c,&ProductionController::completedCard,this,[=](const TraceRecord &r){
        if (tabs->currentWidget()==cards) cards->appendRecord(r);
    });
    connect(c,&ProductionController::operationRecorded,this,[=](const TraceRecord &r){
        if (tabs->currentWidget()==steps) steps->appendRecord(r);
    });
    connect(c,&ProductionController::alarmsChanged,this,[=]{
        int errors=c->alarms().unacknowledgedErrorIds().size();
        tabs->setTabText(3,errors?tr("Alarms (%1)").arg(errors):tr("Alarms"));
        tabs->tabBar()->setTabTextColor(3,QColor(errors?"#bf3246":"#46617e"));
    });
    const auto area=QGuiApplication::primaryScreen()->availableGeometry().size();
    resize(QSize(1390,845).boundedTo(area-QSize(16,48)));
    if (c->pending() && c->state()==ProductionController::Idle) QTimer::singleShot(0,this,[=]{
        bool resume=QMessageBox::question(this,tr("Recovery"),tr("Unfinished batch found. Restore held cards? Choosing No abandons the batch."),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes)==QMessageBox::Yes;
        if (c->recover(resume) && resume) monitor->restoreForm();
        else if (resume) statusBar()->showMessage(tr("Recovery failed. Check the log. Reset to abandon the checkpoint."));
    });
}
