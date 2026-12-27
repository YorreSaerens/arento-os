#include "builtinapps.h"
#include "taskmanager.h"
#include "icons.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QRegularExpression>
#include <QStandardPaths>
#include "appextras.h"
#include "apptools.h"
#include "asynctask.h"
#include "proapps3.h"
#include "asyncproc.h"
#include "network.h"
#include "security.h"
#include <QVBoxLayout>
#include <QTreeWidget>
#include <QSaveFile>
#include <QMessageBox>
#include <QMenu>
#include <QInputDialog>
#include <QHash>
#include <QDialogButtonBox>
#include <QDialog>
#include <QAction>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QSplitter>
#include <QScrollArea>
#include <QListWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QTextEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QUrlQuery>
#include <QFile>
#include <atomic>
#include <csignal>
#include <functional>
#include <memory>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QPointer>
#include <QSysInfo>

static QString commonAppQss(const QString &cls, bool dark)
{
    if (dark) {
        return QString(
            "%1 { background: #1c1c20; color: #f3f3f3; }"
            "QTableWidget, QListWidget, QTextEdit, QLineEdit, QComboBox { background: #26262c; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 6px; padding: 4px; }"
            "QHeaderView::section { background: #2c2c34; color: #e4e4e7; border: none; padding: 5px; }"
            "QPushButton { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 6px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; border-color: #60cdff; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
            "QWidget#card { background: #26262c; border: 1px solid #3c3c46; border-radius: 10px; }").arg(cls);
    }
    return QString(
        "%1 { background: #f3f3f6; color: #1a1a1a; }"
        "QTableWidget, QListWidget, QTextEdit, QLineEdit, QComboBox { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 4px; }"
        "QHeaderView::section { background: #ececf0; color: #1a1a1a; border: none; padding: 5px; }"
        "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; }"
        "QPushButton:hover { background: #0067c0; color: white; border-color: #0067c0; }"
        "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
        "QWidget#card { background: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }").arg(cls);
}

static QString playlistFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Afspeellijsten";
}

// ============================================================================
// 1. MediaPlayerApp (mpv embedded playback + playlist + subtitles + speed)
// ============================================================================
MediaPlayerApp::MediaPlayerApp(const QString &initialFile, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Mediaspeler");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(12, 10, 12, 10);
    vl->setSpacing(8);

    // Top toolbar
    auto *topBar = new QWidget(this);
    auto *top = new QHBoxLayout(topBar);
    top->setContentsMargins(0, 0, 0, 0);
    top->addWidget(new QLabel("<b style='font-size:15px;'>Mediaspeler</b>", this));
    top->addStretch();
    auto *addFileBtn = new QPushButton("+ Bestand(en)", this);
    auto *addDirBtn  = new QPushButton("+ Map", this);
    auto *subBtn     = new QPushButton("Ondertitels (.srt)", this);
    addFileBtn->setAccessibleName("Mediabestanden toevoegen");
    addDirBtn->setAccessibleName("Mediamap toevoegen");
    subBtn->setAccessibleName("Ondertitelbestand kiezen");
    top->addWidget(addFileBtn);
    top->addWidget(addDirBtn);
    top->addWidget(subBtn);
    auto *libBtn = new QPushButton("Bibliotheek", this);
    libBtn->setToolTip("Alles uit de mappen Muziek en Video's");
    auto *libMenu = new QMenu(libBtn);
    libBtn->setMenu(libMenu);
    connect(libMenu->addAction("Artiesten en albums…"), &QAction::triggered, this, &MediaPlayerApp::showLibrary);
    QAction *addAll = libMenu->addAction("Alles aan de afspeellijst toevoegen");
    auto *listsBtn = new QPushButton("Afspeellijsten", this);
    listsBtn->setObjectName("mediaPlaylists");
    auto *listsMenu = new QMenu(listsBtn);
    listsBtn->setMenu(listsMenu);
    connect(listsMenu, &QMenu::aboutToShow, this, [this, listsMenu] {
        listsMenu->clear();
        listsMenu->addAction("Deze lijst opslaan…", this, &MediaPlayerApp::savePlaylist)->setEnabled(!m_files.isEmpty());
        listsMenu->addAction("Afspeellijst openen…", this, [this] {
            const QString path = QFileDialog::getOpenFileName(this, "Afspeellijst openen", playlistFolder(), "Afspeellijsten (*.m3u *.m3u8)");
            if (!path.isEmpty())
                openPlaylist(path);
        });
        listsMenu->addSeparator();
        const auto saved = QDir(playlistFolder()).entryInfoList({"*.m3u8", "*.m3u"}, QDir::Files, QDir::Name);
        for (const QFileInfo &file : saved)
            listsMenu->addAction(file.completeBaseName(), this, [this, path = file.absoluteFilePath()] { openPlaylist(path); });
        if (saved.isEmpty())
            listsMenu->addAction("Nog geen afspeellijsten")->setEnabled(false);
    });
    auto *eqBtn = new QPushButton("Equalizer", this);
    for (QPushButton *b : {libBtn, listsBtn})
        b->setStyleSheet("padding-right: 24px;"); // room for the arrow
    top->addWidget(libBtn);
    top->addWidget(listsBtn);
    top->addWidget(eqBtn);
    connect(eqBtn, &QPushButton::clicked, this, [this] {
        AppExtras::showEqualizer(this, [this](const QString &filter) {
            const QJsonObject message{{"command", QJsonArray{"af", "set", filter}}};
            sendMpvIpc(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
        });
    });
    connect(addAll, &QAction::triggered, this, [this] {
        const QStringList dirs{QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
                               QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)};
        AsyncTask::run(this, [dirs] { return ProApps3::scanMediaLibrary(dirs); }, [this](const QList<ProApps3::MediaLibraryItem> &items) {
            int added = 0;
            for (const auto &item : items) {
                if (m_files.contains(item.filePath))
                    continue;
                addPath(item.filePath, item.title, item.albumArtPath);
                ++added;
            }
            m_nowPlaying->setText(QString("%1 nummers en video's toegevoegd").arg(added));
        });
    });
    vl->addWidget(topBar);

    // Main split: Video Surface + Playlist
    auto *split = new QSplitter(Qt::Horizontal, this);

    m_videoSurface = new QWidget(split);
    m_videoSurface->setAttribute(Qt::WA_NativeWindow);
    m_videoSurface->setMinimumSize(460, 300);
    m_videoSurface->setStyleSheet("background: #09090b; border-radius: 8px;");
    auto *vsl = new QVBoxLayout(m_videoSurface);
    m_videoOverlay = new QLabel("Sleep of open een video- of audiobestand om af te spelen.\nOndersteunt MP4, MKV, WebM, MP3, FLAC, OGG & .srt/.vtt ondertitels.", m_videoSurface);
    m_videoOverlay->setAlignment(Qt::AlignCenter);
    m_videoOverlay->setStyleSheet("color: #a1a1aa; font-size: 13px; background: transparent;");
    vsl->addWidget(m_videoOverlay);

    auto *rightPane = new QWidget(split);
    auto *rpl = new QVBoxLayout(rightPane);
    rpl->setContentsMargins(6, 0, 0, 0);
    rpl->setSpacing(6);
    rpl->addWidget(new QLabel("<b>Afspeellijst</b>", rightPane));
    m_playlist = new QListWidget(rightPane);
    m_playlist->setAccessibleName("Afspeellijst");
    rpl->addWidget(m_playlist, 1);
    auto *clearBtn = new QPushButton("Lijst wissen", rightPane);
    rpl->addWidget(clearBtn);

    split->addWidget(m_videoSurface);
    split->addWidget(rightPane);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    vl->addWidget(split, 1);

    // Transport controls
    auto *ctrl = new QHBoxLayout();
    auto *prevBtn = new QPushButton(this);
    prevBtn->setObjectName("mediaPrevious");
    prevBtn->setToolTip("Vorige");
    m_playPauseBtn = new QPushButton("Afspelen", this);
    m_playPauseBtn->setObjectName("primaryBtn");
    auto *stopBtn = new QPushButton("Stop", this);
    auto *nextBtn = new QPushButton(this);
    nextBtn->setObjectName("mediaNext");
    nextBtn->setToolTip("Volgende");
    prevBtn->setAccessibleName("Vorige nummer");
    m_playPauseBtn->setAccessibleName("Afspelen of pauzeren");
    stopBtn->setAccessibleName("Stoppen");
    nextBtn->setAccessibleName("Volgende nummer");

    m_loopChk = new QCheckBox("Herhalen", this);
    m_speedCombo = new QComboBox(this);
    m_speedCombo->addItems({"0.5x", "0.75x", "1.0x", "1.25x", "1.5x", "2.0x"});
    m_speedCombo->setCurrentText("1.0x");
    m_speedCombo->setFixedWidth(74);

    ctrl->addWidget(prevBtn);
    ctrl->addWidget(m_playPauseBtn);
    ctrl->addWidget(stopBtn);
    ctrl->addWidget(nextBtn);
    ctrl->addSpacing(10);
    auto *volumeText = new QLabel("Volume:", this);
    ctrl->addWidget(volumeText);
    m_volSlider = new QSlider(Qt::Horizontal, this);
    m_volSlider->setRange(0, 100);
    m_volSlider->setValue(85);
    m_volSlider->setFixedWidth(110);
    ctrl->addWidget(m_volSlider);
    ctrl->addWidget(m_speedCombo);
    ctrl->addWidget(m_loopChk);
    ctrl->addStretch();
    auto *miniBtn = new QPushButton("Miniweergave", this);
    miniBtn->setObjectName("mediaMini");
    miniBtn->setCheckable(true);
    miniBtn->setToolTip("Een klein venster boven de andere vensters");
    ctrl->addWidget(miniBtn);
    connect(miniBtn, &QPushButton::toggled, this, &MediaPlayerApp::setMini);
    vl->addLayout(ctrl);
    m_fullOnly = {topBar, rightPane, stopBtn, volumeText, m_volSlider, m_speedCombo, m_loopChk};

    connect(m_volSlider, &QSlider::valueChanged, this, [this](int val) {
        sendMpvIpc(QString("{\"command\":[\"set_property\",\"volume\",%1]}\n").arg(val).toUtf8());
    });
    connect(m_speedCombo, &QComboBox::currentTextChanged, this, [this](const QString &txt) {
        QString sp = txt;
        sp.remove('x');
        bool ok = false;
        const double d = sp.toDouble(&ok);
        if (ok && d > 0.0)
            sendMpvIpc(QString("{\"command\":[\"set_property\",\"speed\",%1]}\n").arg(d, 0, 'f', 2).toUtf8());
    });

    auto *foot = new QHBoxLayout();
    m_nowPlaying = new QLabel("Klaar", this);
    m_nowPlaying->setStyleSheet("font-size: 11px; color: #71717a;");
    m_subLbl = new QLabel("Ondertitels: geen", this);
    m_subLbl->setStyleSheet("font-size: 11px; color: #71717a;");
    foot->addWidget(m_nowPlaying, 1);
    foot->addWidget(m_subLbl);
    m_fullOnly << m_subLbl;
    vl->addLayout(foot);

    connect(addFileBtn, &QPushButton::clicked, this, &MediaPlayerApp::addFiles);
    connect(addDirBtn,  &QPushButton::clicked, this, &MediaPlayerApp::addFolder);
    connect(subBtn,     &QPushButton::clicked, this, &MediaPlayerApp::selectSubtitle);
    connect(clearBtn,   &QPushButton::clicked, this, [this] {
        stopPlayback();
        m_files.clear();
        m_playlist->clear();
        m_curIdx = -1;
        m_nowPlaying->setText("Afspeellijst gewist");
    });
    connect(m_playlist, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) {
        playIndex(m_playlist->row(it));
    });
    connect(m_playPauseBtn, &QPushButton::clicked, this, &MediaPlayerApp::togglePause);
    connect(stopBtn, &QPushButton::clicked, this, &MediaPlayerApp::stopPlayback);
    connect(prevBtn, &QPushButton::clicked, this, [this] {
        if (!m_files.isEmpty()) playIndex((m_curIdx - 1 + m_files.size()) % m_files.size());
    });
    connect(nextBtn, &QPushButton::clicked, this, [this] {
        if (!m_files.isEmpty()) playIndex((m_curIdx + 1) % m_files.size());
    });

    setDarkTheme(false);
    if (!initialFile.isEmpty())
        openMediaFile(initialFile);
}

