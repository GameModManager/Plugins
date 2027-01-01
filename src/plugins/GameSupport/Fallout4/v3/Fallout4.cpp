// Fallout 4 game support, plugin API v3: MO2's IPluginGame plus GMM's optional
// interfaces (uibase/gmm/), which MO2 ignores. Behaviour follows MO2's
// game_fallout4 (ModOrganizer2/modorganizer-game_bethesda).

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QRegularExpression>
#include <QTextStream>

#include <uibase/game_features/dataarchives.h>
#include <uibase/game_features/igamefeatures.h>
#include <uibase/game_features/localsavegames.h>
#include <uibase/game_features/scriptextender.h>
#include <uibase/gmm/archives.h>
#include <uibase/executableinfo.h>
#include <uibase/gmm/game.h>
#include <uibase/gmm/saves.h>
#include <uibase/iplugindiagnose.h>
#include <uibase/iplugingame.h>
#include <uibase/utility.h>

#include "Fallout4SaveGame.h"

#include <memory>

namespace {

using namespace MOBase;

const QString kFolder = QStringLiteral("Fallout4");

// The game sees these names case-insensitively; a Linux folder does not.
QString findFile(const QDir &dir, const QString &name) {
  for (const auto &entry : dir.entryList(QDir::Files | QDir::Hidden))
    if (entry.compare(name, Qt::CaseInsensitive) == 0)
      return dir.filePath(entry);
  return dir.filePath(name);
}

// sTestFile1..10 under [General]: with any set, the game ignores plugins.txt.
QStringList testFiles(const QString &ini) {
  QStringList plugins;
  QFile file(ini);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return plugins;
  bool general = false;
  QTextStream in(&file);
  for (QString line; in.readLineInto(&line);) {
    line = line.trimmed();
    if (line.startsWith('[')) {
      general = line.compare("[General]", Qt::CaseInsensitive) == 0;
      continue;
    }
    const auto eq = line.indexOf('=');
    if (!general || eq < 0)
      continue;
    static const QRegularExpression key("^sTestFile([1-9]|10)$",
                                        QRegularExpression::CaseInsensitiveOption);
    const QString value = line.mid(eq + 1).trimmed();
    if (key.match(line.left(eq).trimmed()).hasMatch() && !value.isEmpty() &&
        !plugins.contains(value, Qt::CaseInsensitive))
      plugins << value;
  }
  return plugins;
}

class Fallout4Save : public ISaveGame, public MOBase::gmm::ISaveDetails {
public:
  explicit Fallout4Save(::gmm::gamebryo::SaveInfo info) : info_(std::move(info)) {}

  QString getFilepath() const override {
    return QString::fromStdString(info_.file_path.string());
  }
  QDateTime getCreationTime() const override {
    return QDateTime::fromSecsSinceEpoch(info_.creation_time);
  }
  QString getName() const override {
    return QStringLiteral("%1, #%2, Level %3, %4")
        .arg(QString::fromStdString(info_.pc_name))
        .arg(info_.save_number)
        .arg(info_.pc_level)
        .arg(QString::fromStdString(info_.pc_location));
  }
  QString getSaveGroupIdentifier() const override {
    return QString::fromStdString(info_.pc_name);
  }
  QStringList allFiles() const override {
    QStringList files{getFilepath()};
    const QFileInfo save(getFilepath());
    const QString cosave = save.dir().filePath(save.completeBaseName() + ".f4se");
    if (QFile::exists(cosave))
      files << cosave;
    return files;
  }

