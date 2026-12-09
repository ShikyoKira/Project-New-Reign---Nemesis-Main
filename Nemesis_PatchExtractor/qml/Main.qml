import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Window

Window {
    id: window
    visible: true
    title: i18n.emptyString + i18n.t("nemesisx.window_title")
    flags: Qt.FramelessWindowHint | Qt.Window
    color: "transparent"

    height: 680
    width: 710
    minimumHeight: 620
    minimumWidth: 660

    property bool windowInitialized: false
    property bool animationStarted: false

    onWidthChanged: {
        if (windowInitialized) extractor.windowWidth = width;
    }
    onHeightChanged: {
        if (windowInitialized) extractor.windowHeight = height;
    }
    onFrameSwapped: {
        if (!animationStarted && windowInitialized) {
            animationStarted = true;
            loader.state = "START";
        }
    }

    Item {
        id: theme

        property color gradientTop: "#2C2C2C"
        property color gradientMiddle: "#1C1C1C"
        property color gradientBottom: "#0E0E0E"
        property real blurOpacity: 0.75
    }

    property int edges: 0
    property int edgeOffset: 20
    property int heightOffset: height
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

                source: "qrc:/resources/logo-x-text.png"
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
                
                ParallelAnimation {
                    ScriptAction {
                        script: {
                            if (extractor.originalDir !== "" && extractor.modifiedDir !== "") {
                                extractor.startScan();
                            }
                        }
                    }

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
            }
        ]
    }

    Component.onCompleted: {
        width = extractor.windowWidth;
        height = extractor.windowHeight;
        windowInitialized = true;
        heightOffset = Math.max(minimumHeight, height);
    }

    MouseArea {
        id: resizeArea
        anchors.fill: parent
        hoverEnabled: true
        z: 0

        function updateEdges(mx, my) {
            edges = 0;

            if (mx < edgeOffset) {
                edges |= Qt.LeftEdge;
            } else if (mx > width - edgeOffset) {
                edges |= Qt.RightEdge;
            }

            if (my < edgeOffset) {
                edges |= Qt.TopEdge;
            } else if (my > height - edgeOffset) {
                edges |= Qt.BottomEdge;
            }
        }

        onPositionChanged: function(mouse) {
            updateEdges(mouse.x, mouse.y);

            if ((edges & Qt.LeftEdge && edges & Qt.TopEdge) || (edges & Qt.RightEdge && edges & Qt.BottomEdge)) {
                cursorShape = Qt.SizeFDiagCursor;
            } else if ((edges & Qt.RightEdge && edges & Qt.TopEdge) || (edges & Qt.LeftEdge && edges & Qt.BottomEdge)) {
                cursorShape = Qt.SizeBDiagCursor;
            } else if (edges & Qt.LeftEdge || edges & Qt.RightEdge) {
                cursorShape = Qt.SizeHorCursor;
            } else if (edges & Qt.TopEdge || edges & Qt.BottomEdge) {
                cursorShape = Qt.SizeVerCursor;
            } else {
                cursorShape = Qt.ArrowCursor;
            }
        }

        onPressed: function(mouse) {
            updateEdges(mouse.x, mouse.y);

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
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            topMargin: 8
            leftMargin: 25.5
            rightMargin: 25.5
            bottomMargin: 23.5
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
                        { labelKey: "nemesisx.original_dir", prop: "originalDir", placeholderKey: "nemesisx.original_dir_placeholder", dialogTitleKey: "nemesisx.original_dir_dialog" },
                        { labelKey: "nemesisx.modified_dir", prop: "modifiedDir", placeholderKey: "nemesisx.modified_dir_placeholder", dialogTitleKey: "nemesisx.modified_dir_dialog" },
                        { labelKey: "nemesisx.output_dir", prop: "outputDir", placeholderKey: "nemesisx.output_dir_placeholder", dialogTitleKey: "nemesisx.output_dir_dialog" }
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
                                text: i18n.emptyString + i18n.t(modelData.labelKey)
                                color: "#A6A7B2"
                                font.pixelSize: window.smallFontSize
                                font.bold: true
                                Layout.preferredWidth: Math.max(86, window.smallFontSize * 8)
                            }

                            TextField {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 60
                                Layout.fillHeight: true
                                text: extractor[modelData.prop]
                                placeholderText: i18n.emptyString + i18n.t(modelData.placeholderKey)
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
                            
                            Rectangle {
                                id: clearOutputChip
                                visible: modelData.prop === "outputDir"
                                Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)
                                Layout.preferredWidth: clearChipRow.implicitWidth + 16
                                radius: height / 2
                                opacity: extractor.extracting ? 0.5 : 1.0
                                color: extractor.clearOutputDir
                                       ? (clearChipMouse.containsMouse ? "#38F6A5A5" : "#24F6A5A5")
                                       : (clearChipMouse.containsMouse ? "#1EFFFFFF" : "#0EFFFFFF")
                                border.color: extractor.clearOutputDir
                                              ? "#73F6A5A5"
                                              : (clearChipMouse.containsMouse ? "#45FFFFFF" : "#26FFFFFF")
                                border.width: 1

                                Row {
                                    id: clearChipRow
                                    anchors.centerIn: parent
                                    spacing: 5

                                    Rectangle {
                                        width: 7
                                        height: 7
                                        radius: 3.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: extractor.clearOutputDir ? "#F6A5A5" : "#55FFFFFF"
                                    }

                                    Text {
                                        text: i18n.emptyString + i18n.t("nemesisx.clear_first")
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: extractor.clearOutputDir ? "#F6B8B8" : "#9D9EA8"
                                        font.pixelSize: window.smallFontSize
                                        font.bold: true
                                    }
                                }

                                MouseArea {
                                    id: clearChipMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !extractor.extracting
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: extractor.clearOutputDir = !extractor.clearOutputDir
                                }

                                ToolTip.visible: clearChipMouse.containsMouse
                                ToolTip.delay: 400
                                ToolTip.text: i18n.emptyString + i18n.t("nemesisx.clear_first_tooltip")
                            }

                            Button {
                                text: i18n.emptyString + i18n.t("nemesisx.browse")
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
                                    const chosen = extractor.browseDirectory(i18n.t(modelData.dialogTitleKey), extractor[modelData.prop]);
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
                    text: i18n.emptyString + i18n.t("nemesisx.tab_diff_results", [extractor.diffModel.count])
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
                    text: i18n.emptyString + i18n.t("nemesisx.tab_patch_info")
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

                Item {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }

                Rectangle {
                    Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: statusLabel.implicitWidth + 20
                    Layout.maximumWidth: statusLabel.implicitWidth + 20
                    radius: 12
                    color: "#245C7CFA"
                    border.color: "#4D5C7CFA"
                    border.width: 1
                    clip: true

                    Text {
                        id: statusLabel
                        anchors {
                            verticalCenter: parent.verticalCenter
                            left: parent.left
                            right: parent.right
                            leftMargin: 10
                            rightMargin: 10
                        }
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: extractor.statusText
                        color: "#9CC2FF"
                        font.pixelSize: window.smallFontSize
                    }
                }

                Button {
                    text: i18n.emptyString + i18n.t("nemesisx.rescan")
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
                            text: i18n.emptyString + i18n.t("nemesisx.col_havok_file")
                            color: "#82848E"
                            font.pixelSize: window.smallFontSize
                            font.bold: true
                            Layout.fillWidth: true
                        }

                        Text {
                            text: i18n.emptyString + i18n.t("nemesisx.col_delta_result")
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

                                Item {
                                    Layout.preferredWidth: Math.max(150, window.fontSize * 12)
                                    Layout.fillHeight: true

                                    Shape {
                                        id: loadingSpinner
                                        visible: model.loading
                                        width: 18
                                        height: 18
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        antialiasing: true
                                        layer.enabled: true
                                        layer.samples: 4

                                        ShapePath {
                                            fillColor: "transparent"
                                            strokeColor: "#28FFFFFF"
                                            strokeWidth: 2
                                            PathAngleArc {
                                                centerX: 9
                                                centerY: 9
                                                radiusX: 7
                                                radiusY: 7
                                                startAngle: 0
                                                sweepAngle: 360
                                            }
                                        }

                                        ShapePath {
                                            fillColor: "transparent"
                                            strokeColor: "#9CC2FF"
                                            strokeWidth: 2
                                            capStyle: ShapePath.RoundCap
                                            PathAngleArc {
                                                centerX: 9
                                                centerY: 9
                                                radiusX: 7
                                                radiusY: 7
                                                startAngle: -90
                                                sweepAngle: 250
                                            }
                                        }

                                        RotationAnimation on rotation {
                                            from: 0
                                            to: 360
                                            duration: 900
                                            loops: Animation.Infinite
                                            running: loadingSpinner.visible
                                        }
                                    }

                                    Text {
                                        visible: !model.loading
                                        anchors.fill: parent
                                        horizontalAlignment: Text.AlignRight
                                        verticalAlignment: Text.AlignVCenter
                                        font.pixelSize: window.fontSize
                                        color: model.errorMessage !== "" ? "#F6A5A5" : "#90E2AE"
                                        text: model.errorMessage !== ""
                                              ? (i18n.emptyString + i18n.t("nemesisx.diff_error"))
                                              : (i18n.emptyString + i18n.t("nemesisx.diff_counts", [model.newCount, model.modifiedCount]))
                                    }
                                }
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 24
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            visible: extractor.diffModel.count === 0
                            color: "#777985"
                            font.pixelSize: window.fontSize
                            text: extractor.scanning
                                  ? (i18n.emptyString + i18n.t("nemesisx.empty_scanning"))
                                  : (i18n.emptyString + i18n.t("nemesisx.empty_idle"))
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

                        Text { text: i18n.emptyString + i18n.t("nemesisx.mod_name"); color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.modName
                            placeholderText: i18n.emptyString + i18n.t("nemesisx.mod_name_placeholder")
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

                        Text { text: i18n.emptyString + i18n.t("nemesisx.mod_code"); color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.modCode
                            placeholderText: i18n.emptyString + i18n.t("nemesisx.mod_code_placeholder")
                            placeholderTextColor: "#636570"
                            color: "#F2F2F5"
                            font.pixelSize: window.fontSize
                            selectByMouse: true
                            validator: RegularExpressionValidator { regularExpression: /^[A-Za-z0-9]*$/ }
                            onTextEdited: extractor.modCode = text
                            background: Rectangle {
                                radius: 7
                                color: "#1C1C20"
                                border.color: extractor.modCode.length > 0 && extractor.modCode.length < 4
                                              ? "#CCF6A5A5"
                                              : (parent.activeFocus ? "#6BFFFFFF" : "#20FFFFFF")
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text { text: i18n.emptyString + i18n.t("nemesisx.author"); color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.author
                            placeholderText: i18n.emptyString + i18n.t("nemesisx.author_placeholder")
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

                        Text { text: i18n.emptyString + i18n.t("nemesisx.auto_ref"); color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.autoRef
                            placeholderText: i18n.emptyString + i18n.t("nemesisx.auto_ref_placeholder")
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

                        Text { text: i18n.emptyString + i18n.t("nemesisx.site"); color: "#9395A0"; font.pixelSize: window.smallFontSize; font.bold: true }
                        TextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(32, window.fontSize + 18)
                            text: extractor.site
                            placeholderText: i18n.emptyString + i18n.t("nemesisx.site_placeholder")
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
                    buttonText: i18n.emptyString + i18n.t("nemesisx.extract")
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
                        text: i18n.emptyString + i18n.t("nemesisx.extracting", [Math.round(extractor.extractProgress * 100)])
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
                        text: i18n.t("nemesisx.ready_log")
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

            // Bottom footer strip (version + auto-sized language pill)
            RowLayout {
                id: footerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                spacing: 8

                Text {
                    text: appVersion
                    color: "#767884"
                    font.pixelSize: 11
                    font.family: "Consolas"
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 4
                }

                Item {
                    Layout.fillWidth: true
                }

                Rectangle {
                    id: langPill
                    visible: i18n.availableLanguages.length > 1
                    Layout.preferredWidth: langPillRow.implicitWidth + 18
                    Layout.preferredHeight: 24
                    radius: 12
                    color: langPillMouse.containsMouse || langPopup.visible ? "#2A2A30" : "#18181C"
                    border.color: langPillMouse.containsMouse || langPopup.visible ? "#66FFFFFF" : "#2EFFFFFF"
                    border.width: 1

                    Row {
                        id: langPillRow
                        anchors.centerIn: parent
                        spacing: 6

                        Canvas {
                            id: globeIcon
                            width: 12
                            height: 12
                            anchors.verticalCenter: parent.verticalCenter
                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.clearRect(0, 0, width, height);
                                ctx.strokeStyle = "#C8CAD6";
                                ctx.lineWidth = 1.1;
                                ctx.beginPath();
                                ctx.arc(6, 6, 4.8, 0, Math.PI * 2);
                                ctx.stroke();
                                ctx.beginPath();
                                ctx.moveTo(1.2, 6);
                                ctx.lineTo(10.8, 6);
                                ctx.stroke();
                                ctx.beginPath();
                                ctx.ellipse(3.7, 1.2, 4.6, 9.6);
                                ctx.stroke();
                            }
                        }

                        Text {
                            text: i18n.currentLanguage
                            color: "#ECECEF"
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: langPopup.visible ? "▾" : "▴"
                            color: "#9A9CA8"
                            font.pixelSize: 10
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: langPillMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (langPopup.visible) {
                                langPopup.close();
                            } else {
                                langPopup.open();
                            }
                        }
                    }

                    Popup {
                        id: langPopup
                        x: langPill.width - width
                        y: -height - 6
                        width: Math.max(langPill.width, 130)
                        padding: 4
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

                        background: Rectangle {
                            color: "#F2141418"
                            border.color: "#38FFFFFF"
                            border.width: 1
                            radius: 10
                        }

                        contentItem: Column {
                            spacing: 2

                            Repeater {
                                model: i18n.availableLanguages

                                delegate: Rectangle {
                                    required property string modelData
                                    width: langPopup.availableWidth
                                    height: 28
                                    radius: 6
                                    color: itemMouse.containsMouse
                                           ? "#2AFFFFFF"
                                           : (modelData === i18n.currentLanguage ? "#1C5C7CFA" : "transparent")

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10

                                        Text {
                                            text: modelData
                                            color: modelData === i18n.currentLanguage ? "#FFFFFF" : "#D4D6E0"
                                            font.pixelSize: 12
                                            font.bold: modelData === i18n.currentLanguage
                                            Layout.fillWidth: true
                                        }

                                        Text {
                                            text: "✓"
                                            visible: modelData === i18n.currentLanguage
                                            color: "#9CC2FF"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }
                                    }

                                    MouseArea {
                                        id: itemMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            i18n.setLanguage(modelData);
                                            langPopup.close();
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
