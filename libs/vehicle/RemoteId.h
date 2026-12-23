// RemoteId.h - Remote ID (OpenDroneID, ASTM F3411 / ASD-STAN EN 4709-002)
// helpers for SETUP → DRONE ID: the EU UAS operator registration number and the
// identity a vehicle keeps across reboots.
//
// An EU registration number is the country code, 12 characters, a check
// character and, after a dash, 3 secret characters: "FIN87astrdge12k8-xyz".
// Only the first 16 characters are broadcast; the secret ones let the check
// character be verified (Luhn mod 36 over the 12 characters and the secret).
//
// The S31 ArduPilot port keeps what the GCS sent in its persistent parameters,
// read over MAVFTP as @SYS/persistent.parm ("NAME=value" lines):
//   DID_BASIC_ID  "<id type>,<UA type>,<UAS ID>"
//   DID_OP_ID     "<operator ID type>,<operator ID>"
//   DID_SELF_ID   "<description type>,<description>"
//   DID_UAS_ID, DID_UAS_ID_TYPE, DID_UA_TYPE: a locked UAS ID (DID_OPTIONS bit 2)
#pragma once

#include <QByteArray>
#include <QString>

namespace corv::remoteid {

/// The check character of `s` (0-9, a-z), Luhn mod 36: what follows the 12
/// characters when `s` is those 12 and the 3 secret ones.
QChar luhn36(const QString &s);

struct OperatorId {
    bool empty = true;
    bool euFormat = false;      // country code + 13 characters
    bool checked = false;       // the secret part was given and the check character verified
    bool checksumOk = false;
    bool tooLong = false;       // more than the 20 characters of the message
    QString broadcast;          // what goes to the vehicle: the 16 public characters, or the text as typed
    QString message;            // for the operator
};
/// The number as typed, with or without "-" and the secret characters.
OperatorId parseOperatorId(const QString &text);

struct StoredIds {
    bool any = false;           // something stored
    bool locked = false;        // DID_UAS_ID: the UAS ID can no longer change
    int idType = 0, uaType = 0;
    QString uasId;
    int operatorIdType = 0;
    QString operatorId;
    int selfIdType = 0;
    QString selfId;
};
/// The text of @SYS/persistent.parm.
StoredIds parsePersistentParams(const QByteArray &text);

} // namespace corv::remoteid
