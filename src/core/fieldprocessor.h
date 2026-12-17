#ifndef FIELDPROCESSOR_H
#define FIELDPROCESSOR_H

#include "appsettings.h"

#include <QStringList>
#include <QVariant>

// Splits records into fields and turns fields into numbers
// using the settings of the fields table (Rem. First, Rem. Last, Divisor).
class FieldProcessor
{
public:
    static bool splitFrame(const QString &frame, const SerialSessionSettings &session, QStringList &parts);
    static bool processField(const QString &raw, const FieldConfig &fc, double &value, QString &cleaned);
    static bool graphValue(const QStringList &parts, const SerialSessionSettings &session, double &value, QString &label);
    static QString previewText(const QString &rawText, int cutFirst, int cutLast, double divisor);

    static QString fieldLabel(const SerialSessionSettings &session, int index);
    static QVariant fieldValue(const QString &raw, const SerialSessionSettings &session, int index, bool processed);
};

#endif // FIELDPROCESSOR_H
