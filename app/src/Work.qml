import QtQuick
import org.asteroid.controls
import org.asteroid.files

// What is being done, above everything; and what went wrong, until it is tapped
Rectangle {
    id: work

    property string problem
    readonly property bool shown: problem !== "" || (Actions.busy && !soon.running)

    anchors.fill: parent
    color: "#F0000000"
    visible: opacity > 0
    opacity: shown ? 1 : 0

    Behavior on opacity { NumberAnimation { duration: 150 } }

    // What is quick is not worth a word.
    Timer {
        id: soon
        interval: 400
    }

    Connections {
        target: Actions
        function onChanged() {
            if (Actions.busy) {
                work.problem = ""
                soon.restart()
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: work.problem = ""
    }

    Words {
        anchors.centerIn: parent
        width: Dims.l(70)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        font.pixelSize: Dims.l(6.4)
        color: work.problem !== "" ? Style.danger : Style.ink
        text: {
            if (work.problem !== "")
                return Style.failure(work.problem)
            //% "%n done"
            return qsTrId("id-done", Actions.done)
        }
    }

    IconButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.l(12)
        width: Dims.l(16)
        visible: Actions.busy
        iconName: "ios-close"
        onClicked: Actions.cancel()
    }
}
