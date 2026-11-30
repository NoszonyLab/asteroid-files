import QtQuick
import org.asteroid.controls
import org.asteroid.files

Wheel {
    id: page

    property var directory
    property var app
    property var pop
    property int depth

    //% "Show"
    title: qsTrId("id-show")
    subtitle: directory ? directory.shownPath : ""

    model: ["name", "newest", "largest", "hidden"]

    function nameOf(word) {
        switch (word) {
        case "name":
            //% "By name"
            return qsTrId("id-by-name")
        case "newest":
            //% "Newest first"
            return qsTrId("id-newest")
        case "largest":
            //% "Largest first"
            return qsTrId("id-largest")
        }
        //% "Hidden files"
        return qsTrId("id-hidden-files")
    }

    delegate: WheelRow {
        title: page.nameOf(modelData)
        icon: ({"name": "ios-list", "newest": "ios-clock", "largest": "ios-stats", "hidden": "ios-eye"})[modelData]
        iconColor: Style.quiet
        mark: (modelData === "hidden" ? Settings.hidden : Settings.order === modelData) ? "ios-checkmark" : ""
        onClicked: {
            if (modelData === "hidden")
                Settings.hidden = !Settings.hidden
            else
                Settings.order = modelData
        }
    }
}
