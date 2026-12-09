#include "keyboard_context.h"
#include "keyboard_logic.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QInputMethodQueryEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QSettings>
#include <QSocketNotifier>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
KeyboardContext *g_instance = nullptr;

// D-Bus: клавиши от оболочки (трансляция экрана) — программе, у которой фокус
class ExternalKeyboard : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Input")
public:
    explicit ExternalKeyboard(KeyboardContext *ctx) : QObject(ctx), m_ctx(ctx) {}
public slots:
    Q_SCRIPTABLE void key(bool down, int qtKey, int modifiers, const QString &text)
    {
        m_ctx->externalKey(down, qtKey, modifiers, text);
    }
private:
    KeyboardContext *m_ctx;
};
}

KeyboardContext *KeyboardContext::instance()
{
    return g_instance;
}

KeyboardContext::KeyboardContext()
{
    g_instance = this;
    // только в программах (клиентах Wayland оболочки): оболочка печатает в свои поля сама
    QTimer::singleShot(0, this, [this] {
        if (QGuiApplication::platformName() != QLatin1String("wayland"))
            return;
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.registerService(QStringLiteral("org.naomi.Input.p%1").arg(QCoreApplication::applicationPid())))
            bus.registerObject(QStringLiteral("/input"), new ExternalKeyboard(this),
                               QDBusConnection::ExportScriptableSlots);
    });
}

KeyboardContext::~KeyboardContext()
{
    closeVoiceSocket();
    if (g_instance == this)
        g_instance = nullptr;
}

void KeyboardContext::setManualOnly(bool enabled)
{
    if (m_manualOnly == enabled)
        return;
    m_manualOnly = enabled;
    emit autoShowChanged();
}

void KeyboardContext::setAutoShow(bool enabled)
{
    setManualOnly(!enabled);
    QSettings(QStringLiteral("naomi"), QStringLiteral("shell")).setValue(QStringLiteral("keyboard/autoShow"), enabled);
}

void KeyboardContext::initAutoShow(bool defaultEnabled)
{
    const bool saved = QSettings(QStringLiteral("naomi"), QStringLiteral("shell"))
                           .value(QStringLiteral("keyboard/autoShow"), defaultEnabled)
                           .toBool();
    setManualOnly(!saved);
}

void KeyboardContext::setSuppressAutoShow(bool suppress)
{
    if (m_suppressAutoShow == suppress)
        return;
    m_suppressAutoShow = suppress;
    if (suppress && m_visible && !m_manual)
        setVisible(false);
    emit suppressAutoShowChanged();
}

void KeyboardContext::setInsetHeight(qreal height)
{
    const qreal clamped = qMax<qreal>(0.0, height);
    if (qAbs(clamped - m_insetHeight) < 0.5)
        return;
    m_insetHeight = clamped;
    emit insetHeightChanged();
}

void KeyboardContext::updateCursorRect()
{
    QRectF r = query(Qt::ImCursorRectangle).toRectF();
    if (r.isValid()) {
        // В Qt 6 QQuickDeliveryAgent поддерживает актуальную матрицу преобразования фокусированного
        // элемента прямо в QInputMethod::inputItemTransform() (без зависимости от Qt6::Quick).
        if (const QInputMethod *im = QGuiApplication::inputMethod())
            r = im->inputItemTransform().mapRect(r).normalized();
    }
    if (r == m_cursorRect)
        return;
    m_cursorRect = r;
    emit cursorRectChanged();
}

void KeyboardContext::showInputPanel()
{
    // поле само просит клавиатуру (касание по нему или zwp_text_input_v3/v1);
    // при manualOnly или подключённой аппаратной клавиатуре — только ручной вызов
    if (!m_suppressAutoShow && naomi::keyboard::shouldShowOnAutoRequest(m_manualOnly, query(Qt::ImEnabled).toBool()))
        setVisible(true);
}

void KeyboardContext::hideInputPanel()
{
    m_manual = false;
    setVisible(false);
}

void KeyboardContext::showManual()
{
    m_manual = true;
    setVisible(true);
}

void KeyboardContext::toggle()
{
    if (m_visible)
        hideInputPanel();
    else
        showManual();
}

void KeyboardContext::setLayout(const QString &layout)
{
    const QByteArray latin = layout.toLatin1();
    const std::string_view normalized = naomi::keyboard::normalizeLayout(std::string_view(latin.constData(), size_t(latin.size())));
    if (normalized.empty())
        return;
    const QString next = QString::fromLatin1(normalized.data(), qsizetype(normalized.size()));
    if (next == m_layout)
        return;
    m_layout = next;
    emit layoutChanged();
}

