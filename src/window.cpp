#include "identity.h"
#include "session.h"
#include "settings.h"
#include <QtWidgets>
#include <deque>
#include <mutex>

namespace {
QGroupBox *group(const QString &title, QLayout *layout) {
    auto *box = new QGroupBox(title);
    box->setLayout(layout);
    return box;
}
QSpinBox *number(int low, int high, int value, const QString &suffix = {}) {
    auto *spin = new QSpinBox;
    spin->setRange(low, high);
    spin->setValue(value);
    spin->setSuffix(suffix);
    return spin;
}
class Window final : public QMainWindow {
    QComboBox *source = new QComboBox, *device = new QComboBox, *profile = new QComboBox,
              *language = new QComboBox;
    QSpinBox *channel = number(1, 64, 1), *port = number(1, 65535, 23), *service = number(1, 4, 1),
             *rows = number(2, 4, 2), *wait = number(0, 2000, 250, " ms"), *age = number(1, 30, 10, " s"),
             *logs = number(1, 30, 5);
    QLineEdit *wav = new QLineEdit, *asr = new QLineEdit, *diar = new QLineEdit, *grammar = new QLineEdit,
              *host = new QLineEdit;
    QCheckBox *itn = new QCheckBox("Aplicar ITN aos resultados finais");
    QLabel *mode = new QLabel("PARADO"), *signal = new QLabel("Sem sinal"), *latency = new QLabel("—"),
           *backend = new QLabel("—"), *notice = new QLabel, *drops = new QLabel("0"),
           *availability = new QLabel("Verificação ao iniciar a prévia");
    QPlainTextEdit *preview = new QPlainTextEdit, *confirmed = new QPlainTextEdit,
                   *diagnostic = new QPlainTextEdit;
    QProgressBar *meter = new QProgressBar;
    QPushButton *start = new QPushButton("Iniciar prévia"), *send = new QPushButton("Iniciar envio"),
                *stop = new QPushButton("Parar");
    QWidget *sourceBox = nullptr, *settingsPage = nullptr;
    QList<Device> found;
    QProcess *discovery = nullptr;
    QJsonObject saved;
    SessionControls control;
    QThread *task = nullptr, *assetTask = nullptr;
    std::mutex mailbox;
    std::deque<QJsonObject> events;
    QJsonObject latestLevel, latestPreview;
    int discarded = 0, queueDropped = 0;
    bool saveAllowed = true, finishRequested = false;
#ifdef LIVE_UI_TESTS
    bool verifyingPreview = false, observedPartial = false, observedFinal = false, previewError = false;
#endif
    QWidget *picker(QLineEdit *edit, const QString &filter, bool directory = false) {
        auto *widget = new QWidget;
        auto *row = new QHBoxLayout(widget);
        row->setContentsMargins(0, 0, 0, 0);
        auto *browse = new QPushButton("Procurar…");
        row->addWidget(edit, 1);
        row->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, [=, this] {
            QString path =
                directory ? QFileDialog::getExistingDirectory(this, "Selecionar diretório", edit->text())
                          : QFileDialog::getOpenFileName(this, "Selecionar arquivo", edit->text(), filter);
            if (!path.isEmpty())
                edit->setText(path);
        });
        return widget;
    }
    void listDevices() {
        if (discovery)
            return;
        auto *process = new QProcess(this);
        discovery = process;
        process->setStandardErrorFile(QProcess::nullDevice());
        connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus result) {
            auto data = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
            if (code == 0 && result == QProcess::NormalExit && data["type"] == "devices") {
                auto previous = device->currentData().toString();
                if (previous.isEmpty())
                    previous = saved["device"].toString();
                found.clear();
                for (auto item : data["entries"].toArray()) {
                    auto d = item.toObject();
                    found.append({d["source"].toString(), d["device"].toString(), d["name"].toString(),
                                  d["channels"].toInt()});
                }
                for (auto warning : data["warnings"].toArray())
                    diagnostic->appendPlainText(warning.toString());
                fillDevices();
                auto selected = device->findData(previous);
                if (selected >= 0)
                    device->setCurrentIndex(selected);
            } else
                diagnostic->appendPlainText("Falha ou prazo excedido na descoberta das entradas");
            discovery = nullptr;
            process->deleteLater();
        });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart) {
                diagnostic->appendPlainText("Falha ao iniciar descoberta de áudio");
                discovery = nullptr;
                process->deleteLater();
            }
        });
        QTimer::singleShot(4000, process, [process] {
            if (process->state() != QProcess::NotRunning)
                process->kill();
        });
        auto program = QDir(QCoreApplication::applicationDirPath()).filePath("escutenus-run");
