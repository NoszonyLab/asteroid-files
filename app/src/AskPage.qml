import QtQuick
import org.asteroid.controls
import org.asteroid.files

// Asks before something is deleted, for a folder a second time with what is in it
Item {
    id: page

    property string handle
    property string name
    property var app
    property var pop
    property int depth

    property bool known: false
    property string problem
    property bool folder: false
    property bool link: false
    property int files: 0
    property int folders: 0
    property string size
    property bool again: false

    Component.onCompleted: Actions.count(handle)

    Connections {
        target: Actions
        function onCounted(handle, problem, folder, link, files, folders, size) {
            if (handle !== page.handle)
                return
            page.known = true
            page.problem = problem
            page.folder = folder
            page.link = link
            page.files = files
            page.folders = folders
            page.size = size
        }
    }

    // Not answered by the second half of a double tap
    onAgainChanged: pause.restart()

    Timer {
        id: pause
        interval: 900
    }

    function question() {
        if (!known) {
            //% "Counting"
            return qsTrId("id-counting")
        }
        if (problem !== "")
            return Style.failure(problem)
        if (again) {
            let text = []
            if (files > 0) {
                //% "%n file(s)"
                text.push(qsTrId("id-files", files))
            }
            if (folders > 0) {
                //% "%n folder(s)"
                text.push(qsTrId("id-folders", folders))
            }
            //% "This deletes %1 for good."
            return qsTrId("id-delete-all").arg(text.join(", "))
        }
        if (link) {
            //% "Delete the link? What it leads to stays."
            return qsTrId("id-delete-link")
        }
        if (folder && files + folders > 0) {
            //% "Delete the folder and all that is in it?"
            return qsTrId("id-delete-folder")
        }
        //% "Delete it for good?"
        return qsTrId("id-delete-file")
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Dims.l(9)
        width: Dims.l(72)
        spacing: Dims.l(3)

        Words {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Dims.l(62)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            font.pixelSize: page.name.length > 20 ? Dims.l(5.4) : Dims.l(7)
            text: Style.shorten(page.name, 60)
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: page.again ? Style.danger : Style.quiet
            text: page.question()
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            color: Style.quiet
            font.pixelSize: Dims.l(4.4)
            visible: page.known && page.problem === "" && !page.link && (!page.folder || page.again)
            text: page.size
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.l(11)
        spacing: Dims.l(10)

        IconButton {
            width: Dims.l(17)
            iconName: "ios-close"
            onClicked: page.app.back(1)
        }

        IconButton {
            width: Dims.l(17)
            visible: page.known && page.problem === ""
            enabled: !pause.running
            opacity: enabled ? 1 : 0.4
            iconName: "ios-trash"
            iconColor: Style.danger
            pressedIconColor: Style.danger
            onClicked: {
                if (page.folder && page.files + page.folders > 0 && !page.again)
                    page.again = true
                else if (Actions.remove(page.handle))
                    page.app.back(2)
                else
                    page.problem = Actions.busy ? "busy" : "changed"
            }
        }
    }
}
