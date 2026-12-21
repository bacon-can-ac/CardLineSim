#include "StationWidget.h"
#include <QtWidgets>

// 每个工位使用一个独立的 QWidget。图形按逻辑像素绘制，缩放时重新排版。
StationWidget::StationWidget(int index,QWidget *parent) : QWidget(parent), number(index)
{
    setMinimumSize(98,191);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}

void StationWidget::display(const Station &s,bool enabled,bool held,bool fault,bool jog,int cycle)
{
    station=s; used=enabled; paused=held; error=fault; jogging=jog; cycleMs=cycle;
    setToolTip(tr("%1\nUID  %2\nCurrent %3 ms  /  Average %4 ms  /  Total %5 ms\nProcessed %6  /  Exceptions %7")
        .arg(ProcessCode::label(s.code),s.busy()?s.card.uid:"—").arg(s.elapsed).arg(s.mean())
        .arg(s.totalMs).arg(s.count).arg(s.errors));
    update();
}

static void icon(QPainter &p,int index)
{
    // 以工位中心为原点绘制不同设备符号。
    auto line=[&](int x,int y,int xx,int yy){p.drawLine(x,y,xx,yy);};
    auto box=[&](int x,int y,int w,int h){p.drawRoundedRect(QRect(x,y,w,h),2,2);};
    switch (index) {
    case 0:
        box(-14,-10,25,14); line(-12,8,3,8); line(8,9,17,9); line(14,6,17,9); line(14,12,17,9); break;
    case 1:
        line(-8,-12,-8,4); line(-16,-4,0,-4); line(-13,-9,-3,1); line(-13,1,-3,-9);
        line(6,0,6,12); line(0,6,12,6); line(8,-9,16,-9); line(12,-13,12,-5); break;
    case 2:
        box(-15,-10,30,20); line(-14,-4,14,-4); line(-14,-1,14,-1); line(-10,5,0,5); break;
    case 3:
        box(-10,-10,20,20); box(-5,-5,10,10);
        for (int n=-6;n<=6;n+=6) {line(n,-14,n,-10);line(n,10,n,14);line(-14,n,-10,n);line(10,n,14,n);} break;
    case 4:
        box(-7,-13,14,6); line(0,-7,0,5); line(-14,11,14,11); line(-4,4,-8,0); line(4,4,8,0); break;
    case 5:
        box(-14,-6,28,13); box(-9,-13,18,7); box(-9,2,18,10); line(-5,7,5,7); line(8,-2,10,-2); break;
    case 6:
        box(-14,-11,28,22); line(-6,6,0,-6); line(0,-6,6,6); line(-3,1,3,1); break;
    case 7:
        p.drawEllipse(QPoint(-9,-6),6,6); p.drawEllipse(QPoint(9,-6),6,6);
        line(-9,0,9,0); line(0,0,0,7); line(-14,11,14,11); line(-4,4,0,7); line(4,4,0,7); break;
    case 8:
        p.drawEllipse(QPoint(-3,-3),10,10); line(4,5,12,13); line(-8,-3,-4,1); line(-4,1,2,-6); break;
    }
}

void StationWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const int w=width(),x=w/2, h=height(), y=h-72;
    const auto &s=station;
    bool bad=s.busy() && s.ready && s.card.badStep==s.code;
    bool wait=s.busy() && (s.ready || paused);
    const QColor muted(97,116,139), blue("#1967df"), red("#c03649"), green("#078662");
    const QColor tint=error || bad ? red : jogging ? blue : !used ? QColor("#aab7c6") :
        wait ? QColor("#b06a06") : s.busy() ? blue : s.count ? green : muted;
    const auto fill=[&](QRectF r,QColor c,int radius){
        p.setPen(Qt::NoPen); p.setBrush(c); p.drawRoundedRect(r,radius,radius);
    };
    auto text=[&](QRect r,QString str,int size,QColor c,bool bold=false,int align=Qt::AlignCenter) {
        QFont f=font(); f.setPixelSize(size); f.setBold(bold);
        while (size>10 && QFontMetrics(f).horizontalAdvance(str)>r.width()) f.setPixelSize(--size);
        p.setFont(f); p.setPen(c); p.drawText(r,align|Qt::AlignVCenter,str);
    };
    QColor light=tint; light.setAlpha(20);
    fill(QRect(3,0,w-6,h-1),used?QColor("#f5f8fc"):QColor("#f7f9fb"),7);
    if (s.busy() || jogging || error) fill(QRect(3,0,w-6,h-1),light,7);
    text({11,5,23,19},QString("%1").arg(number+1,2,10,QChar('0')),11,tint,true,Qt::AlignLeft);
    p.setBrush(tint); p.setPen(Qt::NoPen); p.drawEllipse(QPoint(w-16,14),4,4);
    p.save(); p.translate(x,32); p.setPen(QPen(tint,2.0,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(Qt::NoBrush); icon(p,number); p.restore();
    text({5,48,w-10,22},ProcessCode::label(s.code),15,used?QColor("#18334e"):tint,true);
    QString state=error?tr("Fault"):jogging?tr("Jog"):!used?tr("Bypassed"):bad?tr("Defect"):
        paused && s.busy()?tr("Held"):s.ready?tr("Waiting"):s.busy()?tr("Working"):s.count?tr("Ready"):tr("Idle");
    text({2,70,w-4,19},state,12,tint);
    // 同一批只显示 UID 尾号，悬停可查完整编号。
    int cy=(89+y)/2;
    p.setPen(QPen(QColor("#d2dde9"),2)); p.drawLine(0,cy,w,cy);
    p.setPen(QPen(QColor("#94a8bf"),1.6)); p.drawLine(w-6,cy-4,w-2,cy); p.drawLine(w-6,cy+4,w-2,cy);
    if (s.busy()) {
        fill(QRect(x-37,cy-12,74,24),tint,5);
        text({x-36,cy-12,72,24},"#"+s.card.uid.right(6),13,Qt::white,true);
    } else {
        fill(QRect(x-14,cy-3,28,6),QColor("#cbd8e6"),3);
    }
    const double ratio=double(s.elapsed)/(RecipeManager::ticks(s.code)*cycleMs);
    fill(QRect(12,y,w-24,3),QColor("#e0e7ef"),1);
    if (ratio>0) fill(QRectF(12,y,(w-24)*ratio,3),tint,1);
    text({4,y+5,w-8,20},tr("%1 done · %2 err").arg(s.count).arg(s.errors),12,s.errors?red:muted,true);
    text({4,y+25,w-8,19},tr("Now %1 · Avg %2").arg(s.elapsed).arg(s.mean()),12,muted);
    text({4,y+44,w-8,20},tr("Total %1 ms").arg(s.totalMs),12,muted);
}
