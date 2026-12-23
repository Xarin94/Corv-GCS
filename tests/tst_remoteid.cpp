// tst_remoteid - SETUP → DRONE ID helpers: the EU operator registration number
// (check character with the secret part) and the identity a vehicle keeps in
// @SYS/persistent.parm.
#include "vehicle/RemoteId.h"

#include <QtTest>

using namespace corv::remoteid;

class TestRemoteId : public QObject
{
    Q_OBJECT
private slots:
    void checkCharacter()
    {
        // The example of the EASA / ASD-STAN documents: FIN87astrdge12k8-xyz
        QCOMPARE(luhn36(QStringLiteral("87astrdge12kxyz")), QChar('8'));
        // Upper case is the same number
        QCOMPARE(luhn36(QStringLiteral("87ASTRDGE12KXYZ")), QChar('8'));
        QVERIFY(luhn36(QStringLiteral("87astrdge12k#yz")).isNull());
    }

    void operatorId()
    {
        OperatorId o = parseOperatorId(QStringLiteral(" FIN87astrdge12k8-xyz "));
        QVERIFY(o.euFormat && o.checked && o.checksumOk);
        QCOMPARE(o.broadcast, QStringLiteral("FIN87astrdge12k8"));

        o = parseOperatorId(QStringLiteral("FIN87astrdge12k9-xyz"));
        QVERIFY(o.euFormat && o.checked && !o.checksumOk);

        o = parseOperatorId(QStringLiteral("FIN87astrdge12k8"));
        QVERIFY(o.euFormat && !o.checked);
        QCOMPARE(o.broadcast, QStringLiteral("FIN87astrdge12k8"));

        o = parseOperatorId(QStringLiteral("US-OPERATOR-1"));
        QVERIFY(!o.euFormat && !o.tooLong && !o.empty);
        QCOMPARE(o.broadcast, QStringLiteral("US-OPERATOR-1"));

        QVERIFY(parseOperatorId(QStringLiteral("123456789012345678901")).tooLong);
        QVERIFY(parseOperatorId(QStringLiteral("  ")).empty);
    }

    void storedIds()
    {
        StoredIds s = parsePersistentParams("DID_BASIC_ID=1,2,S31TEST0000000001\n"
                                            "DID_OP_ID=0,ITATEST000000000\n"
                                            "DID_SELF_ID=0,bench test, S31\n");
        QVERIFY(s.any && !s.locked);
        QCOMPARE(s.idType, 1);
        QCOMPARE(s.uaType, 2);
        QCOMPARE(s.uasId, QStringLiteral("S31TEST0000000001"));
        QCOMPARE(s.operatorId, QStringLiteral("ITATEST000000000"));
        QCOMPARE(s.selfId, QStringLiteral("bench test, S31"));

        // A locked UAS ID wins over the one stored from the GCS
        s = parsePersistentParams("DID_UAS_ID=LOCKED123\nDID_UAS_ID_TYPE=1\nDID_UA_TYPE=2\nDID_BASIC_ID=1,2,OTHER\n");
        QVERIFY(s.locked);
        QCOMPARE(s.uasId, QStringLiteral("LOCKED123"));
        QCOMPARE(s.uaType, 2);

        s = parsePersistentParams("");
        QVERIFY(!s.any);
    }
};

QTEST_GUILESS_MAIN(TestRemoteId)
#include "tst_remoteid.moc"
