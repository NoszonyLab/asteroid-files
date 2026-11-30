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

    Rows {
        id: rows

        property string kept
        property int keptRow: 0
        property real keptOffset: 0
        property bool keptTop: true

        visible: directory.state === "ready" && count > 0
        title: directory.title
        subtitle: page.countText()
        model: directory
        optionsIcon: "ios-options"
        onTitleClicked: page.menu()
        onOptionsClicked: page.menu()

        delegate: RowItem {
            title: model.name
            detail: model.detail
            icon: Style.icon(model.symbol)
            iconColor: Style.color(model.symbol)
            dim: model.hidden
            mark: model.link && model.symbol !== "link" ? "ios-link" : ""
            onClicked: page.app.open(model.handle, model.folder)
            onHeld: page.app.openFileMenu(model.handle, model.name)
        }

        // The same row in the same place when the folder was read again
        Connections {
            target: directory
            function onModelAboutToBeReset() {
                const row = rows.indexAt(rows.width / 2, rows.contentY + rows.height / 2)
                const last = row >= 0 ? row : rows.count - 1
                rows.keptTop = rows.count === 0 || rows.atYBeginning
                rows.kept = directory.handleAt(last)
                rows.keptRow = last
                rows.keptOffset = rows.contentY - last * rows.rowHeight
            }
            function onModelReset() {
                Qt.callLater(rows.restore)
            }
        }

        function restore() {
            forceLayout()
            let to = originY
            if (!keptTop && count > 0) {
                const row = directory.rowOf(kept)
                // Rows are all of the same height, the first one is at 0.
                to = (row >= 0 ? row : Math.min(keptRow, count - 1)) * rowHeight + keptOffset
            }
            contentY = Math.max(originY, Math.min(to, originY + Math.max(0, contentHeight - height)))
        }
    }

    Column {
        anchors.centerIn: parent
        width: Dims.l(72)
        spacing: Dims.l(3)
        visible: !rows.visible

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
