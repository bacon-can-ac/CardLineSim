#include "records.h"
#include <QFile>
#include <algorithm>
#include <QSaveFile>
#include <QRandomGenerator>

QStringList Records::headers()
{
    return {tr("Time"),tr("Device"),tr("Card type"),tr("Process"),tr("Result"),tr("Error code")};
}
QStringList Records::cards() { return {tr("Contact IC"),tr("Contactless IC")}; }
QStringList Records::processes() { return {tr("Magnetic"),tr("IC read/write"),tr("Laser marking")}; }

QStringList Records::generate(const QDateTime &time)
{
    auto rng = QRandomGenerator::global();
    bool ng = rng->bounded(100)<5;
    return {time.toString("yyyy-MM-dd HH:mm:ss"),
            rng->bounded(2) ? "XW1600-01" : "XWP8600-01",
            cards().at(rng->bounded(2)), processes().at(rng->bounded(3)),
            ng ? "NG" : "OK", ng ? "XW004004" : ""};
}

// 支持双引号包裹的逗号与成对双引号。一条生产记录占一行。
static bool splitLine(const QString &line, QStringList &row)
{
    QString field;
    bool quoted=false, closed=false;
    for (int i=0; i<line.size(); ++i) {
        QChar c=line[i];
        if (quoted) {
            if (c!='"') field+=c;
            else if (i+1<line.size() && line[i+1]=='"') { field+=c; ++i; }
            else { quoted=false; closed=true; }
        } else if (c==',') {
            row << field;
            field.clear();
            closed=false;
        } else if (closed) return false;
        else if (c!='"') field+=c;
        else if (field.isEmpty()) quoted=true;
        else return false;
    }
    row << field;
    return !quoted && row.size()==Records::Width;
}

QString Records::load(const QString &path, Rows &rows)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return file.errorString();
    Rows parsed;
    int lineNo=0;
    bool header=false;
    const QStringList english{"Time","Device","Card type","Process","Result","Error code"};
    const QStringList chinese{QStringLiteral("时间"),QStringLiteral("设备"),QStringLiteral("卡类型"),
                              QStringLiteral("工序"),QStringLiteral("结果"),QStringLiteral("错误码")};
    while (!file.atEnd()) {
        QByteArray bytes=file.readLine();
        ++lineNo;
        if (lineNo==1 && bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0,3);
        while (bytes.endsWith('\n') || bytes.endsWith('\r')) bytes.chop(1);
        if (bytes.trimmed().isEmpty()) continue;
        QStringList row;
        QString line=QString::fromUtf8(bytes);
        if (line.toUtf8()!=bytes || !splitLine(line,row))
            return tr("Line %1 must contain six UTF-8 fields.").arg(lineNo);
        if (!header) {
            if (!std::equal(row.cbegin(),row.cend(),english.cbegin()) &&
                !std::equal(row.cbegin(),row.cend(),chinese.cbegin()))
                return tr("Unexpected header. Expected: %1").arg(headers().join(","));
            header=true;
            continue;
        }
        if (row[Time].trimmed().isEmpty() || row[Device].trimmed().isEmpty() ||
            row[Card].trimmed().isEmpty() || row[Process].trimmed().isEmpty() ||
            (row[Result]!="OK" && row[Result]!="NG"))
            return tr("Line %1 has missing data or an invalid result.").arg(lineNo);
        parsed.append(row);
    }
    if (file.error()!=QFile::NoError) return file.errorString();
    if (parsed.isEmpty()) return tr("No records to import.");
    // 整份文件校验通过才替换，失败时保留原数据。
    rows.swap(parsed);
    return {};
}

QString Records::save(const QString &path, const Rows &rows)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return file.errorString();
    if (file.write("\xEF\xBB\xBF",3)!=3) return file.errorString();
    auto writeRow = [&file](QStringList row) {
        for (QString &field : row) {
            if (field.contains(',') || field.contains('"'))
                field = '"' + field.replace("\"","\"\"") + '"';
        }
        QByteArray data=row.join(',').toUtf8()+"\r\n";
        return file.write(data)==data.size();
    };
    if (!writeRow({"Time","Device","Card type","Process","Result","Error code"})) return file.errorString();
    for (const auto &row : rows)
        if (!writeRow(row)) return file.errorString();
    if (!file.commit()) return file.errorString();
    return {};
}

