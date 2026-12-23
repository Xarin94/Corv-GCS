#include "vehicle/RemoteId.h"

#include <QHash>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace corv::remoteid {

QChar luhn36(const QString &s)
{
    static const QString digits = u"0123456789abcdefghijklmnopqrstuvwxyz"_s;
    const int n = 36;
    int factor = 2;
    int sum = 0;
    for (qsizetype i = s.size() - 1; i >= 0; --i) {
        const int code = int(digits.indexOf(s[i].toLower()));
        if (code < 0) return {};
        int addend = factor * code;
        factor = factor == 2 ? 1 : 2;
        sum += addend / n + addend % n;
    }
    return digits[(n - sum % n) % n];
}

OperatorId parseOperatorId(const QString &text)
{
    OperatorId out;
    const QString t = text.trimmed();
    if (t.isEmpty()) return out;
    out.empty = false;
    static const QRegularExpression eu(u"^([A-Za-z]{3})([0-9A-Za-z]{12})([0-9A-Za-z])(?:-([0-9A-Za-z]{3}))?$"_s);
    const auto m = eu.match(t);
    if (m.hasMatch()) {
        out.euFormat = true;
        out.broadcast = t.left(16);
        if (m.capturedLength(4) == 3) {
            out.checked = true;
            out.checksumOk = luhn36(m.captured(2) + m.captured(4)) == m.captured(3).toLower().at(0);
            out.message = out.checksumOk ? u"Valid registration number: only the 16 public characters are sent"_s
                                         : u"The check character does not match: a character is mistyped"_s;
        } else {
            out.message = u"EU format. Add the 3 secret characters (-xxx) to check it: they are not sent"_s;
        }
        return out;
    }
    out.broadcast = t;
    if (t.size() > 20) {
        out.tooLong = true;
        out.message = u"Too long: at most 20 characters"_s;
    } else {
        out.message = u"Not an EU registration number (country code + 13 characters): sent as typed"_s;
    }
    return out;
}

namespace {

// "<number>,<rest>"
bool splitType(const QString &value, int &type, QString &rest)
{
    const qsizetype comma = value.indexOf(','_L1);
    if (comma <= 0) return false;
    bool ok = false;
    type = value.left(comma).toInt(&ok);
    rest = value.mid(comma + 1);
    return ok;
}

} // namespace

StoredIds parsePersistentParams(const QByteArray &text)
{
    QHash<QString, QString> kv;
    for (const QByteArray &line : text.split('\n')) {
        const qsizetype eq = line.indexOf('=');
        if (eq <= 0) continue;
        kv.insert(QString::fromLatin1(line.left(eq)).trimmed(), QString::fromLatin1(line.mid(eq + 1)).trimmed());
    }
    StoredIds out;
    int type = 0;
    QString rest;
    if (kv.contains(u"DID_UAS_ID"_s)) {
        out.locked = true;
        out.uasId = kv.value(u"DID_UAS_ID"_s);
        out.idType = kv.value(u"DID_UAS_ID_TYPE"_s).toInt();
        out.uaType = kv.value(u"DID_UA_TYPE"_s).toInt();
    } else if (splitType(kv.value(u"DID_BASIC_ID"_s), type, rest)) {
        out.idType = type;
        QString id;
        if (splitType(rest, type, id)) {
            out.uaType = type;
            out.uasId = id;
        }
    }
    if (splitType(kv.value(u"DID_OP_ID"_s), type, rest)) {
        out.operatorIdType = type;
        out.operatorId = rest;
    }
    if (splitType(kv.value(u"DID_SELF_ID"_s), type, rest)) {
        out.selfIdType = type;
        out.selfId = rest;
    }
    out.any = !out.uasId.isEmpty() || !out.operatorId.isEmpty() || !out.selfId.isEmpty();
    return out;
}

} // namespace corv::remoteid
