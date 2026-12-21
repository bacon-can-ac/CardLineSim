#pragma once
#include <QWidget>
#include "Pipeline.h"

class StationWidget : public QWidget {
    Q_OBJECT
public:
    explicit StationWidget(int index,QWidget *parent=nullptr);
    void display(const Station &s,bool enabled,bool held,bool fault,bool jog,int cycle);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    int number;
    Station station;
    bool used=false, paused=false, error=false, jogging=false;
    int cycleMs=200;
};
