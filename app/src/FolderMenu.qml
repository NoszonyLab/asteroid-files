import QtQuick
import org.asteroid.controls
import org.asteroid.files

Wheel {
    id: page

    property var directory
    property var app
    property bool canAdd: false

    title: directory ? directory.title : ""
    subtitle: directory ? directory.shownPath : ""

    model: (Actions.held !== "" && canAdd ? ["put"] : []).concat(Actions.held !== "" ? ["drop"] : [],
            ["name", "newest", "largest", "hidden"], canAdd ? ["folder"] : [])

    Component.onCompleted: Actions.checkFolder(directory.path)

    Connections {
        target: Actions
        function onChecked(handle, can) {
            if (page.directory && handle === page.directory.path)
                page.canAdd = can
        }
    }

    function nameOf(word) {
        switch (word) {
        case "put":
            //% "Move here"
            return Actions.heldMoves ? qsTrId("id-move-here")
                                     //% "Copy here"
                                     : qsTrId("id-copy-here")
        case "drop":
            //% "Forget it"
            return qsTrId("id-drop")
        case "name":
            //% "By name"
            return qsTrId("id-by-name")
        case "newest":
            //% "Newest first"
            return qsTrId("id-newest")
        case "largest":
            //% "Largest first"
            return qsTrId("id-largest")
        case "hidden":
            //% "Hidden files"
            return qsTrId("id-hidden-files")
        }
        //% "New folder"
        return qsTrId("id-new-folder")
    }

    delegate: WheelRow {
        title: page.nameOf(modelData)
        detail: modelData === "put" || modelData === "drop" ? Actions.heldName : ""
        icon: ({"put": "ios-clipboard", "drop": "ios-close", "name": "ios-list", "newest": "ios-clock",
                "largest": "ios-stats", "hidden": "ios-eye", "folder": "ios-add"})[modelData]
        iconColor: modelData === "put" || modelData === "folder" ? Style.manila : Style.quiet
        mark: (modelData === "hidden" ? Settings.hidden : Settings.order === modelData) ? "ios-checkmark" : ""
        onClicked: {
            switch (modelData) {
            case "put":
                if (Actions.put(page.directory.path))
                    page.app.back(1)
                break
            case "drop":
                Actions.drop()
                break
            case "hidden":
                Settings.hidden = !Settings.hidden
                break
            case "folder":
                page.app.openName(page.directory.path, true)
                break
            default:
                Settings.order = modelData
            }
        }
    }
}
