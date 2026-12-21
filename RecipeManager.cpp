#include "RecipeManager.h"
#include "DataFormat.h"

QStringList RecipeManager::stations()
{
    return {"FEED","CLEAN",ProcessCode::MagWrite,ProcessCode::IcRw,
            ProcessCode::LaserMark,"PRINT","EMBOSS","TIP","QA"};
}

QStringList RecipeManager::devices()
{
    return {"XW1600-01","XW1600-02","XWP8600-01","XWCR1500-01"};
}

QStringList RecipeManager::types() { return {"MAG","CHIP","BANK","SIM"}; }

QString RecipeManager::typeName(const QString &type)
{
    if (type=="MAG") return tr("Magnetic card");
    if (type=="CHIP") return tr("Chip card");
    if (type=="BANK") return tr("Hybrid bank card");
    if (type=="SIM") return tr("Contactless IC");
    return type;
}

// 每道工序占用整数个节拍。慢工位会让上游卡片等待。
int RecipeManager::ticks(const QString &step)
{
    if (step=="IC_RW" || step=="EMBOSS") return 3;
    if (step=="PRINT" || step=="LASER_MARK" || step=="TIP") return 2;
    return 1;
}

QString RecipeManager::defect(const QString &step)
{
    if (step=="IC_RW") return "XW004004";
    if (step=="LASER_MARK") return "XW004005";
    if (step=="QA") return "XW004006";
    return "E_"+step;
}

bool Recipe::valid() const
{
    if (!QRegularExpression("^[A-Za-z][A-Za-z0-9_-]{0,23}$").match(id).hasMatch()
        || !RecipeManager::types().contains(type) || cycle<200 || cycle>500
        || target<1 || target>200 || ngRate<0 || ngRate>100
        || steps.size()<2 || steps.first()!="FEED" || steps.last()!="QA") return false;
    int last=-1;
    for (const QString &code:steps) {
        const int pos=RecipeManager::stations().indexOf(code);
        if (pos<=last) return false;
        last=pos;
    }
    return true;
}

Recipe Recipe::read(QSettings &s)
{
    Recipe r;
    r.id=s.value("ID",s.group()).toString();
    r.type=s.value("CardType").toString();
    r.steps=s.value("Steps").toString().split('+');
    r.cycle=s.value("CycleMs").toInt();
    r.target=s.value("Target").toInt();
    bool ok;
    r.ngRate=s.value("NgRate").toInt(&ok);
    if (!ok) r.ngRate=-1;
    return r;
}

void Recipe::write(QSettings &s) const
{
    s.setValue("CardType",type);
    s.setValue("Steps",steps.join('+'));
    s.setValue("CycleMs",cycle);
    s.setValue("Target",target);
    s.setValue("NgRate",ngRate);
}

RecipeManager::RecipeManager(const QString &directory) : dir(directory)
{
    QDir().mkpath(dir);
    for (QString name:{"recipes.ini","fault_dict.ini"}) {
        const QString dest=dir+"/"+name;
        if (!QFile::exists(dest) && QFile::copy(":/config/"+name,dest))
            QFile::setPermissions(dest,QFile::ReadOwner|QFile::WriteOwner);
    }
    auto load=[this](const QString &file){
        QSettings s(file,QSettings::IniFormat);
        s.setIniCodec("UTF-8");
        for (const QString &id:s.childGroups()) {
            s.beginGroup(id);
            Recipe r=Recipe::read(s);
            s.endGroup();
            if (r.id!=id || !r.valid()) { warnings<<tr("Invalid recipe skipped: %1").arg(id); continue; }
            items.insert(id,r);
        }
    };
    load(dir+"/recipes.ini");
    if (items.isEmpty()) {
        warnings<<tr("No valid recipes. Using built-in settings.");
        load(":/config/recipes.ini");
    }
    order=items.keys();
    for (QString id:{"BANK","CHIP","MAG"})
        if (order.removeOne(id)) order.prepend(id);
}

bool RecipeManager::save(const Recipe &r)
{
    if (!r.valid() || order.contains(r.id,Qt::CaseInsensitive)) return false;
    QSettings s(dir+"/recipes.ini",QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    s.beginGroup(r.id);
    r.write(s);
    s.endGroup();
    s.sync();
    if (s.status()!=QSettings::NoError) return false;
    items.insert(r.id,r);
    order.append(r.id);
    return true;
}

QString RecipeManager::describe(const QString &code) const
{
    QSettings s(dir+"/fault_dict.ini",QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    const auto desc=s.value(code+"/Desc").toString();
    if (desc.isEmpty()) return tr("Unknown error code (not configured)");
    if (!qApp->property("english").toBool()) return desc+" / "+s.value(code+"/Advice").toString();
    if (code=="FILE") return tr("Check disk space and file permissions.");
    if (code=="DEVICE") return tr("Inspect the device and acknowledge the alarm.");
    for (const auto &step:stations())
        if (defect(step)==code) return tr("Inspect %1 and check the card.").arg(ProcessCode::label(step));
    return code;
}
