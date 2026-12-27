// Solaris Monolith LegacyFilesAdapter (shell_v2/adapters — quarantined desktop/files wrapper):
// Wraps desktop/files/FilesWindow with zero diff in shell/app/qml/desktop/**.
// Exposes deskProxy with dragStart/dragMove/dragEnd (mapping coordinates to SolarisShell via mapToItem
// so dragging to globalX <= 24 opens LeftContextPanel and drops files into naomiDropShelf),
// preview integration, and terminal integration.
import QtQuick
import "../stage"
import "../../desktop/files"

ShellWindowHost {
    id: host

    property string startLocation: (typeof naomiFiles !== "undefined" && naomiFiles) ? naomiFiles.home : ""

    _ready: true
    _prefersChromeless: false
    _supportsSplit: true
    _supportsPip: false
    windowTitle: "Файлы"

    function openLocation(loc) {
        if (loc && typeof filesWin.freshen === "function")
            filesWin.freshen(loc)
    }

    function takeFocus() {
        if (typeof filesWin.focusKeys === "function")
            filesWin.focusKeys()
        else
            filesWin.forceActiveFocus()
    }

    function requestClose(force) {
        if (host.shellBridge && typeof host.shellBridge.detachPreviewSource === "function")
            host.shellBridge.detachPreviewSource(filesWin)
        if (typeof filesWin.close === "function")
            filesWin.close()
        else
            closeCompleted(taskId)
    }

    function handleBack() {
        if (filesWin.backStack && filesWin.backStack.length > 0 && typeof filesWin.goBack === "function") {
            filesWin.goBack()
            return true
        }
        return false
    }

    function canAcceptDrop() {
        return true
    }

    function handleFileDrop(localPt, paths) {
        if (typeof filesWin.dropAt === "function") {
            filesWin.dropAt(localPt, paths)
            return true
        }
        return false
    }

    function pushPathsToDropShelf(paths) {
        if (typeof naomiDropShelf === "undefined" || !naomiDropShelf || !paths || !paths.length)
            return
        if (typeof naomiDropShelf.addFiles === "function") {
            naomiDropShelf.addFiles(paths)
            return
        }
        for (let i = 0; i < paths.length; ++i)
            naomiDropShelf.addFile(String(paths[i]), "Файлы")
    }

    // Complete desk proxy contract expected by desktop/files/FilesWindow.qml
    Item {
        id: deskProxy
        anchors.fill: parent

        property var dragPaths: []
        property var dragInfo: null

        function mapToRoot(p) {
            const root = (host.shellBridge && host.shellBridge.rootItem) ? host.shellBridge.rootItem : null
            return root ? deskProxy.mapToItem(root, p.x, p.y) : p
        }

        function dragStart(from, paths, info) {
            dragPaths = paths || []
            dragInfo = info || null
        }

        function dragMove(p) {
            const globalPt = mapToRoot(p)
            if (globalPt.x <= 24 && host.shellBridge && typeof host.shellBridge.openLeftPanelForDrop === "function")
                host.shellBridge.openLeftPanelForDrop()
            if (typeof filesWin.dragOver === "function")
                filesWin.dragOver(deskProxy.mapToItem(filesWin, p.x, p.y))
            if (host.shellBridge && typeof host.shellBridge.dispatchFileDragMove === "function")
                host.shellBridge.dispatchFileDragMove(globalPt)
        }

        function dragEnd(p) {
            const paths = dragPaths
            dragPaths = []
            dragInfo = null
            if (!paths || !paths.length)
                return
            const globalPt = mapToRoot(p)
            const inLeftDropZone = globalPt.x <= 24
                || (host.shellBridge && host.shellBridge.leftPanelOpen && globalPt.x <= (host.shellBridge.leftPanelDropMaxX || 420))
            if (inLeftDropZone) {
                host.pushPathsToDropShelf(paths)
                return
            }
            if (host.shellBridge && typeof host.shellBridge.dispatchFileDrop === "function"
                && host.shellBridge.dispatchFileDrop(globalPt, paths)) {
                return
            }
            const lp = deskProxy.mapToItem(filesWin, p.x, p.y)
            if (lp.x >= 0 && lp.y >= 0 && lp.x <= filesWin.width && lp.y <= filesWin.height
                && typeof filesWin.dropAt === "function") {
                filesWin.dropAt(lp, paths)
            }
        }

        function openPreview(src, path) {
            if (host.shellBridge && typeof host.shellBridge.openPreview === "function")
                host.shellBridge.openPreview(src, path)
        }

        function togglePreview(src, path) {
            if (host.shellBridge && typeof host.shellBridge.togglePreview === "function")
                host.shellBridge.togglePreview(src, path)
        }

        function previewFollow(src, path) {
            if (host.shellBridge && typeof host.shellBridge.previewFollow === "function")
                host.shellBridge.previewFollow(src, path)
        }

        function openTerminalAt(dir) {
            if (host.shellBridge && typeof host.shellBridge.openTerminalAt === "function")
                host.shellBridge.openTerminalAt(dir)
        }

        function openWindow(loc) {
            host.openLocation(loc)
        }

        FilesWindow {
            id: filesWin
            desk: deskProxy
            area: deskProxy
            start: host.startLocation
            x: 0
            y: 0
            width: deskProxy.width
            height: deskProxy.height
            maximized: true
            tabletHosted: true
            active: host.active
            minimized: !host.hosted
            onActivated: host.activated(host.taskId)
            onOpenWindow: (loc) => deskProxy.openWindow(loc)
            onClosed: {
                if (host.shellBridge && typeof host.shellBridge.detachPreviewSource === "function")
                    host.shellBridge.detachPreviewSource(filesWin)
                host.closeCompleted(host.taskId)
            }
        }
    }
}
