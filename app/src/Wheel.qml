import QtQuick
import org.asteroid.controls
import org.asteroid.utils

// A list whose rows follow the edge of the screen, one of them always in the middle
ListView {
    id: wheel

    property string title
    property string subtitle
    readonly property real rowHeight: Dims.l(17)
    property bool lately: false
    // Where the bezel goes to: the current row is still on its way there when it is turned on.
    property int aim: -1

    signal titleClicked()

    anchors.fill: parent
    preferredHighlightBegin: (height - rowHeight) / 2
    preferredHighlightEnd: preferredHighlightBegin + rowHeight
    highlightRangeMode: ListView.StrictlyEnforceRange
    highlightMoveDuration: 110
    snapMode: ListView.SnapToItem
    cacheBuffer: 0
    reuseItems: true
    maximumFlickVelocity: 4000

    header: Item {
        width: wheel.width
        height: Dims.l(36)

        Words {
            id: titleText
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
            text: Style.shorten(wheel.title, 28)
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
            text: wheel.subtitle
        }

        MouseArea {
            anchors.fill: parent
            anchors.leftMargin: Dims.l(20)
            anchors.rightMargin: Dims.l(20)
            onClicked: wheel.titleClicked()
        }
    }

    Bezel {
        onTurned: (steps, pace) => {
            if (wheel.count > 0) {
                const step = pace > 1 ? Math.max(pace, Math.round(wheel.count / 60)) : 1
                const from = wheel.aim >= 0 ? wheel.aim : wheel.currentIndex
                wheel.aim = Math.max(0, Math.min(wheel.count - 1, from + steps * step))
                wheel.currentIndex = wheel.aim
                aimTimer.restart()
            }
            rimTimer.restart()
            wheel.lately = true
        }
    }

    onMovingChanged: {
        lately = true
        if (!moving)
            rimTimer.restart()
    }

    function show(row) {
        aim = -1
        row = Math.max(0, Math.min(row, count - 1))
        if (count === 0)
            return
        currentIndex = row
        positionViewAtIndex(row, ListView.SnapPosition)
    }

    onDragStarted: aim = -1
    onCountChanged: aim = -1

    Timer {
        id: aimTimer
        interval: 300
        onTriggered: {
            if (wheel.aim >= 0 && wheel.aim < wheel.count)
                wheel.currentIndex = wheel.aim
            wheel.aim = -1
        }
    }

    Timer {
        id: rimTimer
        interval: 1200
        onTriggered: wheel.lately = wheel.moving
    }

    Rim {
        parent: wheel
        shown: wheel.lately && wheel.count > 4
        place: wheel.count > 1 ? Math.max(0, Math.min(1, (wheel.contentY - wheel.originY - Dims.l(36) + wheel.preferredHighlightBegin)
                                                          / ((wheel.count - 1) * wheel.rowHeight))) : 0
    }
}
