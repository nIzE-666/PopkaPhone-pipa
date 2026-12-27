// НаомиФон — звук Android (docs/ANDROID.md, «Звук»): поток Android рождается в «приёмной» и сразу уходит на выход стола.
//   Звук Android — служба звука Waydroid (audio.primary.waydroid: ALSA → модуль pulse → PulseAudio телефона) с буфером
//   21 мс (1024 кадра). Модуль ALSA пересоздаёт поток PulseAudio после любого сбоя (пауза, переезд, недогрузка,
//   разморозка Android) — и пересозданный во время игры на динамике телефона (sink.primary_output, задержка 23 мс —
//   больше буфера Android) крутит ожидание без сна: ядро занято на 88–91 %, чаще всего большое. Созданный впервые —
//   2 %; созданный и пересозданный на пустом выходе (задержка ~1 мс) — 2–5 %, и таким остаётся после переезда на
//   динамик (замеры 18 ноября 2026; как именно модуль попадает в кручение, не разобрано). Поэтому Android рождает поток
//   на пустом выходе «Android» (naomi.android, asound.conf в слое Waydroid — device/android-setup.sh), поставленном на
//   паузу: ничего не проигрывается и не теряется, данные ждут.
//   Отсюда поток переезжает на выход по умолчанию (@DEFAULT_SINK@) — и дальше ходит за ним сам, как все потоки
//   (выход стола переключает naomid: «Монитор», «Телефон», Bluetooth).
//   Ещё — поток Android, вставший на паузу (Corked), закрывается: модуль ALSA паузу не ставит и не снимает, а Android
//   на ней писал в звук без конца, крутя ядро и молча (случилось 18 ноября 2026 после переключений выхода; кто ставит
//   паузу — не найдено). Закрытый поток Android открывает заново — уже через «приёмную».
//   Всё — командами pactl и pacmd от пользователя оболочки (у pactl 16 нет «закрыть поток»; pacmd от root нельзя —
//   он делает папку PulseAudio своей, и программы телефона теряют звук).
//   Команды запускает не сама оболочка, а её помощник — один sh на всё время работы Android, команды ему пишутся
//   строками. Запуск программы из оболочки — это fork её процесса (Qt на ядре 4.19 без pidfd запускает через fork, не
//   vfork): карта памяти оболочки копируется целиком, ~5 мс потока интерфейса на большом ядре, а игра при запуске
//   открывает и закрывает звук десятки раз — 38 запусков pactl за две минуты (20 ноября 2026). В отдельный поток это
//   не убрать: копирование держит карту памяти процесса, и поток интерфейса ждёт её при первом же обращении к новой
//   странице (проверено: 40–60 мс, когда копирующий поток попадал на малое ядро). У sh карта памяти маленькая.
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include <functional>

class AndroidSound : public QObject
{
    Q_OBJECT
public:
    explicit AndroidSound(QObject *parent = nullptr);
    ~AndroidSound() override;
    void start();   // Android включается: «приёмная» есть и на паузе, слежка за потоками
    void stop();    // Android выключился: слежка — прочь, «приёмную» — выгрузить

private:
    void subscribe();
    void check();   // проход по потокам Android: из «приёмной» — на выход стола, долго на паузе — закрыть
    // команда помощнику: в очередь; done — вывод команды (при ошибке не зовётся)
    void pactl(const QStringList &args, std::function<void(const QByteArray &)> done = {},
               const QString &program = QStringLiteral("pactl"));
    void next();
    void finish(int code);   // текущая команда кончилась (−1 — помощник умер или не ответил)

    struct Job {
        QByteArray line;     // команда как строка sh
        std::function<void(const QByteArray &)> done;
    };
    QProcess m_sh;              // помощник: sh, команды — в его ввод
    QList<Job> m_jobs;
    bool m_busy = false;
    bool m_leaving = false;     // помощнику сказано выйти
    QByteArray m_out;
    QTimer m_timeout;           // команда не ответила за 5 с — помощника убить (следующая команда запустит нового)

    bool m_on = false;
    bool m_loading = false;     // «приёмная» создаётся
    bool m_wantSubscribe = false; // перезапустить m_events сразу после завершения kill()
    quint64 m_gen = 0;          // поколение start/stop для отсечения устаревших async pactl-колбэков
    QProcess m_events;          // pactl subscribe
    QTimer m_check;             // проход — пачкой событий
    QTimer m_retry;             // PulseAudio пропал — снова через 2 с
    QHash<int, qint64> m_corked;   // поток Android на паузе → с какого времени (мс)
};
