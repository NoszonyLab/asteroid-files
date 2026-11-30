import QtQuick
import org.asteroid.controls

// Not an Application: its background is animated, which costs more than everything that is shown.
Application_p {
    id: app

    anchors.fill: parent

    // For the LayerStack
    function animIndicators() {}

    readonly property Item frontPage: stack.layers.length > 0 ? stack.currentLayer : stack.firstPageItem

    function open(handle, folder) {
        if (folder)
            stack.push(folderPage, {"handle": handle, "app": app})
        else
            stack.push(filePage, {"handle": handle, "app": app})
    }

    function openDetails(handle) {
        stack.push(filePage, {"handle": handle, "app": app, "onlyDetails": true})
    }

    function openFolderMenu(directory) {
        stack.push(folderMenu, {"directory": directory, "app": app})
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    LayerStack {
        id: stack
        objectName: "stack"
        win: app
        firstPage: placesPage
    }

    Component {
        id: placesPage
        Item {
            PlacesPage { onOpened: (handle) => app.open(handle, true) }
        }
    }

    Component { id: folderPage; FolderPage {} }
    Component { id: filePage; FilePage {} }
    Component { id: folderMenu; Item {
        property var directory
        property var app
        property var pop
        property int depth
        FolderMenu { directory: parent.directory }
    } }
}
