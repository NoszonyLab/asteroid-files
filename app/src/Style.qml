pragma Singleton
import QtQuick

QtObject {
    readonly property color ink: "#F3F6F4"
    readonly property color quiet: "#94A3A0"
    readonly property color track: "#25302E"
    readonly property color manila: "#F0B64A"
    readonly property color danger: "#FF8A7A"

    readonly property var colors: ({
        "folder": manila, "text": "#8EC9E8", "picture": "#F08FB0", "sound": "#B59CF5", "film": "#B59CF5",
        "package": "#8FD18A", "archive": "#8FD18A", "link": danger
    })
    readonly property var icons: ({
        "folder": "ios-folder", "text": "ios-paper", "picture": "ios-image", "sound": "ios-musical-note",
        "film": "ios-film", "package": "ios-cube", "archive": "ios-archive", "link": "ios-link",
        "special": "ios-cog", "file": "ios-document", "home": "ios-home", "downloads": "ios-download",
        "pictures": "ios-images", "cache": "ios-filing", "launcher": "ios-watch", "temporary": "ios-stopwatch",
        "root": "ios-disc"
    })

    function color(symbol) {
        return colors[symbol] || quiet
    }

    // The start and the end of a name, for where it has more than one line
    function shorten(name, most) {
        const letters = Array.from(name)
        if (letters.length <= most)
            return name
        const end = Math.floor(most / 3)
        return letters.slice(0, most - end - 1).join("") + "…" + letters.slice(-end).join("")
    }

    function icon(symbol) {
        return icons[symbol] || "ios-document"
    }

    // Why something cannot be shown
    function problem(word) {
        switch (word) {
        case "gone":
            //% "It is not there any more."
            return qsTrId("id-gone")
        case "denied":
            //% "You may not read it."
            return qsTrId("id-denied")
        case "loop":
            //% "The link leads to itself."
            return qsTrId("id-loop")
        case "kernel":
            //% "Belongs to the kernel, is not opened."
            return qsTrId("id-kernel")
        case "pipe":
        case "socket":
        case "device":
        case "special":
            //% "No file, is not opened."
            return qsTrId("id-special")
        case "notDirectory":
            //% "It is not a folder any more."
            return qsTrId("id-not-folder")
        case "busy":
            //% "Too much is being read already. Go back and try again."
            return qsTrId("id-busy")
        case "broken":
            //% "The picture is broken."
            return qsTrId("id-broken")
        case "large":
            //% "The picture is too large for the watch."
            return qsTrId("id-large")
        case "refers":
            //% "The picture needs other files, which are not opened."
            return qsTrId("id-refers")
        case "slow":
            //% "The picture took too long."
            return qsTrId("id-slow")
        case "decoder":
            //% "The watch cannot read this format."
            return qsTrId("id-no-decoder")
        case "empty":
            //% "Empty"
            return qsTrId("id-empty")
        }
        //% "It cannot be read."
        return qsTrId("id-unreadable")
    }

    // Why something could not be done
    function failure(word) {
        switch (word) {
        case "gone":
            return problem("gone")
        case "busy":
            return problem("busy")
        case "denied":
            //% "You may not do that here."
            return qsTrId("id-not-allowed")
        case "place":
            //% "Only files in the home, /tmp, /cache and on cards are changed."
            return qsTrId("id-place")
        case "exists":
            //% "There is something with that name."
            return qsTrId("id-exists")
        case "name":
            //% "That cannot be a name."
            return qsTrId("id-bad-name")
        case "full":
            //% "There is not enough space."
            return qsTrId("id-full")
        case "changed":
            //% "It has changed in the meantime. Look again."
            return qsTrId("id-meanwhile")
        case "mount":
            //% "Another file system is mounted in it."
            return qsTrId("id-mount")
        case "deep":
        case "many":
            //% "There is too much in it for the watch."
            return qsTrId("id-many")
        case "inside":
            //% "A folder cannot go into itself."
            return qsTrId("id-inside")
        case "special":
            //% "There is something in it that is no file."
            return qsTrId("id-has-special")
        case "cancelled":
            //% "Stopped"
            return qsTrId("id-cancelled")
        }
        //% "It did not work."
        return qsTrId("id-failed")
    }
}