void KeyboardContext::toggleLayout()
{
    const QByteArray latin = m_layout.toLatin1();
    const std::string_view next = naomi::keyboard::toggledLayout(std::string_view(latin.constData(), size_t(latin.size())));
    setLayout(QString::fromLatin1(next.data(), qsizetype(next.size())));
}

bool KeyboardContext::inputEnabled() const
{
    return usesDirectInput(QGuiApplication::focusObject());
}

// Фокус ушёл к другому элементу без ввода — клавиатура прячется. Фокуса нет вовсе (окно программы потеряло
// фокус Wayland: её увели домой) — остаётся как была: она часть окна и уезжает вместе с ним.
// Открытая вручную кнопкой панели (m_manual) остаётся на экране, пока её не скроют.
void KeyboardContext::setFocusObject(QObject *object)
{
    clearVoiceUndo();
    const bool imEnabled = object ? query(Qt::ImEnabled).toBool() : false;
    m_lastWaylandImEnabled = (object && object->inherits("QWaylandQuickItem") && imEnabled);
    if (naomi::keyboard::shouldDismissOnFocusChange(m_visible, m_manual, object != nullptr,
                                                    imEnabled,
                                                    m_dismissOnFocusLoss))
        setVisible(false);
    updateCursorRect();
    emit focusObjectChanged();
}

void KeyboardContext::update(Qt::InputMethodQueries queries)
{
    if (queries & Qt::ImCursorRectangle)
        updateCursorRect();
    if (queries & Qt::ImEnabled) {
        QObject *focus = QGuiApplication::focusObject();
        const bool imEnabled = focus ? query(Qt::ImEnabled).toBool() : false;
        const bool isWayland = focus && focus->inherits("QWaylandQuickItem");
        if (isWayland && imEnabled && !m_lastWaylandImEnabled && !m_visible && !m_suppressAutoShow
            && naomi::keyboard::shouldShowOnAutoRequest(m_manualOnly, true)) {
            setVisible(true);
        }
        m_lastWaylandImEnabled = isWayland && imEnabled;
        if (naomi::keyboard::shouldDismissOnImUpdate(m_visible, m_manual, focus != nullptr, imEnabled))
            setVisible(false);
        emit focusObjectChanged();
    }
}

bool KeyboardContext::usesDirectInput(QObject *focus) const
{
    return naomi::keyboard::shouldUseDirectInput(focus != nullptr, focus ? query(Qt::ImEnabled).toBool() : false,
                                                 bool(m_keyFallback), focus && focus->inherits("QWaylandQuickItem"));
}

void KeyboardContext::commit(const QString &text)
{
    if (text.isEmpty())
        return;
    clearVoiceUndo();
    QObject *focus = QGuiApplication::focusObject();
    if (usesDirectInput(focus)) {
        QInputMethodEvent e;
        e.setCommitString(text);
        QCoreApplication::sendEvent(focus, &e);
        return;
    }
    if (m_keyFallback) {
        for (qsizetype i = 0; i < text.size();) {
            const qsizetype len = text[i].isHighSurrogate() && i + 1 < text.size() ? 2 : 1;
            const QString ch = text.mid(i, len);
            m_keyFallback(true, 0, Qt::NoModifier, ch);
            m_keyFallback(false, 0, Qt::NoModifier, ch);
            i += len;
        }
        return;
    }
    if (!focus)
        return;
    QInputMethodEvent e;
    e.setCommitString(text);
    QCoreApplication::sendEvent(focus, &e);
}

// исправление слова: одно событие ввода с заменой (программе по Wayland — тем же протоколом text-input)
void KeyboardContext::replaceBefore(int count, const QString &text)
{
    QObject *focus = QGuiApplication::focusObject();
    // Окну программы без text-input (запасной путь клавишами — как в commit и key) событие ввода с заменой не дойдёт:
    // исправление терялось или дописывалось рядом со словом. Слово стираем Backspace и печатаем заново.
    // count — в единицах UTF-16, а Backspace стирает символ: исправляют слова из букв, суррогатных пар в них нет
    if (m_keyFallback && !usesDirectInput(focus)) {
        for (int i = 0; i < count; ++i) {
            m_keyFallback(true, Qt::Key_Backspace, Qt::NoModifier, QString());
            m_keyFallback(false, Qt::Key_Backspace, Qt::NoModifier, QString());
        }
        commit(text);
        return;
    }
    if (!focus)
        return;
    QInputMethodEvent e;
    e.setCommitString(text, -count, count);
    QCoreApplication::sendEvent(focus, &e);
}