void MediaPlayerApp::addPath(const QString &path, const QString &title, const QString &cover)
{
    m_files << path;
    auto *row = new QListWidgetItem(title.isEmpty() ? QFileInfo(path).fileName() : title, m_playlist);
    row->setToolTip(path);
    if (!cover.isEmpty())
        row->setIcon(QIcon(cover));
}

void MediaPlayerApp::savePlaylist()
{
    bool ok = false;
    QString name = QInputDialog::getText(this, "Afspeellijst opslaan", "Naam van de afspeellijst:", QLineEdit::Normal, "Mijn lijst", &ok).trimmed();
    static const QRegularExpression notInNames("[/\\\\:*?\"<>|]");
    name.remove(notInNames);
    if (!ok || name.isEmpty() || name.startsWith('.'))
        return;
    QDir().mkpath(playlistFolder());
    const QString path = playlistFolder() + '/' + name + ".m3u8";
    if (QFileInfo::exists(path)
        && QMessageBox::question(this, "Afspeellijst opslaan", QString("De lijst \"%1\" bestaat al. Vervangen?").arg(name)) != QMessageBox::Yes)
        return;
    QSaveFile file(path);
    const QByteArray data = AppTools::writePlaylist(m_files);
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    m_nowPlaying->setText(saved ? "Afspeellijst opgeslagen: " + name : QString("De afspeellijst kan niet worden opgeslagen."));
}

void MediaPlayerApp::openPlaylist(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024)
        return;
    stopPlayback();
    m_files.clear();
    m_playlist->clear();
    m_curIdx = -1;
    int missing = 0;
    const QStringList paths = AppTools::readPlaylist(file.readAll(), QFileInfo(path).absolutePath());
    for (const QString &p : paths) {
        if (QFileInfo::exists(p))
            addPath(p);
        else
            ++missing;
    }
    playIndex(0);
    if (missing > 0)
        m_nowPlaying->setText(QString("%1 bestanden uit deze lijst zijn er niet meer.").arg(missing));
}

void MediaPlayerApp::setMini(bool on)
{
    for (QWidget *w : std::as_const(m_fullOnly))
        w->setVisible(!on);
    m_videoSurface->setMinimumSize(on ? QSize(200, 112) : QSize(460, 300));
    AppTools::keepOnTop(this, on); // without it the player is still small
    QWidget *win = window();
    if (win->inherits("Desktop"))
        return;
    if (on) {
        m_fullSize = win->size();
        win->resize(380, 290);
    } else if (m_fullSize.isValid()) {
        win->resize(m_fullSize);
    }
}

