import QtQuick
import org.asteroid.controls
import org.asteroid.files

Wheel {
    id: page

    property int kept: 0

    signal opened(string handle)

    function nameOf(word) {
        switch (word) {
        case "home":
            //% "Home"
            return qsTrId("id-home")
        case "downloads":
            //% "Downloads"
            return qsTrId("id-downloads")
        case "pictures":
            //% "Pictures"
            return qsTrId("id-pictures")
        case "cache":
            //% "Cache"
            return qsTrId("id-cache")
        case "launcher":
            //% "Watchfaces"
            return qsTrId("id-launcher")
        case "temporary":
            //% "Temporary"
            return qsTrId("id-temporary")
        }
        //% "Whole watch"
        return qsTrId("id-root")
    }

    //% "Files"
    title: qsTrId("id-app-launcher-name")
    model: Places { id: places }
    Connections {
        target: places
        function onModelAboutToBeReset() { page.kept = page.currentIndex }
        function onModelReset() { Qt.callLater(page.show, page.kept) }
    }

    // Free space changes while one is in the folders.
    Connections {
        target: Qt.application
        function onActiveChanged() { if (Qt.application.active) places.refresh() }
    }

    delegate: WheelRow {
        title: page.nameOf(model.word)
        //% "%1 free"
        detail: model.free !== "" ? qsTrId("id-free").arg(model.free) : model.shownPath
        icon: Style.icon(model.word)
        iconColor: Style.manila
        onClicked: page.opened(model.handle)
    }
}
