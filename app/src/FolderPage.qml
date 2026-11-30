import QtQuick
import org.asteroid.controls
import org.asteroid.files

Item {
    id: page

    property string handle
    property var app
    property var pop
    property int depth

    readonly property bool inFront: Qt.application.active && app && app.frontPage === page

    Directory {
        id: directory
        path: page.handle
        order: Settings.order
        showHidden: Settings.hidden
        active: page.inFront
    }

    function refresh() {
        directory.refresh()
    }

    function menu() {
        app.openFolderMenu(directory)
    }

    function countText() {
        //% "%n item(s)"
        let text = qsTrId("id-items", directory.count)
        if (directory.more) {
            //% "The first %n"
            text = qsTrId("id-more", directory.count)
        }
        if (directory.hiddenCount > 0) {
            //% "%n hidden"
            text += ", " + qsTrId("id-hidden", directory.hiddenCount)
        }
        return text
    }

    Wheel {
        id: wheel
        objectName: "wheel"

        property string kept
        property int keptRow: 0

        visible: directory.state === "ready" && count > 0
        title: directory.title
        subtitle: page.countText()
        model: directory
        onTitleClicked: page.menu()

        delegate: WheelRow {
            title: model.name
            detail: model.detail
            icon: Style.icon(model.symbol)
            iconColor: Style.color(model.symbol)
            dim: model.hidden
            mark: model.link && model.symbol !== "link" ? "ios-link" : ""
            onClicked: page.app.open(model.handle, model.folder)
            onHeld: page.app.openFileMenu(model.handle, model.name)
        }

        footer: Item {
            width: wheel.width
            height: Dims.l(20)

            IconButton {
                anchors.centerIn: parent
                width: Dims.l(14)
                iconName: "ios-options"
                iconColor: Style.quiet
                onClicked: page.menu()
            }
        }

        // The same row in the middle when the folder was read again
        Connections {
            target: directory
            function onModelAboutToBeReset() {
                wheel.kept = directory.handleAt(wheel.currentIndex)
                wheel.keptRow = wheel.currentIndex
            }
            function onModelReset() {
                const row = wheel.kept !== "" ? directory.rowOf(wheel.kept) : -1
                Qt.callLater(wheel.show, row >= 0 ? row : Math.min(wheel.keptRow, wheel.count - 1))
            }
        }
    }

    Column {
        anchors.centerIn: parent
        width: Dims.l(72)
        spacing: Dims.l(3)
        visible: !wheel.visible

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Dims.l(8)
            text: directory.title
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Style.quiet
            text: {
                if (directory.state === "reading") {
                    if (directory.progress > 500)
                        return qsTrId("id-items", directory.progress)
                    //% "Reading"
                    return qsTrId("id-reading")
                }
                if (directory.state === "ready")
                    return directory.hiddenCount > 0 ? qsTrId("id-hidden", directory.hiddenCount) : qsTrId("id-empty")
                return Style.problem(directory.state)
            }
        }

        IconButton {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Dims.l(14)
            visible: directory.state === "ready"
            iconName: "ios-options"
            iconColor: Style.quiet
            onClicked: page.menu()
        }
    }
}
