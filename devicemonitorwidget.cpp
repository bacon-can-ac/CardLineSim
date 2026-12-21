#include "devicemonitorwidget.h"
#include "StationWidget.h"

using C=ProductionController;
static QWidget *panel()
{
    auto w=new QFrame;
    w->setObjectName("panel");
    return w;
}

static QLabel *label(const QString &text,const QString &style="sub")
{
    auto w=new QLabel(text);
    w->setObjectName(style);
    return w;
}

DeviceMonitorWidget::DeviceMonitorWidget(C *control) : c(control)
{
    // 控制条固定在滚动区域外，小屏也能随时暂停或急停。
    auto shell=new QVBoxLayout(this);
    shell->setContentsMargins(12,6,12,6);
    shell->setSpacing(6);
    auto body=new QWidget;
    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(body);
    shell->addWidget(scroll,1);
    auto root=new QVBoxLayout(body);
    root->setContentsMargins(0,0,0,0);
    root->setSpacing(6);
    root->addWidget(counters());
    root->addWidget(conveyor(),4);
    auto lower=new QHBoxLayout;
    lower->setSpacing(10);
    lower->addWidget(deviceList(),20);
    lower->addWidget(settings(),43);
    lower->addWidget(events(),37);
    root->addLayout(lower,3);
    shell->addLayout(controls());

    connect(c,&C::message,this,&DeviceMonitorWidget::appendLog);
    connect(c,&C::updated,this,&DeviceMonitorWidget::refresh);
    connect(c,&C::stateChanged,this,&DeviceMonitorWidget::refresh);
    connect(recipe,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=]{
        if (!updating && c->editable()) {
            apply(c->recipes.get(recipe->currentData().toString()));
            c->audit(tr("Recipe selected: %1").arg(recipe->currentData().toString()));
        }
    });
    connect(devices,&QTableWidget::currentCellChanged,this,[=](int row) {
        if (row>=0 && !updating) {
            appendLog(tr("Selected device  %1").arg(devices->item(row,0)->text()));
            refresh();
        }
    });
    connect(mode,QOverload<int>::of(&QComboBox::activated),this,[=](int i){ c->setManual(i==1); });
    connect(save,&QPushButton::clicked,this,[=]{
        Recipe r=form();
        r.id="R"+QDateTime::currentDateTime().toString("yyMMddHHmmsszzz");
        if (!c->recipes.save(r)) { appendLog(tr("Could not save recipe. Check permissions."),"#c62828"); return; }
        recipe->addItem(r.id,r.id);
        recipe->setCurrentIndex(recipe->count()-1);
        c->audit(tr("Recipe saved: %1").arg(r.id));
    });
    apply(c->recipes.get(recipe->currentData().toString()));
    appendLog(tr("Ready. Choose a device and set task parameters."));
    for (const auto &w:c->recipes.warnings) appendLog(w,"#c62828");
    if (c->state()==C::Fault) appendLog(tr("Check pending equipment alarms before reset."),"#c62828");
}

QWidget *DeviceMonitorWidget::counters()
{
    auto box=panel();
    auto grid=new QGridLayout(box);
    grid->setContentsMargins(16,5,16,5); grid->setVerticalSpacing(0);
    const QStringList titles{tr("Planned"),tr("Issued"),tr("In process"),tr("Completed"),tr("Passed"),
                             tr("Rejected"),tr("Yield"),tr("Scrap"),tr("Interrupted")};
    const QStringList colors{"#1c314a","#1c314a","#1d65d5","#1c314a","#008260","#c53449","#008260","#c53449","#886222"};
    for (int i=0;i<titles.size();++i) {
        grid->addWidget(label(titles[i]),0,i);
        auto value=label("0","value");
        value->setStyleSheet("color:"+colors[i]);
        metrics<<value;
        grid->addWidget(value,1,i);
        grid->setColumnStretch(i,1);
    }
    summary=label("","title");
    progress=new QProgressBar;
    progress->setTextVisible(false); progress->setFixedHeight(9);
    grid->addWidget(summary,0,9);
    grid->addWidget(progress,1,9);
    grid->setColumnStretch(9,2);
    return box;
}

