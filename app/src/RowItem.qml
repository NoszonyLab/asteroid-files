import QtQuick
import org.asteroid.controls
import org.asteroid.utils

// A row of Rows
Item {
    id: row

    property string title
    property string detail
    property string icon
    property color iconColor: Style.quiet
    property color titleColor: Style.ink
    property bool dim
    property string mark // an icon at the end
    readonly property Item list: ListView.view

    signal clicked()
    signal held()

    width: list ? list.width : 0
    height: list ? list.rowHeight : 0

    // A little with the edge of the screen, as far as a name still has room
    readonly property real inset: {
        if (!list || !DeviceSpecs.hasRoundScreen)
            return Dims.l(6)
        const radius = list.width / 2
        const away = Math.abs(y + height / 2 - list.contentY - list.height / 2)
        const edge = Math.min(radius, away + height * 0.25)
        return Math.min(Dims.l(20), radius - Math.sqrt(radius * radius - edge * edge) + Dims.l(5.5))
    }

    opacity: (press.pressed ? 0.6 : 1) * (dim ? 0.6 : 1)

    Icon {
        id: symbol
        x: row.inset
        anchors.verticalCenter: parent.verticalCenter
        width: Dims.l(9)
        height: width
        name: row.icon
        color: row.iconColor
    }

    Column {
        anchors.left: symbol.right
        anchors.leftMargin: Dims.l(3)
        anchors.right: parent.right
        anchors.rightMargin: row.inset + (row.mark !== "" ? Dims.l(11) : 0)
        anchors.verticalCenter: parent.verticalCenter

        Words {
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            font.pixelSize: Dims.l(6.4)
            color: row.titleColor
            text: row.title
        }

        Words {
            width: parent.width
            visible: text !== ""
            horizontalAlignment: Text.AlignLeft
            font.pixelSize: Dims.l(4.4)
            color: Style.quiet
            text: row.detail
        }
    }

    Icon {
        anchors.right: parent.right
        anchors.rightMargin: row.inset
        anchors.verticalCenter: parent.verticalCenter
        width: Dims.l(9)
        height: width
        visible: row.mark !== ""
        name: row.mark
        color: Style.manila
    }

    MouseArea {
        id: press

        // A row that has moved away under the finger is not the one that is meant.
        property real pressedAt: 0
        readonly property bool moved: !row.list || Math.abs(row.list.contentY - pressedAt) > row.height / 4

        anchors.fill: parent
        onPressed: (mouse) => {
            if (!row.list)
                return
            mouse.accepted = !row.list.rolling
            row.list.halt()
            pressedAt = row.list.contentY
        }
        onClicked: if (!moved) row.clicked()
        onPressAndHold: if (!moved) row.held()
    }
}