namespace {
struct Track {
    QString path, title, cover;
    AppTools::MediaTags tags;
};

// Runs outside the window. The tags are remembered, so only new files take time.
QList<Track> readLibrary(const QStringList &dirs, const std::atomic_bool &stopped)
{
    const QString cacheFile = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/muziek.json";
    QFile old(cacheFile);
    const QJsonObject known = old.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(old.readAll()).object() : QJsonObject();
    QJsonObject fresh;
    QList<Track> all;
    const bool canRead = !QStandardPaths::findExecutable("ffprobe").isEmpty();
    for (const auto &item : ProApps3::scanMediaLibrary(dirs)) {
        if (stopped)
            return {};
        if (item.isVideo)
            continue;
        const QString key = item.filePath + '|' + QString::number(QFileInfo(item.filePath).lastModified().toSecsSinceEpoch());
        QByteArray json = known[key].toString().toUtf8();
        if (json.isEmpty() && canRead) {
            QProcess probe;
            probe.start("ffprobe", {"-v", "error", "-show_entries", "format_tags=artist,album,title:stream_tags=artist,album,title", "-of", "json", "file:" + item.filePath});
            if (probe.waitForFinished(5000))
                json = probe.readAllStandardOutput();
            else
                probe.kill();
        }
        if (!json.isEmpty())
            fresh[key] = QString::fromUtf8(json);
        Track t{item.filePath, item.title, item.albumArtPath, AppTools::parseMediaTags(json)};
        if (!t.tags.title.isEmpty())
            t.title = t.tags.title;
        all << t;
    }
    QDir().mkpath(QFileInfo(cacheFile).absolutePath());
    QSaveFile out(cacheFile);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(fresh).toJson(QJsonDocument::Compact));
        out.commit();
    }
    return all;
}
} // namespace

void MediaPlayerApp::showLibrary()
{
    auto *dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setObjectName("mediaLibrary");
    dlg->setWindowTitle("Muziekbibliotheek");
    dlg->resize(520, 520);
    auto *vl = new QVBoxLayout(dlg);
    auto *search = new QLineEdit(dlg);
    search->setPlaceholderText("Zoek een artiest, album of nummer");
    search->setAccessibleName("Zoeken in de bibliotheek");
    auto *tree = new QTreeWidget(dlg);
    tree->setObjectName("mediaLibraryTree");
    tree->setHeaderHidden(true);
    auto *status = new QLabel("Je muziek wordt gelezen...", dlg);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QPushButton *add = buttons->addButton("Toevoegen", QDialogButtonBox::ActionRole);
    QPushButton *play = buttons->addButton("Afspelen", QDialogButtonBox::ActionRole);
    vl->addWidget(search);
    vl->addWidget(tree, 1);
    vl->addWidget(status);
    vl->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    // A whole artist or album is added in one go
    const auto addChosen = [this, tree, status](bool playNow) {
        const int first = int(m_files.size());
        std::function<void(const QTreeWidgetItem *)> collect = [&](const QTreeWidgetItem *item) {
            if (item->childCount() == 0 && !item->isHidden())
                addPath(item->data(0, Qt::UserRole).toString(), item->text(0), item->data(0, Qt::UserRole + 1).toString());
            for (int i = 0; i < item->childCount(); ++i)
                collect(item->child(i));
        };
        if (const QTreeWidgetItem *item = tree->currentItem())
            collect(item);
        const int count = int(m_files.size()) - first;
        status->setText(count > 0 ? QString("%1 nummers toegevoegd").arg(count) : QString("Kies eerst een artiest, album of nummer."));
        if (playNow && count > 0)
            playIndex(first);
    };
    connect(add, &QPushButton::clicked, dlg, [addChosen] { addChosen(false); });
    connect(play, &QPushButton::clicked, dlg, [addChosen] { addChosen(true); });
    connect(tree, &QTreeWidget::itemDoubleClicked, dlg, [addChosen](QTreeWidgetItem *item) {
        if (item->childCount() == 0)
            addChosen(true);
    });
    connect(search, &QLineEdit::textChanged, dlg, [tree](const QString &typed) {
        std::function<bool(QTreeWidgetItem *, bool)> filter = [&](QTreeWidgetItem *item, bool above) {
            const bool here = above || item->text(0).contains(typed.trimmed(), Qt::CaseInsensitive);
            bool any = here;
            for (int i = 0; i < item->childCount(); ++i)
                any = filter(item->child(i), here) || any;
            item->setHidden(!any);
            if (!typed.trimmed().isEmpty() && any && item->childCount() > 0)
                item->setExpanded(true);
            return any;
        };
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            filter(tree->topLevelItem(i), false);
    });
    dlg->open();
    // Closing the window or the app does not wait for a large collection
    auto stopped = std::make_shared<std::atomic_bool>(false);
    connect(dlg, &QObject::destroyed, qApp, [stopped] { *stopped = true; });
    connect(qApp, &QCoreApplication::aboutToQuit, dlg, [stopped] { *stopped = true; });
    AsyncTask::run(dlg, [stopped, dir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation)] { return readLibrary({dir}, *stopped); }, [tree, status](const QList<Track> &tracks) {
        QHash<QString, QTreeWidgetItem *> artists, albums;
        for (const Track &t : tracks) {
            const QString artist = t.tags.artist.isEmpty() ? QString("Onbekende artiest") : t.tags.artist;
            const QString album = t.tags.album.isEmpty() ? QString("Onbekend album") : t.tags.album;
            QTreeWidgetItem *&a = artists[artist];
            if (!a)
                a = new QTreeWidgetItem(tree, {artist});
            QTreeWidgetItem *&b = albums[artist + '\n' + album];
            if (!b) {
                b = new QTreeWidgetItem(a, {album});
                if (!t.cover.isEmpty())
                    b->setIcon(0, QIcon(t.cover));
            }
            auto *item = new QTreeWidgetItem(b, {t.title});
            item->setData(0, Qt::UserRole, t.path);
            item->setData(0, Qt::UserRole + 1, t.cover);
        }
        tree->sortItems(0, Qt::AscendingOrder);
        status->setText(tracks.isEmpty() ? QString("Er staat nog geen muziek in de map Muziek.")
                                         : QString("%1 artiesten, %2 albums, %3 nummers").arg(artists.size()).arg(albums.size()).arg(tracks.size()));
    });
}

MediaPlayerApp::~MediaPlayerApp()
{
    stopPlayback();
}

void MediaPlayerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("MediaPlayerApp", dark));
    const QColor ink(dark ? "#f3f3f3" : "#1a1a1a");
    if (auto *b = findChild<QPushButton *>("mediaPrevious"))
        b->setIcon(WinIcons::fluentGlyph("previous", 18, ink));
    if (auto *b = findChild<QPushButton *>("mediaNext"))
        b->setIcon(WinIcons::fluentGlyph("next", 18, ink));
}

void MediaPlayerApp::openMediaFile(const QString &path)
{
    if (!QFileInfo::exists(path)) return;
    if (path.endsWith(".m3u", Qt::CaseInsensitive) || path.endsWith(".m3u8", Qt::CaseInsensitive)) {
        openPlaylist(path);
        return;
    }
    addPath(path);
    playIndex(m_files.size() - 1);
}

void MediaPlayerApp::addFiles()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QStringList chosen = QFileDialog::getOpenFileNames(this, "Mediabestanden toevoegen", dir,
        "Media (*.mp4 *.mkv *.webm *.avi *.mov *.mp3 *.flac *.ogg *.wav *.m4a);;Alle bestanden (*)");
    for (const QString &p : chosen) {
        addPath(p);
    }
    if (m_curIdx < 0 && !m_files.isEmpty())
        playIndex(0);
}

void MediaPlayerApp::addFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, "Mediamap kiezen",
        QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    if (dir.isEmpty()) return;
    const QStringList filters = {"*.mp4", "*.mkv", "*.webm", "*.avi", "*.mp3", "*.flac", "*.ogg", "*.wav", "*.m4a"};
    for (const QFileInfo &fi : QDir(dir).entryInfoList(filters, QDir::Files, QDir::Name)) {
        addPath(fi.absoluteFilePath());
    }
    if (m_curIdx < 0 && !m_files.isEmpty())
        playIndex(0);
}

void MediaPlayerApp::selectSubtitle()
{
    const QString p = QFileDialog::getOpenFileName(this, "Ondertitelbestand kiezen", QDir::homePath(),
        "Ondertitels (*.srt *.vtt *.ass *.sub)");
    if (p.isEmpty()) return;
    m_subFile = p;
    m_subLbl->setText("Ondertitels: " + QFileInfo(p).fileName());
    if (m_curIdx >= 0 && m_playerProc && m_playerProc->state() == QProcess::Running)
        playIndex(m_curIdx);
}

