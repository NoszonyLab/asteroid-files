import QtQuick
import org.asteroid.controls
import org.asteroid.utils

// A list with a title, for a round screen
ListView {
    id: rows
    objectName: "rows"

    property string title
    property string subtitle
    property string optionsIcon // of a button at the end
    // Whole pixels: ListView rounds when it estimates.
    readonly property real rowHeight: Math.round(Dims.l(17))
    // A touch now is there to stop it.
    readonly property bool rolling: bezel.running || flicking

    signal titleClicked()
    signal optionsClicked()

    function halt() {
        bezel.stop()
    }

    anchors.fill: parent
    boundsBehavior: Flickable.DragOverBounds
    cacheBuffer: rowHeight * 2
    reuseItems: true

    header: Item {
        width: rows.width
        height: Dims.l(36)

        Words {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: subtitleText.top
            width: Dims.l(58)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignBottom
            wrapMode: Text.Wrap
            maximumLineCount: 2
            font.pixelSize: Dims.l(8)
            lineHeight: 0.9
            elide: Text.ElideRight
            text: Style.shorten(rows.title, 28)
        }

        Words {
            id: subtitleText
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Dims.l(2.5)
            width: Dims.l(64)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Dims.l(4.8)
            color: Style.quiet
            text: rows.subtitle
        }

        MouseArea {
            anchors.fill: parent
            anchors.leftMargin: Dims.l(20)
            anchors.rightMargin: Dims.l(20)
            onPressed: (mouse) => {
                mouse.accepted = !rows.rolling
                rows.halt()
            }
            onClicked: rows.titleClicked()
        }
    }

    // So that the last row comes up to the middle
    footer: Item {
        width: rows.width
        height: DeviceSpecs.hasRoundScreen ? Dims.l(38) : Dims.l(24)

        IconButton {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Dims.l(4)
            width: Dims.l(14)
            visible: rows.optionsIcon !== ""
            iconName: rows.optionsIcon
            iconColor: Style.quiet
            onPressed: (mouse) => {
                mouse.accepted = !rows.rolling
                rows.halt()
            }
            onClicked: rows.optionsClicked()
        }
    }

    BezelScroll {
        id: bezel
        flickable: rows
    }

    onContentYChanged: if (bezel.running || moving) lately.restart()

    Timer {
        id: lately
        interval: 1200
    }

    Rim {
        parent: rows
        shown: lately.running && rows.visibleArea.heightRatio < 1
        place: Math.max(0, Math.min(1, rows.visibleArea.yPosition / Math.max(0.0001, 1 - rows.visibleArea.heightRatio)))
    }
}