QWidget *DeviceMonitorWidget::conveyor()
{
    auto box=panel();
    auto root=new QVBoxLayout(box);
    root->setContentsMargins(12,6,12,5); root->setSpacing(4);
    auto head=new QHBoxLayout;
    head->addWidget(label(tr("Production line"),"title"));
    batch=label("");
    head->addSpacing(10); head->addWidget(batch); head->addStretch();
    slow=label("");
    head->addWidget(slow);
    root->addLayout(head);
    auto row=new QHBoxLayout;
    row->setSpacing(0);
    for (int i=0;i<RecipeManager::stations().size();++i) {
        auto w=new StationWidget(i);
        stations<<w;
        row->addWidget(w,1);
    }
    auto bins=new QVBoxLayout;
    bins->setSpacing(6); bins->setContentsMargins(6,0,0,0);
    auto bin=[&](QLabel *&value,QString title,QString bg,QString fg) {
        auto w=new QFrame;
        w->setStyleSheet("QFrame{background:"+bg+"; color:"+fg+";border-radius:7px;}");
        auto l=new QVBoxLayout(w);
        l->setContentsMargins(4,4,4,4); l->setSpacing(2);
        auto name=label(title,"bin");
        name->setAlignment(Qt::AlignCenter);
        value=label("0","value");
        value->setAlignment(Qt::AlignCenter);
        l->addStretch(); l->addWidget(name); l->addWidget(value); l->addStretch();
        bins->addWidget(w);
    };
    bin(okBox,tr("OK bin"),"#e2f6ef","#087957");
    bin(ngBox,tr("NG bin"),"#ffeaee","#bf3246");
    row->addLayout(bins,1);
    root->addLayout(row,1);
    auto io=new QHBoxLayout;
    io->addWidget(label(tr("I/O"),"title"));
    for (const auto &name:QStringList{tr("DI Feed"),tr("DI Position"),tr("DI IC contact"),tr("DO Magnetic"),
                                     tr("DO Laser"),tr("DO OK"),tr("DO NG")}) {
        auto lamp=label(QStringLiteral("●  ")+name,"io");
        lamp->setProperty("on",false);
        lamp->setToolTip(QTime::currentTime().toString("HH:mm:ss.zzz"));
        lights<<lamp;
        io->addWidget(lamp);
    }
    root->addLayout(io);
    return box;
}

QWidget *DeviceMonitorWidget::deviceList()
{
    auto box=panel();
    auto layout=new QVBoxLayout(box);
    layout->setContentsMargins(11,7,11,7); layout->setSpacing(4);
    layout->addWidget(label(tr("Devices"),"title"));
    const auto ids=RecipeManager::devices();
    devices=new QTableWidget(ids.size(),2);
    devices->setObjectName("devices");
    devices->horizontalHeader()->hide();
    devices->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    devices->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    devices->verticalHeader()->hide();
    devices->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    devices->verticalHeader()->setMinimumSectionSize(23);
    devices->setMinimumSize(185,94);
    devices->setSelectionMode(QAbstractItemView::SingleSelection);
    devices->setSelectionBehavior(QAbstractItemView::SelectRows);
    devices->setShowGrid(false);
    devices->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (int i=0;i<ids.size();++i) {
        devices->setItem(i,0,new QTableWidgetItem(ids[i]));
        devices->setItem(i,1,new QTableWidgetItem(tr("Idle")));
    }
    devices->setCurrentCell(0,0);
    layout->addWidget(devices);
    mode=new QComboBox; mode->setObjectName("mode");
    mode->addItems({tr("Automatic"),tr("Manual jog")});
    layout->addWidget(mode);
    return box;
}