void KeyboardContext::key(int qtKey)
{
    clearVoiceUndo();
    QObject *focus = QGuiApplication::focusObject();
    const auto sendDirect = [focus, qtKey] {
        const QString text = qtKey == Qt::Key_Return ? QStringLiteral("\r")
                           : qtKey == Qt::Key_Backspace ? QStringLiteral("\b")
                           : qtKey == Qt::Key_Tab ? QStringLiteral("\t") : QString();
        QKeyEvent press(QEvent::KeyPress, qtKey, Qt::NoModifier, text);
        QCoreApplication::sendEvent(focus, &press);
        QKeyEvent release(QEvent::KeyRelease, qtKey, Qt::NoModifier, text);
        QCoreApplication::sendEvent(focus, &release);
    };
    if (usesDirectInput(focus)) {
        sendDirect();
        return;
    }
    if (m_keyFallback) {
        const QString text = qtKey == Qt::Key_Return ? QStringLiteral("\r")
                           : qtKey == Qt::Key_Tab ? QStringLiteral("\t") : QString();
        m_keyFallback(true, qtKey, Qt::NoModifier, text);
        m_keyFallback(false, qtKey, Qt::NoModifier, text);
        return;
    }
    if (focus)
        sendDirect();
}

void KeyboardContext::setRealKeys(bool on)
{
    s_realKeys = on;
}

void KeyboardContext::externalKey(bool down, int qtKey, int modifiers, const QString &text)
{
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return;
    if (!qtKey && !text.isEmpty()) {
        const bool ascii = text.size() == 1 && text[0].unicode() < 0x80;
        if (!s_realKeys || (!ascii && query(Qt::ImEnabled).toBool())) {
            if (down)
                commit(text);
            return;
        }
        qtKey = ascii ? text[0].toUpper().unicode() : 0;   // клавиши Qt для латиницы и цифр — их коды ASCII
    }
    QKeyEvent e(down ? QEvent::KeyPress : QEvent::KeyRelease, qtKey, Qt::KeyboardModifiers(modifiers), text);
    QCoreApplication::sendEvent(focus, &e);
}

QString KeyboardContext::textBeforeCursor() const
{
    const QString text = query(Qt::ImSurroundingText).toString();
    const int cursor = query(Qt::ImCursorPosition).toInt();
    return text.left(qBound(0, cursor, int(text.size())));
}