  MOBase::gmm::SaveDetails details() const override {
    MOBase::gmm::SaveDetails d;
    d.characterName = QString::fromStdString(info_.pc_name);
    d.level         = info_.pc_level;
    d.location      = QString::fromStdString(info_.pc_location);
    d.saveNumber    = info_.save_number;
    const auto list = [](const std::vector<std::string> &in) {
      QStringList out;
      for (const auto &s : in)
        out << QString::fromStdString(s);
      return out;
    };
    d.plugins       = list(info_.plugins);
    d.lightPlugins  = list(info_.light_plugins);
    d.mediumPlugins = list(info_.medium_plugins);

    const int w = info_.screenshot_width, h = info_.screenshot_height;
    if (w > 0 && h > 0) {
      const auto pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
      const bool rgba   = info_.screenshot.size() == pixels * 4;
      if (rgba || info_.screenshot.size() == pixels * 3) {
        d.screenshot = QImage(info_.screenshot.data(), w, h, w * (rgba ? 4 : 3),
                              rgba ? QImage::Format_RGBA8888 : QImage::Format_RGB888)
                           .copy();
      }
    }
    return d;
  }

private:
  ::gmm::gamebryo::SaveInfo info_;
};

// MO2's game features for Fallout 4.
class Fallout4Archives : public MOBase::DataArchives, public MOBase::gmm::IArchiveListKey {
public:
  QStringList vanillaArchives() const override {
    return {"Fallout4 - Textures1.ba2",   "Fallout4 - Textures2.ba2",
            "Fallout4 - Textures3.ba2",   "Fallout4 - Textures4.ba2",
            "Fallout4 - Textures5.ba2",   "Fallout4 - Textures6.ba2",
            "Fallout4 - Textures7.ba2",   "Fallout4 - Textures8.ba2",
            "Fallout4 - Textures9.ba2",   "Fallout4 - Meshes.ba2",
            "Fallout4 - MeshesExtra.ba2", "Fallout4 - Voices.ba2",
            "Fallout4 - Sounds.ba2",      "Fallout4 - Interface.ba2",
            "Fallout4 - Animations.ba2",  "Fallout4 - Materials.ba2",
            "Fallout4 - Shaders.ba2",     "Fallout4 - Startup.ba2",
            "Fallout4 - Misc.ba2"};
  }
  // GMM adds and removes the profile's archives itself, for the run only.
  QStringList archives(const MOBase::IProfile *) const override {
    return vanillaArchives();
  }
  void addArchive(MOBase::IProfile *, int, const QString &) override {}
  void removeArchive(MOBase::IProfile *, const QString &) override {}

