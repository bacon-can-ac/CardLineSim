#pragma once
#include <QWidget>
class ProductionController;
class QTableWidget;
class AlarmPanel : public QWidget {
    Q_OBJECT
public:
    explicit AlarmPanel(ProductionController *control);
private:
    ProductionController *controller;
    QTableWidget *table;
    void refresh();
};