void MediaPlayerApp::sendMpvIpc(const QByteArray &jsonLine)
{
    if (m_ipcSocket.isEmpty() || !m_playerProc || m_playerProc->state() != QProcess::Running)
        return;
    const QByteArray pathBytes = QFile::encodeName(m_ipcSocket);
    struct sockaddr_un addr{};
    if (pathBytes.isEmpty() || static_cast<size_t>(pathBytes.size()) >= sizeof(addr.sun_path))
        return;
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, pathBytes.constData(), static_cast<size_t>(pathBytes.size()) + 1);
    if (::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) == 0) {
        const ssize_t written = ::write(fd, jsonLine.constData(), static_cast<size_t>(jsonLine.size()));
        Q_UNUSED(written);
    }
    ::close(fd);
}

void MediaPlayerApp::stopPlayback()
{
    if (m_playerProc) {
        m_playerProc->disconnect(this);
        if (m_playerProc->state() != QProcess::NotRunning) {
            // Resume stopped process before SIGTERM so it does not hang until kill()
            if (m_paused && m_playerProc->processId() > 0)
                ::kill(static_cast<pid_t>(m_playerProc->processId()), SIGCONT);
            m_playerProc->terminate();
            if (!m_playerProc->waitForFinished(600))
                m_playerProc->kill();
        }
        m_playerProc->deleteLater();
        m_playerProc = nullptr;
    }
    if (!m_ipcSocket.isEmpty()) {
        QFile::remove(m_ipcSocket);
        m_ipcSocket.clear();
    }
    m_paused = false;
    if (m_playPauseBtn) m_playPauseBtn->setText("Afspelen");
    if (m_videoOverlay) m_videoOverlay->show();
}

void MediaPlayerApp::togglePause()
{
    if (!m_playerProc || m_playerProc->state() != QProcess::Running) {
        if (!m_files.isEmpty())
            playIndex(m_curIdx >= 0 ? m_curIdx : 0);
        return;
    }
    m_paused = !m_paused;
    if (!m_ipcSocket.isEmpty()) {
        sendMpvIpc(QString("{\"command\":[\"set_property\",\"pause\",%1]}\n")
                       .arg(m_paused ? "true" : "false").toUtf8());
    } else if (m_playerProc->processId() > 0) {
        ::kill(static_cast<pid_t>(m_playerProc->processId()), m_paused ? SIGSTOP : SIGCONT);
    }
    m_playPauseBtn->setText(m_paused ? "Hervatten" : "Pauze");
}

void MediaPlayerApp::playIndex(int idx)
{
    if (idx < 0 || idx >= m_files.size()) return;
    stopPlayback();
    m_curIdx = idx;
    m_playlist->setCurrentRow(idx);
    const QString file = m_files[idx];

    const bool hasMpv = !QStandardPaths::findExecutable("mpv").isEmpty();
    const bool hasFfplay = !QStandardPaths::findExecutable("ffplay").isEmpty();
    const bool hasVlc = !QStandardPaths::findExecutable("vlc").isEmpty();

    if (!hasMpv && !hasFfplay && !hasVlc) {
        m_nowPlaying->setText("Installeer 'mpv' of 'vlc' (via Arento Store) om media af te spelen.");
        return;
    }

    m_videoOverlay->hide();
    m_playerProc = new QProcess(this);
    const QString speed = m_speedCombo->currentText().remove('x');
    if (hasMpv) {
        const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        const QString sockDir = runtimeDir.isEmpty() ? QDir::tempPath() : runtimeDir;
        m_ipcSocket = QDir(sockDir).filePath(
            QString("arento-mpv-%1-%2.sock").arg(static_cast<qulonglong>(::getpid()))
                                            .arg(reinterpret_cast<quintptr>(this), 0, 16));
        QFile::remove(m_ipcSocket);
        QStringList args = {
            QString("--wid=%1").arg(static_cast<qulonglong>(m_videoSurface->winId())),
            QString("--volume=%1").arg(m_volSlider->value()),
            QString("--speed=%1").arg(speed),
            "--input-ipc-server=" + m_ipcSocket,
            "--no-terminal"
        };
        if (!m_subFile.isEmpty())
            args << ("--sub-file=" + m_subFile);
        if (const QString eq = AppExtras::savedEqualizerFilter(); !eq.isEmpty())
            args << "--af=" + eq;
        args << "--" << file;
        m_playerProc->start("mpv", args);
    } else if (hasFfplay) {
        static const QStringList audioExts = {"mp3", "flac", "ogg", "wav", "m4a", "aac", "opus", "wma"};
        QStringList args = {"-autoexit"};
        if (audioExts.contains(QFileInfo(file).suffix().toLower()))
            args << "-nodisp";
        args << "--" << file;
        m_playerProc->start("ffplay", args);
    } else {
        m_playerProc->start("vlc", {"--play-and-exit", "--", file});
    }

    m_playPauseBtn->setText("Pauze");
    m_nowPlaying->setText("Nu afspelen: " + QFileInfo(file).fileName());
    connect(m_playerProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0) {
            m_playPauseBtn->setText("Afspelen");
            m_videoOverlay->show();
            m_nowPlaying->setText(QString("Afspelen mislukt (foutcode %1).").arg(code));
            return;
        }
        if (m_loopChk->isChecked() && m_curIdx >= 0) {
            playIndex(m_curIdx);
        } else if (m_curIdx + 1 < m_files.size()) {
            playIndex(m_curIdx + 1);
        } else {
            m_playPauseBtn->setText("Afspelen");
            m_videoOverlay->show();
            m_nowPlaying->setText("Afspelen voltooid.");
        }
    });
}

// ============================================================================
// 2. ServicesApp (services.msc equivalent for systemd)
// ============================================================================
ServicesApp::ServicesApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Services");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:15px;'>Services</b>  <span style='font-size:11px; color:#71717a;'>Lokaal</span>", this));
    top->addStretch();
    m_stateFilter = new QComboBox(this);
    m_stateFilter->addItems({"Alle statussen", "Actief", "Mislukt", "Gestopt"});
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Filter service...");
    m_search->setFixedWidth(200);
    auto *refBtn = new QPushButton("Vernieuwen", this);
    top->addWidget(m_stateFilter);
    top->addWidget(m_search);
    top->addWidget(refBtn);
    vl->addLayout(top);

    auto *actRow = new QHBoxLayout();
    auto *startBtn   = new QPushButton("Starten", this);
    auto *stopBtn    = new QPushButton("Stoppen", this);
    auto *restartBtn = new QPushButton("Herstarten", this);
    auto *enableBtn  = new QPushButton("Autostart aan", this);
    auto *disableBtn = new QPushButton("Autostart uit", this);
    startBtn->setObjectName("primaryBtn");
    actRow->addWidget(startBtn);
    actRow->addWidget(stopBtn);
    actRow->addWidget(restartBtn);
    actRow->addSpacing(12);
    actRow->addWidget(enableBtn);
    actRow->addWidget(disableBtn);
    actRow->addStretch();
    vl->addLayout(actRow);

    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels({"Service", "Status", "Opstarttype", "Beschrijving"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    vl->addWidget(m_table, 1);

    m_status = new QLabel("Services ophalen...", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(refBtn,     &QPushButton::clicked, this, &ServicesApp::refreshServices);
    connect(startBtn,   &QPushButton::clicked, this, [this] { runServiceAction("start", "Service starten"); });
    connect(stopBtn,    &QPushButton::clicked, this, [this] { runServiceAction("stop", "Service stoppen"); });
    connect(restartBtn, &QPushButton::clicked, this, [this] { runServiceAction("restart", "Service herstarten"); });
    connect(enableBtn,  &QPushButton::clicked, this, [this] { runServiceAction("enable", "Autostart inschakelen"); });
    connect(disableBtn, &QPushButton::clicked, this, [this] { runServiceAction("disable", "Autostart uitschakelen"); });
    connect(m_search,   &QLineEdit::textChanged, this, [this](const QString &) { applyFilter(); });
    connect(m_stateFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { applyFilter(); });

    setDarkTheme(false);
    refreshServices();
}

void ServicesApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("ServicesApp", dark));
}

