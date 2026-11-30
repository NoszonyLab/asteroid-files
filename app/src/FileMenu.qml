import QtQuick
import org.asteroid.controls
import org.asteroid.files

// What can be done with a file or a folder
Wheel {
    id: page

    property string handle
    property string name
    property var app
    property bool can: false

    title: name
    model: ["details", "copy"].concat(can ? ["move"] : [], can ? ["rename"] : [], can ? ["delete"] : [])

    Component.onCompleted: Actions.check(handle)

    Connections {
        target: Actions
        function onChecked(handle, can) {
            if (handle === page.handle)
                page.can = can
        }
    }

    function nameOf(word) {
        switch (word) {
        case "details":
            //% "Details"
            return qsTrId("id-details")
        case "copy":
            //% "Copy"
            return qsTrId("id-copy")
        case "move":
            //% "Move"
            return qsTrId("id-move")
        case "rename":
            //% "Rename"
            return qsTrId("id-rename")
        }
        //% "Delete"
        return qsTrId("id-delete")
    }

    delegate: WheelRow {
        title: page.nameOf(modelData)
        //% "then tap a folder's title"
        detail: modelData === "copy" || modelData === "move" ? qsTrId("id-then") : ""
        icon: ({"details": "ios-information-circle", "copy": "ios-copy", "move": "ios-cut", "rename": "ios-create",
                "delete": "ios-trash"})[modelData]
        iconColor: modelData === "delete" ? Style.danger : Style.quiet
        onClicked: {
            switch (modelData) {
            case "details":
                page.app.openDetails(page.handle)
                break
            case "copy":
            case "move":
                Actions.hold(page.handle, modelData === "move")
                page.app.back(1)
                break
            case "rename":
                page.app.openName(page.handle, false)
                break
            case "delete":
                page.app.openAsk(page.handle, page.name)
                break
            }
        }
    }
}
