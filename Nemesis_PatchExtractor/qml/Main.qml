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

    onWidthChanged: {
        if (windowInitialized) extractor.windowWidth = width;
    }
    onHeightChanged: {
        if (windowInitialized) extractor.windowHeight = height;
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
        opacity: 1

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

        property bool logoIntroDone: false
        property bool initialLoadDone: false

        function tryOpenWindow() {
            if (loader.state === "LOGO_SHOWN" && loader.logoIntroDone && loader.initialLoadDone) {
                loader.state = "OPEN";
            }
        }

        state: "PENDING"

        states: [
            State {
                name: "PENDING"
            },
            State {
                name: "LOGO_SHOWN"

                PropertyChanges {
                    target: logo
                    opacity: 1
                    height: 100
                    anchors.horizontalCenterOffset: -140
                }
            },
            State {
                name: "OPEN"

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
                to: "LOGO_SHOWN"

                ParallelAnimation {
                    ScriptAction {
                        script: {
                            if (extractor.originalDir !== "" && extractor.modifiedDir !== "") {
                                extractor.startScan();
                                if (!extractor.scanning) {
                                    loader.initialLoadDone = true;
                                }
                            } else {
                                loader.initialLoadDone = true;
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

                        ScriptAction {
                            script: {
                                loader.logoIntroDone = true;
                                loader.tryOpenWindow();
                            }
                        }
                    }
                }
            },
            Transition {
                from: "LOGO_SHOWN"
                to: "OPEN"

                SequentialAnimation {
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

        Connections {
            target: extractor

            function onScanningChanged() {
                if (!extractor.scanning && !loader.initialLoadDone) {
                    loader.initialLoadDone = true;
                    loader.tryOpenWindow();
                }
            }
        }
    }

    Component.onCompleted: {
        width = extractor.windowWidth;
        height = extractor.windowHeight;
        windowInitialized = true;
        heightOffset = Math.max(minimumHeight, height);
        Qt.callLater(function() {
            loader.state = "LOGO_SHOWN";
        });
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
        width: 32
        height: 32
        z: 5
        opacity: 0
        source: "qrc:/resources/exit-button.png"
        fillMode: Image.PreserveAspectFit

        anchors {
            top: parent.top
            right: parent.right
            topMargin: 20
            rightMargin: 20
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
                                id: bundleModeChip
                                visible: modelData.prop === "outputDir"
                                Layout.preferredHeight: Math.max(24, window.smallFontSize + 12)
                                Layout.preferredWidth: bundleChipRow.implicitWidth + 16
                                radius: height / 2
                                opacity: extractor.extracting ? 0.5 : 1.0
                                color: extractor.bundlePerBehavior
                                       ? (bundleChipMouse.containsMouse ? "#3878C2FF" : "#2478C2FF")
                                       : (bundleChipMouse.containsMouse ? "#1EFFFFFF" : "#0EFFFFFF")
                                border.color: extractor.bundlePerBehavior
                                              ? "#7378C2FF"
                                              : (bundleChipMouse.containsMouse ? "#45FFFFFF" : "#26FFFFFF")
                                border.width: 1

                                Row {
                                    id: bundleChipRow
                                    anchors.centerIn: parent
                                    spacing: 5

                                    Rectangle {
                                        width: 7
                                        height: 7
                                        radius: 3.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: extractor.bundlePerBehavior ? "#78C2FF" : "#55FFFFFF"
                                    }

                                    Text {
                                        text: i18n.emptyString + i18n.t(extractor.bundlePerBehavior ? "nemesisx.bundle_behavior" : "nemesisx.split_node")
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: extractor.bundlePerBehavior ? "#A8D8FF" : "#9D9EA8"
                                        font.pixelSize: window.smallFontSize
                                        font.bold: true
                                    }
                                }

                                MouseArea {
                                    id: bundleChipMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !extractor.extracting
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: extractor.bundlePerBehavior = !extractor.bundlePerBehavior
                                }

                                ToolTip.visible: bundleChipMouse.containsMouse
                                ToolTip.delay: 400
                                ToolTip.text: i18n.emptyString + i18n.t("nemesisx.bundle_behavior_tooltip")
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

            // Signature centered EXTRACT button / morphing Nemesis progress bar
            Item {
                id: extractZoneContainer
                Layout.fillWidth: true
                Layout.preferredHeight: 54

                Rectangle {
                    id: extractZone
                    anchors.centerIn: parent

                    property int transitionTime: 250
                    property bool readyForExtract: true

                    width: extractButton.width
                    height: extractButton.height
                    color: "transparent"
                    state: "DONE"

                    function beginProcessing() {
                        cooldownTimer.stop();
                        delayFinisher.stop();
                        progressBarAnimation.stop();
                        progressBarFill.width = 0;
                        extractZone.readyForExtract = false;
                        extractZone.state = "PROCESSING";
                        progressLoader.start();
                    }

                    function finishProcessing() {
                        delayFinisher.restart();
                    }

                    Timer {
                        id: delayFinisher
                        interval: 900
                        running: false
                        repeat: false
                        onTriggered: {
                            progressLoader.stop();
                            extractZone.state = "DONE";
                        }
                    }

                    Timer {
                        id: cooldownTimer
                        interval: 400
                        running: false
                        repeat: false
                        onTriggered: {
                            extractZone.readyForExtract = true;
                        }
                    }

                    NemesisButton {
                        id: extractButton

                        width: 180
                        height: 50

                        buttonText: i18n.emptyString + i18n.t("nemesisx.extract")
                        textBold: true
                        textPixelSize: 20
                        hoverEnabled: true
                        enabled: extractZone.readyForExtract && extractZone.state === "DONE" && !progressBar.visible && !extractor.scanning && !extractor.extracting && extractor.diffModel.count > 0
                        opacity: theme.blurOpacity
                        borderColor: buttonBorderColor

                        property bool effective: enabled
                        property color buttonBorderColor: effective ? "white" : "transparent"

                        onEntered: opacity = 1.0
                        onExited: opacity = theme.blurOpacity
                        onClicked: {
                            if (!effective) return;

                            extractor.extractPatches();
                        }

                        Rectangle {
                            id: proxyBorder
                            z: -1
                            radius: 10

                            anchors {
                                fill: parent
                                margins: -1
                            }

                            color: (!extractor.scanning && !extractor.extracting && extractor.diffModel.count > 0) ? "white" : "transparent"
                            opacity: 0
                        }
                    }

                    states: [
                        State {
                            name: "DONE"

                            PropertyChanges {
                                target: progressBarText
                                opacity: 1
                            }

                            PropertyChanges {
                                target: progressBarFill
                                opacity: 0
                            }

                            PropertyChanges {
                                target: extractButton
                                visible: true
                            }

                            PropertyChanges {
                                target: progressBar
                                width: extractButton.width
                                radius: 10
                            }

                            PropertyChanges {
                                target: progressBarOverlay
                                anchors.margins: 0
                            }

                            PropertyChanges {
                                target: innerProgressBlock
                                anchors.margins: -1
                            }
                        },
                        State {
                            name: "PROCESSING"

                            PropertyChanges {
                                target: progressBarText
                                opacity: 0
                            }

                            PropertyChanges {
                                target: progressBarFill
                                opacity: 1
                            }

                            PropertyChanges {
                                target: progressBar
                                width: extractZoneContainer.width
                                visible: true
                                radius: 30
                            }

                            PropertyChanges {
                                target: proxyBorder
                                opacity: 0
                            }

                            PropertyChanges {
                                target: progressBarOverlay
                                anchors.margins: 5
                            }

                            PropertyChanges {
                                target: innerProgressBlock
                                anchors.margins: -5
                            }
                        }
                    ]

                    transitions: [
                        Transition {
                            from: "PROCESSING"
                            to: "DONE"

                            SequentialAnimation {
                                NumberAnimation {
                                    target: progressBarText
                                    property: "opacity"
                                    duration: extractZone.transitionTime
                                }
                            }

                            SequentialAnimation {
                                NumberAnimation {
                                    target: progressBar
                                    property: "width"
                                    duration: extractZone.transitionTime
                                }

                                PropertyAction {
                                    target: progressBar
                                    property: "visible"
                                    value: false
                                }

                                PauseAnimation {
                                    duration: 450
                                }

                                PropertyAnimation {
                                    target: proxyBorder
                                    property: "opacity"
                                    to: 1
                                    duration: 200
                                    easing.type: Easing.OutCubic
                                }

                                ScriptAction {
                                    script: extractZone.readyForExtract = true
                                }

                                PropertyAction {
                                    target: proxyBorder
                                    property: "opacity"
                                    value: 0
                                }
                            }
                        },
                        Transition {
                            from: "DONE"
                            to: "PROCESSING"

                            PropertyAction {
                                target: proxyBorder
                                property: "opacity"
                                value: 0
                            }

                            SequentialAnimation {
                                NumberAnimation {
                                    target: progressBarText
                                    property: "opacity"
                                    duration: extractZone.transitionTime
                                }

                                PropertyAction {
                                    target: extractButton
                                    property: "visible"
                                    value: true
                                }
                            }

                            NumberAnimation {
                                target: progressBar
                                property: "width"
                                duration: extractZone.transitionTime
                            }
                        }
                    ]

                    Rectangle {
                        id: progressBar

                        anchors.centerIn: extractButton

                        width: extractButton.width
                        height: extractButton.height
                        color: extractButton.buttonColor
                        gradient: extractButton.gradient
                        visible: false
                        radius: 10

                        Behavior on radius {
                            NumberAnimation {
                                duration: extractZone.transitionTime
                            }
                        }

                        Rectangle {
                            id: innerProgressBlock

                            anchors.fill: parent
                            anchors.margins: -1

                            Behavior on anchors.margins {
                                NumberAnimation {
                                    duration: extractZone.transitionTime
                                }
                            }

                            clip: true
                            color: "white"
                            opacity: 0
                            radius: progressBar.radius
                            z: 1

                            property color solidColor: "#1B4D89"
                            property real maxOpacity: 0.8
                            property real minOpacity: 0.0
                            property real fadeLength: 0.3
                            property real timing: 0

                            Rectangle {
                                id: progressBarOverlay

                                anchors.fill: parent
                                anchors.margins: 0

                                Behavior on anchors.margins {
                                    NumberAnimation {
                                        duration: extractZone.transitionTime
                                    }
                                }

                                color: extractButton.buttonColor
                                gradient: extractButton.gradient
                                radius: progressBar.radius
                                z: 3
                            }

                            ShaderEffect {
                                id: progressLoading

                                anchors.fill: parent
                                z: 2

                                property color solidColor: innerProgressBlock.solidColor
                                property real radius: innerProgressBlock.radius
                                property real itemWidth: width
                                property real itemHeight: height
                                property real timing: innerProgressBlock.timing
                                property real fadeLength: innerProgressBlock.fadeLength

                                fragmentShader: "qrc:/shaders/ProgressBarCorners.frag.qsb"
                                vertexShader: "qrc:/shaders/ProgressBarCorners.vert.qsb"
                            }

                            SequentialAnimation {
                                id: progressLoader
                                loops: Animation.Infinite

                                PropertyAction {
                                    target: innerProgressBlock
                                    property: "timing"
                                    value: 0
                                }

                                NumberAnimation {
                                    target: innerProgressBlock
                                    property: "timing"
                                    to: 1.0
                                    duration: 1500
                                    easing.type: Easing.InOutQuint
                                }

                                PauseAnimation {
                                    duration: 200
                                }

                                SequentialAnimation {
                                    loops: 2

                                    PropertyAction {
                                        target: innerProgressBlock
                                        property: "timing"
                                        value: 0
                                    }

                                    NumberAnimation {
                                        target: innerProgressBlock
                                        property: "timing"
                                        to: 1.0
                                        duration: 1000
                                        easing.type: Easing.InOutQuint
                                    }
                                }

                                PauseAnimation {
                                    duration: 200
                                }
                            }
                        }

                        Component.onCompleted: {
                            innerProgressBlock.opacity = 1;
                            progressBarFill.opacity = 1;
                        }

                        Rectangle {
                            id: progressBarFill

                            anchors {
                                left: parent.left
                                top: parent.top
                                bottom: parent.bottom
                            }

                            opacity: 0
                            width: 0
                            radius: innerProgressBlock.radius
                            z: 4
                            color: "transparent"

                            ShaderEffect {
                                id: fillShaderEffect

                                anchors {
                                    fill: parent
                                    leftMargin: 7.5
                                    rightMargin: 7.5
                                    topMargin: 7.5
                                    bottomMargin: 7.5
                                }

                                property color solidColor: "#4DA3FF"
                                property real maxOpacity: 0.8
                                property real minOpacity: 0.3
                                property real fadeLength: 0.2 + 0.2 * (progressBarFill.width / Math.max(1, progressBar.width))
                                property real widthRatio: progressBarFill.width / Math.max(1, progressBar.width)
                                property real itemWidth: width
                                property real itemHeight: height
                                property real radius: 17.5

                                fragmentShader: "qrc:/shaders/ProgressBarFill.frag.qsb"
                                vertexShader: "qrc:/shaders/ProgressBarFill.vert.qsb"
                            }

                            PropertyAnimation {
                                id: progressBarAnimation
                                target: progressBarFill
                                property: "width"
                                duration: 600
                                easing.type: Easing.OutCubic

                                onFinished: {
                                    if (progressBarFill.width >= progressBar.width && !extractor.extracting) {
                                        extractZone.finishProcessing();
                                    }
                                }
                            }
                        }

                        Text {
                            id: progressBarText

                            anchors.centerIn: progressBar

                            text: extractButton.buttonText
                            color: extractButton.buttonTextColor
                            z: 3

                            font {
                                pixelSize: 20
                                bold: extractButton.textBold
                            }
                        }

                        Text {
                            anchors.centerIn: progressBar

                            text: (progressBarFill.width / Math.max(1, progressBar.width) * 100).toFixed(2) + "%"
                            color: "white"
                            z: 3
                            opacity: extractZone.state == "DONE" ? 0.0 : 1.0
                            visible: extractZone.state != "DONE"

                            font {
                                pixelSize: 20
                                bold: extractButton.textBold
                            }

                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 500
                                }
                            }
                        }
                    }

                    Connections {
                        target: extractor

                        function onExtractingChanged() {
                            if (extractor.extracting) {
                                extractZone.beginProcessing();
                            }
                        }

                        function onExtractProgressChanged() {
                            if (extractZone.state !== "PROCESSING") return;

                            progressBarAnimation.stop();
                            progressBarAnimation.to = extractZoneContainer.width * extractor.extractProgress;
                            progressBarAnimation.duration = Math.min(
                                Math.max(120, Math.abs(progressBarAnimation.to - progressBarFill.width) * 3),
                                800
                            );
                            progressBarAnimation.start();
                        }

                        function onExtractionFinished(success, summary) {
                            if (extractZone.state !== "PROCESSING") return;

                            if (!success) {
                                progressBarAnimation.stop();
                                extractZone.finishProcessing();
                            } else if (progressBarFill.width >= progressBar.width) {
                                extractZone.finishProcessing();
                            }
                        }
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