#ifdef _WIN32
        program += ".exe";
#endif
        process->start(program, {"--devices"});
    }
    void fillDevices() {
        int previous = channel->value();
        device->clear();
        bool file = source->currentData() == "wav";
        for (const auto &d : found)
            if (d.kind == source->currentData().toString())
                device->addItem(d.name, d.id);
        device->setEnabled(!file);
        wav->parentWidget()->setEnabled(file);
        if (file)
            channel->setMaximum(64);
        channel->setValue(previous);
    }
    QJsonObject config() const {
        return {{"schema", 1},
                {"source", source->currentData().toString()},
                {"device", device->currentData().toString()},
                {"channel", channel->value()},
                {"wav", wav->text()},
                {"asr", asr->text()},
                {"diar", diar->text()},
                {"grammar", itn->isChecked() ? grammar->text() : QString()},
                {"grammarPath", grammar->text()},
                {"enableItn", itn->isChecked()},
                {"language", language->currentData().toString()},
                {"endpointMs", profile->currentIndex() ? 1000 : 500},
                {"segmentMs", profile->currentIndex() ? 8000 : 4000},
                {"profile", profile->currentIndex()},
                {"speakerWaitMs", wait->value()},
                {"host", host->text()},
                {"port", port->value()},
                {"service", service->value()},
                {"rows", rows->value()},
                {"maxAgeMs", age->value() * 1000},
                {"logRetention", logs->value()},
                {"realtime", true}};
    }
    void persist() {
        if (saveAllowed)
            saveSettings(config());
    }
    void status(const QString &text) {
        notice->setText(text);
        diagnostic->appendPlainText(text);
        logStatus(text, logs->value());
    }
    void accept(QJsonObject obj) {
        std::lock_guard lock(mailbox);
        auto kind = obj["type"].toString();
        if (kind == "level")
            latestLevel = std::move(obj);
        else if (kind == "partial")
            latestPreview = std::move(obj);
        else {
            if (kind == "final")
                latestPreview = {};
            if (events.size() >= 128) {
                events.pop_front();
                ++queueDropped;
            }
            events.push_back(std::move(obj));
        }
    }
    void drain() {
        std::deque<QJsonObject> batch;
        QJsonObject level, partial;
        int lost;
        {
            std::lock_guard lock(mailbox);
            batch.swap(events);
            level.swap(latestLevel);
            partial.swap(latestPreview);
            lost = std::exchange(queueDropped, 0);
        }
        if (lost) {
            discarded += lost;
            status("Fila da prévia cheia: " + QString::number(lost) + " eventos descartados");
        }
        for (auto &obj : batch) {
            auto kind = obj["type"].toString();
#ifdef LIVE_UI_TESTS
            if (kind == "error")
                previewError = true;
#endif
            if (kind == "ready") {
                mode->setText("PRÉVIA LOCAL");
                send->setEnabled(true);
                backend->setText(obj["backend"].toString());
                QStringList classes;
                for (auto cls : obj["itn"].toArray())
                    classes << cls.toString();
                availability->setText(classes.isEmpty() ? "ITN inativa ou indisponível" : classes.join(", "));
                status(obj["runtime"].toString() + " · " + backend->text() + " · " +
                       obj["languagePrompt"].toString() + " · " + availability->text());
                if (!obj["warning"].toString().isEmpty())
                    status(obj["warning"].toString());
            } else if (kind == "disconnected") {
                mode->setText("PRÉVIA · FALHA NO ENVIO");
                send->setEnabled(true);
            } else if (kind == "final") {
                preview->clear();
                auto text = obj["caption"].toString();
                if (!text.isEmpty())
                    confirmed->appendPlainText(text);
            } else if (kind == "error" || kind == "notice") {
                auto msg = obj["text"].toString();
                status(msg);
                discarded += obj["discarded"].toInt();
                if (msg.startsWith("Envio interrompido"))
                    mode->setText("PRÉVIA · FALHA NO ENVIO");
                if (msg.startsWith("TCP conectado"))
                    mode->setText("ENVIO REAL · TCP");
            }
        }
        drops->setText(QString::number(discarded));
        if (!level.isEmpty()) {
            double peak = level["peak"].toDouble();
            meter->setValue(qRound(100 * qMin(1., peak)));
            signal->setText(peak > .0001 ? "Áudio presente" : "Silêncio");
            latency->setText(QString::number(level["lagMs"].toInt()) + " ms");
        }
        if (!partial.isEmpty())
            preview->setPlainText(partial["caption"].toString());
#ifdef LIVE_UI_TESTS
        observedPartial |= !preview->toPlainText().isEmpty();
        observedFinal |= !confirmed->toPlainText().isEmpty();
#endif
    }
    void lockSession(bool locked) {
        sourceBox->setEnabled(!locked);
        settingsPage->setEnabled(!locked);
        start->setEnabled(!locked);
        stop->setEnabled(locked);
        send->setEnabled(false);
    }
    void begin() {
        if (task || assetTask)
            return;
        try {
            persist();
        } catch (const std::exception &e) {
            status(QString::fromUtf8(e.what()));
            return;
        }
        control.stop = false;
        control.send = false;
        control.clear = false;
        discarded = 0;
        lockSession(true);
        mode->setText("PREPARANDO");
        preview->clear();
        confirmed->clear();
        status("Verificando modelos e inferência local");
        const auto cfg = config();
        task = QThread::create([this, cfg] {
            try {
                runSession(cfg, control, [this](auto obj) { accept(std::move(obj)); });
            } catch (const std::exception &e) {
                accept({{"type", "error"}, {"text", QString::fromUtf8(e.what())}});
            }
        });
        connect(task, &QThread::finished, this, [this] {
            drain();
            task->deleteLater();
            task = nullptr;
            lockSession(false);
            mode->setText("PARADO");
            meter->setValue(0);
            signal->setText("Sem sinal");
            preview->clear();
            if (finishRequested)
                close();
#ifdef LIVE_UI_TESTS
            if (verifyingPreview) {
                qInfo("Prévia Qt: parcial=%d final=%d erro=%d", observedPartial, observedFinal, previewError);
                qApp->exit(observedPartial && observedFinal && !previewError ? 0 : 1);
            }
#endif
        });
        task->start();
    }
    void importPackage() {
        auto dir = QFileDialog::getExistingDirectory(this, "Importar pacote offline");
        if (dir.isEmpty())
            return;
        start->setEnabled(false);
        settingsPage->setEnabled(false);
        status("Verificando pacote offline");
        assetTask = QThread::create([this, dir] {
            try {
                auto cfg = importAssets(dir);
                QMetaObject::invokeMethod(this, [this, cfg] {
                    asr->setText(cfg["asr"].toString());
                    diar->setText(cfg["diar"].toString());
                    grammar->setText(cfg["grammar"].toString());
                    status("Pacote offline importado e hashes verificados");
                });
            } catch (const std::exception &e) {
                auto msg = QString::fromUtf8(e.what());
                QMetaObject::invokeMethod(this, [this, msg] { status(msg); });
            }
        });
        connect(assetTask, &QThread::finished, this, [this] {
            assetTask->deleteLater();
            assetTask = nullptr;
            start->setEnabled(true);
            settingsPage->setEnabled(true);
            if (finishRequested)
                close();
        });
        assetTask->start();
    }
    void closeEvent(QCloseEvent *event) override {
        if (task || assetTask) {
            finishRequested = true;
            control.stop = true;
            event->ignore();
            return;
        }
        try {
            persist();
        } catch (const std::exception &e) {
            status(QString::fromUtf8(e.what()));
        }
        event->accept();
    }

  public:
    Window() {
        setWindowTitle("Escutenus Live");
        resize(960, 730);
        setMinimumSize(680, 580);
        try {
            saved = loadSettings();
        } catch (const std::exception &e) {
            saveAllowed = false;
            diagnostic->appendPlainText(QString::fromUtf8(e.what()));
        }
        auto args = QCoreApplication::arguments();
        auto index = args.indexOf("--config");
        if (index >= 0) {
            QFile file(args.value(index + 1));
            if (file.open(QIODevice::ReadOnly) && file.size() < 128 * 1024) {
                auto cfg = QJsonDocument::fromJson(file.readAll());
                if (cfg.isObject())
                    saved = cfg.object();
                else
                    diagnostic->appendPlainText("Configuração fornecida inválida");
            } else
                diagnostic->appendPlainText("Configuração fornecida inacessível");
        }
        auto *central = new QWidget;
        auto *layout = new QVBoxLayout(central);
        layout->setContentsMargins(22, 16, 22, 16);
        auto *bar = new QHBoxLayout;
        auto *name = new QLabel("Escutenus Live");
        name->setObjectName("title");
        mode->setObjectName("mode");
        bar->addWidget(name);
        bar->addStretch();
        bar->addWidget(mode);
        layout->addLayout(bar);
        auto *tabs = new QTabWidget;
        layout->addWidget(tabs, 1);
        auto *live = new QWidget;
        auto *liveLayout = new QVBoxLayout(live);
        auto *form = new QGridLayout;
        source->addItem("Arquivo WAV", "wav");
        source->addItem("Áudio do sistema", "system");
        source->addItem("Blackmagic DeckLink · SDI", "decklink");
        source->setCurrentIndex(qMax(0, source->findData(saved["source"].toString())));
        form->addWidget(new QLabel("Fonte"), 0, 0);
        form->addWidget(source, 1, 0);
        form->addWidget(new QLabel("Dispositivo"), 0, 1);
        form->addWidget(device, 1, 1);
        form->addWidget(new QLabel("Canal"), 0, 2);
        form->addWidget(channel, 1, 2);
        auto *refresh = new QPushButton("Atualizar");
        form->addWidget(refresh, 1, 3);
        wav->setText(saved["wav"].toString());
        form->addWidget(picker(wav, "Áudio WAV (*.wav *.WAV)"), 2, 0, 1, 4);
        sourceBox = group("Entrada de áudio", form);
        liveLayout->addWidget(sourceBox);
        connect(refresh, &QPushButton::clicked, this, [this] { listDevices(); });
        connect(source, &QComboBox::currentIndexChanged, this, [this] { fillDevices(); });
        connect(device, &QComboBox::currentIndexChanged, this, [this] {
            for (auto &d : found)
                if (d.kind == source->currentData().toString() && d.id == device->currentData().toString())
                    channel->setMaximum(d.channels);
        });
        fillDevices();
        listDevices();
        channel->setValue(saved["channel"].toInt(1));
        auto *levels = new QHBoxLayout;
        meter->setRange(0, 100);
        meter->setTextVisible(false);
        meter->setMaximumHeight(10);
        levels->addWidget(signal);
        levels->addWidget(meter, 1);
        levels->addWidget(new QLabel("Atraso"));
        levels->addWidget(latency);
        levels->addWidget(new QLabel("Backend"));
        levels->addWidget(backend);
        levels->addWidget(new QLabel("Descartes"));
        levels->addWidget(drops);
        liveLayout->addLayout(levels);
        for (auto *edit : {preview, confirmed, diagnostic}) {
            edit->setReadOnly(true);
            edit->document()->setMaximumBlockCount(250);
        }
        preview->setMaximumHeight(86);
        confirmed->setObjectName("caption");
        liveLayout->addWidget(new QLabel("Texto provisório"));
        liveLayout->addWidget(preview);
        liveLayout->addWidget(new QLabel("Legenda confirmada"));
        liveLayout->addWidget(confirmed, 1);
        auto *actions = new QHBoxLayout;
        start->setObjectName("primary");
        auto *clear = new QPushButton("Limpar");
        for (auto *button : {start, send, stop, clear})
            actions->addWidget(button);
        actions->addStretch();
        liveLayout->addLayout(actions);
        tabs->addTab(live, "Operação");
        auto *options = new QWidget;
        auto *fields = new QFormLayout(options);
        fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        asr->setText(saved["asr"].toString());
        diar->setText(saved["diar"].toString());
        QString defaultGrammar =
            QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../share/escutenus-live/itn/pt");
        grammar->setText(saved["grammarPath"].toString(
            saved["grammar"].toString(QFileInfo::exists(defaultGrammar) ? defaultGrammar : QString())));
        fields->addRow("Modelo ASR", picker(asr, "Modelos (*.gguf)"));
        fields->addRow("Diarização (opcional)", picker(diar, "Modelos (*.gguf)"));
        fields->addRow("Gramáticas PT", picker(grammar, {}, true));
        fields->addRow("", itn);
        itn->setChecked(saved["enableItn"].toBool(!saved["grammar"].toString().isEmpty()));
        availability->setWordWrap(true);
        fields->addRow("Classes validadas", availability);
        auto *install = new QPushButton("Importar pacote offline…");
        fields->addRow("", install);
        connect(install, &QPushButton::clicked, this, [this] { importPackage(); });
        profile->addItems({"Baixa latência", "Maior contexto"});
        profile->setCurrentIndex(saved["profile"].toInt(1));
        fields->addRow("Perfil", profile);
        language->addItem("Português brasileiro", "pt-BR");
        language->addItem("Português de Portugal", "pt-PT");
        language->addItem("Automático", "auto");
        auto savedLanguage = saved["language"].toString("pt-BR");
        // The installed Nemotron prompt dictionary maps the legacy "pt" alias to pt-PT.
        if (savedLanguage == "pt")
            savedLanguage = "pt-PT";
        language->setCurrentIndex(qMax(0, language->findData(savedLanguage)));
        fields->addRow("Idioma", language);
        wait->setValue(saved["speakerWaitMs"].toInt(250));
        fields->addRow("Prazo para locutor", wait);
        host->setText(saved["host"].toString("127.0.0.1"));
        fields->addRow("Endereço do Evertz", host);
        port->setValue(saved["port"].toInt(23));
        fields->addRow("Porta TCP", port);
        service->setValue(saved["service"].toInt(1));
        rows->setValue(saved["rows"].toInt(2));
        fields->addRow("Serviço CC", service);
        fields->addRow("Linhas de roll-up", rows);
        age->setValue(saved["maxAgeMs"].toInt(10000) / 1000);
        fields->addRow("Validade da fila de envio", age);
        logs->setValue(saved["logRetention"].toInt(5));
        fields->addRow("Arquivos de log retidos", logs);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(options);
        settingsPage = scroll;
        tabs->addTab(scroll, "Configuração e instalação");
        tabs->addTab(diagnostic, "Diagnóstico");
        diagnostic->appendPlainText(
            QString("Escutenus Live %1 · %2\nLogs de operação sem transcrições · %3/logs")
                .arg(LIVE_VERSION, LIVE_COMMIT, dataDir()));
        auto *about = menuBar()->addAction("Sobre");
        connect(about, &QAction::triggered, this, [this] {
            QMessageBox::about(this, "Sobre o Escutenus Live",
                               QString("Escutenus Live %1\nGit %2\nLegendagem local em português brasileiro.")
                                   .arg(LIVE_VERSION, LIVE_COMMIT));
        });
        notice->setWordWrap(true);
        layout->addWidget(notice);
        setCentralWidget(central);
        lockSession(false);
        connect(start, &QPushButton::clicked, this, [this] { begin(); });
        connect(stop, &QPushButton::clicked, this, [this] {
            control.stop = true;
            mode->setText("ENCERRANDO");
        });
        connect(send, &QPushButton::clicked, this, [this] {
            control.send = true;
            send->setEnabled(false);
            mode->setText("CONECTANDO");
        });
        connect(clear, &QPushButton::clicked, this, [this] {
            control.clear = true;
            preview->clear();
            confirmed->clear();
        });
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this] { drain(); });
        timer->start(50);
