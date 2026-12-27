// Solaris Monolith LegacyWebAdapter (shell_v2/adapters — quarantined desktop/web wrapper):
// Wraps desktop/web/WebWindow without modifying shell/app/qml/desktop/**.
// Holds frozen Item stableArea so liveResizing emits 0 configures during drag and 1 configure on release
// (incrementing naomiWM.waylandConfigureCount), hosts WebState, and mounts unclipped WebMenu/WebBookmarks
// into shellBridge.webOverlayLayer.
import QtQuick
import "../stage"
import "../../desktop/web"

ShellWindowHost {
    id: host

    property var toplevel: null
    property var xdgSurface: null
    property var _menuItem: null
    property var _bookmarksItem: null
    property real _committedW: 0
    property real _committedH: 0

    _ready: true
    _prefersChromeless: false
    _supportsSplit: true
    _supportsPip: true
    windowTitle: "Браузер"

    function commitStableArea() {
        if (host.liveResizing || !host.hosted)
            return
        const nw = Math.round(host.width)
        const nh = Math.round(host.height)
        if (nw <= 0 || nh <= 0)
            return
        if (nw === _committedW && nh === _committedH)
            return
        const hadPrev = _committedW > 0 && _committedH > 0
        _committedW = nw
        _committedH = nh
        stableArea.width = nw
        stableArea.height = nh
        if (hadPrev && typeof naomiWM !== "undefined" && naomiWM)
            naomiWM.incrementConfigureCount()
    }

    onWidthChanged: if (!liveResizing) commitStableArea()
    onHeightChanged: if (!liveResizing) commitStableArea()
    onLiveResizingChanged: if (!liveResizing) commitStableArea()
    onHostedChanged: if (hosted && !liveResizing) commitStableArea()

    function takeFocus() {
        webWin.takeFocus()
    }

    function requestClose(force) {
        if (typeof naomiWeb !== "undefined" && naomiWeb)
            naomiWeb.send({ type: "quit" })
        if (force && pid > 0 && typeof naomiApps !== "undefined" && naomiApps)
            naomiApps.stop(pid)
    }

    function handleBack() {
        if (webState.activeTab && webState.activeTab.canGoBack && typeof naomiWeb !== "undefined" && naomiWeb) {
            naomiWeb.send({ type: "back" })
            return true
        }
        return false
    }

    function closeMenus() {
        if (_menuItem) _menuItem.close()
        if (_bookmarksItem) _bookmarksItem.close()
    }

    function ensureOverlayItems() {
        const layer = (host.shellBridge && host.shellBridge.webOverlayLayer) ? host.shellBridge.webOverlayLayer : host
        if (!_menuItem) {
            _menuItem = webMenuComp.createObject(layer, { bounds: layer })
            _menuItem.picked.connect((action) => {
                if (typeof naomiWeb === "undefined" || !naomiWeb)
                    return
                if (action === "pin") {
                    const t = webState.tabs.find(o => o.id === _menuItem.tabId)
                    naomiWeb.send({ type: "pin", id: _menuItem.tabId, pinned: !(t && t.pinned) })
                } else if (action === "close") {
                    webState.close(_menuItem.tabId)
                } else {
                    naomiWeb.send({ type: action, id: _menuItem.tabId })
                }
            })
            _menuItem.dismissed.connect(() => {
                if (host.active && !webState.focused)
                    host.takeFocus()
            })
        }
        if (!_bookmarksItem) {
            _bookmarksItem = webBookmarksComp.createObject(layer, { st: webState })
            _bookmarksItem.opened.connect((url) => {
                if (typeof naomiWeb !== "undefined" && naomiWeb)
                    naomiWeb.send({ type: "open", url: url, newTab: !!(webState.activeTab && webState.activeTab.pinned) })
                host.activated(host.taskId)
            })
            _bookmarksItem.dismissed.connect(() => {
                if (host.active && !webState.focused)
                    host.takeFocus()
            })
        }
    }

    Component {
        id: webMenuComp
        WebMenu {
            property int tabId: -1
            z: 20
        }
    }

    Component {
        id: webBookmarksComp
        WebBookmarks {
            z: 20
        }
    }

    Component.onCompleted: {
        commitStableArea()
        ensureOverlayItems()
        if (host.shellBridge && typeof host.shellBridge.registerMenuCloser === "function")
            host.shellBridge.registerMenuCloser(host.taskId, () => host.closeMenus())
    }

    Component.onDestruction: {
        if (host.shellBridge && typeof host.shellBridge.unregisterMenuCloser === "function")
            host.shellBridge.unregisterMenuCloser(host.taskId)
        if (_menuItem) { _menuItem.destroy(); _menuItem = null }
        if (_bookmarksItem) { _bookmarksItem.destroy(); _bookmarksItem = null }
    }

    WebState {
        id: webState
        onRaiseRequested: host.activated(host.taskId)
        onBlurRequested: (refocus) => { if (refocus) host.takeFocus() }
        onTabMenu: (id) => {
            host.ensureOverlayItems()
            if (!host._menuItem)
                return
            const t = webState.tabs.find(o => o.id === id)
            if (!t)
                return
            const pt = (host.shellBridge && host.shellBridge.pointer) ? host.shellBridge.pointer : Qt.point(host.width * 0.5, 48)
            host._menuItem.tabId = id
            host._menuItem.show(pt.x, pt.y, [
                { text: t.pinned ? "Открепить" : "Закрепить", tone: "on", action: "pin" },
                { text: "Дублировать", tone: "off", action: "duplicate" },
                { text: "Закрыть вкладку", tone: "bad", action: "close" }
            ])
        }
    }

    Connections {
        target: typeof naomiWeb !== "undefined" ? naomiWeb : null
        function onFullscreenChanged() {
            host._immersive = !!naomiWeb.fullscreen
        }
        function onContextMenu(tab) {
            if (!webState.tabs.some(t => t.id === tab))
                return
            host.ensureOverlayItems()
            if (!host._menuItem)
                return
            const pt = (host.shellBridge && host.shellBridge.pointer) ? host.shellBridge.pointer : Qt.point(host.width * 0.5, host.height * 0.5)
            host._menuItem.tabId = tab
            host._menuItem.show(pt.x, pt.y, [
                { text: "Назад", tone: "off", action: "back" },
                { text: "Вперёд", tone: "off", action: "forward" },
                { text: "Обновить", tone: "off", action: "reload" },
                { text: "Тёмная / светлая страница", tone: "off", action: "toggle-dark" }
            ])
        }
        function onFieldRequested(text) {
            host.activated(host.taskId)
            webState.focusField(text === undefined ? null : text)
        }
        function onTabsChanged() {
            if (host._menuItem && host._menuItem.open && !webState.tabs.some(t => t.id === host._menuItem.tabId))
                host._menuItem.close()
        }
        function onOpenRequested(url) {
            if (host.shellBridge && typeof host.shellBridge.openLink === "function")
                host.shellBridge.openLink(url)
        }
        function onConnectedChanged() {
            if (naomiWeb.connected && host.shellBridge && host.shellBridge.pendingWebUrl) {
                const url = host.shellBridge.pendingWebUrl
                host.shellBridge.pendingWebUrl = ""
                naomiWeb.send({ type: "open", url: url, newTab: true })
            }
        }
    }

    // Frozen area container prevents liveResizing configure storms
    Item {
        id: stableArea
        x: 0
        y: 0
        width: 1280
        height: 800

        WebWindow {
            id: webWin
            st: webState
            area: stableArea
            toplevel: host.toplevel
            xdgSurface: host.xdgSurface
            box: Qt.rect(0, 0, stableArea.width, stableArea.height)
            maximized: true
            panelMode: false
            tabletHosted: true
            active: host.active
            minimized: !host.hosted
            bookmarksOpen: host._bookmarksItem !== null && host._bookmarksItem.open
            onActivated: host.activated(host.taskId)
            onClosed: host.closeCompleted(host.taskId)
            onStarClicked: (x, y) => {
                host.ensureOverlayItems()
                if (!host._bookmarksItem)
                    return
                if (host._bookmarksItem.open) {
                    host._bookmarksItem.close()
                } else {
                    const layer = (host.shellBridge && host.shellBridge.webOverlayLayer)
                                  ? host.shellBridge.webOverlayLayer : host
                    const pt = stableArea.parent ? stableArea.parent.mapToItem(layer, x, y) : Qt.point(x, y)
                    host._bookmarksItem.show(pt.x, pt.y)
                }
            }
            onDownloadActivated: (d) => {
                if (d && d.state === "completed" && d.path && host.shellBridge && typeof host.shellBridge.openFiles === "function")
                    host.shellBridge.openFiles(d.path.substring(0, d.path.lastIndexOf("/")))
                if (typeof naomiWeb !== "undefined" && naomiWeb && d)
                    naomiWeb.send({ type: "dismiss-download", id: d.id })
            }
        }
    }
}
