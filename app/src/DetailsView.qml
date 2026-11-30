import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.files

// What there is to say about a file
Flickable {
    id: view

    property var file

    readonly property real textWidth: DeviceSpecs.hasRoundScreen ? Dims.l(70) : Dims.l(88)

    contentHeight: column.height
    boundsBehavior: Flickable.StopAtBounds

    function kindText() {
        switch (file.kind) {
        case "text":
            //% "Text"
            return qsTrId("id-kind-text")
        case "picture":
            //% "%1 picture"
            return qsTrId("id-kind-picture").arg(file.format)
        case "media":
            //% "%1, sound or film"
            return qsTrId("id-kind-media").arg(file.format)
        case "package":
            //% "Package"
            return qsTrId("id-kind-package")
        case "folder":
            //% "Folder"
            return qsTrId("id-kind-folder")
        case "pipe":
            //% "Pipe"
            return qsTrId("id-kind-pipe")
        case "socket":
            //% "Socket"
            return qsTrId("id-kind-socket")
        case "device":
            //% "Device"
            return qsTrId("id-kind-device")
        case "empty":
            return qsTrId("id-empty")
        case "data":
            //% "%1 file"
            return file.format !== "" ? qsTrId("id-kind-format").arg(file.format)
                                      //% "File"
                                      : qsTrId("id-kind-data")
        }
        return ""
    }

    function noteText() {
        switch (file.kind) {
        case "media":
            //% "No app on this watch plays it."
            return qsTrId("id-no-app")
        case "package":
            if (file.packageProblem === "compression") {
                //% "Its control file is compressed in a way that is not read here."
                return qsTrId("id-package-compression")
            }
            if (file.packageProblem !== "") {
                //% "The package is broken."
                return qsTrId("id-package-broken")
            }
            return ""
        case "text":
        case "picture":
        case "folder":
        case "empty":
        case "data":
            return ""
        }
        return Style.problem(file.kind)
    }

    Bezel {
        onTurned: (steps) => {
            scroll.to = Math.max(0, Math.min(Math.max(0, view.contentHeight - view.height),
                                             view.contentY + steps * Dims.l(17)))
            scroll.restart()
        }
    }

    NumberAnimation {
        id: scroll
        target: view
        property: "contentY"
        duration: 110
    }

    Column {
        id: column
        anchors.horizontalCenter: parent.horizontalCenter
        width: view.textWidth
        topPadding: Dims.l(14)
        bottomPadding: Dims.l(26)
        spacing: Dims.l(2)

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Dims.l(13)
            height: width
            name: Style.icon(column.symbol)
            color: Style.color(column.symbol)
        }

        readonly property string symbol: {
            if (!view.file)
                return "file"
            switch (view.file.kind) {
            case "text":
            case "picture":
            case "package":
            case "folder":
                return view.file.kind
            case "media":
                return "sound"
            case "pipe":
            case "socket":
            case "device":
            case "kernel":
                return "special"
            }
            return "file"
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 6
            font.pixelSize: Dims.l(6.4)
            text: view.file ? view.file.name : ""
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Style.quiet
            visible: text !== ""
            text: view.file ? view.kindText() : ""
        }

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Style.manila
            visible: text !== ""
            text: view.file ? view.noteText() : ""
        }

        Item { width: 1; height: Dims.l(2) }

        Repeater {
            model: view.file ? view.file.fields : []
            Fact { name: modelData.name; value: modelData.value }
        }

        Fact {
            //% "Size"
            name: qsTrId("id-size")
            value: view.file ? view.file.size : ""
        }

        Fact {
            //% "Changed"
            name: qsTrId("id-date")
            value: view.file ? view.file.date : ""
        }

        Fact {
            //% "Folder"
            name: qsTrId("id-folder")
            value: view.file ? view.file.folder : ""
        }

        Fact {
            //% "Link to"
            name: qsTrId("id-target")
            value: view.file ? view.file.target : ""
        }

        Fact {
            //% "Owner"
            name: qsTrId("id-owner")
            value: view.file ? view.file.owner : ""
        }

        Fact {
            //% "Rights"
            name: qsTrId("id-rights")
            value: view.file ? view.file.rights : ""
        }

        Words {
            width: parent.width
            topPadding: Dims.l(3)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Dims.l(4.4)
            color: Style.quiet
            visible: hex.count > 0 && hex.visible
            //% "First bytes"
            text: qsTrId("id-bytes")
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: view.file && view.file.kind === "data"

            Repeater {
                id: hex
                model: view.file && view.file.kind === "data" ? view.file.hex : []

                Row {
                    id: bytes
                    readonly property var values: modelData.split(" ")

                    Repeater {
                        model: bytes.values

                        Text {
                            width: Dims.l(8.4)
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            font.pixelSize: Dims.l(5)
                            color: modelData === "00" ? Style.quiet : Style.ink
                            text: modelData
                        }
                    }
                }
            }
        }
    }

    Rim {
        parent: view
        shown: view.moving || scroll.running || lately.running
        place: view.contentHeight > view.height ? Math.max(0, Math.min(1, view.contentY / (view.contentHeight - view.height))) : 0
        visible: opacity > 0 && view.contentHeight > view.height
    }

    onMovementEnded: lately.restart()

    Timer {
        id: lately
        interval: 1200
    }
}