QWidget *DeviceMonitorWidget::settings()
{
    auto box=panel();
    auto layout=new QVBoxLayout(box);
    layout->setContentsMargins(13,6,13,7); layout->setSpacing(3);
    auto header=new QHBoxLayout;
    header->addWidget(label(tr("Job settings"),"title"));
    header->addStretch();
    save=new QPushButton(tr("Save as new recipe"));
    save->setObjectName("link");
    header->addWidget(save);
    layout->addLayout(header);
    layout->addStretch();
    auto formGrid=new QGridLayout;
    formGrid->setHorizontalSpacing(8); formGrid->setVerticalSpacing(6);
    card=new QComboBox; card->setObjectName("card");
    for (const auto &type:RecipeManager::types()) card->addItem(RecipeManager::typeName(type),type);
    recipe=new QComboBox; recipe->setObjectName("recipe");
    for (const auto &id:c->recipes.ids()) {
        auto name=RecipeManager::types().contains(id) ? RecipeManager::typeName(id) : id;
        recipe->addItem(name,id);
    }
    auto spin=[](QString name,int low,int high,QString suffix) {
        auto w=new QSpinBox; w->setObjectName(name);
        w->setRange(low,high); w->setSuffix(suffix);
        return w;
    };
    count=spin("target",1,200,"");
    cycle=spin("cycle",200,500," ms"); cycle->setSingleStep(50);
    rate=spin("ngRate",0,100," %");
    formGrid->addWidget(label(tr("Recipe")),0,0);
    formGrid->addWidget(recipe,0,1,1,2);
    formGrid->addWidget(label(tr("Card type")),0,3);
    formGrid->addWidget(card,0,4,1,2);
    formGrid->addWidget(label(tr("Quantity")),1,0);
    formGrid->addWidget(count,1,1);
    formGrid->addWidget(label(tr("Cycle")),1,2);
    formGrid->addWidget(cycle,1,3);
    formGrid->addWidget(label(tr("NG rate")),1,4);
    formGrid->addWidget(rate,1,5);
    for (int col:{1,3,5}) formGrid->setColumnStretch(col,1);
    layout->addLayout(formGrid);
    layout->addStretch();
    auto steps=new QGridLayout;
    steps->setVerticalSpacing(3);
    const auto codes=RecipeManager::stations();
    const QStringList shortNames{tr("Feed"),tr("Clean"),tr("Magnetic"),tr("IC"),tr("Laser"),
                                tr("Print"),tr("Emboss"),tr("Tip"),tr("QA")};
    auto changed=[this]{if (!updating) refresh();};
    for (int i=0;i<codes.size();++i) {
        auto check=new QCheckBox(shortNames[i]);
        check->setObjectName(codes[i]);
        checks<<check; steps->addWidget(check,i/5,i%5);
        connect(check,&QCheckBox::toggled,this,changed);
    }
    layout->addLayout(steps);
    layout->addStretch();
    for (auto w:{count,cycle,rate}) connect(w,QOverload<int>::of(&QSpinBox::valueChanged),this,changed);
    connect(card,QOverload<int>::of(&QComboBox::currentIndexChanged),this,changed);
    return box;
}

QWidget *DeviceMonitorWidget::events()
{
    auto box=panel();
    auto layout=new QVBoxLayout(box);
    layout->setContentsMargins(12,6,12,7); layout->setSpacing(4);
    auto head=new QHBoxLayout;
    head->addWidget(label(tr("Activity log"),"title"));
    head->addStretch();
    exportCsv=new QPushButton(tr("Export batch CSV")); exportCsv->setObjectName("link");
    head->addWidget(exportCsv);
    connect(exportCsv,&QPushButton::clicked,c,&C::exportBatch);
    layout->addLayout(head);
    log=new QTextEdit;
    log->setMinimumSize(190,66);
    log->setReadOnly(true); log->document()->setMaximumBlockCount(3000);
    layout->addWidget(log,1);
    auto row=new QHBoxLayout;
    operation=new QComboBox; operation->setObjectName("station");
    inject=new QPushButton(tr("Simulate fault"));
    inject->setObjectName("simulate");
    jog=new QPushButton(tr("Jog"));
    row->addWidget(operation,1); row->addWidget(jog); row->addWidget(inject);
    connect(inject,&QPushButton::clicked,this,[=]{c->injectFault(operation->currentIndex());});
    connect(jog,&QPushButton::clicked,this,[=]{c->jog(RecipeManager::stations().indexOf(operation->currentData().toString()));});
    layout->addLayout(row);
    return box;
}