QList<ServicesApp::ServiceUnit> ServicesApp::parseSystemctlUnits(const QString &output)
{
    QList<ServiceUnit> out;
    for (const QString &raw : output.split('\n', Qt::SkipEmptyParts)) {
        const QString ln = raw.trimmed();
        if (ln.isEmpty() || !ln.contains(".service")) continue;
        // Strip optional leading status glyph (e.g. '●')
        QString clean = ln;
        if (!clean.front().isLetterOrNumber() && clean.front() != '-')
            clean = clean.mid(1).trimmed();
        const QStringList parts = clean.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (parts.size() < 4) continue;
        ServiceUnit u;
        u.name = parts[0];
        u.loadState = parts[1];
        u.activeState = parts[2];
        u.subState = parts[3];
        u.description = parts.mid(4).join(' ');
        out.append(u);
    }
    return out;
}

QString ServicesApp::startTypeLabel(const QString &state)
{
    if (state.startsWith("enabled")) return "Automatisch";
    if (state == "disabled" || state == "static" || state == "indirect" || state == "generated" || state == "transient") return "Handmatig";
    if (state.startsWith("masked")) return "Uitgeschakeld";
    return QString();
}

void ServicesApp::refreshServices()
{
    m_status->setText("Services ophalen...");
    QPointer<ServicesApp> self(this);
    AsyncProc::run("systemctl", {"list-units", "--type=service", "--all", "--no-pager", "--no-legend"}, this,
                   [self](int, const QString &out, const QString &) {
        if (!self) return;
        const QList<ServiceUnit> units = parseSystemctlUnits(out);
        AsyncProc::run("systemctl", {"list-unit-files", "--type=service", "--no-pager", "--no-legend"}, self, [self, units](int, const QString &files, const QString &) {
            if (!self) return;
            QHash<QString, QString> types;
            for (const QString &line : files.split('\n', Qt::SkipEmptyParts)) {
                const QStringList parts = line.simplified().split(' ');
                types.insert(parts.value(0), parts.value(1));
            }
            self->m_units = units;
            for (ServiceUnit &u : self->m_units) {
                const qsizetype at = u.name.indexOf('@'); // getty@tty1.service comes from getty@.service
                u.startType = types.value(u.name, at < 0 ? QString() : types.value(u.name.left(at) + "@.service"));
            }
            self->applyFilter();
        });
    });
}

void ServicesApp::applyFilter()
{
    const QString q = m_search->text().trimmed().toLower();
    const int mode = m_stateFilter->currentIndex();
    m_table->setRowCount(0);
    int shown = 0;
    for (const auto &u : m_units) {
        if (mode == 1 && u.activeState != "active") continue;
        if (mode == 2 && u.activeState != "failed") continue;
        if (mode == 3 && u.activeState != "inactive") continue;
        if (!q.isEmpty() && !u.name.toLower().contains(q) && !u.description.toLower().contains(q))
            continue;
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(u.name));
        auto *stItem = new QTableWidgetItem(TaskManager::serviceStatusLabel(u.activeState, u.subState));
        if (u.activeState == "active") stItem->setForeground(QColor("#16a34a"));
        else if (u.activeState == "failed") stItem->setForeground(QColor("#ef4444"));
        m_table->setItem(row, 1, stItem);
        m_table->setItem(row, 2, new QTableWidgetItem(startTypeLabel(u.startType)));
        m_table->setItem(row, 3, new QTableWidgetItem(u.description));
        ++shown;
    }
    m_status->setText(QString("%1 van %2 services weergegeven").arg(shown).arg(m_units.size()));
}

QString ServicesApp::selectedUnit() const
{
    const int row = m_table->currentRow();
    if (row < 0 || !m_table->item(row, 0)) return QString();
    return m_table->item(row, 0)->text();
}

void ServicesApp::runServiceAction(const QString &action, const QString &label)
{
    const QString unit = selectedUnit();
    if (unit.isEmpty()) {
        m_status->setText("Selecteer eerst een service in de lijst.");
        return;
    }
    QPointer<ServicesApp> self(this);
    const bool ok = Security::runElevatedCommand(label + ": " + unit, "systemctl", {action, unit}, this);
    if (!self) return;
    if (ok) {
        m_status->setText(QString("Actie '%1' uitgevoerd op %2.").arg(action, unit));
        refreshServices();
    } else {
        m_status->setText("Actie geannuleerd of mislukt.");
    }
}

// ============================================================================
// 3. RdpClientApp (mstsc / xfreerdp with saved profiles)
// ============================================================================
RdpClientApp::RdpClientApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Verbinding met extern bureaublad");
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 12);
    outer->setSpacing(14);

    // Left: saved connections
    auto *left = new QVBoxLayout();
    left->addWidget(new QLabel("<b>Opgeslagen verbindingen</b>", this));
    m_profileList = new QListWidget(this);
    m_profileList->setFixedWidth(210);
    auto *delBtn = new QPushButton("Verwijderen", this);
    left->addWidget(m_profileList, 1);
    left->addWidget(delBtn);
    outer->addLayout(left);

    // Right: connection form
    auto *right = new QVBoxLayout();
    right->addWidget(new QLabel("<b style='font-size:15px;'>Externe bureaubladverbinding</b>", this));

    auto *form = new QFormLayout();
    m_nameEdit   = new QLineEdit(this); m_nameEdit->setPlaceholderText("bijv. Kantoor-PC");
    m_hostEdit   = new QLineEdit(this); m_hostEdit->setPlaceholderText("192.168.1.50 of server.local");
    m_portEdit   = new QLineEdit("3389", this);
    m_userEdit   = new QLineEdit(this); m_userEdit->setPlaceholderText("Gebruikersnaam");
    m_domainEdit = new QLineEdit(this); m_domainEdit->setPlaceholderText("(Optioneel domein)");
    m_resCombo   = new QComboBox(this);
    m_resCombo->addItems({"1280x720", "1600x900", "1920x1080", "Volledig scherm"});
    m_audioChk   = new QCheckBox("Geluid doorsturen naar deze pc", this); m_audioChk->setChecked(true);
    m_clipChk    = new QCheckBox("Klembord delen", this); m_clipChk->setChecked(true);

    form->addRow("Profielnaam:", m_nameEdit);
    form->addRow("Computer / IP:", m_hostEdit);
    form->addRow("Poort:", m_portEdit);
    form->addRow("Gebruikersnaam:", m_userEdit);
    form->addRow("Domein:", m_domainEdit);
    form->addRow("Resolutie:", m_resCombo);
    right->addLayout(form);
    right->addWidget(m_audioChk);
    right->addWidget(m_clipChk);

    auto *btns = new QHBoxLayout();
    auto *saveBtn = new QPushButton("Profiel opslaan", this);
    auto *connBtn = new QPushButton("Verbinden", this);
    connBtn->setObjectName("primaryBtn");
    btns->addWidget(saveBtn);
    btns->addStretch();
    btns->addWidget(connBtn);
    right->addLayout(btns);

    m_status = new QLabel("Klaar om verbinding te maken.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    right->addWidget(m_status);
    right->addStretch();
    outer->addLayout(right, 1);

    connect(saveBtn, &QPushButton::clicked, this, [this] {
        RdpProfile p = currentFormProfile();
        if (p.host.isEmpty()) { m_status->setText("Vul een hostnaam of IP-adres in."); return; }
        if (p.name.isEmpty()) p.name = p.host;
        m_profiles.append(p);
        saveProfiles();
        m_status->setText("Profiel '" + p.name + "' opgeslagen.");
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const int row = m_profileList->currentRow();
        if (row >= 0 && row < m_profiles.size()) {
            m_profiles.removeAt(row);
            saveProfiles();
        }
    });
    connect(m_profileList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= m_profiles.size()) return;
        const auto &p = m_profiles[row];
        m_nameEdit->setText(p.name);
        m_hostEdit->setText(p.host);
        m_portEdit->setText(QString::number(p.port));
        m_userEdit->setText(p.user);
        m_domainEdit->setText(p.domain);
        m_resCombo->setCurrentText(p.resolution);
        m_audioChk->setChecked(p.audio);
        m_clipChk->setChecked(p.clipboard);
    });
    connect(connBtn, &QPushButton::clicked, this, &RdpClientApp::connectCurrent);

    setDarkTheme(false);
    loadProfiles();
}

void RdpClientApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("RdpClientApp", dark));
}

QStringList RdpClientApp::buildFreerdpArgs(const RdpProfile &p)
{
    QStringList args;
    const int safePort = (p.port >= 1 && p.port <= 65535) ? p.port : 3389;
    const QString formattedHost = (p.host.contains(':') && !p.host.startsWith('['))
                                      ? QString("[%1]").arg(p.host)
                                      : p.host;
    args << QString("/v:%1:%2").arg(formattedHost).arg(safePort);
    if (!p.user.isEmpty()) args << ("/u:" + p.user);
    if (!p.domain.isEmpty()) args << ("/d:" + p.domain);
    if (p.resolution == "Volledig scherm") args << "/f";
    else args << ("/size:" + p.resolution);
    if (p.audio) args << "/sound";
    if (p.clipboard) args << "+clipboard";
    args << "/dynamic-resolution" << "/cert:tofu";
    return args;
}

RdpClientApp::RdpProfile RdpClientApp::currentFormProfile() const
{
    RdpProfile p;
    p.name = m_nameEdit->text().trimmed();
    p.host = m_hostEdit->text().trimmed();
    p.port = m_portEdit->text().trimmed().toInt();
    if (p.port <= 0) p.port = 3389;
    p.user = m_userEdit->text().trimmed();
    p.domain = m_domainEdit->text().trimmed();
    p.resolution = m_resCombo->currentText();
    p.audio = m_audioChk->isChecked();
    p.clipboard = m_clipChk->isChecked();
    return p;
}

void RdpClientApp::loadProfiles()
{
    m_profiles.clear();
    m_profileList->clear();
    const QByteArray raw = QSettings("Arento", "ArentoOS").value("rdp/profiles").toByteArray();
    const QJsonArray arr = QJsonDocument::fromJson(raw).array();
    for (const auto &v : arr) {
        const QJsonObject o = v.toObject();
        RdpProfile p;
        p.name = o.value("name").toString();
        p.host = o.value("host").toString();
        p.port = o.value("port").toInt(3389);
        p.user = o.value("user").toString();
        p.domain = o.value("domain").toString();
        p.resolution = o.value("res").toString("1280x720");
        p.audio = o.value("audio").toBool(true);
        p.clipboard = o.value("clip").toBool(true);
        m_profiles.append(p);
        m_profileList->addItem(p.name + " (" + p.host + ")");
    }
}

void RdpClientApp::saveProfiles()
{
    QJsonArray arr;
    m_profileList->clear();
    for (const auto &p : m_profiles) {
        QJsonObject o;
        o["name"] = p.name; o["host"] = p.host; o["port"] = p.port;
        o["user"] = p.user; o["domain"] = p.domain; o["res"] = p.resolution;
        o["audio"] = p.audio; o["clip"] = p.clipboard;
        arr.append(o);
        m_profileList->addItem(p.name + " (" + p.host + ")");
    }
    QSettings("Arento", "ArentoOS").setValue("rdp/profiles", QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void RdpClientApp::connectCurrent()
{
    const RdpProfile p = currentFormProfile();
    if (p.host.isEmpty()) {
        m_status->setText("Vul eerst een computeradres of IP in.");
        return;
    }
    const QString freerdpBin = !QStandardPaths::findExecutable("xfreerdp3").isEmpty()
                                   ? QStringLiteral("xfreerdp3")
                                   : QStandardPaths::findExecutable("xfreerdp");
    if (!freerdpBin.isEmpty()) {
        if (Network::startRdpTerminal(QStringList{freerdpBin} + buildFreerdpArgs(p), p.host))
            m_status->setText("RDP-client geopend voor " + p.host + ". Meld aan in het sessievenster.");
        else
            m_status->setText("De verbinding kon niet worden gestart.");
    } else if (!QStandardPaths::findExecutable("rdesktop").isEmpty()) {
        QStringList rdArgs;
        if (!p.user.isEmpty()) rdArgs << "-u" << p.user;
        if (!p.domain.isEmpty()) rdArgs << "-d" << p.domain;
        if (p.resolution == "Volledig scherm") rdArgs << "-f";
        else if (!p.resolution.isEmpty()) rdArgs << "-g" << p.resolution;
        if (p.clipboard) rdArgs << "-r" << "clipboard:PRIMARYCLIPBOARD";
        const int safePort = (p.port >= 1 && p.port <= 65535) ? p.port : 3389;
        const QString formattedHost = (p.host.contains(':') && !p.host.startsWith('['))
                                          ? QString("[%1]").arg(p.host)
                                          : p.host;
        rdArgs << "--" << QString("%1:%2").arg(formattedHost).arg(safePort);
        QProcess::startDetached("rdesktop", rdArgs);
        m_status->setText("RDP-sessie gestart (rdesktop) met " + p.host);
    } else {
        m_status->setText("xfreerdp3/xfreerdp is niet geïnstalleerd (installeer freerdp3-x11, of freerdp2-x11 op Debian 12).");
    }
}

// ============================================================================
// 4. PhoneLinkApp (KDE Connect UI)
// ============================================================================
PhoneLinkApp::PhoneLinkApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Telefoonkoppeling");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:15px;'>Telefoonkoppeling</b>  <span style='font-size:11px; color:#71717a;'>KDE Connect</span>", this));
    top->addStretch();
    auto *refBtn = new QPushButton("Apparaten vernieuwen", this);
    top->addWidget(refBtn);
    vl->addLayout(top);

    m_devList = new QListWidget(this);
    m_devList->setFixedHeight(120);
    vl->addWidget(m_devList);

    auto *actions = new QHBoxLayout();
    auto *pingBtn  = new QPushButton("Ping telefoon", this);
    auto *ringBtn  = new QPushButton("Laat rinkelen", this);
    auto *shareBtn = new QPushButton("Bestand verzenden...", this);
    auto *clipBtn  = new QPushButton("Klembord sturen", this);
    shareBtn->setObjectName("primaryBtn");
    actions->addWidget(pingBtn);
    actions->addWidget(ringBtn);
    actions->addWidget(shareBtn);
    actions->addWidget(clipBtn);
    actions->addStretch();
    vl->addLayout(actions);

    // SMS quick-send card
    auto *smsCard = new QWidget(this);
    smsCard->setObjectName("card");
    auto *sl = new QVBoxLayout(smsCard);
    sl->setContentsMargins(12, 10, 12, 10);
    sl->addWidget(new QLabel("<b>SMS versturen via gekoppelde telefoon</b>", smsCard));
    auto *smsRow = new QHBoxLayout();
    m_smsNumber = new QLineEdit(smsCard); m_smsNumber->setPlaceholderText("+32 4xx xx xx xx"); m_smsNumber->setFixedWidth(160);
    m_smsBody   = new QLineEdit(smsCard); m_smsBody->setPlaceholderText("Typ je SMS-bericht...");
    auto *smsBtn = new QPushButton("Versturen", smsCard);
    smsBtn->setObjectName("primaryBtn");
    smsRow->addWidget(m_smsNumber);
    smsRow->addWidget(m_smsBody, 1);
    smsRow->addWidget(smsBtn);
    sl->addLayout(smsRow);
    vl->addWidget(smsCard);

    auto *more = new QHBoxLayout();
    auto *noteBtn = new QPushButton("Meldingen ophalen", this);
    auto *clearBtn = new QPushButton("Melding wissen", this);
    auto *filesBtn = new QPushButton("Bestanden bekijken", this);
    auto *photoBtn = new QPushButton("Foto maken", this);
    auto *screenBtn = new QPushButton("Telefoonscherm", this);
    for (QPushButton *b : {noteBtn, clearBtn, filesBtn, photoBtn, screenBtn})
        more->addWidget(b);
    more->addStretch();
    vl->addLayout(more);
    m_notifications = new QListWidget(this);
    m_notifications->setAccessibleName("Meldingen van je telefoon");
    m_notifications->setWordWrap(true);
    vl->addWidget(m_notifications, 1);
    connect(noteBtn, &QPushButton::clicked, this, &PhoneLinkApp::loadNotifications);
    connect(clearBtn, &QPushButton::clicked, this, [this] {
        auto *item = m_notifications->currentItem();
        if (!item) {
            m_status->setText("Kies eerst een melding.");
            return;
        }
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall("org.kde.kdeconnect", item->data(Qt::UserRole).toString(),
            "org.kde.kdeconnect.device.notifications.notification", "dismiss"));
        delete item;
    });
    connect(filesBtn, &QPushButton::clicked, this, [this] {
        m_status->setText("Verbinden met de bestanden van je telefoon...");
        askPhone("sftp", "mountAndWait", {}, [this](const QVariant &ok) {
            if (!ok.toBool()) {
                m_status->setText("De telefoon geeft geen toegang. Sta bestanden toe in de app KDE Connect op je telefoon.");
                return;
            }
            askPhone("sftp", "mountPoint", {}, [this](const QVariant &place) {
                m_status->setText("Bestanden geopend in Verkenner.");
                QProcess::startDetached("xdg-open", {place.toString()});
            });
        });
    });
    connect(photoBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty()) { m_status->setText("Selecteer eerst een telefoon."); return; }
        const QString file = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Telefoon_"
                             + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".jpg";
        QProcess::startDetached("kdeconnect-cli", {"-d", id, "--photo", file});
        m_status->setText("Maak de foto op je telefoon. Ze komt in Afbeeldingen.");
    });
    connect(screenBtn, &QPushButton::clicked, this, [this] {
        const bool there = !QStandardPaths::findExecutable("scrcpy").isEmpty();
        if (there)
            QProcess::startDetached("scrcpy", {"--window-title", "Telefoonscherm"});
        m_status->setText(there ? "Sluit een Android-telefoon aan met USB en sta USB-foutopsporing toe."
                                : "Hiervoor is scrcpy nodig: Instellingen, Systeembeheer, Optionele onderdelen.");
    });

    m_status = new QLabel("Zoeken naar gekoppelde telefoons via KDE Connect...", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(refBtn, &QPushButton::clicked, this, &PhoneLinkApp::refreshDevices);
    connect(pingBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty()) { m_status->setText("Selecteer eerst een telefoon."); return; }
        QProcess::startDetached("kdeconnect-cli", {"-d", id, "--ping-msg", "Hallo vanaf Arento OS!"});
        m_status->setText("Ping verstuurd naar telefoon.");
    });
    connect(ringBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty()) { m_status->setText("Selecteer eerst een telefoon."); return; }
        QProcess::startDetached("kdeconnect-cli", {"-d", id, "--ring"});
        m_status->setText("Rinkelsignaal verzonden.");
    });
    connect(shareBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty()) { m_status->setText("Selecteer eerst een telefoon."); return; }
        const QString f = QFileDialog::getOpenFileName(this, "Bestand naar telefoon sturen", QDir::homePath());
        if (f.isEmpty()) return;
        QProcess::startDetached("kdeconnect-cli", {"-d", id, "--share", f});
        m_status->setText("Bestand verzonden: " + QFileInfo(f).fileName());
    });
    connect(clipBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty()) { m_status->setText("Selecteer eerst een telefoon."); return; }
        const QString txt = QApplication::clipboard()->text();
        if (!txt.isEmpty()) {
            QProcess::startDetached("kdeconnect-cli", {"-d", id, "--share-text", txt});
            m_status->setText("Klembord gedeeld met telefoon.");
        }
    });
    connect(smsBtn, &QPushButton::clicked, this, [this] {
        const QString id = selectedDeviceId();
        if (id.isEmpty() || m_smsNumber->text().trimmed().isEmpty() || m_smsBody->text().trimmed().isEmpty()) {
            m_status->setText("Selecteer een telefoon en vul nummer + bericht in.");
            return;
        }
        QProcess::startDetached("kdeconnect-cli", {"-d", id, "--send-sms", m_smsBody->text().trimmed(),
                                                   "--destination", m_smsNumber->text().trimmed()});
        m_smsBody->clear();
        m_status->setText("SMS-opdracht verstuurd naar telefoon.");
    });

    setDarkTheme(false);
    refreshDevices();
}

void PhoneLinkApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("PhoneLinkApp", dark));
}

QList<PhoneLinkApp::PhoneDevice> PhoneLinkApp::parseKdeConnectDevices(const QString &output)
{
    QList<PhoneDevice> out;
    for (const QString &raw : output.split('\n', Qt::SkipEmptyParts)) {
        const QString ln = raw.trimmed();
        if (ln.isEmpty()) continue;
        // 'kdeconnect-cli --id-name-only' outputs "<id> <name>" (space-separated, no colon);
        // also accept legacy "<id>: <name>" format for backward compatibility.
        const int sepSpace = ln.indexOf(' ');
        const int sepColon = ln.indexOf(':');
        PhoneDevice d;
        if (sepColon > 0 && (sepSpace < 0 || sepColon < sepSpace)) {
            d.id = ln.left(sepColon).trimmed();
            d.name = ln.mid(sepColon + 1).trimmed();
        } else if (sepSpace > 0) {
            d.id = ln.left(sepSpace).trimmed();
            d.name = ln.mid(sepSpace + 1).trimmed();
        }
        if (!d.id.isEmpty() && !d.name.isEmpty())
            out.append(d);
    }
    return out;
}

void PhoneLinkApp::askPhone(const QString &plugin, const QString &method, const QVariantList &args, std::function<void(const QVariant &)> answer)
{
    const QString id = selectedDeviceId();
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_]+$")); // it becomes part of an object path
    if (!safe.match(id).hasMatch()) {
        m_status->setText("Selecteer eerst een telefoon.");
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall("org.kde.kdeconnect", "/modules/kdeconnect/devices/" + id + '/' + plugin,
                                                      "org.kde.kdeconnect.device." + plugin, method);
    msg.setArguments(args);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 30000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, answer](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError())
            m_status->setText("De telefoon antwoordt niet. Staat deze functie aan in KDE Connect?");
        else
            answer(w->reply().arguments().value(0));
    });
}

void PhoneLinkApp::loadNotifications()
{
    m_notifications->clear();
    askPhone("notifications", "activeNotifications", {}, [this, device = selectedDeviceId()](const QVariant &ids) {
        const QStringList list = ids.toStringList();
        m_status->setText(list.isEmpty() ? QString("Geen meldingen op je telefoon.") : QString("%1 melding(en)").arg(list.size()));
        for (const QString &id : list)
            addNotification(device, id);
    });
}

void PhoneLinkApp::addNotification(const QString &device, const QString &id)
{
    const QString path = "/modules/kdeconnect/devices/" + device + "/notifications/" + id;
    QDBusMessage msg = QDBusMessage::createMethodCall("org.kde.kdeconnect", path, "org.freedesktop.DBus.Properties", "GetAll");
    msg << "org.kde.kdeconnect.device.notifications.notification";
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError())
            return;
        const QVariantMap map = reply.value();
        auto *item = new QListWidgetItem(QString("%1: %2\n%3").arg(map.value("appName").toString(), map.value("title").toString(), map.value("text").toString()), m_notifications);
        item->setData(Qt::UserRole, path);
    });
}

