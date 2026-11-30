import QtQuick
import org.asteroid.controls
import org.asteroid.files

// A file, shown by what is in it
Item {
    id: page

    property string handle
    property bool onlyDetails
    property var app
    property var pop
    property int depth

    readonly property bool inFront: Qt.application.active && app && app.frontPage === page

    FileDetails {
        id: found
        handle: page.handle
    }

    Loader {
        anchors.fill: parent
        sourceComponent: {
            if (!found.ready)
                return null
            if (page.onlyDetails)
                return details
            if (found.kind === "text")
                return text
            if (found.kind === "picture")
                return picture
            return details
        }
    }

    Component {
        id: text
        TextView {
            handle: page.handle
            title: found.name
            onDetails: page.app.openDetails(page.handle)
        }
    }

    Component {
        id: picture
        PictureView {
            handle: page.handle
            format: found.format
            title: found.name
            playing: page.inFront
            onDetails: page.app.openDetails(page.handle)
        }
    }

    Component {
        id: details
        DetailsView { file: found }
    }
}
