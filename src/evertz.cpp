#include "evertz.h"
#include "captions.h"
#include "protocol.h"
#include <QElapsedTimer>
#include <QTcpSocket>
#include <QThread>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
struct Line {
    QString text;
    Clock::time_point expires;
    bool clear;
};
class Connection {
    QTcpSocket socket;
    int state = 0, verb = 0;
    bool paused = false, binary = false;
    void write(const QByteArray &bytes) {
        if (socket.state() != QAbstractSocket::ConnectedState || socket.write(bytes) != bytes.size())
            fail("Conexão Evertz encerrada");
        if (socket.bytesToWrite() && !socket.waitForBytesWritten(1000))
            fail(socket.errorString());
    }

  public:
    Connection(const QString &host, int port, int service) {
        socket.connectToHost(host, port);
        if (!socket.waitForConnected(2500))
            fail(socket.errorString());
        write(QByteArray::fromHex("fffb00fffd00"));
        // NVT CR NUL until the peer accepts BINARY.
        QByteArray command = "\x01"
                             "3 4 C" +
                             QByteArray::number(service) + "\r";
        command += '\0';
        write(command);
    }
    void poll() {
        if (!socket.bytesAvailable())
            socket.waitForReadyRead(1);
        if (socket.state() != QAbstractSocket::ConnectedState)
            fail("Evertz desconectado");
        auto data = socket.read(4096);
        for (unsigned char value : data) {
            switch (state) {
            case 0:
                if (value == 255)
                    state = 1;
                else if (value == 19)
                    paused = true;
                else if (value == 17)
                    paused = false;
                break;
            case 1:
                if (value >= 251 && value <= 254) {
                    verb = value;
                    state = 2;
                } else
                    state = value == 250 ? 3 : 0;
                break;
            case 2:
                if (verb == 253 && value == 0)
                    binary = true;
                if (verb == 254 && value == 0)
                    binary = false;
                if (value != 0 && (verb == 251 || verb == 253))
                    write(QByteArray(1, char(255)) + char(verb == 251 ? 254 : 252) + char(value));
                state = 0;
                break;
            case 3:
                if (value == 255)
                    state = 4;
                break;
            case 4:
                state = value == 240 ? 0 : 3;
                break;
            }
        }
    }
    bool flow() const {
        return !paused;
    }
    void pair(QByteArray data) {
        if (!binary)
            data.replace("\r", QByteArray("\r\0", 2));
        data.replace(QByteArray(1, char(255)), QByteArray(2, char(255)));
        write(data);
    }
    void leave() {
        write(QByteArray(1, '\x03'));
    }
};
class Evertz final : public CaptionSink {
    QString host;
    int port, service, rows, ageMs;
    Notice notify;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Line> queue;
    bool closing = false, abort = false;
    std::atomic<bool> failed{false};
    const std::atomic<bool> &cancelled;
    std::atomic<unsigned> generation{0};
    std::thread writer;
    void run() {
        try {
            Connection connection(host, port, service);
            notify("TCP conectado ao Evertz", 0);
            Encoder608 encoder(service, rows);
            auto next = Clock::now();
            auto send = [&](const QByteArray &bytes, Clock::time_point expires, unsigned epoch) {
                for (int i = 0; i < bytes.size(); i += 2) {
                    for (;;) {
                        connection.poll();
                        if (cancelled || generation != epoch || Clock::now() > expires)
                            return false;
                        if (connection.flow() && Clock::now() >= next)
                            break;
                        std::this_thread::sleep_for(5ms);
                    }
                    connection.pair(bytes.mid(i, 2));
                    next = Clock::now() + (uchar(bytes[i]) < 0x20 ? 67ms : 34ms);
                }
                return true;
            };
            bool reset = true;
            while (true) {
                Line line;
                unsigned epoch;
                {
                    std::unique_lock lock(mutex);
                    if (abort || cancelled)
                        break;
                    if (queue.empty() && closing)
                        break;
                    if (queue.empty() && !reset) {
                        wake.wait_for(lock, 100ms);
                        lock.unlock();
                        connection.poll();
                        continue;
                    }
                    epoch = generation;
                    if (reset)
                        line = {{}, Clock::now() + 2s, true};
                    else {
                        line = std::move(queue.front());
                        queue.pop_front();
                    }
                }
                if (Clock::now() > line.expires) {
                    notify("Legenda antiga descartada", 1);
                    continue;
                }
                auto payload = line.clear ? encoder.start() : encoder.encode(line.text);
                bool complete = send(payload, line.expires, epoch);
                if (!complete && line.clear && !cancelled && generation == epoch)
                    fail("Prazo de controle de fluxo Evertz excedido");
                reset = !complete;
                if (!complete && !line.clear)
                    notify("Legenda vencida ou cancelada descartada", 1);
            }
            // Stop never replays queued text. Leave Direct Control even after cancellation.
            if (connection.flow())
                connection.pair(encoder.clear());
            connection.leave();
        } catch (const std::exception &e) {
            std::lock_guard lock(mutex);
            failed = true;
            int lost = static_cast<int>(queue.size());
            queue.clear();
            notify("Envio interrompido; fila descartada. " + QString::fromUtf8(e.what()), lost);
        }
    }

  public:
    Evertz(QString h, int p, int s, int r, int age, Notice n, const std::atomic<bool> &cancel)
        : host(std::move(h)), port(p), service(s), rows(r), ageMs(age), notify(std::move(n)),
          cancelled(cancel), writer([this] { run(); }) {}
    ~Evertz() {
        finish(false);
    }
    void publish(const QString &text) override {
        std::lock_guard lock(mutex);
        if (failed || closing || text.isEmpty())
            return;
        if (queue.size() >= 8) {
            queue.clear();
            ++generation;
            notify("Fila Evertz cheia: oito legendas antigas descartadas", 8);
        }
        queue.push_back({text, Clock::now() + std::chrono::milliseconds(ageMs), false});
        wake.notify_one();
    }
    bool disconnected() const override {
        return failed.load();
    }
    void clear() override {
        std::lock_guard lock(mutex);
        ++generation;
        queue.clear();
        queue.push_back({{}, Clock::now() + 2s, true});
        wake.notify_one();
    }
    void finish(bool drain) override {
        if (!writer.joinable())
            return;
        {
            std::lock_guard lock(mutex);
            closing = true;
            if (!drain) {
                abort = true;
                ++generation;
                queue.clear();
            }
        }
        wake.notify_one();
        writer.join();
    }
};
} // namespace
std::unique_ptr<CaptionSink> openEvertz(QString host, int port, int service, int rows, int age, Notice n,
                                        const std::atomic<bool> &cancel) {
    if (host.trimmed().isEmpty() || port < 1 || port > 65535)
        fail("Destino TCP inválido");
    return std::make_unique<Evertz>(host, port, service, rows, qBound(500, age, 30000), std::move(n), cancel);
}