int KeyboardContext::hints() const
{
    if (!usesDirectInput(QGuiApplication::focusObject()))
        return int(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
    return query(Qt::ImHints).toInt();
}

void KeyboardContext::setRect(qreal x, qreal y, qreal w, qreal h)
{
    const QRectF r(x, y, w, h);
    if (r == m_rect)
        return;
    m_rect = r;
    emitKeyboardRectChanged();
}

bool KeyboardContext::trackStart()
{
    QObject *item = QGuiApplication::focusObject();
    if (!item || !item->property("cursorRectangle").isValid())
        return false;
    m_trackItem = item;
    m_trackPoint = item->property("cursorRectangle").toRectF().center();
    m_arrowCarry = 0;
    m_tracking = true;
    emit trackPointChanged();
    emit trackingChanged();
    return true;
}

void KeyboardContext::trackMove(qreal dx, qreal dy)
{
    QObject *item = m_trackItem.data();
    if (!m_tracking || !item)
        return;
    // курсор чуть быстрее пальца (просьба пользователя: +10–14 %) — ровно, без разгона у краёв
    const qreal gain = 1.12;
    const qreal h = qMax(item->property("height").toReal(), item->property("contentHeight").toReal());
    m_trackPoint = QPointF(qBound<qreal>(0, m_trackPoint.x() + dx * gain, item->property("width").toReal()),
                           qBound<qreal>(0, m_trackPoint.y() + dy * gain, h));
    emit trackPointChanged();
    int pos = -1;
    if (QMetaObject::invokeMethod(item, "positionAt", Q_RETURN_ARG(int, pos), Q_ARG(qreal, m_trackPoint.x()),
                                  Q_ARG(qreal, m_trackPoint.y()))) {
        if (pos >= 0 && item->property("cursorPosition").toInt() != pos)
            item->setProperty("cursorPosition", pos);
        return;
    }
    m_arrowCarry += dx * gain;   // однострочное поле (TextInput): стрелками
    while (qAbs(m_arrowCarry) >= 9) {
        key(m_arrowCarry > 0 ? Qt::Key_Right : Qt::Key_Left);
        m_arrowCarry -= m_arrowCarry > 0 ? 9 : -9;
    }
}

void KeyboardContext::trackEnd()
{
    if (!m_tracking)
        return;
    m_tracking = false;
    m_trackItem = nullptr;
    emit trackingChanged();
}

QVariant KeyboardContext::query(Qt::InputMethodQuery q) const
{
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return {};
    QInputMethodQueryEvent e(q);
    QCoreApplication::sendEvent(focus, &e);
    return e.value(q);
}

void KeyboardContext::setVisible(bool visible)
{
    if (!visible) {
        m_manual = false;
        if (m_voiceState == QLatin1String("listening") || m_voiceState == QLatin1String("processing"))
            cancelVoice();
        clearVoiceUndo();
        setInsetHeight(0.0);
    }
    if (visible == m_visible)
        return;
    m_visible = visible;
    emitInputPanelVisibleChanged();
    emit visibleChanged();
}

void KeyboardContext::setVoiceState(const QString &state, const QString &status)
{
    if (m_voiceErrorTimer && state != QLatin1String("error"))
        m_voiceErrorTimer->stop();
    if (m_voiceState != state) {
        m_voiceState = state;
        emit voiceStateChanged();
    }
    if (m_voiceStatus != status) {
        m_voiceStatus = status;
        emit voiceStatusChanged();
    }
    if (state != QLatin1String("listening"))
        setVoiceLevel(0.0);
    if (state == QLatin1String("error")) {
        if (!m_voiceErrorTimer) {
            m_voiceErrorTimer = new QTimer(this);
            m_voiceErrorTimer->setSingleShot(true);
            connect(m_voiceErrorTimer, &QTimer::timeout, this, [this] {
                if (m_voiceState == QLatin1String("error"))
                    setVoiceState(QStringLiteral("idle"), QString());
            });
        }
        m_voiceErrorTimer->start(2600);
    }
}

void KeyboardContext::setVoiceLevel(qreal level)
{
    const qreal clamped = qBound<qreal>(0.0, level, 1.0);
    if (qAbs(clamped - m_voiceLevel) < 0.005)
        return;
    m_voiceLevel = clamped;
    emit voiceLevelChanged();
}

void KeyboardContext::clearVoiceUndo()
{
    if (m_lastVoiceChars == 0)
        return;
    m_lastVoiceChars = 0;
    emit canUndoVoiceChanged();
}

bool KeyboardContext::ensureVoiceSocket()
{
    if (m_voiceFd >= 0)
        return true;
    QByteArray runtimeDir = qgetenv("XDG_RUNTIME_DIR");
    if (runtimeDir.isEmpty())
        runtimeDir = QByteArray("/run/user/") + QByteArray::number(quint64(::getuid()));
    const QByteArray sockPath = runtimeDir + "/naomi-voice.sock";

    sockaddr_un addr {};
    if (size_t(sockPath.size()) >= sizeof(addr.sun_path))
        return false;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, sockPath.constData(), size_t(sockPath.size()) + 1);

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return false;
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        return false;
    }
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    m_voiceFd = fd;
    m_voiceReadBuf.clear();
    m_voiceNotifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_voiceNotifier, &QSocketNotifier::activated, this, &KeyboardContext::onVoiceSocketReady);
    return true;
}

void KeyboardContext::closeVoiceSocket()
{
    if (m_voiceNotifier) {
        m_voiceNotifier->setEnabled(false);
        delete m_voiceNotifier;
        m_voiceNotifier = nullptr;
    }
    if (m_voiceFd >= 0) {
        ::close(m_voiceFd);
        m_voiceFd = -1;
    }
    m_voiceReadBuf.clear();
}

bool KeyboardContext::sendVoiceCommand(const char *cmd)
{
    const bool wasOpen = m_voiceFd >= 0;
    if (!ensureVoiceSocket())
        return false;
    const QByteArray payload = QByteArray("{\"cmd\":\"") + cmd + "\"}\n";
    ssize_t written = ::send(m_voiceFd, payload.constData(), size_t(payload.size()), MSG_NOSIGNAL);
    if (written != payload.size()) {
        closeVoiceSocket();
        if (!wasOpen || !ensureVoiceSocket())
            return false;
        written = ::send(m_voiceFd, payload.constData(), size_t(payload.size()), MSG_NOSIGNAL);
        if (written != payload.size()) {
            closeVoiceSocket();
            return false;
        }
    }
    return true;
}

