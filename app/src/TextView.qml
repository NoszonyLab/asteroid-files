import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.files

Item {
    id: view

    property alias handle: content.handle
    property string title
    property real size: 5.4

    signal details()

    // The row in the middle stays there.
    function zoomTo(value) {
        const row = lines.indexAt(lines.width / 2, lines.contentY + lines.height / 2)
        size = Math.max(3.2, Math.min(14, value))
        if (row >= 0) {
            lines.forceLayout()
            lines.positionViewAtIndex(row, ListView.Center)
        }
    }

    TextModel { id: content }

    Words {
        anchors.centerIn: parent
        width: Dims.l(72)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: Style.quiet
        visible: content.state !== "ready" && content.state !== "reading"
        text: Style.problem(content.state)
    }

    ListView {
        id: lines
        objectName: "lines"
        anchors.fill: parent
        model: content
        visible: content.state === "ready"
        cacheBuffer: height
        boundsBehavior: Flickable.DragOverBounds

        readonly property real side: DeviceSpecs.hasRoundScreen ? Dims.l(14) : Dims.l(5)

        onContentYChanged: {
            Qt.callLater(look)
            if (scroll.running)
                rimTimer.restart()
        }
        onCountChanged: Qt.callLater(look)

        // What comes next is read before one gets there.
        function look() {
            const last = indexAt(width / 2, contentY + height - 1)
            if (last < 0 || last > count - 150)
                content.later()
            const first = indexAt(width / 2, contentY)
            if (first >= 0 && first < 100)
                content.earlier()
            if (first >= 0)
                rim.place = last >= count - 1 && content.atEnd ? 1 : content.placeOf(first)
        }

        header: Item {
            width: lines.width
            height: content.atStart ? Dims.l(27) : Dims.l(10)

            Words {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Dims.l(4)
                width: Dims.l(56)
                horizontalAlignment: Text.AlignHCenter
                color: Style.color("text")
                visible: content.atStart
                text: view.title
            }

            MouseArea {
                anchors.fill: parent
                onClicked: view.details()
            }
        }

        footer: Item {
            width: lines.width
            height: Dims.l(34)

            Words {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.l(3)
                width: Dims.l(56)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.pixelSize: Dims.l(4.4)
                color: Style.quiet
                text: {
                    if (content.fileChanged) {
                        //% "The file has changed. Tap to read it again."
                        return qsTrId("id-changed")
                    }
                    if (!content.atEnd)
                        return qsTrId("id-reading")
                    //% "End"
                    return qsTrId("id-end")
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: content.fileChanged
                onClicked: content.reload()
            }
        }

        delegate: Item {
            width: lines.width
            height: words.height

            Text {
                id: words
                x: lines.side
                width: lines.width - 2 * lines.side
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignLeft
                color: Style.ink
                font.pixelSize: Dims.l(view.size)
                text: line === "" ? " " : line
            }
        }

        onMovementEnded: rimTimer.restart()

        BezelScroll {
            id: scroll
            flickable: lines
        }

        PointHandler {
            onActiveChanged: if (active) scroll.stop()
        }
    }

    PinchHandler {
        target: null
        property real before: 1
        onActiveChanged: if (active) before = view.size
        onActiveScaleChanged: if (active) view.zoomTo(before * activeScale)
    }

    Timer {
        id: rimTimer
        interval: 1200
    }

    Rim {
        id: rim
        shown: lines.visible && (lines.moving || scroll.running || rimTimer.running)
    }
}
