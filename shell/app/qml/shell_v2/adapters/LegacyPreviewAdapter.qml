// Solaris Monolith LegacyPreviewAdapter (shell_v2/adapters — quarantined desktop/preview wrapper z:40):
// Modal light-box over desktop/preview/PreviewWindow.qml with real width/height deskProxy.
import QtQuick
import "../../desktop/preview"

Item {
    id: adapter

    readonly property bool isOpen: previewItem !== null && previewItem.isOpen
    property var previewItem: null

    visible: isOpen

    Component {
        id: previewComp
        PreviewWindow {}
    }

    function ensureItem() {
        if (!previewItem)
            previewItem = previewComp.createObject(deskProxy, { desk: deskProxy, area: deskProxy, parked: true })
    }

    function open(source, path) {
        if (!path)
            return
        ensureItem()
        previewItem.open(source, path)
    }

    function toggle(source, path) {
        if (previewItem && previewItem.isOpen)
            previewItem.hide()
        else
            open(source, path)
    }

    function follow(source, path) {
        if (previewItem && previewItem.isOpen && previewItem.source === source)
            previewItem.show(path, false)
    }

    function hide() {
        if (previewItem && previewItem.isOpen)
            previewItem.hide()
    }

    function detachSource(source) {
        if (previewItem && previewItem.source === source)
            previewItem.detachSource()
    }

    Component.onDestruction: {
        if (previewItem) {
            previewItem.destroy()
            previewItem = null
        }
    }

    Item {
        id: deskProxy
        anchors.fill: parent
    }
}