void KeyboardContext::toggleVoice()
{
    if (m_voiceState == QLatin1String("listening")) {
        stopVoice();
        return;
    }
    if (m_voiceState == QLatin1String("processing"))
        return;
    if (!sendVoiceCommand("start")) {
        setVoiceState(QStringLiteral("error"), QStringLiteral("Голосовая служба недоступна"));
        return;
    }
    setVoiceState(QStringLiteral("listening"), QStringLiteral("Слушаю… говорите RU / EN"));
}

void KeyboardContext::stopVoice()
{
    if (m_voiceFd >= 0)
        sendVoiceCommand("stop");
}

void KeyboardContext::cancelVoice()
{
    if (m_voiceFd >= 0)
        sendVoiceCommand("cancel");
    setVoiceState(QStringLiteral("idle"), QString());
}

void KeyboardContext::undoVoice()
{
    if (m_lastVoiceChars <= 0)
        return;
    const int count = m_lastVoiceChars;
    clearVoiceUndo();
    replaceBefore(count, QString());
}

void KeyboardContext::pasteClipboard()
{
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return;
    const QString text = cb->text();
    if (!text.isEmpty())
        commit(text);
}

void KeyboardContext::onVoiceSocketReady()
{
    char buf[4096];
    while (m_voiceFd >= 0) {
        const ssize_t n = ::recv(m_voiceFd, buf, sizeof(buf), 0);
        if (n > 0) {
            m_voiceReadBuf.append(buf, qsizetype(n));
            while (m_voiceFd >= 0) {
                const qsizetype nl = m_voiceReadBuf.indexOf('\n');
                if (nl < 0)
                    break;
                const QByteArray line = m_voiceReadBuf.left(nl).trimmed();
                m_voiceReadBuf.remove(0, nl + 1);
                if (!line.isEmpty())
                    handleVoiceMessage(line);
            }
        } else if (n == 0) {
            closeVoiceSocket();
            if (m_voiceState == QLatin1String("listening") || m_voiceState == QLatin1String("processing"))
                setVoiceState(QStringLiteral("error"), QStringLiteral("Связь с диктовкой прервана"));
            return;
        } else {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return;
            closeVoiceSocket();
            if (m_voiceState == QLatin1String("listening") || m_voiceState == QLatin1String("processing"))
                setVoiceState(QStringLiteral("error"), QStringLiteral("Ошибка сокета голоса"));
            return;
        }
    }
}

void KeyboardContext::handleVoiceMessage(const QByteArray &line)
{
    const QJsonDocument doc = QJsonDocument::fromJson(line);
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const QString type = obj.value(QLatin1String("type")).toString();
    if (type == QLatin1String("level")) {
        setVoiceLevel(obj.value(QLatin1String("level")).toDouble());
    } else if (type == QLatin1String("state")) {
        setVoiceState(obj.value(QLatin1String("state")).toString(QStringLiteral("idle")),
                      obj.value(QLatin1String("status")).toString());
    } else if (type == QLatin1String("result")) {
        if (!m_visible)
            return;
        const QString raw = obj.value(QLatin1String("text")).toString().trimmed();
        if (raw.isEmpty())
            return;
        const bool hadPreviousVoice = m_lastVoiceChars > 0;
        QString inserted = raw;
        const QString before = textBeforeCursor();
        if (!before.isEmpty()) {
            const QChar last = before.back();
            if (!last.isSpace() && last != QLatin1Char('(') && last != QLatin1Char('[')
                && last != QLatin1Char('{') && last != QLatin1Char('"') && last != QChar(0x00AB))
                inserted.prepend(QLatin1Char(' '));
        } else if (hadPreviousVoice) {
            inserted.prepend(QLatin1Char(' '));
        }
        commit(inserted);
        m_lastVoiceChars = int(inserted.size());
        emit canUndoVoiceChanged();
    }
}

QPlatformInputContext *KeyboardContextPlugin::create(const QString &key, const QStringList &)
{
    return key.compare(QLatin1String("naomi"), Qt::CaseInsensitive) == 0 ? new KeyboardContext : nullptr;
}

#include "keyboard_context.moc"
