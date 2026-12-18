import QtQuick.Controls
import QtQuick
import QtQuick.Layouts
import QtMultimedia
import QtQuick.Window
import QtQuick.Shapes

Window {
    id: window
    visible: true
    title: i18n.emptyString + i18n.t("ui.window_title")
    flags: Qt.FramelessWindowHint | Qt.Window
    color: "transparent"

    height: 600
    width: modNameWidth + authorWidth + priorityWidth + 20
    minimumHeight: 600
    minimumWidth: modNameWidth + authorWidth + priorityWidth

    Item {
        id: theme

        property color gradientTop: "#2C2C2C"
        property color gradientMiddle: "#1C1C1C"
        property color gradientBottom: "#0E0E0E"
        
        property real blurOpacity: 0.75
    }

    property int edges: 0
    property int edgeOffest: 20
    property int modNameWidth: 540
    property int authorWidth: 100
    property int priorityWidth: 50
    property int fontSize: 14
    property string dataDirectory
    property string stageDirectory
    property string enginePath
    property bool isLoading: true
    property bool hasRun: false
    property bool canLaunch: true
    property bool modsLoaded: false
    property bool engineLoaded: false
    property int heightOffset: height

    Item {
        id: loader

        anchors {
            top: parent.top
            horizontalCenter: parent.horizontalCenter
            topMargin: 20
        }

        width: 700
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

                source: "qrc:/resources/logo-text.png"
                fillMode: Image.PreserveAspectFit
                opacity: 1

            }
        }

        property bool logoIntroDone: false

        function tryOpenWindow() {
            if (loader.state === "LOGO_SHOWN" && loader.logoIntroDone && window.modsLoaded && window.engineLoaded) {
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
    }

    Component.onCompleted: {
        dataDirectory = appConfig.getDataDirectory();
        stageDirectory = appConfig.getStageDirectory();
        enginePath = dataDirectory + "/nemesis_engine/Nemesis_Engine" + (Qt.platform.os === "windows" ? ".exe" : "");
        minimumHeight = appConfig.getHeight();
        minimumWidth = appConfig.getWidth();
        modNameWidth = appConfig.getModNameWidth();
        authorWidth = appConfig.getAuthorWidth();
        priorityWidth = appConfig.getPriorityWidth();
        fontSize = appConfig.getFontSize();
        heightOffset = Math.max(minimumHeight, height);

        modHandler.dataReady.connect(function(data) {
            listModel.clear();

            for(let item of data) {
                listModel.append(item);
                modNameWidth = Math.max(modNameWidth, item["name"].length * 14);
                authorWidth = Math.max(authorWidth, item["author"].length * 14);
            }

            window.modsLoaded = true;
            loader.tryOpenWindow();
        });

        modHandler.populateModel(dataDirectory + "/nemesis_engine/mods", appConfig.isDevMode());
        loader.state = "LOGO_SHOWN";

        if (!appConfig.isDevMode()) {
            preloadEngine();
        } else {
            window.engineLoaded = true;
            loader.tryOpenWindow();
        }
    }

    function saveDisplayData() {
        let args = [];

        for (var i = 0; i < visualModel.count; ++i) {
            var item = visualModel.items.get(i);
            args.push({mod_code: item.model.mod_code, checked: item.model.checked});
        }

        appConfig.setModListData(args);
    }

    function preloadEngine() {
        let args = [
                "-p"
                , appConfig.getPlatform()
                , "-pi"
                , "-pr"
                , "-json"
            ];

        if (dataDirectory !== "") {
            args.push("-d");
            args.push(dataDirectory);
        }

        if (stageDirectory !== "") {
            args.push("-o");
            args.push(stageDirectory);
        }

        appLauncher.launchProgram(enginePath, args, true);
    }

    function setEdges(x, y) {
        edges = 0;

        if(x < edgeOffest) edges |= Qt.LeftEdge;

        if(x > (width - edgeOffest))  edges |= Qt.RightEdge;

        if(y < edgeOffest) edges |= Qt.TopEdge;

        if(y > (height - edgeOffest)) edges |= Qt.BottomEdge;
    }

    MouseArea {
        id: resizeArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton

        cursorShape: {
            return !containsMouse ? Qt.ArrowCursor:
                   edges == 3 || edges == 12 ? Qt.SizeFDiagCursor :
                   edges == 5 || edges == 10 ? Qt.SizeBDiagCursor :
                   edges & 9 ? Qt.SizeVerCursor :
                   edges & 6 ? Qt.SizeHorCursor : Qt.ArrowCursor;
        }

        onPositionChanged: setEdges(mouseX, mouseY);

        onPressed: {
            setEdges(mouseX, mouseY);

            if(!edges || !containsMouse) return;

            startSystemResize(edges);
        }
    }

    MouseArea {
        id: topLeftCorner

        anchors {
            top: parent.top
            left: parent.left
            margins: 5
        }

        width: 15
        height: 15
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.SizeFDiagCursor
        z: 1

        onPressed: {
            if(!containsMouse) return;

            startSystemResize(Qt.TopEdge | Qt.LeftEdge);
        }
    }

    MouseArea {
        id: topRightCorner

        anchors {
            top: parent.top
            right: parent.right
            topMargin: 20
            rightMargin: 20
        }

        width: 32
        height: 32
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.PointingHandCursor
        z: 5
        opacity: 0

        onEntered: {
            if (contentZone.opacity != 1) return;

            topRightCorner.opacity = 1;
        }

        onExited: {
            if (contentZone.opacity != 1) return;

            topRightCorner.opacity = 0.8;
        }

        onReleased: {
            if (!containsMouse) return;

            Qt.callLater(Qt.quit);
        }

        Image {
            anchors.fill: parent
            source: "qrc:/resources/exit-button.png"
            fillMode: Image.PreserveAspectFit
            z: 2
        }
    }

    MouseArea {
        id: bottomLeftCorner

        anchors {
            bottom: parent.bottom
            left: parent.left
            margins: 5
        }

        width: 15
        height: 15
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.SizeBDiagCursor
        z: 1

        onPressed: {
            if(!containsMouse) return;

            startSystemResize(Qt.BottomEdge | Qt.LeftEdge);
        }
    }

    MouseArea {
        id: bottomRightCorner

        anchors {
            bottom: parent.bottom
            right: parent.right
            margins: 5
        }

        width: 15
        height: 15
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.SizeFDiagCursor
        z: 1

        onPressed: {
            if(!containsMouse) return;

            startSystemResize(Qt.BottomEdge | Qt.RightEdge);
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

            onPressed: {
                window.startSystemMove();
            }
        }
    }

    FocusScope {
        id: focusScope
        anchors.fill: parent
        focus: true

        property bool shiftHeld: false
        property int lastToggledIndex: -1

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Shift) {
                shiftHeld = true;
                console.log("Shift key pressed");
            }
        }

        Keys.onReleased: (event) => {
            if (event.key === Qt.Key_Shift) {
                shiftHeld = false;
                console.log("Shift key released");
            }
        }
    }

    Rectangle {
        id: contentZone

        anchors.fill: parent
        anchors.topMargin: 100

        color: "transparent"
        z: 1
        opacity: 0

        ColumnLayout {
            id: columnLayout

            anchors {
                fill: parent
                margins: 30
            }

            Gradient {
                id: rowBlockGradient

                GradientStop { position: 0.0; color: theme.gradientTop }  // Top light color
                GradientStop { position: 0.5; color: theme.gradientMiddle }  // Middle color
                GradientStop { position: 1.0; color: theme.gradientBottom }  // Bottom darker color
            }

            Component {
                id: dragDelegate

                MouseArea {
                    id: dragArea

                    property bool held: false
                    required property bool checked
                    required property string display_name
                    required property string name
                    required property string author
                    required property string site
                    required property string mod_code

                    anchors {
                        left: parent?.left
                        right: parent?.right
                        rightMargin: scrollBar.width + 2
                    }

                    enabled: button.enabled
                    height: content.height
                    hoverEnabled: true
                    preventStealing: true
                    scrollGestureEnabled: false
                    opacity: theme.blurOpacity

                    onEntered: {
                        opacity = 1;
                    }

                    onExited: {
                        opacity = theme.blurOpacity;
                    }

                    onPressed: {
                        DelegateModel.inPersistedItems = true;
                        held = true;
                        listView.dragItem = content;
                    }

                    onReleased: {
                        held = false;
                        listView.dragItem = null;
                        DelegateModel.inPersistedItems = false;
                    }

                    onCanceled: {
                        held = false;
                        listView.dragItem = null;
                        DelegateModel.inPersistedItems = false;
                    }

                    drag {
                        target: held ? content : undefined
                        axis: Drag.YAxis
                        smoothed: false
                    }

                    onDoubleClicked: (mouse) => {
                        var pos = mapToItem(checkbox, mouse.x, mouse.y);
                        if (pos.x >= 0 && pos.x <= checkbox.width && pos.y >= 0 && pos.y <= checkbox.height) {
                            held = false;
                            listView.dragItem = null;
                            DelegateModel.inPersistedItems = false;
                            return;
                        }
                        Qt.openUrlExternally(dragArea.site);
                        held = false;
                        listView.dragItem = null;
                        DelegateModel.inPersistedItems = false;
                    }

                    ToolTip {
                        visible: dragArea.containsMouse
                        delay: 500
                        text: dragArea.site
                    }

                    Rectangle {
                        id: content

                        anchors {
                            horizontalCenter: parent.horizontalCenter
                            verticalCenter: parent.verticalCenter
                        }

                        width: dragArea.width
                        height: 50
                        radius: 15
                        gradient: rowBlockGradient
                        opacity: held ? 0.5 : 1.0

                        border.width: 1
                        border.color: held ? "white" : "grey"

                        Drag.active: dragArea.held
                        Drag.source: dragArea
                        Drag.hotSpot.x: width / 2
                        Drag.hotSpot.y: height / 2


                        states: State {
                            when: dragArea.held

                            ParentChange {
                                target: content
                                parent: contentZone
                            }

                            AnchorChanges {
                                target: content
                                anchors {
                                    horizontalCenter: undefined
                                    verticalCenter: undefined
                                }
                            }
                        }

                        RowLayout {
                            id: row
                            anchors {
                                left: parent.left
                                leftMargin: 20
                            }

                            width: parent.width
                            height: parent.height

                            NemesisCheckBox  {
                                id: checkbox

                                Layout.alignment: Qt.AlignVCenter

                                preventStealing: true
                                enabled: button.enabled && appConfig.isDevMode()
                                checked: dragArea.checked
                                width: 20
                                height: 20
                                z: 15

                                onToggled: (checked) => {
                                    var curIndex = dragArea.DelegateModel.itemsIndex;
                                    var itemData;

                                    if (focusScope.shiftHeld) {
                                        if (focusScope.lastToggledIndex < curIndex) {
                                            for (var i = focusScope.lastToggledIndex + 1; i < curIndex; ++i) {
                                                itemData = visualModel.items.get(i);
                                                listModel.setProperty(itemData.model.index, "checked", checked);
                                                console.log(itemData.model.mod_code + ": " + itemData.model.checked.toString());
                                            }
                                        } else if (focusScope.lastToggledIndex > curIndex) {
                                            for (var k = curIndex + 1; k < focusScope.lastToggledIndex; ++k) {
                                                itemData = visualModel.items.get(k);
                                                listModel.setProperty(itemData.model.index, "checked", checked);
                                                console.log(itemData.model.mod_code + ": " + itemData.model.checked.toString());
                                            }
                                        }
                                    }

                                    itemData = visualModel.items.get(curIndex);
                                    listModel.setProperty(itemData.model.index, "checked", checked);
                                    saveDisplayData();
                                    console.log(itemData.model.mod_code + ": " + itemData.model.checked.toString());
                                    focusScope.lastToggledIndex = curIndex;
                                }
                            }

                            Text  {
                                font.pixelSize: window.fontSize

                                Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                                Layout.preferredWidth: window.modNameWidth
                                Layout.fillWidth: true

                                text: dragArea.name
                                color: "white"
                                leftPadding: 20
                            }

                            Row {
                                Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                                Layout.rightMargin: 50

                                height: Math.max(authorText.height, indexText.height)

                                Text  {
                                    id: authorText

                                    anchors.verticalCenter: parent.verticalCenter

                                    font.pixelSize: window.fontSize

                                    text: dragArea.author
                                    color: "white"
                                }

                                Text  {
                                    id: indexText

                                    anchors.verticalCenter: parent.verticalCenter

                                    font.pixelSize: window.fontSize

                                    text: dragArea.DelegateModel.itemsIndex + 1
                                    color: "white"
                                    width: window.priorityWidth
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                        }
                    }

                    DropArea {
                        anchors {
                            fill: parent
                            margins: 10
                        }

                        onEntered: (drag) => {
                            visualModel.items.move(
                                    drag.source.DelegateModel.itemsIndex,
                                    dragArea.DelegateModel.itemsIndex);
                                    
                            saveDisplayData();
                        }
                    }
                }
            }

            DelegateModel {
                id: visualModel

                model: ListModel {
                    id: listModel
                }

                delegate: dragDelegate
            }

            ScrollView {
                id: scrollView

                Layout.alignment: Qt.AlignHCenter | Qt.AlignTop
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 200
                Layout.preferredHeight: 200

                ScrollBar.vertical.visible: false

                ListView {
                    id: listView

                    anchors.fill: parent

                    clip: true

                    model: visualModel
                    spacing: 2

                    property QtObject dragItem

                    // Required to force drag update on scroll
                    onContentYChanged: {
                        if (dragItem == undefined) return;

                        dragItem.Drag.hotSpot.y += 1;
                        dragItem.Drag.hotSpot.y -= 1;
                    }

                    Timer {
                        id: dragAutoScrollTimer
                        interval: 16
                        repeat: true
                        running: listView.dragItem !== null && listView.dragItem !== undefined

                        onTriggered: {
                            if (!listView.dragItem || listView.contentHeight <= listView.height) return;

                            const edgeMargin = 45;
                            const maxStep = 10;
                            const localY = listView.dragItem.mapToItem(listView, 0, listView.dragItem.height / 2).y;
                            const minY = listView.originY;
                            const maxY = listView.originY + listView.contentHeight - listView.height;

                            if (localY < edgeMargin) {
                                const ratio = Math.min(1.0, (edgeMargin - localY) / edgeMargin);
                                const step = Math.max(2, Math.round(ratio * maxStep));
                                listView.contentY = Math.max(minY, listView.contentY - step);
                            } else if (localY > listView.height - edgeMargin) {
                                const ratio = Math.min(1.0, (localY - (listView.height - edgeMargin)) / edgeMargin);
                                const step = Math.max(2, Math.round(ratio * maxStep));
                                listView.contentY = Math.min(maxY, listView.contentY + step);
                            }
                        }
                    }

                    NemesisScrollBar {
                        id: scrollBar

                        opacity: 0.75
                        interactivelyAppear: true
                    }
                }
            }

            Rectangle {
                id: startZone

                Layout.alignment: Qt.AlignHCenter
                Layout.margins: 20

                property int transitionTime: 250
                property int recoveryPauseTime: 450
                property bool recovering: false

                width: button.width
                height: button.height

                color: "transparent"
                state: "DONE"

                function start() {
                    if (!button.effective) return;

                    delayFinisher1.stop();
                    delayFinisher2.stop();
                    startZone.recovering = true;
                    startZone.state = "PROCESSING";
                    outputArea.text = "";
                    progressBarFill.width = 0;
                    progressBarFill.completed = false;
                    progressBarFill.completeText = "";
                    window.hasRun = true;
                    window.canLaunch = false;

                    console.log("========= START ===========");
                    
                    if (!appConfig.isDevMode()) {
                        let mods = [];
                        
                        for (var i = 0; i < visualModel.count; ++i) {
                            var item = visualModel.items.get(i);
                            console.log(item.model.mod_code + ": " + item.model.checked.toString());

                            if (!item.model.checked) continue;

                            mods.push(item.model.mod_code);
                        }

                        if (!appLauncher.isRunning()) {
                            preloadEngine();
                        }
                    
                        console.log("preloaded");
                        appLauncher.writeToProgram(mods);
                    } else {
                        let args = [
                                "-p"
                                , appConfig.getPlatform()
                                , "-pi"
                                , "-json"
                            ];
                            
                        if (dataDirectory !== "") {
                            args.push("-d");
                            args.push(dataDirectory);
                        }

                        if (stageDirectory !== "") {
                            args.push("-o");
                            args.push(stageDirectory);
                        }
                        
                        args.push("-m");

                        for (var i = 0; i < visualModel.count; ++i) {
                            var item = visualModel.items.get(i);
                            console.log(item.model.mod_code + ": " + item.model.checked.toString());

                            if (!item.model.checked) continue;

                            args.push(item.model.mod_code);
                        }
                    
                        appLauncher.launchProgram(enginePath, args, false);
                    }

                    console.log("========= END ===========");
                }

                function finish() {
                    if (startZone.state !== "PROCESSING" || delayFinisher2.running) return;

                    delayFinisher1.start();
                    delayFinisher2.start();
                }

                Timer {
                    id: delayFinisher1
                    interval: 200
                    running: false
                    repeat: false
                    onTriggered: {
                        outputArea.text += progressBarFill.completeText;
                    }
                }

                Timer {
                    id: delayFinisher2
                    interval: 1000
                    running: false
                    repeat: false
                    onTriggered: {
                        progressLoader.stop();
                        startZone.state = "DONE";
                    }
                }

                NemesisButton {
                    id: button

                    width: 150

                    buttonText: i18n.emptyString + i18n.t("ui.start")
                    textBold: true
                    textPixelSize: 20
                    hoverEnabled: true
                    enabled: startZone.state === "DONE" && !startZone.recovering
                    opacity: theme.blurOpacity
                    borderColor: buttonBorderColor

                    property bool effective: startZone.state === "DONE" && !startZone.recovering && window.canLaunch
                    property color buttonBorderColor: effective ? "white" : "transparent"

                    onEntered: {
                        opacity = 1;
                    }

                    onExited: {
                        opacity = theme.blurOpacity;
                    }

                    onClicked: {
                        if (!effective) return;

                        startZone.start();
                        progressLoader.start();
                    }

                    Rectangle {
                        id: proxyBorder
                        z: -1
                        radius: 10

                        anchors {
                            fill: parent
                            margins: -1
                        }

                        color: window.canLaunch ? "white" : "transparent"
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
                            target: button
                            visible: true
                        }
                        
                        PropertyChanges {
                            target: progressBar
                            width: button.width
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
                            width: 0
                            completed: false
                            completeText: ""
                        }

                        PropertyChanges {
                            target: progressBar
                            width: scrollView.width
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
                                duration: startZone.transitionTime
                            }
                        }

                        SequentialAnimation {
                            NumberAnimation {
                                target: progressBar
                                property: "width"
                                duration: startZone.transitionTime
                            }

                            PropertyAction {
                                target: progressBar
                                property: "visible"
                                value: false
                            }

                            PauseAnimation {
                                duration: startZone.recoveryPauseTime
                            }

                            PropertyAnimation {
                                target: proxyBorder
                                property: "opacity"
                                to: 1
                                duration: 200
                                easing.type: Easing.OutCubic
                            }

                            ScriptAction {
                                script: startZone.recovering = false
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
                                duration: startZone.transitionTime
                            }

                            PropertyAction {
                                target: button
                                property: "visible"
                                value: true
                            }
                        }

                        NumberAnimation {
                            target: progressBar
                            property: "width"
                            duration: startZone.transitionTime
                        }
                    }
                ]

                Rectangle {
                    id: progressBar

                    anchors.centerIn: button

                    width: button.width
                    height: button.height
                    color: button.buttonColor
                    gradient: button.gradient
                    visible: false
                    radius: 10

                    Behavior on radius {
                        NumberAnimation {
                            duration: startZone.transitionTime
                        }
                    }

                    Rectangle {
                        id: innerProgressBlock

                        anchors.fill: parent
                        anchors.margins: -1

                        Behavior on anchors.margins {
                            NumberAnimation {
                                duration: startZone.transitionTime
                            }
                        }

                        clip: true
                        color: "white"
                        opacity: 0
                        radius: progressBar.radius
                        z: 1

                        property color solidColor: "#245818"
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
                                    duration: startZone.transitionTime
                                }
                            }

                            color: button.buttonColor
                            gradient: button.gradient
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
                                easing.type: Easing.InOutQuint;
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
                                    easing.type: Easing.InOutQuint;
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

                        property bool completed: false
                        property string completeText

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

                            property color solidColor: "#5DEF3D"
                            property real maxOpacity: 0.8
                            property real minOpacity: 0.3
                            property real fadeLength: 0.2 + 0.2 * (progressBarFill.width / progressBar.width)
                            property real widthRatio: progressBarFill.width / progressBar.width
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
                                if (progressBarFill.completed && progressBarFill.width >= scrollView.width - 0.5) {
                                    startZone.finish();
                                }
                            }
                        }
                    }

                    Text {
                        id: progressBarText

                        anchors.centerIn: progressBar

                        text: button.buttonText
                        color: button.buttonTextColor
                        z: 3

                        font {
                            pixelSize: 20
                            bold: button.textBold
                        }
                    }

                    Text {
                        anchors.centerIn: progressBar

                        text: (progressBarFill.width / progressBar.width * 100).toFixed(2) + "%"
                        color: "white"
                        z: 3
                        opacity: startZone.state == "DONE" ? 0.0 : 1.0
                        visible: startZone.state != "DONE"

                        font {
                            pixelSize: 20
                            bold: button.textBold
                        }

                        Behavior on opacity {
                            NumberAnimation {
                                duration: 500
                            }
                        }
                    }
                }
            }

            ScrollView {
                id: outputView

                Layout.alignment: Qt.AlignHCenter | Qt.AlignBottom
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 200
                Layout.preferredHeight: 200
                opacity: 0.8

                ScrollBar.vertical.visible: false

                TextArea {
                    id: outputArea

                    color: "white"
                    readOnly: true
                    topPadding: 15
                    leftPadding: 20
                    rightPadding: 20
                    bottomPadding: 10
                    wrapMode: TextEdit.WordWrap

                    font.pixelSize: window.fontSize

                    background: Rectangle {
                        color: "#080808"
                        radius: 20
                    }

                    onTextChanged: {
                        outputArea.cursorPosition = outputArea.length;
                    }
                }
            }

            RowLayout {
                id: footerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                Layout.topMargin: 4
                spacing: 8

                Text {
                    text: appVersion
                    color: "#767884"
                    font.pixelSize: 11
                    font.family: "Consolas"
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 6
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
                                            appConfig.setLanguage(modelData);
                                            langPopup.close();
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Connections {
                target: appLauncher

                onOutputReceived: (output) => {
                    if (progressBarFill.completed) {
                        progressBarFill.completeText += output;
                        return;
                    }

                    outputArea.text += output;
                }

                onReadyReceived: {
                    if (!window.engineLoaded) {
                        window.engineLoaded = true;
                        loader.tryOpenWindow();
                    }
                }

                onErrorReceived: (error) => {
                    if (!window.engineLoaded) {
                        window.engineLoaded = true;
                        loader.tryOpenWindow();
                    }
                    progressBarAnimation.stop();
                    outputArea.text += error;
                    startZone.finish();
                }

                onFinishedReceived: {
                    if (!window.engineLoaded) {
                        window.engineLoaded = true;
                        loader.tryOpenWindow();
                    }
                    if (!appConfig.isDevMode() && window.hasRun) {
                        window.hasRun = false;
                        Qt.callLater(function() {
                            preloadEngine();
                            window.canLaunch = true;
                        });
                    } else {
                        window.canLaunch = true;
                    }

                    if (startZone.state === "PROCESSING" && !progressBarFill.completed) {
                        startZone.finish();
                    }
                }

                onProgressUp: (step, max) => {
                    if (max <= 0) return;

                    progressBarAnimation.stop();
                    progressBarFill.completed = step / max >= 1;
                    progressBarAnimation.to = scrollView.width * Math.min(1, step / max);
                    progressBarAnimation.duration = Math.max(80, Math.min(Math.abs(progressBarAnimation.to - progressBarFill.width) * 4, 600));
                    progressBarAnimation.start();
                }
            }
        }
    }
}
