import QtQuick
import org.asteroid.controls
import org.asteroid.files

// Not an Application: its background is animated, which costs more than everything that is shown.
Application_p {
    id: app

    anchors.fill: parent

    readonly property Item appItem: app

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
        stack.push(folderMenu, {"directory": directory})
    }

    function openFileMenu(handle, name) {
        stack.push(fileMenu, {"handle": handle, "name": name})
    }

    function openName(handle, folder) {
        stack.push(namePage, {"handle": handle, "folder": folder, "app": app})
    }

    function openAsk(handle, name) {
        stack.push(askPage, {"handle": handle, "name": name, "app": app})
    }

    function back(pages) {
        for (let i = 0; i < pages && stack.layers.length > 0; ++i)
            stack.pop(stack.currentLayer)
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
    Component { id: askPage; AskPage {} }
    Component { id: namePage; NamePage {} }

    Component {
        id: folderMenu
        Item {
            id: folderMenuPage
            property var directory
            property var pop
            property int depth
            FolderMenu {
                directory: folderMenuPage.directory
                app: appItem
            }
        }
    }

    Component {
        id: fileMenu
        Item {
            id: fileMenuPage
            property string handle
            property string name
            property var pop
            property int depth
            FileMenu {
                handle: fileMenuPage.handle
                name: fileMenuPage.name
                app: appItem
            }
        }
    }

    Connections {
        target: Actions
        function onFinished(problem) {
            if (app.frontPage && app.frontPage.refresh)
                app.frontPage.refresh()
            // A page that asked for a name says it itself.
            if (problem !== "" && !(app.frontPage && app.frontPage.asked !== undefined))
                work.problem = problem
        }
    }

    Work {
        id: work
        objectName: "work"
    }
}
