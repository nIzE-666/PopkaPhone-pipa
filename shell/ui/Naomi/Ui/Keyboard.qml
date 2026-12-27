// Клавиатура НаомиФона: русская ЙЦУКЕН, английская QWERTY, две страницы цифр и знаков,
// офлайн голосовой ввод RU+EN (Parakeet TDT 0.6B v3 через naomi-voice-stt) и сменные тактильные темы
// (Amber / Neon / Stealth, сохраняются в ~/.config/naomi/keyboard.ini).
// Печатает в поле в фокусе через naomiKeyboard (модуль ввода «naomi», shell/input/keyboard_context).
import QtQuick
import QtCore
import Naomi.Ui

Item {
    id: root
    property bool tablet: false
    property Item dragReferenceItem: null
    property alias langs: conf.langs    // ru-en | ru | en
    property alias style: conf.style    // priliv | amber | cyber | oled
    property string styleOverride: ""   // non-persistent theme override (e.g. "solaris-light")
    property alias floatingMode: conf.floatingMode
    readonly property bool bothLangs: langs !== "ru" && langs !== "en"
    property string lang: "ru"          // ru | en
    property string userLang: "ru"      // язык, выбранный переключателем в обычном поле
    property bool latinForced: false    // поле ImhLatinOnly временно переключило на en
    Settings {
        id: conf
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/naomi/keyboard.ini"
        category: "keyboard"
        property string langs: "ru-en"
        property string style: (typeof naomiTablet !== "undefined" && naomiTablet) ? "priliv" : "amber"
        property bool floatingMode: false
    }
    onLangsChanged: if (!bothLangs) {
        userLang = lang = langs   // один язык — сразу он
        latinForced = false
        syncToContext(lang)
    }
    property bool symbols: false        // цифры и знаки
    property bool more: false           // вторая страница знаков (#+=)
    property int shift: 0               // 0 — строчные, 1 — одна заглавная, 2 — капс
    signal hideRequested()
    signal barDragDelta(real dx, real dy)
    signal barDragReleased(real vy)

    // тактильные темы клавиатуры (переключаются прямо с верхней полосы)
    readonly property var styleOrder: ["priliv", "amber", "cyber", "oled"]
    readonly property var palettes: ({
        priliv: {
            name: "Прилив",
            dot: "#B7A7FF",
            deckTop: "#182642",
            deckBot: "#0C1426",
            deckLine: "#536784",
            keyTop: "#243554",
            keyBot: "#182642",
            keyLip: "#0A1120",
            keyBevel: "#44536784",
            fnTop: "#1E2E4E",
            fnBot: "#131F3D",
            fnLip: "#09101E",
            downBg: "#31587A",
            downBorder: "#9CDBFF",
            enterBg: "#B7A7FF",
            enterDown: "#C9BCFF",
            enterFg: "#181334",
            accent: "#B7A7FF",
            accentSoft: "#28B7A7FF",
            accentBorder: "#78B7A7FF",
            pillBg: "#243554",
            pillDown: "#31587A",
            pillBorder: "#536784",
            voiceActive: "#FF9CAB",
            voiceDown: "#FFB4C0",
            voiceFg: "#181334",
            voiceSoft: "#2EFF9CAB",
            voiceBorder: "#99FF9CAB",
            voiceProc: "#7DE0B7",
            voiceProcSoft: "#287DE0B7",
            fg: "#F3F6FF",
            fgSub: "#AFBDD8",
            hint: "#9CDBFF"
        },
        amber: {
            name: "Amber",
            dot: "#d8b25a",
            deckTop: "#131417",
            deckBot: "#090a0c",
            deckLine: "#58d8b25a",
            keyTop: "#26282e",
            keyBot: "#1c1e23",
            keyLip: "#0a0b0d",
            keyBevel: "#16ffffff",
            fnTop: "#17191e",
            fnBot: "#111317",
            fnLip: "#07080a",
            downBg: "#3a301e",
            downBorder: "#d8b25a",
            enterBg: "#d8b25a",
            enterDown: "#eccb78",
            enterFg: "#12100a",
            accent: "#d8b25a",
            accentSoft: "#22d8b25a",
            accentBorder: "#58d8b25a",
            pillBg: "#1a1c21",
            pillDown: "#2a2d35",
            pillBorder: "#18ffffff",
            voiceActive: "#e06452",
            voiceDown: "#c95341",
            voiceFg: "#ffffff",
            voiceSoft: "#2ae06452",
            voiceBorder: "#88e06452",
            voiceProc: "#63b6b0",
            voiceProcSoft: "#2663b6b0",
            fg: "#f0ede6",
            fgSub: "#9b968c",
            hint: "#79756c"
        },
        cyber: {
            name: "Neon",
            dot: "#22d3ee",
            deckTop: "#0b1121",
            deckBot: "#050812",
            deckLine: "#6622d3ee",
            keyTop: "#17223b",
            keyBot: "#10182b",
            keyLip: "#040710",
            keyBevel: "#2422d3ee",
            fnTop: "#0e1526",
            fnBot: "#0a0f1c",
            fnLip: "#03050c",
            downBg: "#154962",
            downBorder: "#22d3ee",
            enterBg: "#06b6d4",
            enterDown: "#22d3ee",
            enterFg: "#031219",
            accent: "#22d3ee",
            accentSoft: "#2022d3ee",
            accentBorder: "#5822d3ee",
            pillBg: "#111a2e",
            pillDown: "#1a2946",
            pillBorder: "#2622d3ee",
            voiceActive: "#f43f5e",
            voiceDown: "#e11d48",
            voiceFg: "#ffffff",
            voiceSoft: "#2cf43f5e",
            voiceBorder: "#88f43f5e",
            voiceProc: "#a78bfa",
            voiceProcSoft: "#28a78bfa",
            fg: "#e8f4fa",
            fgSub: "#82a8c2",
            hint: "#38bdf8"
        },
        oled: {
            name: "Stealth",
            dot: "#e4e4e7",
            deckTop: "#08080a",
            deckBot: "#000000",
            deckLine: "#28ffffff",
            keyTop: "#1a1a1f",
            keyBot: "#121216",
            keyLip: "#000000",
            keyBevel: "#16ffffff",
            fnTop: "#0f0f12",
            fnBot: "#0a0a0c",
            fnLip: "#000000",
            downBg: "#2e2e36",
            downBorder: "#a1a1aa",
            enterBg: "#e4e4e7",
            enterDown: "#ffffff",
            enterFg: "#09090b",
            accent: "#e4e4e7",
            accentSoft: "#1affffff",
            accentBorder: "#3affffff",
            pillBg: "#141418",
            pillDown: "#24242b",
            pillBorder: "#1cffffff",
            voiceActive: "#ef4444",
            voiceDown: "#dc2626",
            voiceFg: "#ffffff",
            voiceSoft: "#28ef4444",
            voiceBorder: "#88ef4444",
            voiceProc: "#94a3b8",
            voiceProcSoft: "#2694a3b8",
            fg: "#f4f4f5",
            fgSub: "#8e8e98",
            hint: "#6a6a75"
        },
        "solaris-light": {
            name: "Solaris Day",
            dot: "#E54826",
            deckTop: "#EFEAE2",
            deckBot: "#E5DFD5",
            deckLine: "#D2CBC0",
            keyTop: "#FCFBF8",
            keyBot: "#F5F1EA",
            keyLip: "#D8D2C8",
            keyBevel: "#FFFFFFFF",
            fnTop: "#E8E2D8",
            fnBot: "#DED7CC",
            fnLip: "#C8C0B4",
            downBg: "#F7D9D0",
            downBorder: "#E54826",
            enterBg: "#E54826",
            enterDown: "#CC3B1C",
            enterFg: "#FFFFFF",
            accent: "#E54826",
            accentSoft: "#22E54826",
            accentBorder: "#78E54826",
            pillBg: "#FCFBF8",
            pillDown: "#E8E2D8",
            pillBorder: "#D2CBC0",
            voiceActive: "#D93025",
            voiceDown: "#B8251C",
            voiceFg: "#FFFFFF",
            voiceSoft: "#22D93025",
            voiceBorder: "#88D93025",
            voiceProc: "#1E8E3E",
            voiceProcSoft: "#221E8E3E",
            fg: "#15181E",
            fgSub: "#4E5663",
            hint: "#7A828F"
        }
    })
    readonly property var pal: palettes[styleOverride !== "" ? styleOverride : style] ?? (tablet ? palettes.priliv : palettes.amber)
    function cycleStyle() {
        const idx = styleOrder.indexOf(style)
        style = styleOrder[(idx + 1) % styleOrder.length]
        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
            naomiHaptics.tap(10)
    }

    // состояние голосового ввода от naomiKeyboard
    readonly property string voiceState: naomiKeyboard ? naomiKeyboard.voiceState : "idle"
    readonly property real voiceLevel: naomiKeyboard ? naomiKeyboard.voiceLevel : 0
    readonly property string voiceStatus: naomiKeyboard ? naomiKeyboard.voiceStatus : ""
    readonly property bool canUndoVoice: naomiKeyboard ? naomiKeyboard.canUndoVoice : false
    readonly property bool voiceBusy: voiceState === "listening" || voiceState === "processing" || voiceState === "error"

    // выезд и уход (просьба пользователя: чуть медленнее, чем 240 / 200 мс) — по ним же едет и окно программы
    readonly property int openMs: 320
    readonly property int closeMs: 280

    readonly property real s: tablet ? Math.min(width / 1125, floatingMode ? 0.34 : 0.42) : width / 1125
    readonly property real edge: tablet ? (floatingMode ? 8 : 12) : 0
    readonly property color pressedColor: pal.downBg
    readonly property real keyGap: tablet ? (floatingMode ? 4 : 7) : 14 * s
    readonly property real unit: (width - 2 * edge + keyGap) / 11   // шаг клавиши: русский ряд — 11 букв
    readonly property real keyH: tablet ? Math.max(floatingMode ? 40 : 46, 130 * s) : 130 * s
    readonly property real keyRadius: tablet ? (floatingMode ? 8 : 10) : 15 * s
    readonly property real gap: tablet ? (floatingMode ? 5 : 8) : 33 * s
    readonly property real barH: tablet ? (floatingMode ? 44 : 54) : 42
    readonly property real topPad: barH + (tablet ? 8 : 14 * s)
    readonly property real keysBottom: topPad + 4 * keyH + 3 * gap
    readonly property real touchLift: tablet ? 0 : 31 * s
    readonly property real bottomPad: tablet ? 12 : 239 * s
    readonly property real iconsY: keysBottom + (tablet ? 26 : 119 * s)
    implicitHeight: keysBottom + bottomPad

    readonly property var letters: ({
        ru: ["йцукенгшщзх", "фывапролджэ", "ячсмитьбю"],
        en: ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
    })
    readonly property var signs: [
        ["1234567890", "-/:;()₽&@\""],     // «₽» у английской — «$» (label)
        ["[]{}#%^*+=", "_\\|~<>€£¥•"]
    ]
    readonly property var alts: ({ "е": "ё", "ь": "ъ" })

    // Раскладки всех страниц (русская, английская, две страницы знаков) создаются заранее.
    readonly property string page: symbols ? (more ? "sym1" : "sym0") : lang
    function layoutOf(page) {
        const chars = (str, w) => str.split("").map(c => ({ kind: "char", text: c, w: w }))
        const rows = []
        if (page === "sym0" || page === "sym1") {
            const src = signs[page === "sym1" ? 1 : 0]
            rows.push(chars(src[0], 1.1), chars(src[1], 1.1))
            rows.push([{ kind: "more", w: 1.4 }, { kind: "gap", w: 0.25 }].concat(chars(".,?!'", 1.54),
                      [{ kind: "gap", w: 0.25 }, { kind: "bksp", w: 1.4 }]))
        } else if (page === "ru") {
            const src = letters.ru
            rows.push(chars(src[0], 1), chars(src[1], 1))
            rows.push([{ kind: "shift", w: 1 }].concat(chars(src[2], 1), [{ kind: "bksp", w: 1 }]))
        } else {
            const src = letters.en
            rows.push(chars(src[0], 1.1), chars(src[1], 1.1))
            rows.push([{ kind: "shift", w: 1.45 }, { kind: "gap", w: 0.2 }].concat(chars(src[2], 1.1),
                      [{ kind: "gap", w: 0.2 }, { kind: "bksp", w: 1.45 }]))
        }
        if (tablet) {
            rows.push([
                { kind: "mode", w: 1.75 },
                { kind: "char", text: ",", w: 1.0 },
                { kind: "space", w: 5.5 },
                { kind: "char", text: ".", w: 1.0 },
                { kind: "enter", w: 1.75 }
            ])
        } else {
            rows.push([{ kind: "mode", w: 2.75 }, { kind: "space", w: 5.5 }, { kind: "enter", w: 2.75 }])
        }
        const out = []
        rows.forEach((row, i) => {
            let x = (width - row.reduce((sum, k) => sum + k.w, 0) * unit) / 2
            row.forEach((k, j) => {
                out.push(Object.assign({ page: page, row: i, col: j, x: x, y: topPad + i * (keyH + gap),
                                         kw: k.w * unit }, k))
                x += k.w * unit
            })
        })
        return out
    }
    readonly property var pages: ["ru", "en", "sym0", "sym1"]
    readonly property var layouts: ({ ru: layoutOf("ru"), en: layoutOf("en"), sym0: layoutOf("sym0"),
                                      sym1: layoutOf("sym1") })
    readonly property var keys: layouts[page]   // клавиши страницы на экране

    function label(k) {
        if (k.kind !== "char")
            return ""
        if (k.text === "₽" && lang !== "ru")
            return "$"
        return shift > 0 && (k.page === "ru" || k.page === "en") ? k.text.toUpperCase() : k.text
    }
    function altFor(k) {
        if (k.kind !== "char" || k.page === "sym0" || k.page === "sym1" || k.row >= 3)
            return ""
        const a = alts[k.text] ?? (k.row === 0 && k.col < 10 ? "1234567890"[k.col] : "")
        return shift > 0 ? a.toUpperCase() : a
    }

    // какая клавиша под точкой: промежутки делятся между соседями, края ряда — крайним клавишам
    function keyAt(x, y) {
        if (y < topPad - gap / 2 || y > keysBottom + gap / 2)
            return -1
        const row = Math.max(0, Math.min(3, Math.floor((y - topPad + gap / 2) / (keyH + gap))))
        let best = -1
        for (let i = 0; i < keys.length; ++i) {
            const k = keys[i]
            if (k.row !== row)
                continue
            if (best < 0 || x >= k.x)
                best = i
        }
        if (best >= 0 && keys[best].kind === "gap")   // пустое место между клавишами — ближайшей
            best = x < keys[best].x + keys[best].kw / 2 ? best - 1 : best + 1
        return best
    }

    // ввод
    function type(text) {
        naomiKeyboard.commit(text)
        if (shift === 1)
            shift = 0
        autoShift()
    }
    function noAutoCaps() {
        return (naomiKeyboard.hints() & (Qt.ImhNoAutoUppercase | Qt.ImhHiddenText | Qt.ImhSensitiveData
                                         | Qt.ImhUrlCharactersOnly | Qt.ImhEmailCharactersOnly)) !== 0
    }
    function autoShift() {
        if (shift === 2 || symbols)
            return
        shift = !noAutoCaps() && /(^|[.!?…]\s+|\n\s*)$/.test(naomiKeyboard.textBeforeCursor()) ? 1 : 0
        shiftAuto = shift === 1
    }
    // пробел: в знаках — обратно к буквам; два пробела подряд после слова — «. » (как в iOS)
    property real spaceAt: 0
    function space() {
        const now = Date.now()
        if (!symbols && !noAutoCaps() && now - spaceAt < 600
                && /[^\s.,!?…:;]\s$/.test(naomiKeyboard.textBeforeCursor())) {
            naomiKeyboard.key(Qt.Key_Backspace)
            spaceAt = 0
            type(". ")
            return
        }
        spaceAt = now
        if (symbols) {
            symbols = false
            more = false
        }
        if (finishWord(" ")) {
            if (shift === 1)
                shift = 0
            autoShift()
        } else {
            type(" ")
        }
    }
    property real shiftTapAt: 0
    function activate(k, x, y) {
        if (k.kind !== "space")
            spaceAt = 0
        undo = null
        switch (k.kind) {
        case "char": typeChar(label(k), x, y, symbols); break
        case "space": space(); break
        case "enter":
            finishWord("")
            naomiKeyboard.key(Qt.Key_Return)
            if (shift !== 2 && !symbols && !noAutoCaps())
                shift = 1
            break
        case "mode": symbols = !symbols; more = false; shift = 0; if (!symbols) autoShift(); break
        case "more": more = !more; break
        case "shift": {
            const now = Date.now()
            shiftAuto = false
            shift = shift === 2 ? 0 : (shift === 1 && now - shiftTapAt < 350) ? 2 : (shift === 1 ? 0 : 1)
            shiftTapAt = now
            break
        }
        }
    }
    function syncFromContext() {
        if (!tablet || !bothLangs || !naomiKeyboard)
            return
        const ctxLang = naomiKeyboard.layout.toLowerCase()
        if ((ctxLang !== "ru" && ctxLang !== "en") || ctxLang === lang)
            return
        resetWord()
        lang = ctxLang
        latinForced = false
        if (!(naomiKeyboard.hints() & Qt.ImhLatinOnly))
            userLang = ctxLang
    }
    function syncToContext(code) {
        if (tablet && naomiKeyboard && (code === "ru" || code === "en"))
            naomiKeyboard.setLayout(code.toUpperCase())
    }
    function switchLang() {
        if (!bothLangs)
            return
        resetWord()
        lang = lang === "ru" ? "en" : "ru"
        latinForced = false
        if (!(naomiKeyboard.hints() & Qt.ImhLatinOnly))
            userLang = lang
        syncToContext(lang)
    }

    // ---------- исправление опечаток ----------
    property var word: []          // касания текущего слова: {x, y, ch, exact}
    property string typed: ""      // как набрано
    property var result: null      // разбор naomiSpell.decode после последней буквы: что подставит пробел
    property var undo: null        // {original, replaced}: только что исправили — «стереть» вернёт набранное
    property bool shiftAuto: false // заглавную поставила сама клавиатура (начало предложения)
    property bool capAuto: false   // первая буква слова — такой заглавной
    function canPredict() {
        return visible && (naomiKeyboard.hints() & (Qt.ImhHiddenText | Qt.ImhSensitiveData
            | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly | Qt.ImhEmailCharactersOnly | Qt.ImhDigitsOnly
            | Qt.ImhDialableCharactersOnly)) === 0
    }
    // центры букв и разброс касаний — движку (только ряды букв 0..2, без запятой и точки)
    function spellKeys() {
        if (!symbols)
            naomiSpell.setKeys(keys.filter(k => k.kind === "char" && k.row < 3).map(k => ({ ch: k.text, x: k.x + k.kw / 2,
                                                                                            y: k.y + keyH / 2 })),
                               0.45 * unit, 0.38 * (keyH + gap))
    }
    onKeysChanged: spellKeys()
    Component.onCompleted: {
        spellKeys()
        if (!bothLangs) {
            userLang = lang = langs   // один язык — сразу он
            syncToContext(lang)
        } else {
            syncFromContext()
        }
    }

    function resetWord() {
        word = []
        typed = ""
        result = null
    }
    function wordIntact() {   // курсор там, где кончается набранное слово (не уводили, программа не меняла)
        return typed.length > 0 && naomiKeyboard.textBeforeCursor().endsWith(typed)
    }
    // буква или знак: буквы (и дефис, апостроф внутри слова) копят слово, знак препинания его заканчивает
    function typeChar(t, x, y, exact) {
        if (/[a-zа-яё]/i.test(t) || (typed.length && /^[-']$/.test(t))) {
            if (!typed.length)
                capAuto = shift === 1 && shiftAuto
            type(t)
            if (!canPredict())
                return
            word = word.concat([{ x: x, y: y, ch: t, exact: exact }])
            typed += t
            result = naomiSpell.decode(lang, word)
        } else if (/^[.,!?:;…]$/.test(t) && finishWord(t)) {
            if (shift === 1)
                shift = 0
            autoShift()
        } else {
            resetWord()
            type(t)
        }
    }
    // конец слова: исправить, если уверены (tail — пробел или знак — дописать тем же событием)
    function finishWord(tail) {
        if (!typed.length || !canPredict()) {
            resetWord()
            return false
        }
        const r = result, intact = wordIntact()
        const name = typed[0] !== typed[0].toLowerCase() && !capAuto
        let done = false
        if (intact && r && r.correct && !name && r.best !== typed) {
            naomiKeyboard.replaceBefore(typed.length, r.best + tail)
            undo = { original: typed, replaced: r.best + tail }
            done = true
        } else if (intact && r && !r.known) {
            naomiSpell.learn(lang, typed, 1)
        }
        resetWord()
        return done
    }
    function backspace() {
        if (undo && naomiKeyboard.textBeforeCursor().endsWith(undo.replaced)) {   // вернуть набранное
            naomiKeyboard.replaceBefore(undo.replaced.length, undo.original)
            naomiSpell.learn(lang, undo.original, 2)
            undo = null
            return false
        }
        undo = null
        naomiKeyboard.key(Qt.Key_Backspace)
        if (typed.length) {
            typed = typed.slice(0, -1)
            word = word.slice(0, -1)
            result = typed.length ? naomiSpell.decode(lang, word) : null
        }
        return true
    }

    // пальцы: pointId → { key, used, x, y, x0 }; used — клавиша уже сработала (долгое нажатие, «стереть», тачпад)
    property var held: ({})
    property int padId: -1                 // палец, что ведёт тачпад; −1 — тачпада нет
    readonly property bool padActive: padId >= 0
    function startPad(id) {
        const h = held[id]
        if (!h || padActive || !naomiKeyboard.trackStart())
            return
        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
            naomiHaptics.tap(30)   // пробел стал тачпадом — отклик подлиннее
        padId = id
        h.used = true
        hold.stop()
        previewKey = -1
        resetWord()
        undo = null
        spaceAt = 0
        updateDown()
    }
    Timer {
        id: padHold
        interval: 450
        property int pointId: -1
        onTriggered: {
            const h = root.held[pointId]
            if (h && !h.used && h.key >= 0 && h.key < root.keys.length && root.keys[h.key].kind === "space")
                root.startPad(pointId)
        }
    }
    property var downKeys: []
    property int previewKey: -1
    function updateDown() {
        downKeys = Object.keys(held).map(id => held[id].key)
    }
    function press(id, x, y) {
        const i = keyAt(x, y)
        if (i < 0)
            return
        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
            naomiHaptics.tap(12)
        const kind = keys[i].kind
        if (kind === "mode" || kind === "more") {   // страница — сразу по касанию (как в iOS), не по отпусканию
            activate(keys[i], x, y)
            const mappedKey = keys.findIndex(k => k.kind === kind)
            if (mappedKey >= 0)
                held[id] = { key: mappedKey, used: true, x: x, y: y }
            updateDown()
            return
        }
        held[id] = { key: i, used: false, x: x, y: y, x0: x }
        startHold(id, i)
        if (kind === "space") {
            padHold.pointId = id
            padHold.restart()
        }
        updateDown()
    }
    function move(id, x, y) {
        const h = held[id]
        if (padActive) {   // тачпад: палец водит курсор, остальные пальцы молчат
            if (id === padId && h) {
                naomiKeyboard.trackMove(x - h.x, y - h.y)
                h.x = x
                h.y = y
            }
            return
        }
        if (!h || h.used)
            return
        if (h.key >= 0 && h.key < keys.length && keys[h.key].kind === "space" && Math.abs(x - h.x0) > 14) {   // повёл по пробелу вбок — тачпад сразу
            startPad(id)
            if (padActive) {
                naomiKeyboard.trackMove(x - h.x, y - h.y)
                h.x = x
                h.y = y
                return
            }
        }
        h.x = x
        h.y = y
        const i = keyAt(x, y)
        if (i >= 0 && i !== h.key) {
            h.key = i
            startHold(id, i)
            updateDown()
        }
    }
    function release(id, commit) {
        const h = held[id]
        if (!h)
            return
        delete held[id]
        if (hold.pointId === id)
            hold.stop()
        if (padHold.pointId === id)
            padHold.stop()
        if (id === padId) {
            padId = -1
            naomiKeyboard.trackEnd()
        }
        if (commit && !h.used && h.key >= 0 && h.key < keys.length)
            activate(keys[h.key], h.x, h.y)
        updateDown()
    }
    function startHold(id, i) {
        if (i < 0 || i >= keys.length)
            return
        const k = keys[i]
        hold.stop()
        hold.pointId = id
        previewKey = k.kind === "char" ? i : -1
        if (k.kind === "bksp") {
            held[id].used = true
            spaceAt = 0
            if (backspace()) {   // вернула исправленное — не повторять
                hold.interval = 420
                hold.start()
            }
            reshift.restart()
        } else if (altFor(k) !== "") {
            hold.interval = 420
            hold.start()
        }
    }
    onDownKeysChanged: if (downKeys.length === 0) previewKey = -1
    onVisibleChanged: {
        if (padActive) {
            padId = -1
            naomiKeyboard.trackEnd()
        }
        held = {}
        downKeys = []
        resetWord()
        undo = null
        if (visible) {
            symbols = false
            more = false
            if (tablet && bothLangs && naomiKeyboard) {
                const ctxLang = naomiKeyboard.layout.toLowerCase()
                if (ctxLang === "ru" || ctxLang === "en")
                    userLang = ctxLang
            }
            const latinOnly = (naomiKeyboard.hints() & Qt.ImhLatinOnly) !== 0
            latinForced = latinOnly && userLang !== "en"
            lang = latinOnly ? "en" : userLang
            syncToContext(lang)
            if (shift !== 2)
                autoShift()
        } else if (latinForced) {
            latinForced = false
            syncToContext(userLang)
        }
    }
    Connections {
        target: naomiKeyboard
        function onLayoutChanged() { root.syncFromContext() }
        function onFocusObjectChanged() {
            if (!root.visible)
                return
            root.resetWord()
            root.undo = null
            if (root.tablet && root.bothLangs) {
                const latinOnly = (naomiKeyboard.hints() & Qt.ImhLatinOnly) !== 0
                if (latinOnly && root.lang !== "en") {
                    root.latinForced = true
                    root.lang = "en"
                    root.syncToContext("en")
                } else if (!latinOnly && root.latinForced) {
                    root.latinForced = false
                    root.lang = root.userLang
                    root.syncToContext(root.userLang)
                }
            }
            if (root.shift !== 2)
                root.autoShift()
        }
    }

    Timer {
        id: hold
        property int pointId: -1
        repeat: true
        onTriggered: {
            const h = root.held[pointId]
            if (!h || h.key < 0 || h.key >= root.keys.length) {
                stop()
                return
            }
            const k = root.keys[h.key]
            if (k.kind === "bksp") {
                root.backspace()
                interval = 60
                reshift.restart()
            } else {
                root.spaceAt = 0
                root.undo = null
                root.typeChar(root.altFor(k), h.x, h.y, true)
                h.used = true
                root.previewKey = -1
                stop()
            }
        }
    }
    Timer { id: reshift; interval: 120; onTriggered: root.autoShift() }

    // плавное дыхание для индикатора записи голоса
    property real voicePulse: 0.35
    SequentialAnimation on voicePulse {
        running: root.visible && (root.voiceState === "listening" || root.voiceState === "processing")
        loops: Animation.Infinite
        NumberAnimation { to: 1.0; duration: 550; easing.type: Easing.InOutSine }
        NumberAnimation { to: 0.25; duration: 550; easing.type: Easing.InOutSine }
    }

    // ---------- корпус клавиатуры ----------
    Rectangle {
        anchors.fill: parent
        radius: root.tablet ? 18 : 0
        border.width: root.tablet ? 1 : 0
        border.color: root.pal.deckLine
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.pal.deckTop }
            GradientStop { position: 1.0; color: root.pal.deckBot }
        }
        // ровные нижние углы у края экрана (в плавающем компактном режиме все 4 угла скруглены)
        Rectangle {
            visible: root.tablet && !root.floatingMode
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 18
            color: root.pal.deckBot
        }
        // светящаяся акцентная нить по верхнему краю
        Rectangle {
            x: root.tablet ? 24 : 0
            y: 0
            width: root.tablet ? parent.width - 48 : parent.width
            height: 1.5
            color: root.voiceState === "listening" ? root.pal.voiceActive
                 : root.voiceState === "processing" ? root.pal.voiceProc
                 : root.pal.deckLine
            Behavior on color { ColorAnimation { duration: 180 } }
        }
    }

    // ---------- верхняя панель инструментов + живой голосовой диктофон ----------
    Item {
        id: topBar
        x: root.edge + 2
        y: 6
        width: parent.width - 2 * (root.edge + 2)
        height: root.barH - 6

        // Обычный режим панели инструментов
        Item {
            anchors.fill: parent
            visible: !root.voiceBusy

            // Тонкая ручка перетаскивания сверху в плавающем режиме
            Rectangle {
                visible: root.floatingMode
                anchors.top: parent.top
                anchors.topMargin: -4
                anchors.horizontalCenter: parent.horizontalCenter
                width: 44
                height: 3.5
                radius: 2
                color: root.pal.pillBorder
            }

            // Свайп вниз по полосе скрывает клавиатуру; в плавающем режиме тянет её по экрану
            // Координаты считаем относительно dragReferenceItem (родителя KeyboardPanel),
            // чтобы при повороте сцены на 90°/270° оси X/Y никогда не инвертировались.
            DragHandler {
                id: topBarDrag
                enabled: root.tablet
                target: null
                dragThreshold: 10
                property real startX: 0
                property real startY: 0
                property real lastY: 0
                property real lastMs: 0
                property real vy: 0
                onActiveChanged: {
                    if (active) {
                        const p = topBar.mapToItem(root.dragReferenceItem, centroid.position.x, centroid.position.y)
                        startX = p.x; startY = p.y; lastY = p.y; lastMs = Date.now(); vy = 0
                    } else {
                        root.barDragReleased(vy)
                    }
                }
                onCentroidChanged: {
                    if (!active) return
                    const p = topBar.mapToItem(root.dragReferenceItem, centroid.position.x, centroid.position.y)
                    const now = Date.now()
                    const dt = Math.max(0.008, (now - lastMs) / 1000.0)
                    vy = (p.y - lastY) / dt
                    lastY = p.y; lastMs = now
                    root.barDragDelta(p.x - startX, p.y - startY)
                    if (root.floatingMode) {
                        startX = p.x
                        startY = p.y
                    }
                }
            }

            // Слева: переключение языка и сдвиг курсора
            Row {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: root.floatingMode ? 4 : 6

                Rectangle {
                    visible: root.bothLangs
                    height: 32
                    width: langRow.implicitWidth + (root.floatingMode ? 12 : 18)
                    radius: 9
                    color: langTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Row {
                        id: langRow
                        anchors.centerIn: parent
                        spacing: 4
                        Text {
                            visible: !root.floatingMode
                            text: "language"
                            font.family: "Material Symbols Rounded"
                            font.pixelSize: 16
                            font.variableAxes: ({ "wght": 350 })
                            color: root.pal.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: root.lang.toUpperCase()
                            font.family: Theme.sans
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: root.pal.fg
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: langTap
                        margin: 4
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            root.switchLang()
                        }
                    }
                }

                Rectangle {
                    visible: root.tablet
                    height: root.floatingMode ? 32 : 38
                    width: root.floatingMode ? 32 : 40
                    radius: 10
                    color: leftTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: "chevron_left"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 20
                        color: root.pal.fgSub
                    }
                    TapHandler {
                        id: leftTap
                        margin: 5
                        onTapped: if (naomiKeyboard) naomiKeyboard.key(Qt.Key_Left)
                    }
                }

                Rectangle {
                    visible: root.tablet
                    height: root.floatingMode ? 32 : 38
                    width: root.floatingMode ? 32 : 40
                    radius: 10
                    color: rightTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: "chevron_right"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 20
                        color: root.pal.fgSub
                    }
                    TapHandler {
                        id: rightTap
                        margin: 5
                        onTapped: if (naomiKeyboard) naomiKeyboard.key(Qt.Key_Right)
                    }
                }
            }

            // По центру: переключатель стиля + кнопка компактной плавающей клавиатуры
            Row {
                anchors.centerIn: parent
                spacing: root.floatingMode ? 4 : 6

                Rectangle {
                    height: root.tablet ? (root.floatingMode ? 32 : 38) : 32
                    width: themeRow.implicitWidth + (root.floatingMode ? 14 : 22)
                    radius: height / 2
                    color: themeTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Row {
                        id: themeRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: root.pal.dot
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            visible: !root.floatingMode
                            text: root.pal.name
                            font.family: Theme.sans
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: root.pal.fgSub
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: themeTap
                        margin: 5
                        onTapped: root.cycleStyle()
                    }
                }

                Rectangle {
                    visible: root.tablet
                    height: root.floatingMode ? 32 : 38
                    width: root.floatingMode ? 34 : 40
                    radius: 10
                    color: floatKbTap.pressed ? root.pal.pillDown
                         : root.floatingMode ? root.pal.accentSoft : root.pal.pillBg
                    border.width: 1
                    border.color: root.floatingMode ? root.pal.accentBorder : root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: root.floatingMode ? "dock_to_bottom" : "picture_in_picture_alt"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 18
                        color: root.floatingMode ? root.pal.accent : root.pal.fgSub
                    }
                    TapHandler {
                        id: floatKbTap
                        margin: 5
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            root.floatingMode = !root.floatingMode
                        }
                    }
                }
            }

            // Справа: Отмена голоса, Вставить, Микрофон (офлайн RU+EN), Скрыть
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: root.floatingMode ? 4 : 6

                Rectangle {
                    visible: root.canUndoVoice
                    height: root.tablet ? (root.floatingMode ? 32 : 38) : 32
                    width: root.floatingMode ? 32 : (undoRow.implicitWidth + 18)
                    radius: 10
                    color: undoTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.accentBorder
                    Row {
                        id: undoRow
                        anchors.centerIn: parent
                        spacing: 4
                        Text {
                            text: "undo"
                            font.family: "Material Symbols Rounded"
                            font.pixelSize: 16
                            color: root.pal.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            visible: root.tablet && !root.floatingMode
                            text: "Отмена"
                            font.family: Theme.sans
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: root.pal.fg
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: undoTap
                        margin: 5
                        onTapped: if (naomiKeyboard) naomiKeyboard.undoVoice()
                    }
                }

                Rectangle {
                    visible: root.tablet
                    height: root.floatingMode ? 32 : 38
                    width: root.floatingMode ? 34 : 42
                    radius: 10
                    color: pasteTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: "content_paste"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 18
                        font.variableAxes: ({ "wght": 350 })
                        color: root.pal.fgSub
                    }
                    TapHandler {
                        id: pasteTap
                        margin: 5
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            if (naomiKeyboard)
                                naomiKeyboard.pasteClipboard()
                        }
                    }
                }

                // Кнопка офлайн голосового ввода RU+EN
                Rectangle {
                    height: root.tablet ? (root.floatingMode ? 32 : 38) : 32
                    width: root.floatingMode ? 34 : (micRow.implicitWidth + (root.tablet ? 22 : 14))
                    radius: 10
                    color: micTap.pressed ? root.pal.downBg : root.pal.accentSoft
                    border.width: 1
                    border.color: root.pal.accentBorder
                    Row {
                        id: micRow
                        anchors.centerIn: parent
                        spacing: 5
                        Text {
                            text: "mic"
                            font.family: "Material Symbols Rounded"
                            font.pixelSize: 18
                            font.variableAxes: ({ "FILL": 1, "wght": 400 })
                            renderType: Text.NativeRendering
                            color: root.pal.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            visible: root.tablet && !root.floatingMode
                            text: "Голос"
                            font.family: Theme.sans
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: root.pal.fg
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: micTap
                        margin: 5
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(18)
                            if (naomiKeyboard)
                                naomiKeyboard.toggleVoice()
                        }
                    }
                }

                Rectangle {
                    height: root.tablet ? (root.floatingMode ? 32 : 38) : 32
                    width: root.floatingMode ? 34 : (root.tablet ? 42 : 36)
                    radius: 10
                    color: hideTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: "keyboard_hide"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 19
                        font.variableAxes: ({ "wght": 320 })
                        color: root.pal.fgSub
                    }
                    TapHandler {
                        id: hideTap
                        margin: 5
                        onTapped: root.hideRequested()
                    }
                }
            }
        }

        // Активная капсула диктовки (запись / распознавание / ошибка)
        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 2
            anchors.bottomMargin: 2
            visible: root.voiceBusy
            radius: 12
            color: root.voiceState === "processing" ? root.pal.voiceProcSoft : root.pal.voiceSoft
            border.width: 1
            border.color: root.voiceState === "processing" ? root.pal.voiceProc : root.pal.voiceBorder

            // Слева: пульсирующий индикатор и 9-полосный эквалайзер речи
            Row {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.right: voiceBtnsRow.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Rectangle {
                    width: 10
                    height: 10
                    radius: 5
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.voiceState === "processing" ? root.pal.voiceProc : root.pal.voiceActive
                    opacity: root.voiceState === "error" ? 1.0 : root.voicePulse
                }

                Row {
                    id: waveRow
                    visible: root.voiceState === "listening"
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 3
                    Repeater {
                        model: [0.36, 0.58, 0.84, 0.96, 1.0, 0.92, 0.80, 0.56, 0.34]
                        Rectangle {
                            required property real modelData
                            required property int index
                            readonly property real wave: Math.max(0.16, Math.min(1.0,
                                (root.voiceLevel * 1.15 + 0.14 * root.voicePulse) * modelData))
                            width: 3
                            height: Math.round(6 + 18 * wave)
                            radius: 1.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: root.pal.voiceActive
                            Behavior on height { NumberAnimation { duration: 65 } }
                        }
                    }
                }

                Text {
                    width: Math.max(40, parent.width - 20 - (waveRow.visible ? (waveRow.width + 10) : 0))
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.voiceStatus !== "" ? root.voiceStatus
                        : (root.voiceState === "processing" ? "Распознаю RU+EN…" : "Слушаю…")
                    font.family: Theme.sans
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: root.pal.fg
                }
            }

            // Справа: Отмена и Готово (остановить и распознать сразу)
            Row {
                id: voiceBtnsRow
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Rectangle {
                    visible: root.voiceState === "listening" || root.voiceState === "processing"
                    height: root.tablet ? 36 : 30
                    width: root.tablet ? 38 : 34
                    radius: 9
                    color: cancelTap.pressed ? root.pal.pillDown : root.pal.pillBg
                    border.width: 1
                    border.color: root.pal.pillBorder
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 18
                        color: root.pal.fgSub
                    }
                    TapHandler {
                        id: cancelTap
                        margin: 5
                        onTapped: if (naomiKeyboard) naomiKeyboard.cancelVoice()
                    }
                }

                Rectangle {
                    visible: root.voiceState === "listening"
                    height: root.tablet ? 36 : 30
                    width: doneRow.implicitWidth + 18
                    radius: 9
                    color: stopTap.pressed ? root.pal.voiceDown : root.pal.voiceActive
                    Row {
                        id: doneRow
                        anchors.centerIn: parent
                        spacing: 4
                        Text {
                            text: "check"
                            font.family: "Material Symbols Rounded"
                            font.pixelSize: 16
                            font.variableAxes: ({ "wght": 600 })
                            color: root.pal.voiceFg
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            visible: root.tablet
                            text: "Готово"
                            font.family: Theme.sans
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: root.pal.voiceFg
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: stopTap
                        margin: 5
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(14)
                            if (naomiKeyboard)
                                naomiKeyboard.stopVoice()
                        }
                    }
                }
            }
        }
    }

    // ---------- клавиши ----------
    Repeater {   // все страницы созданы заранее, видна одна (page)
        model: root.pages
        Item {
            id: pageItem
            required property string modelData
            readonly property bool active: root.page === modelData
            anchors.fill: parent
            visible: active
            Repeater {
                model: root.layouts[pageItem.modelData]
                delegate: Rectangle {
                    id: key
                    required property var modelData
                    required property int index
                    readonly property string kind: modelData.kind
                    readonly property bool down: pageItem.active && root.downKeys.indexOf(index) >= 0
                    readonly property bool fn: kind !== "char" && kind !== "space" && kind !== "enter"
                    readonly property bool isEnter: kind === "enter"
                    readonly property bool isShiftLit: kind === "shift" && root.shift > 0
                    readonly property string hintText: root.altFor(modelData)
                    visible: kind !== "gap"
                    x: modelData.x + root.keyGap / 2
                    y: modelData.y
                    width: modelData.kw - root.keyGap
                    height: root.keyH
                    radius: root.keyRadius
                    color: root.padActive ? root.pal.fnBot : (fn ? root.pal.fnLip : root.pal.keyLip)

                    // верхняя тактильная грань клавиши (3D-фаска)
                    Rectangle {
                        anchors.fill: parent
                        anchors.bottomMargin: root.padActive ? 0 : (key.down ? 1 : 2.5)
                        radius: root.keyRadius
                        border.width: root.padActive ? 0 : 1
                        border.color: key.isEnter ? "transparent"
                                    : key.down ? root.pal.downBorder
                                    : key.isShiftLit ? root.pal.accent
                                    : root.pal.keyBevel
                        gradient: Gradient {
                            GradientStop {
                                position: 0.0
                                color: root.padActive ? root.pal.fnBot
                                     : key.isEnter ? (key.down ? root.pal.enterDown : root.pal.enterBg)
                                     : key.down ? root.pal.downBg
                                     : key.fn ? root.pal.fnTop
                                     : root.pal.keyTop
                            }
                            GradientStop {
                                position: 1.0
                                color: root.padActive ? root.pal.fnBot
                                     : key.isEnter ? (key.down ? root.pal.enterDown : root.pal.enterBg)
                                     : key.down ? root.pal.downBg
                                     : key.fn ? root.pal.fnBot
                                     : root.pal.keyBot
                            }
                        }
                    }

                    // подсказка долгого нажатия (1..0, ё, ъ)
                    Text {
                        opacity: root.padActive ? 0 : 0.72
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        visible: key.hintText !== ""
                        anchors.top: parent.top
                        anchors.topMargin: 3
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        text: key.hintText
                        font.family: Theme.sans
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        color: root.pal.hint
                    }

                    Text {   // буквы и знаки
                        opacity: root.padActive ? 0 : 1
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        visible: key.kind === "char"
                        text: root.label(key.modelData)
                        font.family: Theme.sans
                        font.pixelSize: root.tablet ? 23 : 24
                        font.weight: Font.Normal
                        color: root.pal.fg
                    }
                    Text {   // ⇧ и ⌫ — значки Material Symbols
                        opacity: root.padActive ? 0 : 1
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        visible: key.kind === "shift" || key.kind === "bksp"
                        text: key.kind === "bksp" ? "backspace" : root.shift === 2 ? "shift_lock" : "shift"
                        font.family: "Material Symbols Rounded"
                        font.pixelSize: 23
                        font.variableAxes: ({ "FILL": key.isShiftLit ? 1 : 0, "wght": 320 })
                        renderType: Text.NativeRendering
                        color: key.isShiftLit ? root.pal.accent : root.pal.fg
                    }
                    Text {   // «123», «#+=», «Пробел · RU», «Ввод»
                        opacity: root.padActive ? 0 : 1
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        visible: text !== ""
                        text: ({ mode: key.modelData.page.startsWith("sym") ? (root.lang === "ru" ? "АБВ" : "ABC") : "123",
                                 more: key.modelData.page === "sym1" ? "123" : "#+=",
                                 space: root.lang === "ru" ? "Пробел · RU" : "Space · EN",
                                 enter: root.lang === "ru" ? "Ввод" : "Return" })[key.kind] ?? ""
                        font.family: Theme.sans
                        font.pixelSize: key.kind === "space" ? 13 : (key.kind === "more" ? 14 : 16)
                        font.weight: key.isEnter ? Font.DemiBold : Font.Medium
                        color: key.isEnter ? root.pal.enterFg
                             : key.kind === "space" ? root.pal.fgSub
                             : root.pal.fg
                    }
                }
            }
        }
    }

    // увеличенная буква над пальцем; в углу — что даст долгое нажатие
    Rectangle {
        readonly property var k: root.previewKey >= 0 ? root.keys[root.previewKey] : null
        visible: k !== null
        width: k ? Math.max(k.kw + 12, 48) : 0
        height: 64
        x: k ? Math.max(4, Math.min(root.width - width - 4, k.x + k.kw / 2 - width / 2)) : 0
        y: k ? k.y - height + 6 : 0
        radius: 12
        color: root.pal.downBg
        border.width: 1
        border.color: root.pal.accent
        Text {
            anchors.centerIn: parent
            text: parent.k ? root.label(parent.k) : ""
            font.family: Theme.sans
            font.pixelSize: 28
            font.weight: Font.Medium
            color: root.pal.fg
        }
        Caps {
            anchors.right: parent.right
            anchors.rightMargin: 6
            y: 5
            text: parent.k ? root.altFor(parent.k) : ""
            font.pixelSize: 10
            color: root.pal.accent
        }
    }

    // область мультитача — строго под верхней панелью, чтобы не перехватывать кнопки панели
    MultiPointTouchArea {
        x: 0
        y: root.barH
        width: parent.width
        height: root.keysBottom - root.barH + root.gap / 2
        mouseEnabled: true
        onPressed: (points) => { for (const p of points) root.press(p.pointId, p.x, p.y + root.barH - root.touchLift) }
        onUpdated: (points) => { for (const p of points) root.move(p.pointId, p.x, p.y + root.barH - root.touchLift) }
        onReleased: (points) => { for (const p of points) root.release(p.pointId, true) }
        onCanceled: (points) => { for (const p of points) root.release(p.pointId, false) }
    }

    // нижние значки телефона (на планшете они в верхней панели, без лишней пустой полосы)
    Repeater {
        model: root.tablet ? [] : [{ icon: "language", cx: 125, act: "lang" }, { icon: "keyboard_hide", cx: 1000, act: "hide" }]
        Text {
            required property var modelData
            visible: modelData.act !== "lang" || root.bothLangs
            x: modelData.cx * root.width / 1125 - width / 2
            y: root.iconsY - height / 2
            font.family: "Material Symbols Rounded"
            font.pixelSize: 30
            font.variableAxes: ({ "wght": 300 })
            color: tap.pressed ? Theme.muted : Theme.text
            text: modelData.icon
            TapHandler {
                id: tap
                margin: 14
                onTapped: modelData.act === "lang" ? root.switchLang() : root.hideRequested()
            }
        }
    }
}
