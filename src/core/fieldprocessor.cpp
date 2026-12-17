#include "fieldprocessor.h"

// Splits a record into fields by the field separator (for example ";").
// The end-of-record symbol is removed first so it does not stick to the last field.
// Returns false if no field separator is set.
bool FieldProcessor::splitFrame(const QString &frame, const SerialSessionSettings &session, QStringList &parts) {
    if (session.fieldDelimiter.isNull())
        return false;

    QString cleanFrame = frame;
    if (session.logMode == LogMode::DelimiterFrames)
        cleanFrame.remove(session.packetDelimiter);

    parts = cleanFrame.split(session.fieldDelimiter);
    return true;
}

// Turns the raw text of one field into a number using the table settings.
// Steps: cut the first and last characters, convert the rest to a number,
// then divide it by the divisor. Returns false if the text is not a number;
// in "cleaned" the text after cutting is always returned.
bool FieldProcessor::processField(const QString &raw, const FieldConfig &fc, double &value, QString &cleaned) {
    // If more characters would be cut than the field has, nothing is left.
    cleaned = raw;
    if (fc.remFirst + fc.remLast < cleaned.length())
        cleaned = cleaned.mid(fc.remFirst, cleaned.length() - fc.remFirst - fc.remLast);
    else
        cleaned.clear();

    bool ok = false;
    double val = cleaned.toDouble(&ok);
    if (!ok)
        return false;

    // A divisor of 0 is treated as 1, so there is no division by zero.
    value = val / (fc.divisor == 0.0 ? 1.0 : fc.divisor);
    return true;
}

// Gets the value for the graph from the field selected with the Plot button.
// Returns false if no field is selected, the record has fewer fields,
// or the field is not a number. In "label" the field name is returned.
bool FieldProcessor::graphValue(const QStringList &parts, const SerialSessionSettings &session, double &value, QString &label) {
    int idx = session.activeGraphIndex;
    if (idx < 0 || idx >= parts.size() || idx >= session.fieldParsers.size())
        return false;

    const FieldConfig &fc = session.fieldParsers[idx];
    QString cleaned;
    if (!processField(parts[idx], fc, value, cleaned))
        return false;

    label = fc.label;
    return true;
}

// Makes the text for the Preview column of the fields table:
// a number with 2 decimals, or the cut text if it is not a number.
QString FieldProcessor::previewText(const QString &rawText, int cutFirst, int cutLast, double divisor) {
    FieldConfig fc;
    fc.remFirst = cutFirst;
    fc.remLast = cutLast;
    fc.divisor = divisor;

    double value = 0.0;
    QString cleaned;
    if (processField(rawText, fc, value, cleaned))
        return QString::number(value, 'f', 2);
    return cleaned;
}

// Returns the name of a field for headers (Excel, PDF).
// If the name is empty, "Field N" is used (numbering starts from 1).
QString FieldProcessor::fieldLabel(const SerialSessionSettings &session, int index) {
    if (index < session.fieldParsers.size() && !session.fieldParsers[index].label.trimmed().isEmpty())
        return session.fieldParsers[index].label;
    return QString("Field %1").arg(index + 1);
}

// Returns the value of a field for a table cell.
// Processed: the field is cut and divided by the table settings.
// Raw: the field is used as it is.
// In both cases a number is returned if possible, otherwise text.
QVariant FieldProcessor::fieldValue(const QString &raw, const SerialSessionSettings &session, int index, bool processed) {
    if (processed && index < session.fieldParsers.size()) {
        double value = 0.0;
        QString cleaned;
        if (processField(raw, session.fieldParsers[index], value, cleaned))
            return value;
        return cleaned;
    }

    bool ok = false;
    double value = raw.trimmed().toDouble(&ok);
    if (ok)
        return value;
    return raw;
}