QLayout *DeviceMonitorWidget::controls()
{
    auto row=new QHBoxLayout;
    row->setSpacing(9);
    auto button=[&](QString title,QString name) {
        auto b=new QPushButton(title); b->setObjectName(name); b->setMinimumHeight(36);
        row->addWidget(b,1); return b;
    };
    start=button(tr("Start task"),"primary");
    pause=button(tr("Pause"),"pause");
    resume=button(tr("Resume"),"resume");
    drain=button(tr("Drain & stop").replace("&","&&"),"drain");
    stop=button(tr("Stop"),"stop");
    reset=button(tr("Reset"),"reset");
    row->addSpacing(20);
    estop=button(tr("E-STOP"),"estop");
    stop->setToolTip(tr("Stop immediately and log unfinished cards."));
    drain->setToolTip(tr("Stop feeding and finish all issued cards."));
    connect(start,&QPushButton::clicked,this,[=]{
        if (!c->start(form(),devices->item(devices->currentRow(),0)->text()))
            appendLog(tr("Cannot start. Check settings and pending alarms."),"#c62828");
    });
    connect(pause,&QPushButton::clicked,c,&C::pause);
    connect(resume,&QPushButton::clicked,c,&C::resume);
    connect(drain,&QPushButton::clicked,c,&C::drain);
    connect(stop,&QPushButton::clicked,c,&C::stop);
    connect(reset,&QPushButton::clicked,c,&C::reset);
    connect(estop,&QPushButton::clicked,c,&C::estop);
    return row;
}

Recipe DeviceMonitorWidget::form() const
{
    Recipe r;
    r.type=card->currentData().toString();
    r.id=recipe->currentData().toString();
    r.cycle=cycle->value(); r.ngRate=rate->value(); r.target=count->value();
    for (auto ch:checks) if (ch->isChecked()) r.steps<<ch->objectName();
    return r;
}

void DeviceMonitorWidget::apply(const Recipe &r)
{
    updating=true;
    card->setCurrentIndex(card->findData(r.type));
    count->setValue(r.target); cycle->setValue(r.cycle); rate->setValue(r.ngRate);
    for (auto check:checks) check->setChecked(r.steps.contains(check->objectName()));
    updating=false;
    refresh();
}

void DeviceMonitorWidget::restoreForm()
{
    const auto &p=c->data();
    updating=true;
    devices->setCurrentCell(RecipeManager::devices().indexOf(p.device),0);
    int i=recipe->findData(p.recipe.id);
    if (i<0) {recipe->addItem(p.recipe.id,p.recipe.id); i=recipe->count()-1;}
    recipe->setCurrentIndex(i);
    apply(p.recipe);
}

QString DeviceMonitorWidget::currentRecipe() const
{
    auto r=form();
    auto base=c->recipes.get(r.id);
    return recipe->currentText()+(r.steps.join('+')==base.steps.join('+') && r.type==base.type && r.cycle==base.cycle
        && r.ngRate==base.ngRate && r.target==base.target ? "" : " *");
}

void DeviceMonitorWidget::updateActions()
{
    auto state=c->state();
    bool edit=c->editable();
    for (QWidget *w:QList<QWidget*>{card,recipe,count,cycle,rate,save,devices,mode}) w->setEnabled(edit);
    for (int i=0;i<checks.size();++i) checks[i]->setEnabled(edit && i>0 && i<checks.size()-1);
    start->setEnabled(edit && !c->manual());
    pause->setEnabled(state==C::Running);
    resume->setEnabled(state==C::Paused);
    stop->setEnabled(c->active() || state==C::Paused);
    drain->setEnabled(state==C::Running || state==C::Paused);
    reset->setEnabled(!c->active() && state!=C::Preparing);
    estop->setEnabled(state!=C::Estop);
    inject->setEnabled(c->active());
    operation->setEnabled(c->active() || edit);
    jog->setEnabled(edit && c->manual() && c->jogIndex()<0);
    exportCsv->setEnabled(c->data().done()>0);
}

