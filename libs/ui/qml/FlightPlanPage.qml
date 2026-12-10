// FLIGHT PLAN workspace: left 332 px mission inspector dock, full-bleed map with floating
// SpaceX/Anduril tool & layer capsules, and 172 px elevation & Fresnel link profile at bottom.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Corv.Ui

Item {
    id: page
    property bool shown: false
    property string popover: ""
    property bool menuOpen: false
    onShownChanged: Plan.pageShown(shown)

    readonly property var icon: ({
        select: [{ d: "M5 3l14 8-6 2-3 6z", stroke: 1.8, join: "round" }],
        waypoint: [{ d: "M12 21s7-6.5 7-12a7 7 0 1 0-14 0c0 5.5 7 12 7 12z", stroke: 1.8, join: "round" }, { d: Icons.circle(12, 9, 2.4), stroke: 1.8 }],
        circle: [{ d: Icons.circle(12, 12, 8), stroke: 1.8 }, { d: Icons.circle(12, 12, 1.5), fill: true }, { d: "M12 12h8", stroke: 1.8, dash: [2, 2] }],
        perimeter: [{ d: "M5 6l9-2 6 7-4 9-11-3z", stroke: 1.8, join: "round" }, { d: Icons.circle(5, 6, 1.5), fill: true },
                    { d: Icons.circle(14, 4, 1.5), fill: true }, { d: Icons.circle(20, 11, 1.5), fill: true },
                    { d: Icons.circle(16, 20, 1.5), fill: true }, { d: Icons.circle(5, 17, 1.5), fill: true }],
        area: [{ d: "M4 5l16-1v15L4 20z", stroke: 1.8, join: "round" }, { d: "M7 8.5h10M7 12h10M7 15.5h10", stroke: 1.3 }],
        corridor: [{ d: "M3 18c4-2 5-9 9-9s5 6 9 4", stroke: 1.8, cap: "round" }, { d: "M3 13c4-2 5-9 9-9s5 6 9 4", stroke: 1.2, cap: "round", opacity: 0.6 },
                   { d: "M3 23c4-2 5-9 9-9s5 6 9 4", stroke: 1.2, cap: "round", opacity: 0.6 }],
        poi: [{ d: Icons.circle(12, 12, 3), stroke: 1.8 }, { d: "M12 2v4M12 18v4M2 12h4M18 12h4", stroke: 1.8, cap: "round" }],
        landing: [{ d: "M12 3v11", stroke: 1.8, cap: "round" }, { d: "M7 10l5 5 5-5", stroke: 1.8, cap: "round", join: "round" }, { d: "M4 20h16", stroke: 1.8, cap: "round" }],
        operator: [{ d: "M12 22v-9", stroke: 1.8, cap: "round" }, { d: Icons.circle(12, 10.5, 2.2), stroke: 1.8 },
                   { d: "M8.3 6.8a5.2 5.2 0 0 0 0 7.4M15.7 6.8a5.2 5.2 0 0 1 0 7.4", stroke: 1.8, cap: "round" },
                   { d: "M5.5 4a9.2 9.2 0 0 0 0 13M18.5 4a9.2 9.2 0 0 1 0 13", stroke: 1.8, cap: "round" }],
        trash: [{ d: "M4 7h16M10 11v6M14 11v6M6 7l1 13h10l1-13M9 7V4h6v3", stroke: 1.8, cap: "round", join: "round" }],
        warn: [{ d: "M12 3L2 21h20z", stroke: 1.8, join: "round" }, { d: "M12 10v5M12 18v.5", stroke: 1.8, cap: "round" }],
        camera: [{ d: "M3 8h4l2-3h6l2 3h4v11H3z", stroke: 1.8, join: "round" }, { d: Icons.circle(12, 13, 3.3), stroke: 1.8 }],
        gear: [{ d: Icons.circle(12, 12, 3), stroke: 1.8 },
               { d: "M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z", stroke: 1.7 }],
        menu: [{ d: Icons.circle(5, 12, 1.8), fill: true }, { d: Icons.circle(12, 12, 1.8), fill: true }, { d: Icons.circle(19, 12, 1.8), fill: true }],
        undo: [{ d: "M9 14 4 9l5-5", stroke: 1.8, cap: "round", join: "round" }, { d: "M4 9h11a5 5 0 0 1 0 10h-3", stroke: 1.8, cap: "round" }],
        redo: [{ d: "m15 14 5-5-5-5", stroke: 1.8, cap: "round", join: "round" }, { d: "M20 9H9a5 5 0 0 0 0 10h3", stroke: 1.8, cap: "round" }]
    })

    function togglePopover(which) { menuOpen = false; popover = popover === which ? "" : which }
    function boldify(s) { return String(s).replace(/<b>/g, "<font color=\"" + (Theme.light ? "#0F172A" : "#E2E8F0") + "\">").replace(/<\/b>/g, "</font>") }

    Connections {
        target: Plan
        function onOpenPopover(which) { page.menuOpen = false; page.popover = which }
        function onScrollToSegment(index) { segList.positionViewAtIndex(index, ListView.Contain) }
        function onSaveFileRequested(name) { exportDialog.selectedFile = "file:///" + name; exportDialog.open() }
    }

    Shortcut { sequence: "Escape"; enabled: page.shown; onActivated: { ctxMenu.visible = false; page.popover = ""; page.menuOpen = false; Plan.escape() } }
    Shortcut { sequences: ["Return", "Enter"]; enabled: page.shown && Plan.drafting; onActivated: Plan.finishDraft() }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: page.shown && Plan.selectedId.length > 0; onActivated: Plan.deleteSelected() }
    Shortcut { sequence: "Ctrl+Z"; enabled: page.shown; onActivated: Plan.undo() }
    Shortcut { sequences: ["Ctrl+Y", "Ctrl+Shift+Z"]; enabled: page.shown; onActivated: Plan.redo() }
    Repeater {
        model: ["V", "W", "C", "P", "A", "K", "I", "L", "O"]
        delegate: Item {
            required property string modelData
            Shortcut { sequence: parent.modelData; enabled: page.shown; onActivated: Plan.keyTool(parent.modelData) }
        }
    }

    // The profile at the bottom: 174 px; on a short screen folded to its title, opened by a tap
    property bool profileOpen: !Theme.compact
    readonly property real profileH: !Theme.compact ? 174 : profileOpen ? 128 : 24

    Item {
        id: layout
        width: parent.width
        height: parent.height - page.profileH

        // ── Left Mission Dock ──
        Rectangle {
            id: side
            width: 332
            height: parent.height
            color: Theme.bgDrawer
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.borderAccent }

            // Route Summary Card
            Rectangle {
                id: card
                width: 331
                height: cardCol.implicitHeight + 22
                color: Theme.bgElevated
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }

                Column {
                    id: cardCol
                    x: 14
                    y: 11
                    width: 303
                    spacing: 0

                    // Mission Title & Quick Popovers
                    Item {
                        width: parent.width
                        height: 26
                        Rectangle {
                            id: statusDot
                            width: 8; height: 8; radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: Plan.status === "ok" ? Theme.accentGreen : Plan.status === "warn" ? Theme.accentOrange
                                 : Plan.status === "error" ? Theme.accentRed : Plan.status === "busy" ? Theme.accentBlue : Theme.textDim
                            Rectangle {
                                z: -1
                                anchors.centerIn: parent
                                width: 14; height: 14; radius: 7
                                color: Plan.status === "ok" ? Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.22) : Plan.status === "warn" ? Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.24)
                                     : Plan.status === "error" ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.28) : Qt.rgba(1, 1, 1, 0.05)
                            }
                            SequentialAnimation on opacity {
                                running: Plan.status === "busy"
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.25; duration: 400; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 1; duration: 400; easing.type: Easing.InOutSine }
                                onStopped: statusDot.opacity = 1
                            }
                            HoverHandler { id: statusHover }
                            ToolTip.visible: statusHover.hovered
                            ToolTip.text: Theme.tr(Plan.statusTitle)
                        }
                        TextField {
                            id: nameField
                            x: 16
                            width: 164
                            height: 26
                            leftPadding: 2
                            rightPadding: 2
                            topPadding: 2
                            bottomPadding: 2
                            text: Plan.routeName
                            placeholderText: qsTr("Untitled route")
                            placeholderTextColor: Theme.textDim
                            color: Theme.textMain
                            font.family: Theme.fontDisplay
                            font.pixelSize: Theme.px(14)
                            font.weight: Font.Bold
                            selectByMouse: true
                            background: Rectangle {
                                color: "transparent"
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    width: parent.width
                                    height: 1
                                    color: nameField.activeFocus || nameHover.hovered ? Theme.borderAccentMid : "transparent"
                                }
                            }
                            HoverHandler { id: nameHover }
                            onEditingFinished: if (text !== Plan.routeName) Plan.setRouteName(text)
                        }
                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            FpIconButton { parts: page.icon.camera; iconSize: 15; tip: "Camera & gimbal"; onClicked: page.togglePopover("camera") }
                            FpIconButton { parts: page.icon.operator; iconSize: 15; tip: "Radio link"; onClicked: page.togglePopover("radio") }
                            FpIconButton { parts: page.icon.gear; iconSize: 15; tip: "Route settings"; onClicked: page.togglePopover("route") }
                            FpIconButton { parts: page.icon.menu; iconSize: 15; tip: "Route menu"; onClicked: { page.popover = ""; page.menuOpen = !page.menuOpen } }
                        }
                    }

                    Item { width: 1; height: 10 }

                    // 4-Cell Telemetry Strip
                    Row {
                        spacing: 5
                        Repeater {
                            model: ["LENGTH", "TIME", "WAYPOINTS", "MAX AGL"]
                            delegate: Rectangle {
                                required property string modelData
                                required property int index
                                width: (303 - 15) / 4
                                height: 42
                                radius: Theme.radiusSm
                                color: Theme.bgRecessed
                                border.color: Theme.borderSubtle
                                border.width: 1
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 6
                                    text: Plan.stats[parent.index]
                                    color: Theme.textMain
                                    font.family: Theme.fontDisplay
                                    font.weight: Font.Bold
                                    font.pixelSize: Theme.px(13)
                                    font.features: { "tnum": 1 }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 25
                                    text: Theme.tr(parent.modelData)
                                    color: Theme.textDim
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(8)
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.8
                                }
                            }
                        }
                    }

                    Item { width: 1; height: 9 }

                    // Route Parameter Pills
                    Flow {
                        id: chips
                        width: parent.width
                        spacing: 4
                        HoverHandler { id: chipsHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: page.togglePopover("route") }
                        Repeater {
                            model: Plan.chips
                            delegate: Rectangle {
                                required property var modelData
                                readonly property color tone: modelData.cls === "link-good" ? Theme.accentGreen : modelData.cls === "link-degraded" ? Theme.accentOrange
                                                            : modelData.cls === "link-marginal" ? Theme.statusRed : modelData.cls === "link-none" ? Theme.textMuted : Theme.textMutedBright
                                width: chipText.implicitWidth + 12
                                height: 18
                                radius: Theme.radiusXs
                                color: Theme.bgControl
                                border.color: modelData.cls ? Qt.rgba(tone.r, tone.g, tone.b, 0.42) : chipsHover.hovered ? Theme.borderHover : Theme.borderSubtle
                                border.width: 1
                                Text {
                                    id: chipText
                                    anchors.centerIn: parent
                                    text: Theme.tr(parent.modelData.text)
                                    color: parent.tone
                                    font.family: Theme.fontData
                                    font.pixelSize: Theme.px(10)
                                }
                            }
                        }
                    }

                    Item { width: 1; height: 8 }

                    // Validation Issues
                    Column {
                        width: parent.width
                        spacing: 3
                        visible: Plan.issues.length > 0
                        bottomPadding: 8
                        Repeater {
                            model: Plan.issues
                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool err: modelData.level === "error"
                                readonly property bool wrn: modelData.level === "warn"
                                width: parent.width
                                height: issueText.implicitHeight + 8
                                radius: Theme.radiusXs
                                color: err ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.12) : wrn ? Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.10) : Qt.rgba(1, 1, 1, 0.04)
                                Rectangle { width: 2.5; height: parent.height; radius: 1; color: parent.err ? Theme.accentRed : parent.wrn ? Theme.accentOrange : Theme.accentBlue }
                                Text {
                                    id: issueText
                                    x: 9; y: 4
                                    width: parent.width - 16
                                    wrapMode: Text.Wrap
                                    textFormat: Text.StyledText
                                    text: (parent.modelData.where ? "<font face=\"IBM Plex Mono\" color=\"#F3F5F8\"><b>" + parent.modelData.where + "</b></font> " : "") + Theme.tr(parent.modelData.text)
                                    color: parent.err ? "#FCA5A5" : parent.wrn ? "#FDE68A" : Theme.textMutedBright
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(11)
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: parent.modelData.segId.length > 0
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: Plan.issueClicked(parent.modelData.segId)
                                }
                            }
                        }
                    }

                    Row {
                        spacing: 7
                        GcsButton {
                            width: 148; height: 29; fontSize: Theme.px(10.5); spacing: 0.8
                            primary: true
                            blocked: Plan.uploadBlocked
                            text: Plan.uploadText
                            tip: "Write the calculated route to the autopilot"
                            onClicked: Plan.upload()
                        }
                        GcsButton {
                            width: 148; height: 29; fontSize: Theme.px(10.5); spacing: 0.8
                            text: Plan.readText
                            tip: "Read the mission stored on the autopilot"
                            onClicked: Plan.read()
                        }
                    }
                    Item { width: 1; height: 6 }
                    Row {
                        spacing: 7
                        GcsButton { width: 148; height: 29; fontSize: Theme.px(10.5); spacing: 0.8; text: Plan.saveText; tip: "Save to the local mission library"; onClicked: Plan.save() }
                        GcsButton { width: 148; height: 29; fontSize: Theme.px(10.5); spacing: 0.8; text: "LIBRARY"; tip: "Open the local mission library"; onClicked: Plan.openLibrary() }
                    }
                }
            }

            // Segments Header
            Item {
                id: listHead
                y: card.height
                width: 331
                height: 38
                Row {
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Text { text: qsTr("SEGMENTS"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 1.6 }
                    Text { text: Plan.segmentCount ? String(Plan.segmentCount) : ""; color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(11); font.weight: Font.DemiBold }
                }
                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    FpIconButton { parts: page.icon.undo; enabled: Plan.canUndo; tip: Plan.undoTip; onClicked: Plan.undo() }
                    FpIconButton { parts: page.icon.redo; enabled: Plan.canRedo; tip: Plan.redoTip; onClicked: Plan.redo() }
                }
            }

            // Empty Plan Hint
            Column {
                visible: Plan.segmentCount === 0
                x: 18
                y: listHead.y + listHead.height + 16
                width: 331 - 36
                spacing: 8
                Text { text: qsTr("No segments yet"); color: Theme.textMain; font.family: Theme.fontDisplay; font.pixelSize: Theme.px(14); font.weight: Font.Bold }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    lineHeight: 1.45
                    text: qsTr("Pick a tool on the map: a <b>waypoint</b>, a <b>circle</b>, a <b>perimeter</b> to fly around, an <b>area</b> to scan, a <b>corridor</b> to map, a <b>POI</b> for the camera, a <b>landing</b>.")
                    color: Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(12)
                }
                Text {
                    topPadding: 2
                    width: parent.width
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    lineHeight: 1.4
                    text: qsTr("The route is calculated as you draw. Open <b>⚙ Route settings</b> for altitude mode, speed, take-off and what happens at the end.")
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(11)
                }
            }

            // Segment Cards List
            ListView {
                id: segList
                x: 10
                y: listHead.y + listHead.height
                width: 311
                height: side.height - y
                clip: true
                spacing: 5
                bottomMargin: 14
                boundsBehavior: Flickable.StopAtBounds
                model: Plan.segmentModel
                ScrollBar.vertical: ScrollBar { width: 5 }
                property int dragFrom: -1
                property int dragOver: -1

                delegate: Rectangle {
                    id: seg
                    required property string segId
                    required property int segIndex
                    required property string segType
                    required property string segLabel
                    required property string segColor
                    required property string summary
                    required property string worst
                    required property string issuesText
                    required property bool open

                    width: segList.width
                    height: segHead.height + (open ? inspector.height : 0) + 2
                    radius: Theme.radiusMd
                    color: open ? Theme.bgSurfaceHover : segHover.hovered ? Theme.bgSurface : Theme.bgElevated
                    border.color: worst === "error" ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.45) : open ? Theme.borderHover : Theme.borderSubtle
                    border.width: 1
                    opacity: segList.dragFrom === segIndex ? 0.4 : 1
                    HoverHandler { id: segHover }

                    Rectangle { x: 0; y: 4; width: 3; height: parent.height - 8; color: seg.segColor; radius: 1.5 }
                    Rectangle { visible: segList.dragOver === seg.segIndex && segList.dragFrom !== seg.segIndex; width: parent.width; height: 2; color: Theme.accentBlue }

                    Item {
                        id: segHead
                        width: parent.width
                        height: 40
                        Rectangle {
                            id: idxPill
                            x: 11
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(20, idxText.implicitWidth + 8)
                            height: 20
                            radius: Theme.radiusSm
                            color: Qt.rgba(Qt.color(seg.segColor).r, Qt.color(seg.segColor).g, Qt.color(seg.segColor).b, 0.18)
                            border.color: Qt.rgba(Qt.color(seg.segColor).r, Qt.color(seg.segColor).g, Qt.color(seg.segColor).b, 0.55)
                            border.width: 1
                            Text { id: idxText; anchors.centerIn: parent; text: seg.segIndex + 1; color: seg.segColor; font.family: Theme.fontData; font.pixelSize: Theme.px(11); font.weight: Font.Bold }
                        }
                        SvgIcon {
                            id: segIcon
                            x: idxPill.x + idxPill.width + 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: 15; height: 15
                            parts: page.icon[seg.segType] || []
                            color: seg.segColor
                        }
                        Column {
                            x: segIcon.x + 22
                            anchors.verticalCenter: parent.verticalCenter
                            width: delBtn.x - x - 6 - (badge.visible ? 20 : 0)
                            spacing: 1
                            Text { width: parent.width; elide: Text.ElideRight; text: Theme.tr(seg.segLabel); color: Theme.textMain; font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.DemiBold }
                            Text { width: parent.width; elide: Text.ElideRight; text: Theme.tr(seg.summary); color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                        }
                        SvgIcon {
                            id: badge
                            visible: seg.worst.length > 0
                            x: delBtn.x - 20
                            anchors.verticalCenter: parent.verticalCenter
                            width: 13; height: 13
                            parts: page.icon.warn
                            color: seg.worst === "error" ? Theme.statusRed : Theme.accentOrange
                            HoverHandler { id: badgeHover }
                            ToolTip.visible: badgeHover.hovered
                            ToolTip.text: Theme.tr(seg.issuesText)
                        }
                        MouseArea {
                            anchors.fill: parent
                            anchors.rightMargin: 32
                            property real pressY: 0
                            property bool dragging: false
                            cursorShape: dragging ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                            onPressed: (m) => { pressY = m.y; dragging = false }
                            onPositionChanged: (m) => {
                                if (!dragging && Math.abs(m.y - pressY) > 6) { dragging = true; segList.dragFrom = seg.segIndex }
                                if (dragging) {
                                    const p = mapToItem(segList.contentItem, m.x, m.y)
                                    segList.dragOver = segList.indexAt(10, p.y)
                                }
                            }
                            onReleased: {
                                if (dragging && segList.dragOver >= 0 && segList.dragOver !== segList.dragFrom) Plan.moveSegment(segList.dragFrom, segList.dragOver)
                                else if (!dragging) Plan.toggleSegment(seg.segId, false)
                                dragging = false
                                segList.dragFrom = -1
                                segList.dragOver = -1
                            }
                            onDoubleClicked: Plan.selectSegment(seg.segId, true)
                        }
                        FpIconButton {
                            id: delBtn
                            x: parent.width - width - 6
                            anchors.verticalCenter: parent.verticalCenter
                            parts: page.icon.trash
                            opacity: segHover.hovered || seg.open ? 1 : 0
                            iconColor: hovered2.hovered ? Theme.statusRed : Theme.textMuted
                            tip: "Delete segment"
                            HoverHandler { id: hovered2 }
                            onClicked: Plan.deleteSegment(seg.segId)
                        }
                    }

                    // Expanded Segment Inspector
                    Item {
                        id: inspector
                        visible: seg.open
                        y: segHead.height
                        width: parent.width
                        height: seg.open ? inspCol.implicitHeight + 14 : 0
                        Rectangle { x: 10; width: parent.width - 20; height: 1; color: Theme.borderSubtle }
                        Column {
                            id: inspCol
                            x: 12
                            y: 6
                            width: parent.width - 22
                            spacing: 0

                            Column {
                                width: parent.width
                                spacing: 3
                                topPadding: 4
                                bottomPadding: 6
                                visible: seg.open && Plan.inspectorIssues.length > 0
                                Repeater {
                                    model: seg.open ? Plan.inspectorIssues : []
                                    delegate: Rectangle {
                                        required property var modelData
                                        readonly property bool err: modelData.level === "error"
                                        width: parent.width
                                        height: it.implicitHeight + 6
                                        radius: Theme.radiusXs
                                        color: err ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.12) : Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.10)
                                        Rectangle { width: 2; height: parent.height; color: parent.err ? Theme.accentRed : Theme.accentOrange }
                                        Text {
                                            id: it
                                            x: 8; y: 3
                                            width: parent.width - 14
                                            wrapMode: Text.Wrap
                                            text: Theme.tr(parent.modelData.text)
                                            color: parent.err ? "#FCA5A5" : "#FDE68A"
                                            font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                                        }
                                    }
                                }
                            }

                            Column {
                                width: parent.width
                                spacing: 4
                                Repeater {
                                    model: seg.open ? Plan.inspectorFields : []
                                    delegate: FpField {
                                        required property var modelData
                                        field: modelData
                                        width: parent.width
                                        onEdited: (key, value) => Plan.setField("seg", seg.segId, -1, key, value)
                                    }
                                }
                            }

                            Rectangle {
                                visible: seg.open && Plan.inspectorDerived.length > 0
                                width: parent.width
                                height: visible ? derivedFlow.implicitHeight + 18 : 0
                                color: "transparent"
                                Rectangle {
                                    y: 6
                                    width: parent.width
                                    height: derivedFlow.implicitHeight + 10
                                    radius: Theme.radiusSm
                                    color: Theme.bgRecessed
                                    border.color: Theme.borderSubtle
                                    border.width: 1
                                    Flow {
                                        id: derivedFlow
                                        x: 8; y: 5
                                        width: parent.width - 16
                                        spacing: 10
                                        Repeater {
                                            model: seg.open ? Plan.inspectorDerived : []
                                            delegate: Text {
                                                required property string modelData
                                                textFormat: Text.StyledText
                                                text: Theme.tr(page.boldify(modelData))
                                                color: Theme.textDim
                                                font.family: Theme.fontData
                                                font.pixelSize: Theme.px(10)
                                                bottomPadding: 3
                                            }
                                        }
                                    }
                                }
                            }

                            // Segment Actions
                            Column {
                                visible: seg.open && Plan.inspectorCanAct
                                width: parent.width
                                topPadding: 8
                                spacing: 0
                                Item {
                                    width: parent.width
                                    height: 24
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: qsTr("ACTIONS")
                                        color: Theme.textMuted
                                        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.4
                                    }
                                    CfgSelect {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 124
                                        height: 21
                                        fontSize: Theme.px(10)
                                        options: Plan.addActionOptions
                                        value: ""
                                        onPicked: (v) => { if (v.length) Plan.addAction(seg.segId, v); currentIndex = 0 }
                                    }
                                }
                                Item { width: 1; height: 4 }
                                Repeater {
                                    model: seg.open ? Plan.inspectorActions : []
                                    delegate: Rectangle {
                                        id: act
                                        required property var modelData
                                        width: parent.width
                                        height: actCol.implicitHeight + 12
                                        color: "transparent"
                                        Rectangle {
                                            width: parent.width
                                            height: actCol.implicitHeight + 8
                                            radius: Theme.radiusSm
                                            color: Theme.bgRecessed
                                            border.color: Theme.borderSubtle
                                            border.width: 1
                                            opacity: act.modelData.unsupported ? 0.5 : 1
                                            Column {
                                                id: actCol
                                                x: 8; y: 4
                                                width: parent.width - 16
                                                Item {
                                                    width: parent.width
                                                    height: 20
                                                    Text {
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        text: Theme.tr(act.modelData.label)
                                                        color: Theme.textMutedBright
                                                        font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.DemiBold
                                                    }
                                                    Text {
                                                        anchors.right: actDel.left
                                                        anchors.rightMargin: 6
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        text: Theme.tr(act.modelData.summary)
                                                        color: Theme.textDim
                                                        font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                                                        font.italic: act.modelData.unsupported
                                                    }
                                                    FpIconButton {
                                                        id: actDel
                                                        anchors.right: parent.right
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        width: 20; height: 20
                                                        glyph: "×"; glyphSize: 13
                                                        tip: "Remove action"
                                                        onClicked: Plan.removeAction(seg.segId, act.modelData.idx)
                                                    }
                                                }
                                                Column {
                                                    width: parent.width
                                                    topPadding: act.modelData.fields.length ? 3 : 0
                                                    spacing: 3
                                                    Repeater {
                                                        model: act.modelData.fields
                                                        delegate: FpField {
                                                            required property var modelData
                                                            field: modelData
                                                            compact: true
                                                            width: parent.width
                                                            onEdited: (key, value) => Plan.setField("action", seg.segId, act.modelData.idx, key, value)
                                                        }
                                                    }
                                                }
                                            }
                                            HoverHandler { id: actHover }
                                            ToolTip.visible: actHover.hovered && act.modelData.title.length > 0
                                            ToolTip.text: Theme.tr(act.modelData.title)
                                        }
                                    }
                                }
                            }

                            Text {
                                topPadding: 6
                                width: parent.width
                                wrapMode: Text.Wrap
                                text: seg.open ? Plan.inspectorCoords : ""
                                color: Theme.textDim
                                font.family: Theme.fontData
                                font.pixelSize: Theme.px(9)
                            }
                        }
                    }
                }
            }

            // ── Popovers ──
            FpPopover {
                visible: page.popover === "route"
                title: "ROUTE SETTINGS"
                onCloseRequested: page.popover = ""
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 10
                    bottomPadding: 10
                    spacing: 5
                    Repeater {
                        model: page.popover === "route" ? Plan.routeForm : []
                        delegate: FpField {
                            required property var modelData
                            field: modelData
                            selectWidth: 156
                            width: parent.width
                            onEdited: (key, value) => Plan.setField("route", "", -1, key, value)
                        }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 10
                    bottomPadding: 12
                    Text { text: qsTr("TAKE-OFF POINT"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.4 }
                    Text { topPadding: 4; bottomPadding: 4; width: parent.width; wrapMode: Text.Wrap; text: Theme.tr(Plan.homeDesc); color: Theme.textMutedBright; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                    Row {
                        topPadding: 6
                        spacing: 6
                        GcsButton { width: (parent.parent.width - 6) / 2; height: 28; fontSize: Theme.px(10.5); spacing: 0.8; text: "VEHICLE"; tip: "Use the vehicle's current position"; onClicked: Plan.setHomeVehicle() }
                        GcsButton { width: (parent.parent.width - 6) / 2; height: 28; fontSize: Theme.px(10.5); spacing: 0.8; text: "AUTO"; tip: "Follow the vehicle's home position"; onClicked: Plan.resetHome() }
                    }
                    Text { topPadding: 6; width: parent.width; wrapMode: Text.Wrap; text: qsTr("Drag the H marker on the map to move it"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(10) }
                }
            }

            FpPopover {
                visible: page.popover === "camera"
                title: "CAMERA & GIMBAL"
                onCloseRequested: page.popover = ""
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 10
                    bottomPadding: 10
                    spacing: 5
                    Repeater {
                        model: page.popover === "camera" ? Plan.cameraForm : []
                        delegate: FpField {
                            required property var modelData
                            field: modelData
                            selectWidth: 174
                            width: parent.width
                            onEdited: (key, value) => Plan.setField("camera", "", -1, key, value)
                        }
                    }
                    Text { topPadding: 8; text: qsTr("GIMBAL"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.4 }
                    Repeater {
                        model: page.popover === "camera" ? Plan.gimbalForm : []
                        delegate: FpField {
                            required property var modelData
                            field: modelData
                            width: parent.width
                            onEdited: (key, value) => Plan.setField("gimbal", "", -1, key, value)
                        }
                    }
                }
                Rectangle {
                    x: 12
                    width: parent.width - 24
                    height: camFlow.implicitHeight + 10
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Flow {
                        id: camFlow
                        x: 8; y: 5
                        width: parent.width - 16
                        spacing: 10
                        Repeater {
                            model: Plan.cameraDerived
                            delegate: Text { required property string modelData; textFormat: Text.StyledText; text: Theme.tr(page.boldify(modelData)); color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(10); bottomPadding: 3 }
                        }
                    }
                }
                Item { width: 1; height: 8 }
                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }
                Text {
                    x: 12
                    width: parent.width - 24
                    topPadding: 12
                    bottomPadding: 12
                    wrapMode: Text.Wrap
                    lineHeight: 1.35
                    text: qsTr("A red dot on the route marks every photo (trigger-by-distance along survey lanes, single shots). Hover a dot to see the ground footprint at the planned height, heading and camera pitch. While a POI is active, hover a waypoint to see the wedge the camera is looking through.")
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                }
            }

            FpPopover {
                visible: page.popover === "radio"
                title: "RADIO LINK"
                onCloseRequested: page.popover = ""
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 10
                    bottomPadding: 10
                    Text { text: qsTr("OPERATOR POSITION"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.4 }
                    Text { topPadding: 4; bottomPadding: 4; width: parent.width; wrapMode: Text.Wrap; text: Theme.tr(Plan.operatorDesc); color: Theme.textMutedBright; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                    Row {
                        topPadding: 6
                        spacing: 6
                        GcsButton { width: (parent.parent.width - 6) / 2; height: 28; fontSize: Theme.px(10.5); spacing: 0.8; text: "PLACE ON MAP"; tip: "Click on the map to place the ground antenna (O)"; onClicked: { page.popover = ""; Plan.placeOperator() } }
                        GcsButton { width: (parent.parent.width - 6) / 2; height: 28; fontSize: Theme.px(10.5); spacing: 0.8; text: "TAKE-OFF"; enabled: Plan.operatorPlaced; tip: "Put the operator back at the take-off point"; onClicked: Plan.resetOperator() }
                    }
                    Text { topPadding: 6; width: parent.width; wrapMode: Text.Wrap; text: qsTr("Drag the antenna marker on the map to move it"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(10) }
                    Item { width: 1; height: 8 }
                    FpField {
                        width: parent.width
                        field: ({ key: "link", label: "Coverage overlay on the map", type: "check", checked: Plan.showLink })
                        onEdited: (key, value) => Plan.showLink = value
                    }
                }
                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 10
                    bottomPadding: 10
                    spacing: 5
                    Repeater {
                        model: page.popover === "radio" ? Plan.radioForm : []
                        delegate: FpField {
                            required property var modelData
                            field: modelData
                            selectWidth: 190
                            width: parent.width
                            onEdited: (key, value) => Plan.setField("radio", "", -1, key, value)
                        }
                    }
                }
                Rectangle {
                    x: 12
                    width: parent.width - 24
                    height: radioFlow.implicitHeight + 10
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Flow {
                        id: radioFlow
                        x: 8; y: 5
                        width: parent.width - 16
                        spacing: 10
                        Repeater {
                            model: Plan.radioDerived
                            delegate: Text { required property string modelData; textFormat: Text.StyledText; text: Theme.tr(page.boldify(modelData)); color: Theme.textDim; font.family: Theme.fontData; font.pixelSize: Theme.px(10); bottomPadding: 3 }
                        }
                    }
                }
                Item { width: 1; height: 8 }
                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }
                Column {
                    x: 12
                    width: parent.width - 24
                    topPadding: 8
                    bottomPadding: 12
                    Flow {
                        width: parent.width
                        spacing: 10
                        topPadding: 4
                        Repeater {
                            model: [["good link", Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.55)], ["degraded", Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.65)],
                                    ["below margin", Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.65)], ["no link", Qt.rgba(148 / 255, 163 / 255, 184 / 255, 0.5)]]
                            delegate: Row {
                                required property var modelData
                                spacing: 5
                                Rectangle { width: 12; height: 8; radius: 2; anchors.verticalCenter: parent.verticalCenter; color: parent.modelData[1] }
                                Text { text: Theme.tr(parent.modelData[0]); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10) }
                            }
                        }
                    }
                    Text {
                        topPadding: 8
                        width: parent.width
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: qsTr("Line of sight and first Fresnel zone are checked against the elevation model between the ground antenna and the aircraft. Green: clear zone and margin above the safety budget. Orange: the terrain intrudes into the Fresnel zone or blocks the line of sight (diffraction path). Red: link possible but below the safety budget. The map overlay is computed at the route default altitude; the route band and the profile use the planned altitude of every point. Preset figures are typical datasheet values — verify them against your radio and air rate.")
                        color: Theme.textDim
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.px(10)
                    }
                }
            }

            // Route Dropdown Menu
            Rectangle {
                id: menu
                visible: page.menuOpen
                z: 31
                x: side.width - 12 - width
                y: 42
                width: 188
                height: menuCol.implicitHeight + 8
                radius: Theme.radiusMd
                color: Theme.bgPopup
                border.color: Theme.borderHover
                border.width: 1
                Column {
                    id: menuCol
                    y: 4
                    width: parent.width
                    Repeater {
                        model: [["new", "New route"], ["invert", "Invert direction"], ["flatten", "Convert to waypoints"], ["fit", "Zoom to route"], ["-"],
                                ["import", "Import .waypoints…"], ["export", "Export .waypoints"], ["-"], ["clear", "Clear route", true]]
                        delegate: Item {
                            required property var modelData
                            width: menuCol.width
                            height: modelData[0] === "-" ? 9 : 30
                            Rectangle { visible: parent.modelData[0] === "-"; x: 8; y: 4; width: parent.width - 16; height: 1; color: Theme.borderSubtle }
                            Rectangle {
                                visible: parent.modelData[0] !== "-"
                                x: 4; width: parent.width - 8; height: parent.height
                                radius: Theme.radiusXs
                                color: mh.hovered ? (parent.modelData[2] ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.14) : Theme.bgControlHover) : "transparent"
                                Text {
                                    x: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: parent.parent.modelData[1] || ""
                                    color: parent.parent.modelData[2] ? Theme.statusRed : Theme.textMain
                                    font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.Medium
                                }
                                HoverHandler { id: mh; cursorShape: Qt.PointingHandCursor }
                                TapHandler {
                                    onTapped: {
                                        page.menuOpen = false
                                        const act = parent.parent.modelData[0]
                                        if (act === "import") importDialog.open()
                                        else Plan.menuAction(act)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ── Map Canvas & Floating Capsules ──
        Item {
            id: mapWrap
            x: side.width
            width: parent.width - side.width
            height: parent.height
            clip: true

            PlanMapItem {
                id: map
                objectName: "planMap"
                anchors.fill: parent
                onContextMenu: (x, y, items, lat, lng, segId, pointIdx) => ctxMenu.show(x, y, items, lat, lng, segId, pointIdx)
                onClickedAway: { ctxMenu.visible = false; page.menuOpen = false }
                HoverHandler { id: mapHoverZ }
                ToolTip.visible: map.zoneTip.length > 0 && mapHoverZ.hovered
                ToolTip.text: Theme.tr(map.zoneTip)
                ToolTip.delay: 300
            }

            GeoZoneLegend {
                visible: GeoZones.enabled && GeoZones.inReach > 0
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 12
                z: 5
            }

            // Floating Map Tool Dock (left)
            Rectangle {
                id: tools
                x: 12
                y: 12
                width: 40
                height: toolCol.implicitHeight + 6
                radius: Theme.radiusLg
                color: Theme.glassPanel
                border.color: Theme.borderInput
                border.width: 1
                Column {
                    id: toolCol
                    x: 3; y: 3
                    spacing: 2
                    Repeater {
                        model: Plan.tools
                        delegate: Rectangle {
                            id: tb
                            required property var modelData
                            required property int index
                            readonly property bool active: Plan.tool === modelData.id
                            width: 34
                            height: 34
                            radius: Theme.radiusSm
                            color: active ? Qt.rgba(76 / 255, 154 / 255, 1, 0.22) : th.hovered && !modelData.disabled ? Qt.rgba(1, 1, 1, 0.07) : "transparent"
                            border.width: active ? 1 : 0
                            border.color: Theme.borderAccentMid
                            opacity: modelData.disabled ? 0.28 : 1
                            SvgIcon {
                                anchors.centerIn: parent
                                width: 17; height: 17
                                parts: page.icon[tb.modelData.id] || []
                                color: tb.active ? Theme.textMain : th.hovered && !tb.modelData.disabled ? Theme.textMain : Theme.textMutedBright
                            }
                            HoverHandler { id: th; cursorShape: tb.modelData.disabled ? Qt.ForbiddenCursor : Qt.PointingHandCursor }
                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: Plan.setTool(tb.modelData.id) }
                            ToolTip.visible: th.hovered
                            ToolTip.text: Theme.tr(tb.modelData.title)
                            ToolTip.delay: 450
                        }
                    }
                }
            }

            // Drawing Hint Pill
            Rectangle {
                visible: Plan.hint.length > 0
                x: 62
                y: 15
                width: hintText.implicitWidth + 24
                height: 30
                radius: Theme.radiusPill
                color: Theme.glassPanel
                border.color: Theme.borderAccentMid
                border.width: 1
                Text {
                    id: hintText
                    anchors.centerIn: parent
                    text: Theme.tr(Plan.hint)
                    color: Theme.textMain
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Medium
                }
            }

            // Floating Layers Segmented Capsule (top-right)
            Rectangle {
                x: mapWrap.width - 54 - width
                y: 12
                width: layerRow.implicitWidth + 6
                height: 34
                radius: Theme.radiusMd
                color: Theme.glassPanel
                border.color: Theme.borderInput
                border.width: 1
                Row {
                    id: layerRow
                    x: 3; y: 3
                    spacing: 2
                    Repeater {
                        model: [["SAT", "Satellite imagery"], ["WP", "Show calculated waypoints"], ["CAM", "Show camera footprints and POI view cones"],
                                ["LINK", "Radio link coverage from the operator position"], ["FIT", "Zoom to route"]]
                        delegate: Rectangle {
                            id: lb
                            required property var modelData
                            required property int index
                            readonly property bool active: index === 0 ? Plan.showSat : index === 1 ? Plan.showCalc : index === 2 ? Plan.showCam : index === 3 ? Plan.showLink : false
                            width: lbText.implicitWidth + 20
                            height: 28
                            radius: Theme.radiusSm
                            color: active ? Theme.bgActiveTab : lh.hovered ? Theme.hoverWash : "transparent"
                            border.width: active ? 1 : 0
                            border.color: Theme.borderInput
                            Text {
                                id: lbText
                                anchors.centerIn: parent
                                text: Theme.tr(lb.modelData[0])
                                color: lb.active ? Theme.textMain : lh.hovered ? Theme.textMutedBright : Theme.textMuted
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 0.9
                            }
                            SequentialAnimation on opacity {
                                running: lb.index === 3 && Plan.linkBusy
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.25; duration: 400 }
                                NumberAnimation { to: 1; duration: 400 }
                                onStopped: lb.opacity = 1
                            }
                            HoverHandler { id: lh; cursorShape: Qt.PointingHandCursor }
                            TapHandler {
                                gesturePolicy: TapHandler.ReleaseWithinBounds
                                onTapped: {
                                    if (lb.index === 0) Plan.showSat = !Plan.showSat
                                    else if (lb.index === 1) Plan.showCalc = !Plan.showCalc
                                    else if (lb.index === 2) Plan.showCam = !Plan.showCam
                                    else if (lb.index === 3) Plan.showLink = !Plan.showLink
                                    else map.fitRoute()
                                }
                            }
                            ToolTip.visible: lh.hovered
                            ToolTip.text: Theme.tr(lb.modelData[1])
                            ToolTip.delay: 500
                        }
                    }
                }
            }

            // Floating Map Zoom Capsule
            Rectangle {
                x: mapWrap.width - 12 - width
                y: 12
                width: 34
                height: 68
                radius: Theme.radiusMd
                color: Theme.glassPanel
                border.color: Theme.borderInput
                border.width: 1
                clip: true
                Column {
                    x: 2; y: 2
                    spacing: 2
                    Repeater {
                        model: ["+", "−"]
                        delegate: Rectangle {
                            id: zb
                            required property string modelData
                            required property int index
                            width: 30
                            height: 31
                            radius: Theme.radiusSm
                            color: zh.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: zb.modelData
                                color: Theme.textMain
                                font.family: Theme.fontUi
                                font.pixelSize: Theme.px(17)
                                font.weight: Font.DemiBold
                            }
                            HoverHandler { id: zh; cursorShape: Qt.PointingHandCursor }
                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: zb.index === 0 ? map.zoomIn() : map.zoomOut() }
                        }
                    }
                }
            }

            // Map Context Menu
            Rectangle {
                id: ctxMenu
                visible: false
                z: 50
                property real lat: 0
                property real lng: 0
                property string segId: ""
                property int pointIdx: -1
                property var items: []
                function show(px, py, list, la, ln, sid, pi) {
                    items = list; lat = la; lng = ln; segId = sid; pointIdx = pi
                    x = Math.min(px, mapWrap.width - width - 6)
                    y = Math.min(py, mapWrap.height - height - 6)
                    visible = true
                }
                width: 180
                height: ctxCol.implicitHeight + 8
                radius: Theme.radiusMd
                color: Theme.bgPopup
                border.color: Theme.borderHover
                border.width: 1
                Column {
                    id: ctxCol
                    y: 4
                    width: parent.width
                    Repeater {
                        model: ctxMenu.items
                        delegate: Rectangle {
                            required property var modelData
                            x: 4
                            width: ctxCol.width - 8
                            height: 28
                            radius: Theme.radiusXs
                            color: ch.hovered ? (modelData[2] ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.14) : Theme.bgControlHover) : "transparent"
                            Text {
                                x: 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: Theme.tr(parent.modelData[1])
                                color: parent.modelData[2] ? Theme.statusRed : Theme.textMain
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.Medium
                            }
                            HoverHandler { id: ch; cursorShape: Qt.PointingHandCursor }
                            TapHandler {
                                gesturePolicy: TapHandler.ReleaseWithinBounds
                                onTapped: {
                                    ctxMenu.visible = false
                                    Plan.contextAction(parent.modelData[0], ctxMenu.lat, ctxMenu.lng, ctxMenu.segId, ctxMenu.pointIdx)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── Elevation & RF Link Profile ──
    Rectangle {
        id: profileBox
        y: layout.height
        width: parent.width
        height: page.profileH
        color: "#090C11"   // Dark instrument plot bezel for elevation/Fresnel profile
        Rectangle { width: parent.width; height: 1; color: Theme.borderAccent }
        // Short screen: a title strip that folds the profile away
        Item {
            id: profileBar
            visible: Theme.compact
            y: 1
            width: parent.width
            height: visible ? 23 : 0
            Row {
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9; height: 9
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.3, cap: "round" }]
                    rotation: page.profileOpen ? 0 : 180
                    color: Theme.textMuted
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("ELEVATION PROFILE")
                    color: Theme.textMuted
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.2
                }
            }
            TapHandler { onTapped: page.profileOpen = !page.profileOpen }
        }
        ProfileItem {
            id: profile
            visible: height > 8
            y: 1 + profileBar.height
            width: parent.width
            height: parent.height - 1 - profileBar.height
        }
        Rectangle {
            visible: profile.tipVisible
            x: profile.tipX
            y: profile.tipY + 1
            width: tipText.implicitWidth + 18
            height: tipText.implicitHeight + 10
            radius: Theme.radiusSm
            color: Theme.bgPopup
            border.color: Theme.borderHover
            border.width: 1
            Text {
                id: tipText
                x: 9; y: 5
                textFormat: Text.StyledText
                text: Theme.tr(profile.tipText.replace(/<b>/g, "<font color=\"#F3F5F8\">").replace(/<\/b>/g, "</font>"))
                color: Theme.textMutedBright
                font.family: Theme.fontData
                font.pixelSize: Theme.px(10)
                lineHeight: 1.45
            }
        }
    }

    FileDialog {
        id: importDialog
        title: "Import route"
        nameFilters: ["Waypoint files (*.waypoints *.txt *.json)", "All files (*)"]
        onAccepted: Plan.importFile(selectedFile)
    }
    FileDialog {
        id: exportDialog
        title: "Export .waypoints"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Waypoint files (*.waypoints)", "All files (*)"]
        onAccepted: Plan.exportFile(selectedFile)
    }
}