QString PhoneLinkApp::selectedDeviceId() const
{
    const int row = m_devList->currentRow();
    if (row < 0 || row >= m_devices.size()) return QString();
    return m_devices[row].id;
}

void PhoneLinkApp::refreshDevices()
{
    m_devList->clear();
    m_devices.clear();
    if (QStandardPaths::findExecutable("kdeconnect-cli").isEmpty()) {
        m_status->setText("Installeer KDE Connect via Arento Store om je Android/iPhone te koppelen.");
        return;
    }
    QPointer<PhoneLinkApp> self(this);
    AsyncProc::run("kdeconnect-cli", {"-a", "--id-name-only"}, this,
                   [self](int, const QString &out, const QString &) {
        if (!self) return;
        self->m_devices = parseKdeConnectDevices(out);
        for (const auto &d : self->m_devices)
            self->m_devList->addItem(d.name + " (" + d.id + ")");
        if (self->m_devices.isEmpty())
            self->m_status->setText("Geen gekoppelde telefoons bereikbaar op dit Wi-Fi-netwerk.");
        else {
            self->m_devList->setCurrentRow(0);
            self->m_status->setText(QString("%1 gekoppelde telefoon(s) gevonden.").arg(self->m_devices.size()));
        }
    });
}

// ============================================================================
// 5. FeedbackHubApp (Pre-filled GitHub Issues + System Logs)
// ============================================================================
FeedbackHubApp::FeedbackHubApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Feedback-hub");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    vl->addWidget(new QLabel("<b style='font-size:15px;'>Arento Feedback-hub</b>  <span style='font-size:11px; color:#71717a;'>GitHub Issues</span>", this));

    auto *form = new QFormLayout();
    m_catCombo = new QComboBox(this);
    m_catCombo->addItems({"Bug / Probleem", "Functievoorstel", "Prestaties / Crash"});
    m_titleEdit = new QLineEdit(this);
    m_titleEdit->setPlaceholderText("Korte samenvatting van je feedback...");
    form->addRow("Categorie:", m_catCombo);
    form->addRow("Titel:", m_titleEdit);
    vl->addLayout(form);

    m_descEdit = new QTextEdit(this);
    m_descEdit->setPlaceholderText("Beschrijf de stappen om het probleem te reproduceren of je idee...");
    vl->addWidget(m_descEdit, 1);

    m_attachLogs = new QCheckBox("Systeeminfo en laatste 20 journalctl-regels automatisch bijvoegen", this);
    m_attachLogs->setChecked(true);
    vl->addWidget(m_attachLogs);

    auto *btns = new QHBoxLayout();
    auto *copyBtn = new QPushButton("Kopieer Markdown", this);
    auto *sendBtn = new QPushButton("Openen op GitHub Issues", this);
    sendBtn->setObjectName("primaryBtn");
    btns->addWidget(copyBtn);
    btns->addStretch();
    btns->addWidget(sendBtn);
    vl->addLayout(btns);

    m_status = new QLabel("Feedback wordt nooit zonder jouw toestemming verstuurd.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(copyBtn, &QPushButton::clicked, this, [this] { submitFeedback(false); });
    connect(sendBtn, &QPushButton::clicked, this, [this] { submitFeedback(true); });
    setDarkTheme(false);
}

void FeedbackHubApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("FeedbackHubApp", dark));
}

QString FeedbackHubApp::buildIssueUrl(const QString &category, const QString &title, const QString &body)
{
    QUrl url("https://github.com/YorreSaerens/arento-os/issues/new");
    QUrlQuery q;
    q.addQueryItem("title", QString("[%1] %2").arg(category, title));
    q.addQueryItem("body", body);
    url.setQuery(q);
    return url.toString();
}

void FeedbackHubApp::submitFeedback(bool openBrowser)
{
    const QString title = m_titleEdit->text().trimmed();
    if (title.isEmpty()) {
        m_status->setText("Vul eerst een titel in.");
        return;
    }
    const QString cat = m_catCombo->currentText();
    QString body = m_descEdit->toPlainText().trimmed() +
        QString("\n\n### Systeeminfo\n- OS: %1 (%2)\n- Kernel: %3\n")
            .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(), QSysInfo::kernelVersion());

    auto finish = [this, openBrowser, cat, title](const QString &fullBody) {
        if (!openBrowser) {
            QApplication::clipboard()->setText(QString("# [%1] %2\n\n%3").arg(cat, title, fullBody));
            m_status->setText("Volledig rapport gekopieerd naar klembord.");
        } else {
            QDesktopServices::openUrl(QUrl(buildIssueUrl(cat, title, fullBody)));
            m_status->setText("GitHub Issues-formulier geopend in je browser.");
        }
    };

    if (!m_attachLogs->isChecked()) {
        finish(body);
        return;
    }
    QPointer<FeedbackHubApp> self(this);
    AsyncProc::run("journalctl", {"-n", "20", "--no-pager"}, this,
                   [self, body, finish](int, const QString &out, const QString &) {
        if (!self) return;
        QString withLogs = body;
        if (!out.isEmpty())
            withLogs += "\n### Recente logs\n```\n" + out.left(1200) + "\n```\n";
        finish(withLogs);
    });
}

// ============================================================================
// 6. TipsApp (Interactive Arento OS Onboarding & Shortcut Guide)
// ============================================================================
TipsApp::TipsApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Aan de slag — Tips");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(12);

    vl->addWidget(new QLabel("<b style='font-size:18px;'>Welkom bij Arento OS — Aan de slag</b>", this));
    vl->addWidget(new QLabel("Ontdek de krachtigste sneltoetsen en ingebouwde tools. Klik op 'Probeer nu' om een functie direct te testen.", this));

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *host = new QWidget(scroll);
    auto *grid = new QGridLayout(host);
    grid->setSpacing(12);

    struct TipCard { const char *title; const char *desc; const char *btn; const char *act; };
    static const TipCard kTips[] = {
        {"Snap Layouts (Win + Z)", "Deel je scherm direct op in 2, 3 of 4 vensters met 1 klik.", "Snap Layouts tonen", "snaplayouts"},
        {"Arento AI (100% Lokaal)", "Voer acties uit op je pc of stel een vraag. Alles blijft op deze computer.", "Arento AI openen", "ai"},
        {"Knipprogramma & OCR (Win+Shift+S)", "Maak schermknipsels, teken aantekeningen of kopieer tekst uit foto's.", "Knipprogramma starten", "snip"},
        {"Logboeken & Apparaatbeheer", "Inspecteer systeemgebeurtenissen, hardware en services.", "Logboeken openen", "eventviewer"},
        {"Kleurkiezer (Win+Shift+C)", "Pak elke pixelkleur op je scherm in HEX, RGB of HSL.", "Kleurkiezer starten", "colorpicker"},
        {"Arento Beveiliging & Drivers", "Beheer je firewall, virusscanner, versleuteling en stuurprogramma's.", "Beveiliging openen", "security"},
    };

    int i = 0;
    for (const auto &t : kTips) {
        auto *card = new QWidget(host);
        card->setObjectName("card");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(8);
        cl->addWidget(new QLabel(QString("<b style='font-size:13px;'>%1</b>").arg(QString::fromUtf8(t.title)), card));
        auto *dl = new QLabel(QString::fromUtf8(t.desc), card);
        dl->setWordWrap(true);
        cl->addWidget(dl, 1);
        auto *btn = new QPushButton(QString::fromUtf8(t.btn), card);
        btn->setObjectName("primaryBtn");
        connect(btn, &QPushButton::clicked, this, [this, act = QString::fromUtf8(t.act)] {
            emit actionRequested(act);
        });
        cl->addWidget(btn, 0, Qt::AlignLeft);
        grid->addWidget(card, i / 2, i % 2);
        ++i;
    }

    scroll->setWidget(host);
    vl->addWidget(scroll, 1);
    setDarkTheme(false);
}

void TipsApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(commonAppQss("TipsApp", dark));
}