void DeviceMonitorWidget::refresh()
{
    const auto &p=c->data();
    auto state=c->state();
    auto r=form();
    bool fresh=p.batch.isEmpty();
    QStringList visible;
    for (int i=0;i<operation->count();++i) visible<<operation->itemData(i).toString();
    if (visible.join('+')!=r.steps.join('+')) {
        operation->clear();
        for (const auto &code:r.steps) operation->addItem(ProcessCode::label(code),code);
    }
    updateActions();
    const auto pct=[&](int n){return p.done()?QString::number(n*100.0/p.done(),'f',1)+"%":QString("—");};
    int total=fresh?r.target:p.recipe.target;
    const QList<int> numbers{total,p.issued,p.wip(),p.done(),p.ok,p.ng};
    for (int i=0;i<numbers.size();++i) metrics[i]->setNum(numbers[i]);
    metrics[6]->setText(pct(p.ok)); metrics[7]->setText(pct(p.ng)); metrics[8]->setNum(p.interrupted);
    int percent=total?p.done()*100/total:0;
    progress->setValue(percent);
    summary->setText(tr("Progress   %1%").arg(percent));
    okBox->setNum(p.ok); ngBox->setNum(p.ng);
    batch->setText(fresh?tr("No active batch"):tr("Batch  %1").arg(p.batch));
    auto longest=p.slowest();
    QString note=longest.isEmpty()?tr("Station time in ms"):tr("Longest average  %1 · %2 ms")
        .arg(ProcessCode::label(longest)).arg(p.line[p.recipe.steps.indexOf(longest)].mean());
    bool warning=p.done() && 1000*p.ng>3*p.done();
    if (warning) note+="     "+tr("Scrap above 3‰");
    slow->setText(note);
    slow->setStyleSheet(warning?"color:#bf3246":"color:#526984");
    for (int i=0;i<devices->rowCount();++i) {
        bool selected=devices->item(i,0)->text()==p.device || (fresh && i==devices->currentRow());
        devices->item(i,1)->setText(selected?c->stateText():tr("Idle"));
    }
    QSet<QString> working;
    const auto codes=RecipeManager::stations();
    for (int i=0;i<stations.size();++i) {
        Station s; s.code=codes[i];
        int pos=p.recipe.steps.indexOf(s.code);
        if (pos>=0) s=p.line[pos];
        bool enabled=fresh ? r.steps.contains(s.code) : pos>=0;
        bool fault=state==C::Estop || (state==C::Fault && c->faultStation()==s.code);
        bool pulse=c->jogIndex()==i;
        stations[i]->display(s,enabled,state==C::Paused,fault,pulse,fresh?r.cycle:p.recipe.cycle);
        if ((c->active() && s.busy() && !s.ready) || pulse) working.insert(s.code);
    }
    const QList<bool> outputs{working.contains("FEED"),!working.isEmpty(),working.contains("IC_RW"),
        working.contains("MAG_WRITE"),working.contains("LASER_MARK"),false,false};
    for (int i=0;i<lights.size();++i) {
        auto lamp=lights[i];
        bool on=outputs[i];
        if (i>=5 && c->active()) {
            int n=i==5?p.ok:p.ng;
            on=n>lamp->property("count").toInt();
            lamp->setProperty("count",n);
        }
        if (lamp->property("on").toBool()!=on) {
            lamp->setProperty("on",on);
            lamp->setStyleSheet(on?"color:#008466;font-weight:bold":"color:#708199");
            lamp->setToolTip(QTime::currentTime().toString("HH:mm:ss.zzz"));
        }
    }
    emit headerChanged();
}

void DeviceMonitorWidget::appendLog(const QString &text,const QString &color)
{
    log->append(QString("<span style='color:#8293a8'>%1</span> &nbsp; <span style='color:%2'>%3</span>")
                .arg(QTime::currentTime().toString("HH:mm:ss"),color,text.toHtmlEscaped()));
    log->verticalScrollBar()->setValue(log->verticalScrollBar()->maximum());
}
