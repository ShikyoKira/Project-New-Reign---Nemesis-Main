import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: window
    visible: true
    title: "Nemesis Unlimited Behavior Engine"
    flags: Qt.FramelessWindowHint | Qt.Window
    color: "transparent"

    height: 680
    width: 710
    minimumHeight: 620
    minimumWidth: 660

    Item {
        id: theme

        property color gradientTop: "#2C2C2C"
        property color gradientMiddle: "#1C1C1C"
        property color gradientBottom: "#0E0E0E"
        property real blurOpacity: 0.75
    }

    property int edges: 0
    property int edgeOffset: 20
    property int heightOffset: 680
    property int activeTab: 0
    readonly property int fontSize: extractor.fontSize
    readonly property int smallFontSize: Math.max(8, fontSize - 1)

    Item {
        id: loader

        anchors {
            top: parent.top
            horizontalCenter: parent.horizontalCenter
            topMargin: 20
        }

        width: Math.min(700, parent.width - 20)
        height: 100
        clip: true
        z: 10
        opacity: 0.8

        Image {
            id: logo

            anchors {
                top: parent.top
                centerIn: parent
            }

            source: "qrc:/resources/logo.png"
            width: 200
            height: 200
            fillMode: Image.PreserveAspectFit
            opacity: 0
            z: 12
        }

        Rectangle {
            anchors {
                left: logo.right
                verticalCenter: parent.verticalCenter
                leftMargin: -80
            }

            width: 300
            height: 80
            z: 11
            clip: true
            color: "transparent"

            Image {
                id: logo_text

                anchors {
                    fill: parent
                    leftMargin: -800
                }

                source: "qrc:/resources/logo-text.png"
                fillMode: Image.PreserveAspectFit
                opacity: 1
            }
        }

        state: "PENDING"

        states: [
            State {
                name: "PENDING"
            },
            State {
                name: "START"

                PropertyChanges {
                    target: logo
                    opacity: 1
                    height: 100
                    anchors.horizontalCenterOffset: -140
                }
            }
        ]

        transitions: [
            Transition {
                from: "PENDING"
                to: "START"

                SequentialAnimation {
                    NumberAnimation {
                        target: logo
                        properties: "opacity, height"
                        duration: 300
                    }

                    PauseAnimation {
                        duration: 100
                    }

                    ParallelAnimation {
                        NumberAnimation {
                            target: logo
                            property: "anchors.horizontalCenterOffset"
                            duration: 300
                        }

                        PropertyAnimation {
                            target: logo_text
                            property: "anchors.leftMargin"
                            to: 15
                            duration: 300
                        }
                    }

                    PropertyAnimation {
                        target: window
                        property: "heightOffset"
                        to: 0
                        duration: 300
                    }

                    ParallelAnimation {
                        PropertyAnimation {
                            target: topRightCorner
                            property: "opacity"
                            to: theme.blurOpacity
                            duration: 250
                        }

                        PropertyAnimation {
                            target: contentZone
                            property: "opacity"
                            to: 1
                            duration: 250
                        }
                    }
                }
            }
        ]
    }

    Component.onCompleted: {
        Qt.callLater(function() {
            loader.state = "START";
        });
    }

    MouseArea {
        id: resizeArea
        anchors.fill: parent
        hoverEnabled: true
        z: 0

        onPositionChanged: {
            edges = 0;

            if (mouseX < edgeOffset) {
                edges |= Qt.LeftEdge;
            } else if (mouseX > width - edgeOffset) {
                edges |= Qt.RightEdge;
            }

            if (mouseY < edgeOffset) {
                edges |= Qt.TopEdge;
            } else if (mouseY > height - edgeOffset) {
                edges |= Qt.BottomEdge;
            }

            if (edges & Qt.LeftEdge || edges & Qt.RightEdge) {
                cursorShape = Qt.SizeHorCursor;
            } else if (edges & Qt.TopEdge || edges & Qt.BottomEdge) {
                cursorShape = Qt.SizeVerCursor;
            } else {
                cursorShape = Qt.ArrowCursor;
            }
        }

        onPressed: {
            if (edges !== 0) {
                window.startSystemResize(edges);
            }
        }
    }

    MouseArea {
        id: topLeftCorner
        width: 15
        height: 15
        anchors.top: parent.top
        anchors.left: parent.left
        z: 1
        cursorShape: Qt.SizeFDiagCursor
        onPressed: window.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
    }

    MouseArea {
        id: bottomLeftCorner
        width: 15
        height: 15
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        z: 1
        cursorShape: Qt.SizeBDiagCursor
        onPressed: window.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
    }

    MouseArea {
        id: bottomRightCorner
        width: 15
        height: 15
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        z: 1
        cursorShape: Qt.SizeFDiagCursor
        onPressed: window.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
    }

    Image {
        id: topRightCorner
        width: 50
        height: 50
        z: 5
        opacity: 0
        source: "qrc:/resources/exit-button.png"
        fillMode: Image.PreserveAspectFit

        anchors {
            top: parent.top
            right: parent.right
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onEntered: topRightCorner.opacity = 1
            onExited: topRightCorner.opacity = 0.8
            onClicked: Qt.callLater(Qt.quit)
        }
    }

    Rectangle {
        id: windowBackground

        anchors {
            fill: parent
            topMargin: 7.5
            leftMargin: 7.5
            rightMargin: 7.5
            bottomMargin: window.heightOffset + 7.5
        }

        z: 0
        color: "#1F1F21"
        opacity: windowBlur.blurActive ? 0.80 : 0.92
        radius: 20
        antialiasing: true

        Behavior on opacity {
            NumberAnimation {
                duration: 150
            }
        }

        function syncWindowBlur() {
            windowBlur.updateBlur(
                window,
                windowBackground.x,
                windowBackground.y,
                windowBackground.width,
                windowBackground.height,
                windowBackground.radius,
                window.heightOffset === 0
            );
        }

        onXChanged: syncWindowBlur()
        onYChanged: syncWindowBlur()
        onWidthChanged: syncWindowBlur()
        onHeightChanged: syncWindowBlur()

        Connections {
            target: window
            function onHeightOffsetChanged() {
                windowBackground.syncWindowBlur();
            }
        }

        MouseArea {
            id: dragArea
            anchors.fill: parent
            onPressed: window.startSystemMove()
        }
    }

    Item {
        id: contentZone

        anchors {
            top: loader.bottom
            left: windowBackground.left
            right: windowBackground.right
            bottom: windowBackground.bottom
            topMargin: 8
            leftMargin: 18
            rightMargin: 18
            bottomMargin: 16
        }

        z: 1
        opacity: 0

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            // Directory pickers
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: [
                        { label: "ORIGINAL DIR", prop: "originalDir", placeholder: "Skyrim Data folder containing base .nemx files", dialogTitle: "Select Original (Data) Directory" },
                        { label: "MODIFIED DIR", prop: "modifiedDir", placeholder: "Mod folder containing modified .hkx files", dialogTitle: "Select Modified Directory" },
                        { label: "OUTPUT DIR", prop: "outputDir", placeholder: "<Data>/nemesis_engine/mods/<mod_code>", dialogTitle: "Select Output Patch Directory" }
                    ]

                    delegate: Rectangle {
                        required property var modelData

                        Layout.fillWidth: true
                        height: Math.max(34, window.fontSize + 20)
                        radius: 8
                        border.color: "#18FFFFFF"
                        border.width: 1

                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#C82C2C2C" }
                            GradientStop { position: 1.0; color: "#D8161618" }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 8

                            Text {
                                text: modelData.label
                                color: "#A6A7B2"
                                font.pixelSize: window.smallFontSize
                                font.bold: true
                                Layout.preferredWidth: Math.max(86, window.smallFontSize * 8)
                            }

                            TextField {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                text: extractor[modelData.prop]
                                placeholderText: modelData.placeholder
                                placeholderTextColor: "#6B6D78"
                                color: "#E8E8EC"
                                font.pixelSize: window.fontSize
                                verticalAlignment: TextInput.AlignVCenter
                                selectByMouse: true
                                background: Item {}

                                onEditingFinished: {
                                    extractor[modelData.prop] = text;
                                }
                            }

                            Button {
                                text: "Browse"
                                Layout.preferredWidth: Math.max(66, window.smallFontSize * 6)
                                Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)

                                HoverHandler {
                                    cursorShape: Qt.PointingHandCursor
                                }

                                contentItem: Text {
                                    text: parent.text
                                    color: "#E8E8EA"
                                    font.pixelSize: window.smallFontSize
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }

                                background: Rectangle {
                                    radius: 5
                                    color: parent.hovered ? "#24FFFFFF" : "#10FFFFFF"
                                    border.color: parent.hovered ? "#60FFFFFF" : "#30FFFFFF"
                                    border.width: 1
                                }

                                onClicked: {
                                    const chosen = extractor.browseDirectory(modelData.dialogTitle, extractor[modelData.prop]);
                                    if (chosen !== "") {
                                        extractor[modelData.prop] = chosen;
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Tabs + async status
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    text: "Diff Results (" + extractor.diffModel.count + ")"
                    Layout.preferredHeight: Math.max(28, window.fontSize + 14)
                    onClicked: window.activeTab = 0

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }

                    contentItem: Text {
                        text: parent.text
                        color: window.activeTab === 0 ? "#FFFFFF" : "#9D9EA8"
                        font.pixelSize: window.fontSize
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                        rightPadding: 10
                    }

                    background: Rectangle {
                        radius: 7
                        color: window.activeTab === 0 ? "#1FFFFFFF" : "#08FFFFFF"
                        border.color: window.activeTab === 0 ? "#48FFFFFF" : "#14FFFFFF"
                        border.width: 1
                    }
                }

                Button {
                    text: "Patch Info (info.ini)"
                    Layout.preferredHeight: Math.max(28, window.fontSize + 14)
                    onClicked: window.activeTab = 1

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }

                    contentItem: Text {
                        text: parent.text
                        color: window.activeTab === 1 ? "#FFFFFF" : "#9D9EA8"
                        font.pixelSize: window.fontSize
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                        rightPadding: 10
                    }

                    background: Rectangle {
                        radius: 7
                        color: window.activeTab === 1 ? "#1FFFFFFF" : "#08FFFFFF"
                        border.color: window.activeTab === 1 ? "#48FFFFFF" : "#14FFFFFF"
                        border.width: 1
                    }
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)
                    implicitWidth: statusLabel.implicitWidth + 20
                    radius: 12
                    color: "#245C7CFA"
                    border.color: "#4D5C7CFA"
                    border.width: 1

                    Text {
                        id: statusLabel
                        anchors.centerIn: parent
                        text: extractor.statusText
                        color: "#9CC2FF"
                        font.pixelSize: window.smallFontSize
                    }
                }

                Button {
                    text: "Re-scan"
                    enabled: !extractor.extracting
                    Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)
                    onClicked: extractor.startScan()

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }

                    contentItem: Text {
                        text: parent.text
                        color: parent.enabled ? "#D8DAE4" : "#666872"
                        font.pixelSize: window.smallFontSize
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 8
                        rightPadding: 8
                    }

                    background: Rectangle {
                        radius: 6
                        color: parent.hovered ? "#20FFFFFF" : "#0CFFFFFF"
                        border.color: "#26FFFFFF"
                        border.width: 1
                    }
                }
            }

            // Tabbed middle panel
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: 1
                Layout.minimumHeight: 120
                radius: 10
                color: "#8C0C0C0E"
                border.color: "#12FFFFFF"
                border.width: 1
                clip: true

                // Tab 0: Diff Results
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6
                    visible: window.activeTab === 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10

                        Item { Layout.preferredWidth: 24 }

                        Text {
                            text: "HAVOK FILE"
                            color: "#82848E"
                            font.pixelSize: window.smallFontSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "DELTA RESULT"
                            color: "#82848E"
                            font.pixelSize: window.smallFontSize
                            font.bold: true
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: Math.max(150, window.fontSize * 12)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#12FFFFFF"
                    }

                    ListView {
                        id: diffListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 5
                        model: extractor.diffModel

                        NemesisScrollBar {
                            target: diffListView
                            interactivelyAppear: true
                        }

                        delegate: Rectangle {
                            id: fileRow
                            width: diffListView.width - 10
                            height: Math.max(36, window.fontSize + 22)
                            radius: 7
                            opacity: rowHover.containsMouse ? 1.0 : 0.85
                            border.color: rowHover.containsMouse ? "#30FFFFFF" : "#10FFFFFF"
                            border.width: 1

                            gradient: Gradient {
                                GradientStop { position: 0.0; color: theme.gradientTop }
                                GradientStop { position: 0.52; color: theme.gradientMiddle }
                                GradientStop { position: 1.0; color: theme.gradientBottom }
                            }

                            MouseArea {
                                id: rowHover
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    if (!model.loading && model.errorMessage === "") {
                                        extractor.diffModel.setChecked(index, !model.checked);
                                    }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 12
                                spacing: 8

                                NemesisCheckBox {
                                    Layout.preferredWidth: 16
                                    Layout.preferredHeight: 16
                                    checked: model.checked
                                    enabled: !model.loading && model.errorMessage === ""
                                    onToggled: function(isChecked) {
                                        extractor.diffModel.setChecked(index, isChecked);
                                    }
                                }

                                Text {
                                    text: model.relativePath
                                    color: "#F0F0F4"
                                    font.pixelSize: window.fontSize
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }

                                Text {
                                    Layout.preferredWidth: Math.max(150, window.fontSize * 12)
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: window.fontSize
                                    font.italic: model.loading
                                    color: model.errorMessage !== ""
                                           ? "#F6A5A5"
                                           : (model.loading ? "#9BA0B4" : "#90E2AE")
                                    text: model.errorMessage !== ""
                                          ? "Error"
                                          : (model.loading
                                             ? "Loading..."
                                             : ("+" + model.newCount + " new · " + model.modifiedCount + " mod"))
                                }
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: extractor.diffModel.count === 0
                            color: "#777985"
                            font.pixelSize: window.fontSize
                            text: extractor.scanning
                                  ? "Running async DeltaSerializer..."
                                  : "Select Original Dir (.nemx) and Modified Dir (.hkx) to scan for diffs."
                        }
                    }
                }

                // Tab 1: Patch Info (info.ini)
                GridLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 10
                    visible: window.activeTab === 1

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text { text: "MOD NAME"; color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.modName
                            placeholderText: "Display name in Nemesis"
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            onTextEdited: extractor.modName = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF"
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text { text: "MOD CODE"; color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.modCode
                            placeholderText: "Unique folder/mod code (e.g. mco_addon)"
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            onTextEdited: extractor.modCode = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF"
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text { text: "AUTHOR"; color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.author
                            placeholderText: "Mod author"
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            onTextEdited: extractor.author = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF"
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text { text: "AUTO-REF FILE"; color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.autoRef
                            placeholderText: "Optional plugin (e.g. MyMod.esp)"
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            onTextEdited: extractor.autoRef = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF"
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.columnSpan: 2
                        spacing: 4

                        Text { text: "SITE / MOD PAGE URL"; color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.site
                            placeholderText: "https://www.nexusmods.com/..."
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            onTextEdited: extractor.site = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF"
                            }
                        }
                    }

                    Item { Layout.fillHeight: true; Layout.columnSpan: 2 }
                }
            }

            // Signature centered EXTRACT button / progress bar
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 46

                NemesisButton {
                    id: extractButton
                    anchors.centerIn: parent
                    width: 180
                    height: 44
                    buttonText: "EXTRACT"
                    textBold: true
                    textPixelSize: 18
                    hoverEnabled: true
                    visible: !extractor.extracting
                    enabled: !extractor.scanning && extractor.diffModel.count > 0
                    opacity: enabled ? theme.blurOpacity : 0.4
                    borderColor: "white"

                    onEntered: opacity = 1.0
                    onExited: opacity = enabled ? theme.blurOpacity : 0.4
                    onClicked: extractor.extractPatches()
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width
                    height: 36
                    radius: 10
                    visible: extractor.extracting
                    color: "#CC0A0A0C"
                    border.color: "#33FFFFFF"
                    border.width: 1
                    clip: true

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: parent.width * extractor.extractProgress
                        radius: 10

                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "#3B82F6" }
                            GradientStop { position: 0.5; color: "#8B5CF6" }
                            GradientStop { position: 1.0; color: "#38BDF8" }
                        }

                        Behavior on width {
                            NumberAnimation { duration: 150 }
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        text: "EXTRACTING " + Math.round(extractor.extractProgress * 100) + "%"
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.bold: true
                    }
                }
            }

            // Console log box (matches Nemesis_App #080808 @ 0.8)
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: 1
                Layout.minimumHeight: 80
                radius: 9
                color: "#CC080808"
                border.color: "#14FFFFFF"
                border.width: 1
                clip: true

                ScrollView {
                    id: consoleScroll
                    anchors.fill: parent
                    anchors.margins: 6
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    TextArea {
                        id: outputArea
                        readOnly: true
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        color: "#C8CAD4"
                        font.pixelSize: window.fontSize
                        background: Item {}
                        text: "Ready. Pick Original Dir (Data with .nemx) and Modified Dir (.hkx)."
                    }
                }

                Connections {
                    target: extractor
                    function onLogMessage(line) {
                        if (outputArea.text.length > 0) {
                            outputArea.text += "\n" + line;
                        } else {
                            outputArea.text = line;
                        }
                        outputArea.cursorPosition = outputArea.text.length;
                    }
                }
            }
        }
    }
}
