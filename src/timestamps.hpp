#pragma once
#include "model.hpp"
#include <QDateTime>
#include <QString>
namespace palette {
struct TimestampResult {
    CalcStatus status=CalcStatus::none;
    QString text,detail;
    bool detail_on_hover=false;
};
TimestampResult convert_zoned_time(const QString& query,const QDateTime& now);
TimestampResult convert_timestamp(QString query,QDateTime now=QDateTime::currentDateTimeUtc());
}