#ifdef LIVE_UI_TESTS
        if (args.contains("--test-preview")) {
            verifyingPreview = true;
            saveAllowed = false;
            QTimer::singleShot(0, this, [this] { start->click(); });
        }
#endif
    }
};
} // namespace
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Escutenus Live");
    app.setOrganizationName("Escutenus");
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
        QWidget { background: #182329; color: #edf2ef; font-family: "Inter", "Segoe UI", sans-serif; font-size: 14px; }
        QLabel#title { font-size: 29px; font-weight: 650; }
        QLabel#mode { background: #25443f; color: #a9f0d0; padding: 7px 12px; border-radius: 4px; }
        QGroupBox { border: 1px solid #405057; margin-top: 12px; padding: 12px 5px 4px; }
        QGroupBox::title { subcontrol-origin: margin; left: 8px; }
        QLineEdit, QSpinBox, QComboBox, QPlainTextEdit { background: #101a20; border: 1px solid #495961; padding: 5px; border-radius: 3px; }
        QPlainTextEdit#caption { font-size: 22px; padding: 12px; }
        QPushButton, QTabBar::tab { background: #2c3c43; padding: 7px 12px; border: 1px solid #495961; border-radius: 3px; }
        QTabBar::tab:selected, QPushButton:hover { background: #3c5158; }
        QPushButton#primary { background: #a4ddc3; color: #14261e; }
        QPushButton:disabled { background: #233037; color: #899398; }
        QProgressBar { background: #39484f; border: 0; } QProgressBar::chunk { background: #83e5b5; }
    )");
    Window window;
    window.show();
    if (app.arguments().contains("--smoke-test"))
        QTimer::singleShot(250, &app, &QApplication::quit);
    return app.exec();
}
