import QtQuick
import org.asteroid.controls
import org.asteroid.files

// A new name, or that of a new folder
Item {
    id: page

    property string handle
    property bool folder
    property var app
    property var pop
    property int depth

    property string problem
    property bool asked: false

    Component.onCompleted: {
        field.text = folder ? "" : Actions.editable(handle)
        field.forceActiveFocus()
    }

    function go() {
        const started = folder ? Actions.makeFolder(handle, field.text) : Actions.rename(handle, field.text)
        asked = started
        problem = started ? "" : "busy"
    }

    Connections {
        target: Actions
        enabled: page.asked
        function onFinished(problem) {
            page.asked = false
            page.problem = problem
            if (problem === "")
                page.app.back(2)
        }
    }

    Words {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: field.top
        anchors.bottomMargin: Dims.l(2)
        width: Dims.l(64)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: page.problem !== "" ? Style.danger : Style.ink
        text: page.problem !== "" ? Style.failure(page.problem) : page.folder ? qsTrId("id-new-folder") : qsTrId("id-rename")
    }

    TextField {
        id: field
        anchors.centerIn: parent
        width: Dims.l(84)
        //% "Name"
        previewText: qsTrId("id-name")
    }

    IconButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.l(10)
        width: Dims.l(17)
        iconName: "ios-checkmark-circle"
        enabled: !Actions.busy && field.text.trim() !== ""
        opacity: enabled ? 1 : 0.4
        onClicked: page.go()
    }

    HandWritingKeyboard { anchors.fill: parent }
}