  QString archiveListIni() const override { return "Fallout4.ini"; }
  QString archiveListSection() const override { return "Archive"; }
  QString archiveListKey() const override { return "sResourceArchiveList2"; }
};

class Fallout4LocalSavegames : public MOBase::LocalSavegames {
public:
  explicit Fallout4LocalSavegames(const IPluginGame &game) : game_(game) {}
  MappingType mappings(const QDir &profileSaveDir) const override {
    return {{profileSaveDir.absolutePath(),
             game_.documentsDirectory().absoluteFilePath("Saves"), true, true}};
  }
  // GMM writes sLocalSavePath itself, so there is nothing to prepare.
  bool prepareProfile(MOBase::IProfile *) override { return false; }

private:
  const IPluginGame &game_;
};

// Reads the COFF Machine field from a PE executable header (0 if unreadable).
WORD peMachine(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return 0;
  const QByteArray head = file.read(0x40);
  if (head.size() < 0x40 || head[0] != 'M' || head[1] != 'Z')
    return 0;
  const auto u16 = [](const QByteArray &b, int at) {
    return static_cast<WORD>(static_cast<unsigned char>(b[at]) |
                             (static_cast<unsigned char>(b[at + 1]) << 8));
  };
  const auto u32 = [&u16](const QByteArray &b, int at) {
    return static_cast<quint32>(u16(b, at)) |
           (static_cast<quint32>(u16(b, at + 2)) << 16);
  };
  if (!file.seek(u32(head, 0x3C)))
    return 0;
  const QByteArray sig = file.read(6);
  if (sig.size() < 6 || sig[0] != 'P' || sig[1] != 'E' || sig[2] != 0 || sig[3] != 0)
    return 0;
  return u16(sig, 4);
}

class Fallout4ScriptExtender : public MOBase::ScriptExtender {
public:
  explicit Fallout4ScriptExtender(const IPluginGame &game) : game_(game) {}
  QString BinaryName() const override { return "f4se_loader.exe"; }
  QString PluginPath() const override { return "f4se/plugins"; }
  QString loaderName() const override { return BinaryName(); }
  QString loaderPath() const override {
    return game_.gameDirectory().absoluteFilePath(loaderName());
  }
  QString savegameExtension() const override { return "f4se"; }
  bool isInstalled() const override {
    return game_.gameDirectory().exists(loaderName());
  }
  QString getExtenderVersion() const override { return getFileVersion(loaderPath()); }
  WORD getArch() const override { return peMachine(loaderPath()); }

private:
  const IPluginGame &game_;
};

class GameFallout4 : public IPluginGame,
                     public IPluginDiagnose,
                     public MOBase::gmm::IGameBuilds,
                     public MOBase::gmm::IGameLayout,
                     public MOBase::gmm::ISaveReader {
  Q_OBJECT
  Q_PLUGIN_METADATA(IID "org.gamemodmanager.Fallout4")
  Q_INTERFACES(MOBase::IPlugin MOBase::IPluginGame MOBase::IPluginDiagnose
                   MOBase::gmm::IGameBuilds
                   MOBase::gmm::IGameLayout MOBase::gmm::ISaveReader)

public:
  // -- IPlugin
  bool init(IOrganizer *organizer) override {
    auto *features = organizer->gameFeatures();
    features->registerFeature(this, std::make_shared<Fallout4Archives>(), 0);
    features->registerFeature(this, std::make_shared<Fallout4LocalSavegames>(*this), 0);
    features->registerFeature(this, std::make_shared<Fallout4ScriptExtender>(*this), 0);
    return true;
  }
  QString name() const override { return "Fallout 4"; }
  QString author() const override { return "GameModManager Team"; }
  QString description() const override {
    return "Fallout 4 game support (plugins.txt load order, Data/ layout, "
           "BA2 archives, Fallout4.ccc Creation Club)";
  }
  VersionInfo version() const override { return VersionInfo(3, 0, 0); }
  QList<PluginSetting> settings() const override { return {}; }

  // -- IPluginGame: identity
  QString gameName() const override { return "Fallout 4"; }
  QString gameShortName() const override { return kFolder; }
  QString gameNexusName() const override { return "fallout4"; }
  QString steamAPPId() const override { return "377160"; }
  int nexusGameID() const override { return 1151; }
  int nexusModOrganizerID() const override { return 28715; }
  QStringList validShortNames() const override { return {}; }
  QString lootGameName() const override { return "fallout4"; }
  QStringList primarySources() const override { return {"Nexus Mods"}; }
  QIcon gameIcon() const override { return {}; }

  // -- files and folders
  QString binaryName() const override { return "Fallout4.exe"; }
  QString getLauncherName() const override { return "Fallout4Launcher.exe"; }
  QList<ExecutableInfo> executables() const override {
    QList<ExecutableInfo> list;
    for (const char *exe : {"f4se_loader.exe", "Fallout4.exe", "Fallout4Launcher.exe",
                            "CreationKit.exe"})
      list << ExecutableInfo(QString(exe).section('.', 0, 0),
                             QFileInfo(gameDirectory().filePath(exe)));
    return list;
  }
  QList<ExecutableForcedLoadSetting> executableForcedLoads() const override {
    return {};
  }
  void detectGame() override {}
  bool isInstalled() const override { return looksValid(gameDirectory()); }
  bool looksValid(const QDir &dir) const override {
    return !dir.path().isEmpty() && dir.exists(binaryName());
  }
  void setGamePath(const QString &path) override { path_ = path; }
  QDir gameDirectory() const override { return QDir(path_); }
  QDir dataDirectory() const override { return gameDirectory().filePath("Data"); }
  QDir documentsDirectory() const override {
    return getKnownFolder(FOLDERID_Documents).filePath("My Games/" + kFolder);
  }
  QDir savesDirectory() const override {
    return documentsDirectory().filePath("Saves");
  }
  QStringList gameVariants() const override { return {"Regular"}; }
  QString gameVersion() const override {
    return getFileVersion(gameDirectory().filePath(binaryName()));
  }
  void setGameVariant(const QString &) override {}

  void initializeProfile(const QDir &directory,
                         ProfileSettings settings) const override {
    const auto copy = [&](const QDir &from, const QString &name, const QString &as) {
      const QString target = directory.filePath(as);
      if (!QFile::exists(target))
        QFile::copy(findFile(from, name), target);
    };
    if (settings.testFlag(MODS))
      copy(localAppData(), "plugins.txt", "plugins.txt");
    if (settings.testFlag(CONFIGURATION)) {
      if (settings.testFlag(PREFER_DEFAULTS) ||
          !QFile::exists(findFile(documentsDirectory(), "fallout4.ini")))
        copy(gameDirectory(), "fallout4_default.ini", "fallout4.ini");
      else
        copy(documentsDirectory(), "fallout4.ini", "fallout4.ini");
      copy(documentsDirectory(), "fallout4prefs.ini", "fallout4prefs.ini");
      copy(documentsDirectory(), "fallout4custom.ini", "fallout4custom.ini");
    }
  }
  QStringList iniFiles() const override {
    return {"fallout4.ini", "fallout4prefs.ini", "fallout4custom.ini"};
  }

  // -- load order
  QStringList primaryPlugins() const override {
    QStringList plugins{"Fallout4.esm"};
    plugins << DLCPlugins();
    plugins << (testFilePlugins().isEmpty() ? CCPlugins() : testFilePlugins());
    return plugins;
  }
  QStringList DLCPlugins() const override {
    return {"DLCRobot.esm",       "DLCworkshop01.esm", "DLCCoast.esm",
            "DLCworkshop02.esm",  "DLCworkshop03.esm", "DLCNukaWorld.esm",
            "DLCUltraHighResolution.esm"};
  }
  QStringList CCPlugins() const override {
    QStringList plugins;
    if (path_.isEmpty())
      return plugins;
    QFile ccc(findFile(gameDirectory(), "Fallout4.ccc"));
    if (!ccc.open(QIODevice::ReadOnly | QIODevice::Text))
      return plugins;
    QTextStream in(&ccc);
    for (QString line; in.readLineInto(&line);) {
      line = line.trimmed();
      if (!line.isEmpty() && !line.startsWith('#') &&
          !plugins.contains(line, Qt::CaseInsensitive))
        plugins << line;
    }
    return plugins;
  }
  LoadOrderMechanism loadOrderMechanism() const override {
    return testFilePlugins().isEmpty() ? LoadOrderMechanism::PluginsTxt
                                       : LoadOrderMechanism::None;
  }
  SortMechanism sortMechanism() const override {
    return testFilePlugins().isEmpty() ? SortMechanism::LOOT : SortMechanism::NONE;
  }

  // -- IPluginDiagnose
  std::vector<unsigned int> activeProblems() const override {
    if (testFilePlugins().isEmpty())
      return {};
    return {kTestFile};
  }
  QString shortDescription(unsigned int) const override {
    return "sTestFile entries are present";
  }
  QString fullDescription(unsigned int) const override {
    return "Fallout4Custom.ini has sTestFile settings. Remove them, or the game "
           "will not read plugins.txt.";
  }
  bool hasGuidedFix(unsigned int) const override { return false; }
  void startGuidedFix(unsigned int) const override {}

  // -- saves
  std::vector<std::shared_ptr<const ISaveGame>>
  listSaves(QDir folder) const override {
    std::vector<std::shared_ptr<const ISaveGame>> saves;
    for (const auto &file : folder.entryInfoList({"*.fos"}, QDir::Files))
      if (auto save = readSave(file.filePath()))
        saves.push_back(std::move(save));
    return saves;
  }
  std::shared_ptr<const ISaveGame> readSave(const QString &path) const override {
    ::gmm::gamebryo::Fallout4SaveGame parser(path.toStdString(), "Fallout4");
    auto info = parser.parse();
    if (info.pc_name.empty())  // not a readable save
      return nullptr;
    return std::make_shared<Fallout4Save>(std::move(info));
  }

  // -- GMM: the builds supported (Windows; on Linux that means Proton)
  QList<MOBase::gmm::GameBuild> gameBuilds() const override {
    return {{MOBase::gmm::Platform::Windows, {}, {}, {}}};
  }

  // -- GMM: main window layout and facts MO2 has no method for
  QList<MOBase::gmm::GameTab> gameTabs() const override {
    return {
        {"plugins", "Plugins", "Data/",
         "ESP/ESM/ESL plugin load order via plugins.txt", "", "", "archives", ""},
        {"archives", "Archives", "Data/", "BA2 archive files loaded by the game engine",
         "", "", "downloads", ""},
        {"saves", "Saves", "Documents/My Games/Fallout4/Saves/",
         "Save game files (.fos, .f4se)", "", "", "downloads", "data"},
        {"downloads", "Downloads", "downloads/", "Download mods from Nexus Mods", "nxm",
         "nexusmods.com", "", ""},
        {"data", "Data", "", "Virtual file system view of the game's Data folder", "",
         "", "downloads", "archives"}};
  }
  QMap<QString, QString> gameKnowledge() const override {
    return {
        {"mod_counter_label", "Plugins"},
        {"mod_valid_dirs",
         "interface,meshes,music,scripts,sound,strings,textures,trees,video,"
         "materials,f4se,distantlod,asi,Tools,MCM,distantland,mits,dllplugins,"
         "CalienteTools,shadersfx,aaf"},
        {"mod_valid_exts", "esp,esm,esl,ba2,modgroups,ini,csg,cdx"},
        {"case_sensitive", "false"},
        {"localappdata_folder", kFolder},
        {"mygames_folder", kFolder},
        {"game_cover_url",
         "https://shared.steamstatic.com/store_item_assets/steam/apps/377160/"
         "library_600x900_2x.jpg"},
        {"game_icon_url",
         "https://cdn.cloudflare.steamstatic.com/steamcommunity/public/images/apps/"
         "377160/4779b4257a79b821717aaec10e6ddd5074bb5680.ico"},
        {"creation_club_file", "Fallout4.ccc"},
        {"save_extensions", "fos"},
        {"loot_masterlist_repo", "fallout4"}};
  }

private:
  static constexpr unsigned int kTestFile = 1;

  static QDir localAppData() {
    return getKnownFolder(FOLDERID_LocalAppData).filePath(kFolder);
  }
  // Without a game path there is no prefix to look in yet.
  QStringList testFilePlugins() const {
    if (path_.isEmpty())
      return {};
    return testFiles(findFile(documentsDirectory(), "Fallout4Custom.ini"));
  }

  QString path_;
};

}  // namespace

#include "Fallout4.moc"
