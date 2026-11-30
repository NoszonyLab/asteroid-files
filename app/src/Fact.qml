import QtQuick
import org.asteroid.controls

Column {
    id: fact

    property string name
    property string value

    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined
    visible: value !== ""

    Words {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Dims.l(4.4)
        color: Style.quiet
        text: fact.name
    }

    Words {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 30
        font.pixelSize: Dims.l(5.4)
        text: fact.value
    }
}
