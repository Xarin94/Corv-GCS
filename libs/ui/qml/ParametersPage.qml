// SETUP → PARAMETERS: side catalog (PARAM LIST), live-editable Bento data grid,
// and interactive parameter documentation & choice-chip inspector.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Corv.Ui

Rectangle {
    id: page
    objectName: "parametersPage"
    radius: Theme.radiusLg
    color: Theme.bgSurface
    border.color: Theme.borderPanel
    border.width: Theme.hairline
    property string selected: ""
    function editBits(name) { selected = name; bitmask.openFor(name) }
    function closeBits() { bitmask.close() }
    onVisibleChanged: if (visible) Params.pageShown()

    BitmaskEditor { id: bitmask; parent: Overlay.overlay }

    Text {
        x: 18; y: 16
        text: qsTr("PARAMETERS")
        color: Theme.textMain
        font.family: Theme.fontDisplay; font.pixelSize: Theme.px(13); font.weight: Font.Bold; font.letterSpacing: 1.8
    }
    Rectangle { x: 18; y: 42; width: parent.width - 36; height: Theme.hairline; color: Theme.borderSubtle }

    Item {
        id: layout
        x: 18; y: 54
        width: parent.width - 36
        height: parent.height - 70

        // ── Left parameter catalog ──
        Rectangle {
            id: cat
            width: layout.width < 900 ? 224 : 292
            height: parent.height
            radius: Theme.radiusMd
            color: Theme.bgElevated
            border.color: Theme.borderSubtle
            border.width: Theme.hairline

            Column {
                id: catHead
                x: 10; y: 10
                width: cat.width - 20
                spacing: 8
                Item {
                    width: parent.width; height: 16
                    Text { text: qsTr("PARAM LIST"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.4 }
                    Text { anchors.right: parent.right; text: Params.catalogCount; color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                }
                CfgInput {
                    id: catSearch
                    width: parent.width
                    numeric: false
                    placeholderText: qsTr("Type a parameter name...")
                    font.family: Theme.fontUi
                    onTextEdited: catDebounce.restart()
                    Keys.onReturnPressed: { Params.catalogFilter = text; Params.fetchTyped() }
                    Keys.onEnterPressed: { Params.catalogFilter = text; Params.fetchTyped() }
                    Timer { id: catDebounce; interval: 120; onTriggered: Params.catalogFilter = catSearch.text }
                }
                Row {
                    spacing: 6
                    CfgSelect {
                        width: (catHead.width - 6) * 0.62
                        tip: "Filter by parameter group"
                        options: [{ value: "", label: "All groups" }].concat(Params.groups.map(g => ({ value: g, label: g })))
                        value: Params.catalogGroup
                        onPicked: (v) => Params.catalogGroup = v
                    }
                    CfgSelect {
                        width: (catHead.width - 6) * 0.38
                        options: [{ value: "2000", label: "2 s" }, { value: "4000", label: "4 s" }, { value: "8000", label: "8 s" }, { value: "15000", label: "15 s" }]
                        value: String(Params.fetchTimeout)
                        onPicked: (v) => Params.fetchTimeout = parseInt(v)
                        ToolTip.visible: hovered; ToolTip.text: qsTr("Per-request timeout — raise it on high-latency links")
                    }
                }
            }

            ListView {
                id: catList
                x: 1
                y: catHead.y + catHead.height + 8
                width: cat.width - 2
                height: cat.height - y - catFoot.height - 16
                clip: true
                model: Params.catalog
                ScrollBar.vertical: ScrollBar {
                    width: 4
                    policy: ScrollBar.AsNeeded
                    contentItem: Rectangle { radius: 2; color: Qt.rgba(1, 1, 1, 0.16) }
                    background: Item {}
                }
                Rectangle { anchors.top: parent.top; width: parent.width; height: Theme.hairline; color: Theme.borderSubtle }
                delegate: Rectangle {
                    id: row
                    required property string name
                    required property string value
                    required property bool loaded
                    required property bool custom
                    required property string fetchState
                    required property bool favorite
                    width: catList.width
                    height: 25
                    color: page.selected === row.name ? Qt.rgba(76 / 255, 154 / 255, 1, 0.13)
                         : custom ? Qt.rgba(76 / 255, 154 / 255, 1, 0.06)
                         : rowMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.hairline; color: Qt.rgba(1, 1, 1, 0.03) }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { page.selected = row.name; Params.fetch(row.name) }
                        ToolTip.visible: containsMouse && ToolTip.text.length > 0
                        ToolTip.text: containsMouse ? (Params.meta(row.name).title || "") : ""
                        ToolTip.delay: 500
                    }
                    Rectangle { visible: page.selected === row.name; width: 2; height: parent.height; color: Theme.accentBlue }
                    Text {
                        x: 7; width: 14
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: row.favorite ? "★" : "☆"
                        color: row.favorite ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.20)
                        font.pixelSize: Theme.px(11)
                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: Params.toggleFavorite(row.name) }
                    }
                    Text {
                        x: 26
                        width: parent.width - 26 - 72
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.name
                        elide: Text.ElideRight
                        color: row.loaded ? Theme.textMain : Theme.textMuted
                        font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                    }
                    Text {
                        anchors.right: stateMark.left; anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56
                        horizontalAlignment: Text.AlignRight
                        text: row.value
                        elide: Text.ElideLeft
                        color: Theme.accentBlue
                        font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                    }
                    Text {
                        id: stateMark
                        anchors.right: parent.right; anchors.rightMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        width: 10
                        text: row.fetchState === "pending" ? "◌" : row.fetchState === "ok" ? "●" : row.fetchState === "fail" ? "✕" : ""
                        color: row.fetchState === "pending" ? Theme.accentBlue : row.fetchState === "ok" ? Theme.accentGreen : Theme.statusRed
                        font.pixelSize: Theme.px(10)
                    }
                }
                Text {
                    visible: catList.count === 0
                    anchors.centerIn: parent
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No matching parameter.\nType a full name to read it anyway.")
                    color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                }
            }

            Column {
                id: catFoot
                x: 10
                anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                width: cat.width - 20
                spacing: 6
                Row {
                    spacing: 6
                    GcsButton { width: (catFoot.width - 6) / 2; text: "READ LISTED"; tip: "Read every parameter currently listed"; enabled: Params.linkReady; onClicked: Params.fetchListed() }
                    GcsButton { width: (catFoot.width - 6) / 2; text: "READ ★"; tip: "Read all starred parameters"; enabled: Params.linkReady; onClicked: Params.fetchFavorites() }
                }
                Text {
                    width: parent.width
                    text: Theme.tr(Params.queueText)
                    visible: text.length > 0
                    elide: Text.ElideRight
                    color: Params.queueBusy ? Theme.accentBlue : Params.queueError ? Theme.accentOrange : Theme.textDim
                    font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                }
            }
        }

        // ── Main parameter table & detail inspector ──
        Item {
            id: main
            x: cat.width + 16
            width: layout.width - x
            height: parent.height

            Flow {
                id: toolbar
                width: parent.width
                spacing: 8
                GcsButton { text: Params.reading ? "STOP" : "READ ALL"; height: 30; enabled: Params.linkReady || Params.reading; onClicked: Params.reading ? Params.cancelRead() : Params.readAll() }
                GcsButton { text: Params.changedCount ? "WRITE CHANGED (" + Params.changedCount + ")" : "WRITE CHANGED"; primary: Params.changedCount > 0; height: 30; enabled: Params.linkReady; onClicked: Params.writeChanged() }
                Row {
                    id: readRow
                    visible: Params.readText.length > 0
                    height: 30
                    spacing: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 120; height: 5; radius: 2.5
                        color: Theme.bgTrack
                        Rectangle { width: parent.width * Params.readFraction; height: parent.height; radius: 2.5; color: Theme.accentBlue }
                    }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(Params.readText); color: Theme.textMuted; font.family: Theme.fontData; font.pixelSize: Theme.px(11) }
                }
                CfgInput {
                    id: tableSearch
                    width: Math.max(180, main.width - 430 - (readRow.visible ? readRow.width + 10 : 0))
                    height: 30
                    font.family: Theme.fontUi
                    placeholderText: qsTr("Filter loaded parameters...")
                    onTextEdited: tableDebounce.restart()
                    Timer { id: tableDebounce; interval: 200; onTriggered: Params.tableFilter = tableSearch.text }
                }
                GcsButton { text: "SAVE .PARAM"; height: 30; onClicked: saveDialog.open() }
                GcsButton { text: "LOAD .PARAM"; height: 30; enabled: Params.linkReady; onClicked: loadDialog.open() }
            }

            Rectangle {
                id: tableFrame
                y: toolbar.height + 10
                width: parent.width
                height: parent.height - y - detail.height - 10
                color: Theme.bgElevated
                border.color: Theme.borderSubtle
                border.width: Theme.hairline
                radius: Theme.radiusMd
                clip: true

                readonly property real nameW: 172
                readonly property real valueW: 172
                readonly property real unitsW: 66
                readonly property real meaningW: Math.max(150, Math.min(300, width * 0.22))
                readonly property real descX: nameW + valueW + unitsW + meaningW

                Rectangle {
                    id: head
                    width: parent.width; height: 32
                    color: Theme.bgSurface
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Row {
                        anchors.fill: parent
                        Repeater {
                            model: [["NAME", tableFrame.nameW], ["VALUE", tableFrame.valueW], ["UNITS", tableFrame.unitsW],
                                    ["MEANING / RANGE", tableFrame.meaningW], ["DESCRIPTION", tableFrame.width - tableFrame.descX]]
                            delegate: Text {
                                required property var modelData
                                width: modelData[1]; height: 32
                                leftPadding: 12
                                verticalAlignment: Text.AlignVCenter
                                text: Theme.tr(modelData[0])
                                elide: Text.ElideRight
                                color: Theme.textMuted
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.3
                            }
                        }
                    }
                }

                ListView {
                    id: table
                    y: head.height
                    width: parent.width
                    height: parent.height - head.height
                    clip: true
                    model: Params.table
                    reuseItems: true
                    ScrollBar.vertical: ScrollBar {
                        width: 5
                        policy: ScrollBar.AsNeeded
                        contentItem: Rectangle { radius: 2.5; color: Qt.rgba(1, 1, 1, 0.16) }
                        background: Item {}
                    }
                    delegate: Rectangle {
                        id: prow
                        required property string name
                        required property string value
                        required property string desc
                        required property bool edited
                        required property string editText
                        required property string title
                        required property string units
                        required property string kind
                        required property string meaning
                        required property var options
                        required property bool outOfRange
                        readonly property bool selected: page.selected === name
                        width: table.width
                        height: 32
                        color: selected ? Qt.rgba(76 / 255, 154 / 255, 1, 0.11) : (hover.hovered ? Qt.rgba(1, 1, 1, 0.03) : "transparent")
                        HoverHandler { id: hover }
                        MouseArea { anchors.fill: parent; onClicked: page.selected = prow.name }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.hairline; color: Qt.rgba(1, 1, 1, 0.04) }
                        Rectangle { visible: prow.selected; width: 2; height: parent.height; color: Theme.accentBlue }

                        Text {
                            width: tableFrame.nameW
                            height: parent.height
                            leftPadding: 12
                            verticalAlignment: Text.AlignVCenter
                            text: prow.name
                            elide: Text.ElideRight
                            color: Theme.textMain
                            font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                        }
                        CfgSelect {
                            visible: prow.kind === "values" && prow.options.length > 0
                            x: tableFrame.nameW + 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: tableFrame.valueW - 12
                            height: 24
                            popupMinWidth: 280
                            options: visible ? prow.options : []
                            value: prow.editText
                            onPicked: (v) => { page.selected = prow.name; Params.setEdit(prow.name, v) }
                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusSm
                                color: "transparent"
                                visible: prow.edited
                                border.color: Theme.accentOrange
                                border.width: 1
                            }
                        }
                        CfgInput {
                            visible: !(prow.kind === "values" && prow.options.length > 0)
                            x: tableFrame.nameW + 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: tableFrame.valueW - 12 - (prow.kind === "bitmask" ? 30 : 0)
                            height: 24
                            text: prow.editText
                            color: prow.edited ? Theme.accentOrange : Theme.accentBlue
                            frame: prow.outOfRange ? Theme.statusRed : prow.edited ? Theme.accentOrange : Theme.borderInput
                            onActiveFocusChanged: if (activeFocus) page.selected = prow.name
                            onCommitted: (t) => Params.setEdit(prow.name, t)
                        }
                        GcsButton {
                            visible: prow.kind === "bitmask"
                            x: tableFrame.nameW + tableFrame.valueW - 6 - width
                            anchors.verticalCenter: parent.verticalCenter
                            width: 26; height: 24
                            text: "▦"
                            fontSize: Theme.px(11.5)
                            tip: "Edit the bits"
                            onClicked: { page.selected = prow.name; bitmask.openFor(prow.name) }
                        }
                        Text {
                            x: tableFrame.nameW + tableFrame.valueW
                            width: tableFrame.unitsW
                            height: parent.height
                            leftPadding: 12
                            verticalAlignment: Text.AlignVCenter
                            text: prow.units
                            elide: Text.ElideRight
                            color: Theme.textMuted
                            font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                        }
                        Text {
                            x: tableFrame.nameW + tableFrame.valueW + tableFrame.unitsW
                            width: tableFrame.meaningW
                            height: parent.height
                            leftPadding: 12
                            verticalAlignment: Text.AlignVCenter
                            text: prow.meaning
                            elide: Text.ElideRight
                            color: prow.outOfRange ? Theme.statusRed : prow.kind === "number" ? Theme.textDim : Theme.textMutedBright
                            font.family: prow.kind === "number" ? Theme.fontData : Theme.fontUi
                            font.pixelSize: Theme.px(prow.kind === "number" ? 10 : 11)
                        }
                        Row {
                            x: tableFrame.descX
                            width: parent.width - x - 8
                            height: parent.height
                            leftPadding: 12
                            spacing: 8
                            Text {
                                id: titleText
                                width: Math.min(implicitWidth, (parent.width - 12) * 0.5)
                                height: parent.height
                                verticalAlignment: Text.AlignVCenter
                                text: prow.title
                                visible: text.length > 0
                                elide: Text.ElideRight
                                color: Theme.textMain
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width - 12 - (titleText.visible ? titleText.width + 8 : 0)
                                height: parent.height
                                verticalAlignment: Text.AlignVCenter
                                text: prow.desc
                                elide: Text.ElideRight
                                color: Theme.textDim
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                            }
                        }
                    }
                    Text {
                        visible: table.count === 0
                        anchors.centerIn: parent
                        horizontalAlignment: Text.AlignHCenter
                        text: Theme.tr(Params.loadedCount === 0 ? "No parameters loaded.\nREAD ALL, or pick names in the PARAM LIST." : "No parameter matches the filter.")
                        color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
                    }
                }
            }

            // ── Selected parameter inspector ──
            Rectangle {
                id: detail
                readonly property var info: page.selected.length > 0 && Params.metaRev >= 0 ? Params.meta(page.selected) : null
                readonly property var choices: !info ? [] : info.kind === "bitmask" ? info.bits : info.kind === "values" ? info.values : []
                anchors.bottom: parent.bottom
                width: parent.width
                height: choices.length > 0 ? Math.max(190, Math.min(250, main.height * 0.36)) : 132
                radius: Theme.radiusMd
                color: "#0D1017"
                border.color: Theme.borderSubtle
                border.width: Theme.hairline

                component Badge: Rectangle {
                    property alias text: badgeText.text
                    property color tint: Theme.accentOrange
                    anchors.verticalCenter: parent.verticalCenter
                    width: badgeText.implicitWidth + 12; height: 18; radius: Theme.radiusXs
                    color: Qt.rgba(tint.r, tint.g, tint.b, 0.12)
                    border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.42)
                    border.width: 1
                    Text { id: badgeText; anchors.centerIn: parent; color: parent.tint; font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                }

                Text {
                    visible: !detail.info
                    anchors.centerIn: parent
                    text: qsTr("Click a parameter, here or in the PARAM LIST, to see what it does, its range and what each value or bit means.")
                    color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
                }

                Column {
                    id: docs
                    visible: !!detail.info
                    x: 14; y: 10
                    width: parent.width - 28
                    spacing: 6
                    Row {
                        spacing: 10
                        height: 20
                        Text { anchors.verticalCenter: parent.verticalCenter; text: detail.info ? detail.info.name : ""; color: Theme.accentBlue; font.family: Theme.fontData; font.pixelSize: Theme.px(13); font.weight: Font.Bold }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: Theme.tr(detail.info && detail.info.title ? detail.info.title : (detail.info && !detail.info.known ? "Not documented for this firmware" : ""))
                            color: detail.info && detail.info.known ? Theme.textMain : Theme.textDim
                            font.family: Theme.fontUi; font.pixelSize: Theme.px(13); font.weight: Font.DemiBold
                        }
                        Badge { visible: !!detail.info && !!detail.info.reboot; text: qsTr("REBOOT REQUIRED") }
                        Badge { visible: !!detail.info && !!detail.info.readOnly; text: qsTr("READ ONLY"); tint: Theme.statusRed }
                        Badge { visible: !!detail.info && detail.info.user === "Advanced"; text: qsTr("ADVANCED"); tint: Theme.textMuted }
                        Badge { visible: !!detail.info && !!detail.info.outOfRange; text: qsTr("OUT OF RANGE"); tint: Theme.statusRed }
                        Badge { visible: !!detail.info && !!detail.info.lastRelease; text: detail.info ? qsTr("UP TO FIRMWARE ") + detail.info.lastRelease : ""; tint: Theme.textMuted }
                    }
                    Text {
                        width: parent.width
                        text: detail.info ? (detail.info.description || "") : ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        color: Theme.textMutedBright
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
                    }
                    Row {
                        spacing: 18
                        height: 26
                        Repeater {
                            model: detail.info ? [
                                ["VALUE", detail.info.current + (detail.info.edited && detail.info.value !== "" ? "  (vehicle " + detail.info.value + ")" : "")],
                                ["UNITS", detail.info.units || ""],
                                ["RANGE", detail.info.range || ""],
                                ["INCREMENT", detail.info.increment || ""],
                                [detail.info.kind === "bitmask" ? "BITS SET" : "MEANING", detail.info.kind === "number" ? "" : (detail.info.meaning || "")]
                            ].filter(f => f[1] !== "") : []
                            delegate: Row {
                                required property var modelData
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                Text { anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(parent.modelData[0]); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.1 }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: Theme.tr(parent.modelData[1])
                                    width: Math.min(implicitWidth, 420)
                                    elide: Text.ElideRight
                                    color: Theme.accentBlue; font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                                }
                            }
                        }
                        GcsButton {
                            visible: !!detail.info && detail.info.kind === "bitmask"
                            anchors.verticalCenter: parent.verticalCenter
                            height: 24
                            text: "EDIT BITS"
                            onClicked: bitmask.openFor(page.selected)
                        }
                    }
                }

                Flickable {
                    id: choiceView
                    visible: detail.choices.length > 0
                    x: 14
                    y: docs.y + docs.height + 6
                    width: parent.width - 28
                    height: parent.height - y - 32
                    contentHeight: choiceFlow.height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        width: 4
                        policy: choiceView.contentHeight > choiceView.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        contentItem: Rectangle { radius: 2; color: Qt.rgba(1, 1, 1, 0.16) }
                        background: Item {}
                    }
                    Flow {
                        id: choiceFlow
                        width: choiceView.width - 14
                        spacing: 5
                        Repeater {
                            model: detail.choices
                            delegate: Rectangle {
                                id: chip
                                required property var modelData
                                readonly property bool bit: modelData.bit !== undefined
                                readonly property bool on: bit ? modelData.set : modelData.value === detail.info.current
                                readonly property bool canSet: detail.info.loaded && !detail.info.readOnly
                                width: chipRow.implicitWidth + 16
                                height: 23
                                radius: Theme.radiusSm
                                color: on ? Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.16) : chipHover.hovered && canSet ? Theme.bgControlHover : Theme.bgControl
                                border.color: on ? Theme.accentBlue : Theme.borderInput
                                border.width: 1
                                Row {
                                    id: chipRow
                                    x: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 6
                                    Text { text: chip.bit ? qsTr("bit ") + chip.modelData.bit : chip.modelData.value; color: Theme.accentBlue; font.family: Theme.fontData; font.pixelSize: Theme.px(10); font.weight: Font.Bold }
                                    Text { text: chip.modelData.label; color: chip.on ? Theme.textMain : Theme.textMutedBright; font.family: Theme.fontUi; font.pixelSize: Theme.px(11) }
                                }
                                HoverHandler { id: chipHover; cursorShape: chip.canSet ? Qt.PointingHandCursor : Qt.ArrowCursor }
                                TapHandler {
                                    enabled: chip.canSet
                                    onTapped: chip.bit ? Params.toggleBit(page.selected, chip.modelData.bit) : Params.setEdit(page.selected, chip.modelData.value)
                                }
                                ToolTip.visible: chip.bit && chipHover.hovered
                                ToolTip.text: chip.bit ? qsTr("adds ") + chip.modelData.value : ""
                                ToolTip.delay: 400
                            }
                        }
                    }
                }

                Row {
                    anchors.right: parent.right; anchors.rightMargin: 12
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                    spacing: 8
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Theme.tr(Params.metaSource)
                        color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                    }
                    GcsButton {
                        height: 21
                        fontSize: Theme.px(9.5)
                        text: Params.metaBusy ? "DOWNLOADING…" : "UPDATE DESCRIPTIONS"
                        enabled: !Params.metaBusy
                        tip: "Download the latest parameter documentation of this firmware from autotest.ardupilot.org"
                        onClicked: Params.updateMeta()
                    }
                    GcsButton {
                        height: 21
                        fontSize: Theme.px(9.5)
                        text: "BUNDLED"
                        visible: Params.metaSource.indexOf("autotest") >= 0
                        tip: "Go back to the documentation shipped with the GCS"
                        onClicked: Params.resetMeta()
                    }
                }
            }
        }
    }

    FileDialog {
        id: saveDialog
        title: "Save parameters"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "param"
        nameFilters: ["Parameter files (*.param *.txt)"]
        onAccepted: Params.saveFile(selectedFile)
    }
    FileDialog {
        id: loadDialog
        title: "Load parameters"
        nameFilters: ["Parameter files (*.param *.txt)", "All files (*)"]
        onAccepted: Params.loadFile(selectedFile)
    }
}
